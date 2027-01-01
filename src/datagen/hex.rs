// Bullet hex example for the 370-byte training file. Arguments are the file and output prefix.
use std::hash::{DefaultHasher, Hash, Hasher};
use std::{env, fs, io};

use bullet_trainer::{
    model::{ModelDefinition, ModelInputs, ModelInputsMapper, ModelWeights, SavedFormat},
    optimiser::adam::{AdamW, AdamWParams},
    reader::{FixedSizeData, FixedSizeDataReader, ReadMapLoader},
    run::{DefaultDevice, TrainingSchedule, TrainingSteps, train},
};

const BOARD_SIZE: usize = 19;
const CELLS: usize = BOARD_SIZE * BOARD_SIZE;
const INPUTS: usize = 2 * CELLS + 19;
const HIDDEN_SIZE: usize = 128;

const BATCH_SIZE: usize = 4096;
const SUPERBATCHES: usize = 10;
const LEARNING_RATE: f32 = 0.001;

#[repr(C)]
#[derive(Clone, Copy)]
struct HexBoard {
    board: [u8; CELLS],
    stm: u8,
    result: u8,
    size: u8,
    best_move: u16,
    last: u16,
    previous: u16,
}

const _: () = assert!(size_of::<HexBoard>() == 370);

// SAFETY: The record has no implicit padding or invalid bit patterns.
unsafe impl FixedSizeData for HexBoard {}

impl HexBoard {
    fn map_features(&self, features: &mut [f32], target: &mut [f32], mask: &mut [f32], rotate: bool) {
        // Datagen stores turns as 1/2, but cells as White = 0, Black = 1, empty = 2.
        assert!(matches!(self.stm, 1 | 2), "Invalid side to move");
        let turn = self.stm - 1;
        let size = usize::from(self.size);
        let offset = (BOARD_SIZE - size) / 2;
        let best = usize::from(self.best_move);
        assert!(best < size * size && self.board[best] == 2);
        features.fill(0.0); // Empty and off-board squares.
        mask.fill(-30.0);
        target.fill(0.0);

        let mut last = None;
        for (square, &piece) in self.board[..size * size].iter().enumerate() {
            let pos = if rotate { size * size - 1 - square } else { square };
            // Transpose Black's left-to-right connection to White's top-to-bottom axis.
            let (row, col) = if turn == 1 { (pos % size, pos / size) } else { (pos / size, pos % size) };
            let mapped = (row + offset) * BOARD_SIZE + col + offset;
            if piece == 2 {
                features[mapped] = 0.0;
                mask[mapped] = 0.0;
            } else {
                features[mapped] = if piece == turn { 1.0 } else { -1.0 };
            }
            if square == usize::from(self.last) {
                assert!(piece == 1 - turn);
                features[CELLS + mapped] = 1.0;
                last = Some((row as i32, col as i32));
            }
            if square == best {
                target[mapped] = 1.0;
            }
        }

        // Copy signed stones from the already oriented board. Empty and off-board cells are zero.
        if let Some((r, c)) = last {
            let mut slot = 2 * CELLS;
            for dr in -2_i32..=2 {
                for dc in (-2).max(-2 - dr)..=2.min(2 - dr) {
                    let row = (r + dr) as usize;
                    let col = (c + dc) as usize;
                    if row < size && col < size {
                        features[slot] = features[(row + offset) * BOARD_SIZE + col + offset];
                    }
                    slot += 1;
                }
            }
            debug_assert_eq!(slot, INPUTS);
        }
    }
}

fn main() -> io::Result<()> {
    let mut args = env::args().skip(1);
    let data_path = args.next().unwrap_or_else(|| "../Hex/data_shuffled.bin".into());
    let output_path = args.next().unwrap_or_else(|| format!("policy-{HIDDEN_SIZE}"));
    if args.next().is_some() {
        return Err(io::Error::other("Usage: hex train.bin output_prefix"));
    }

    let bytes = fs::metadata(&data_path)?.len() as usize;
    if bytes == 0 || bytes % size_of::<HexBoard>() != 0 {
        return Err(io::Error::other("Expected a non-empty file of 370-byte HexBoard records"));
    }
    let positions = bytes / size_of::<HexBoard>();

    let inputs = ModelInputs::default()
        .add_dense("stm", (INPUTS, 1))
        .add_dense("target", (CELLS, 1))
        .add_dense("mask", (CELLS, 1));
    let mapper = ModelInputsMapper::build(&inputs, move |pos: &HexBoard, step, ((stm, target), mask)| {
        // Choose a reproducible 50% rotation per position without sharing RNG state across threads.
        let mut hash = DefaultHasher::new();
        (&pos.board, step.total_batches()).hash(&mut hash);
        pos.map_features(stm, target, mask, hash.finish() & 1 != 0);
    });

    let model = ModelDefinition::build(&inputs, |builder, ((stm, target), mask)| {
        let l0 = builder.new_affine("l0", INPUTS, HIDDEN_SIZE);
        let l1 = builder.new_affine("l1", HIDDEN_SIZE, CELLS);
        let output = l1.forward(l0.forward(stm).relu());
        let masked = (output + mask).clip_pass_through_grad(-54.0, 26.0);
        let loss = masked.softmax_crossentropy_loss(target).reduce_sum_rows().reduce_sum_batch();
        (Some(loss), vec![("output".to_string(), output)])
    });

    let weights = ModelWeights::new(&model, 198273612);
    let device = DefaultDevice::new(0).unwrap();
    let mut optimiser = AdamW::new(model, weights, device, AdamWParams::default()).unwrap();
    let reader = FixedSizeDataReader::new(&[&data_path]);
    let loader = ReadMapLoader::new(reader, mapper, 4);

    // One superbatch covers the dataset rounded up to a full batch. Bullet wraps at EOF.
    let batch_size = BATCH_SIZE.min(positions);
    let schedule = TrainingSchedule {
        steps: TrainingSteps {
            batch_size,
            batches_per_superbatch: positions.div_ceil(batch_size),
            start_superbatch: 1,
            end_superbatch: SUPERBATCHES,
        },
        log_rate: 128,
        lr_schedule: Box::new(|_| LEARNING_RATE),
        track_grad_norms: false,
    };
    // Keep the trained floats in the order expected by src/network/policy.h.
    let format = [
        SavedFormat::id("l0w"),
        SavedFormat::id("l0b"),
        SavedFormat::id("l1w"),
        SavedFormat::id("l1b"),
    ];
    let mut epoch = 0;
    train(&mut optimiser, schedule, loader, |_, loss| assert!(loss.is_finite()), |opt, _| {
        epoch += 1;
        let network = opt.cpu_weights().unwrap().to_quantised_buffer(&format, false).unwrap();
        let name = format!("{output_path}.{epoch}.nn");
        fs::write(format!("{name}.partial"), network).unwrap();
        fs::rename(format!("{name}.partial"), name).unwrap();
    }).unwrap();
    assert_eq!(epoch, SUPERBATCHES);
    println!("Saved {INPUTS} -> {HIDDEN_SIZE} -> {CELLS} network to {output_path}.{epoch}.nn");
    Ok(())
}
