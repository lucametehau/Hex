#pragma once
#include "adjacent.h"
#include "node.h"
#include "limits.h"
#include "../hex/board.h"
#include "../network/policy.h"
#include <limits>
#include <random>

constexpr std::size_t inf = std::numeric_limits<std::size_t>::max();

constexpr float FPU_CONSTANT = 1.0f;
constexpr float EXPLORATION_CONSTANT = 0.05f;

namespace counter_move {
    constexpr int TOTAL_CELLS = BOARD_SIZE * BOARD_SIZE;
    constexpr unsigned char NO_MOVE = 255;
    static_assert(TOTAL_CELLS <= NO_MOVE);
}

class Searcher {
public:
    explicit Searcher(const PolicyNetwork *network = nullptr) : network_(network) {}

    std::pair<Move, float> search(Board<BOARD_SIZE> &board, SearchLimits &limits, bool verbose = true);

private:
    float get_score(std::size_t parent_visits, std::size_t visits, float wins, std::size_t visits_amaf, float wins_amaf, float policy, float parent_exploit);

    std::size_t select();

    bool expand(std::size_t node_idx);

    Move playout_move(unsigned random);

    float play();

    void update_counter_moves(std::size_t first_move);

    void backprop(std::size_t node_idx, Player turn, float score);

    bool iteration();

    std::size_t push_node(std::size_t parent_index, Move move, float policy);

    std::vector<Move> get_relevant_moves();

private:
    Board<BOARD_SIZE> board_, root_board_;
    std::vector<Node> tree_;
    std::size_t nodes_;
    AdjacentValues adj_values;
    const PolicyNetwork *network_;
    std::mt19937 rng_{std::random_device{}()};
    unsigned char counter_move_[2][counter_move::TOTAL_CELLS];

    std::array<Player, BOARD_SIZE * BOARD_SIZE> playout_played_by_;
};
