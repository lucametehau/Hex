#pragma once
#include "../hex/board.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

class PolicyNetwork {
    static constexpr int CELLS = BOARD_SIZE * BOARD_SIZE;
    static constexpr int HIDDEN_SIZE = 64;
    static constexpr int QA = 255;
    static constexpr int QB = 64;

public:
    using Policy = std::array<float, CELLS>;

    bool load(const std::string &path) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        // Bullet pads the whole export to a multiple of 64 bytes.
        constexpr std::streamoff bytes = (sizeof(weights_) + 63) / 64 * 64;
        if (!file || file.tellg() != bytes)
            return false;

        file.seekg(0);
        return static_cast<bool>(file.read(reinterpret_cast<char*>(&weights_), sizeof(weights_)));
    }

    Policy evaluate(const Board<BOARD_SIZE> &board, const std::vector<Move> &moves) const {
        return evaluate(board.get_raw_board(), board.get_turn(), moves);
    }

    Policy evaluate(const std::array<uint8_t, CELLS> &cells, Player turn, const std::vector<Move> &moves) const {
        // Black's transpose maps both input stones and output moves to the training coordinates.
        const auto map_square = [turn](int sq) {
            return turn == Player::BLACK ? (sq % BOARD_SIZE) * BOARD_SIZE + sq / BOARD_SIZE : sq;
        };

        std::array<int, HIDDEN_SIZE> acc;
        std::copy(weights_.feature_bias.begin(), weights_.feature_bias.end(), acc.begin());
        for (int sq = 0; sq < CELLS; ++sq) {
            if (cells[sq] == static_cast<uint8_t>(Player::NONE))
                continue;
            const int feature = map_square(sq) + (cells[sq] == static_cast<uint8_t>(turn) ? 0 : CELLS);
            for (int i = 0; i < HIDDEN_SIZE; ++i)
                acc[i] += weights_.feature_weights[feature][i];
        }

        Policy logits;
        for (int sq = 0; sq < CELLS; ++sq)
            logits[sq] = weights_.output_bias[sq] / float(QA * QB);

        for (int i = 0; i < HIDDEN_SIZE; ++i) {
            const float act = std::clamp(acc[i], 0, QA) / float(QA);
            if (act == 0.0f)
                continue;
            const float scaled = act * act / QB;
            for (int sq = 0; sq < CELLS; ++sq)
                logits[sq] += scaled * weights_.output_weights[i][sq];
        }

        // Softmax over legal moves only, indexed by the original board squares.
        Policy policy{};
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
    struct {
        std::array<std::array<int16_t, HIDDEN_SIZE>, 2 * CELLS> feature_weights;
        std::array<int16_t, HIDDEN_SIZE> feature_bias;
        std::array<std::array<int16_t, CELLS>, HIDDEN_SIZE> output_weights;
        std::array<int16_t, CELLS> output_bias;
    } weights_;
};
