"""Run after make datagen shuffle test_network. Uses only a temporary directory."""
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SIZE = 13
CELLS = SIZE * SIZE
RECORD = CELLS + 3


def won(board, color):
    start = range(0, CELLS, SIZE) if color else range(SIZE)
    seen = {i for i in start if board[i] == color}
    todo = list(seen)
    while todo:
        r, c = divmod(todo.pop(), SIZE)
        if (c if color else r) == SIZE - 1:
            return True
        for dr, dc in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, -1), (-1, 1)):
            x, y = r + dr, c + dc
            if 0 <= x < SIZE and 0 <= y < SIZE:
                i = x * SIZE + y
                if i not in seen and board[i] == color:
                    todo.append(i)
                    seen.add(i)
    return False


def records(data):
    assert data and len(data) % RECORD == 0
    return [data[i:i + RECORD] for i in range(0, len(data), RECORD)]


def replay(rows):
    board = None
    for row in rows:
        cells, (stm, result, move) = row[:CELLS], row[CELLS:]
        if board is None:
            assert cells.count(0) == cells.count(1) == 2 and cells.count(2) == CELLS - 4
            board, turn, outcome = bytearray(cells), 1, result
        assert board == cells and stm == turn + 1 and outcome == result
        assert move < CELLS and board[move] == 2
        board[move] = turn
        if won(board, turn):
            assert result == 2
            board = None
        turn, outcome = 1 - turn, 2 - outcome
    assert board is None


def check(tmp):
    def run(tool, *args, ok=True):
        result = subprocess.run([ROOT / tool, *args], cwd=tmp, capture_output=True, text=True, timeout=60)
        assert (result.returncode == 0) == ok, (tool, args, result.stderr)
        return result.stdout

    run("hex-datagen", "1", "1", "166", ok=False)
    run("hex-datagen", "500", "2", "3500")
    files = list(tmp.glob("data_thread_*.bin"))
    assert len(files) == 2
    data = b"".join(f.read_bytes() for f in files)
    rows = records(data)
    assert len(rows) >= 500
    replay(rows)
    (tmp / "data.bin").write_bytes(data)
    run("shuffle", "data.bin", "mixed.bin")
    assert sorted(records((tmp / "mixed.bin").read_bytes())) == sorted(rows)
    run("test_network", "mixed.bin", ROOT / "src/network/policy-64.nn")

    # The largest bias is on an occupied square. The runner-up should map to
    # square 13 for White and square 1 for Black after undoing the transpose.
    weights = bytearray(65408)
    biases = 2 * (2 * CELLS * 64 + 64 + 64 * CELLS)
    struct.pack_into("<h", weights, biases, 32767)
    struct.pack_into("<h", weights, biases + 2 * SIZE, 32640)
    (tmp / "bias.nn").write_bytes(weights)
    cells = bytes([1] + [2] * (CELLS - 1))
    (tmp / "moves.bin").write_bytes(cells + bytes([1, 2, SIZE]) + cells + bytes([2, 0, 1]))
    assert "top-1 100.00%" in run("test_network", "moves.bin", "bias.nn").splitlines()[1]
    (tmp / "bad.bin").write_bytes(cells + bytes([1, 2, 0]))
    run("test_network", "bad.bin", "bias.nn", ok=False)
    (tmp / "bad.bin").write_bytes(data[:-1])
    run("test_network", "bad.bin", "bias.nn", ok=False)
    run("shuffle", "bad.bin", "out.bin", ok=False)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        check(Path(directory))
    print("Policy and self-play checks passed")
