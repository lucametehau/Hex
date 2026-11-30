#pragma once
#include "../hex/board.h"
#include <cstdint>
#include <fstream>
#include <iostream>
#include <memory>

constexpr int INPUTS = BOARD_SIZE * BOARD_SIZE * 2;
constexpr int HIDDEN_SIZE = 1024;
constexpr int QA = 255;
constexpr int QB = 64;

struct Accumulator {
    std::array<int16_t, HIDDEN_SIZE> vals;
};

class Network {
public:
    Network() = default;

    float evaluate(const Board<BOARD_SIZE> &board) const {
        const auto cells = board.get_raw_board();
        const auto turn = static_cast<int>(board.get_turn());

        return evaluate(cells, turn);
    }

    float evaluate(const std::array<uint8_t, BOARD_SIZE * BOARD_SIZE> &cells, const int turn) const {
        std::array<int16_t, HIDDEN_SIZE> acc;

        for (int i = 0; i < HIDDEN_SIZE; i++) {
            acc[i] = feature_bias.vals[i];
        }
        
        for (int sq = 0; sq < BOARD_SIZE * BOARD_SIZE; sq++) {
            const auto piece = cells[sq];

            if (piece == static_cast<int>(Player::NONE)) 
                continue;

            int x = sq % BOARD_SIZE;
            int y = sq / BOARD_SIZE;

            if (turn == static_cast<int>(Player::BLACK))
                std::swap(x, y);
            
            int mapped_sq = y * BOARD_SIZE + x;

            int feature_idx = piece == turn ? mapped_sq : BOARD_SIZE * BOARD_SIZE + mapped_sq;

            for (int i = 0; i < HIDDEN_SIZE; i++) {
                acc[i] += feature_weights[feature_idx].vals[i];
            }
        }

        int32_t output = 0;
        for (int i = 0; i < HIDDEN_SIZE; i++) {
            int32_t act = std::clamp(static_cast<int>(acc[i]), 0, QA);
            act *= act;
            output += act * output_weights[i];
        }

        output /= QA;
        output += output_bias;

        return static_cast<float>(output) / (QA * QB);
    }

    void load(const std::string &file_path) {
        std::ifstream file(file_path, std::ios::binary);
        if (!file) {
            std::cerr << "Failed to load Neural Network!\n";
            throw std::abort;
        }
        
        // Read the bytes directly into the struct
        file.read(reinterpret_cast<char*>(this), sizeof(Network));
        file.close();
    }

private:
    std::array<Accumulator, INPUTS> feature_weights;
    Accumulator feature_bias;
    std::array<int16_t, HIDDEN_SIZE> output_weights;
    int16_t output_bias;
};