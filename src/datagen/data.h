#pragma once
#include <array>
#include <cstdint>

constexpr int MAX_BOARD_SIZE = 19;

struct HexBoard {
    std::array<uint8_t, MAX_BOARD_SIZE * MAX_BOARD_SIZE> board;
    uint8_t stm;
    uint8_t result;
    uint8_t size;
    uint16_t best_move;
    uint16_t last, previous;
};

static_assert(sizeof(HexBoard) == 370);
