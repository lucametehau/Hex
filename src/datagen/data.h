#pragma once
#include "../hex/board.h"

struct HexBoard {
    std::array<uint8_t, BOARD_SIZE * BOARD_SIZE> board;
    uint8_t stm;
    uint8_t result;
    uint8_t best_move; // Zero-based move in the original coordinates, formerly padding.
};

static_assert(sizeof(HexBoard) == 172);
