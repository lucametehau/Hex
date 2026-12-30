#pragma once
#include "../hex/board.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

template<int Size>
class PolicyNetwork {
    static constexpr int CELLS = Size * Size;
    static constexpr int MAX_SIZE = 19;
    static constexpr int INPUTS = MAX_SIZE * MAX_SIZE;
    static constexpr int HIDDEN_SIZE = 128;
    using Hidden = std::array<float, HIDDEN_SIZE>;

public:
    static constexpr bool SUPPORTED = Size <= MAX_SIZE;
    using Move = typename Board<Size>::Move;
    using Policy = std::array<float, CELLS>;

    struct Weights {
        std::array<Hidden, INPUTS> feature_weights;
        std::array<Hidden, INPUTS> last_weights;
        std::array<Hidden, 19> patch_weights;
        Hidden feature_bias;
        std::array<std::array<float, INPUTS>, HIDDEN_SIZE> output_weights;
        std::array<float, INPUTS> output_bias;
    };

    bool load(const std::string &path) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file || file.tellg() != std::streamoff(sizeof(Weights)))
            return false;

        Weights weights;
        file.seekg(0);
        if (!file.read(reinterpret_cast<char*>(&weights), sizeof(weights)))
            return false;
        return load(weights);
    }

    bool load(const Weights &weights, std::size_t size = sizeof(Weights)) {
        if (!SUPPORTED || size != sizeof(Weights))
            return false;

        // Keep only the on-board inputs and outputs. Off-board inputs are zero.
        feature_bias_ = weights.feature_bias;
        patch_weights_ = weights.patch_weights;
        constexpr int offset = (MAX_SIZE - Size) / 2;
        for (int sq = 0; sq < INPUTS; ++sq) {
            const int row = sq / MAX_SIZE - offset;
            const int col = sq % MAX_SIZE - offset;
            if (row < 0 || row >= Size || col < 0 || col >= Size)
                continue;

            const int pos = row * Size + col;
            feature_weights_[pos] = weights.feature_weights[sq];
            last_weights_[pos] = weights.last_weights[sq];
            output_bias_[pos] = weights.output_bias[sq];
            for (int i = 0; i < HIDDEN_SIZE; ++i)
                output_weights_[i][pos] = weights.output_weights[i][sq];
        }
        return true;
    }

#if defined(__linux__) && defined(__x86_64__) && !defined(__AVX2__) && __has_attribute(target_clones)
    [[gnu::target_clones("avx2", "default")]]
#endif
    Policy evaluate(const Board<Size> &board, const std::vector<Move> &moves) const {
        Policy policy{};
        if (moves.size() == 1) {
            policy[moves.front().get_pos()] = 1.0f;
            return policy;
        }

        const auto turn = board.get_turn();
        // Transpose Black's left-to-right connection to White's top-to-bottom axis.
        const auto map_square = [turn](int sq) {
            return turn == Player::BLACK ? sq % Size * Size + sq / Size : sq;
        };

        auto acc = feature_bias_;
        const auto add = [&](const Hidden &weights, bool friendly) {
            for (int i = 0; i < HIDDEN_SIZE; ++i)
                acc[i] += friendly ? weights[i] : -weights[i];
        };

        const auto count = board.get_move_count();
        for (std::size_t ply = 0; ply < count; ++ply) {
            const int sq = map_square(board.get_move(ply).get_pos());
            add(feature_weights_[sq], (count - ply) % 2 == 0);
        }

        if (const auto last = board.get_last_move()) {
            const int center = map_square(last->get_pos());
            add(last_weights_[center], true);

            // Scan the 3, 4, 5, 4, 3 cells in the same orientation as the board input.
            int slot = 0;
            for (int dr = -2; dr <= 2; ++dr) {
                for (int dc = std::max(-2, -2 - dr); dc <= std::min(2, 2 - dr); ++dc, ++slot) {
                    const int row = center / Size + dr;
                    const int col = center % Size + dc;
                    if (!board.is_inside(row, col))
                        continue;

                    const auto cell = turn == Player::BLACK ? board.get_cell(col, row) : board.get_cell(row, col);
                    if (cell != Player::NONE)
                        add(patch_weights_[slot], cell == turn);
                }
            }
        }

        // Keep active ReLU units in order, without branching on each one.
        std::array<int, HIDDEN_SIZE> active;
        int active_count = 0;
        for (int i = 0; i < HIDDEN_SIZE; ++i) {
            active[active_count] = i;
            active_count += acc[i] > 0;
        }

        // Accumulate four rows per pass over the logits, then handle the tail.
        auto logits = output_bias_;
        const auto accumulate = [&](int first, int rows) {
            for (int sq = 0; sq < CELLS; ++sq) {
                for (int j = first; j < first + rows; ++j) {
                    const int i = active[j];
                    logits[sq] += acc[i] * output_weights_[i][sq];
                }
            }
        };
        int j = 0;
        for (; j + 4 <= active_count; j += 4)
            accumulate(j, 4);
        for (; j < active_count; ++j)
            accumulate(j, 1);

        // Softmax over the moves retained by the existing search.
        float maximum = -std::numeric_limits<float>::infinity();
        for (Move move : moves) {
            const int sq = move.get_pos();
            policy[sq] = logits[map_square(sq)];
            maximum = std::max(maximum, policy[sq]);
        }
        double sum = 0.0;
        for (Move move : moves) {
            float &p = policy[move.get_pos()];
            p = std::exp(p - maximum);
            sum += p;
        }
        for (Move move : moves)
            policy[move.get_pos()] /= sum;

        return policy;
    }

private:
    std::array<Hidden, CELLS> feature_weights_;
    std::array<Hidden, CELLS> last_weights_;
    std::array<Hidden, 19> patch_weights_;
    Hidden feature_bias_;
    std::array<Policy, HIDDEN_SIZE> output_weights_;
    Policy output_bias_;
};
