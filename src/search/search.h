#pragma once
#include "adjacent.h"
#include "node.h"
#include "limits.h"
#include "virtual_connections.h"
#include "../hex/board.h"
#include "../network/policy.h"
#include <array>
#include <limits>

constexpr std::size_t inf = std::numeric_limits<std::size_t>::max();

#ifdef HEX_BOARD_SIZE
constexpr int BOARD_SIZE = HEX_BOARD_SIZE;
#else
constexpr int BOARD_SIZE = 13;
#endif
using Move = Board<BOARD_SIZE>::Move;

constexpr float FPU_CONSTANT = 1.0f;
constexpr float EXPLORATION_CONSTANT = 0.05f;
constexpr float POLICY_BONUS = 0.12f;
constexpr float POLICY_DECAY = 7500.0f;
constexpr float BRIDGE_CUT_BONUS = 0.05f;
constexpr float BRIDGE_CUT_DECAY = 10000.0f;

class Searcher {
public:
    explicit Searcher(const PolicyNetwork<BOARD_SIZE> *network = nullptr) : network_(network) {}

    std::pair<Move, float> search(const Board<BOARD_SIZE> &board, SearchLimits &limits);

    struct Analysis {
        std::size_t nodes, playouts;
        std::vector<Node<Move>> moves;
    };

    Analysis get_analysis() const;

private:
    float get_score(std::size_t parent_visits, std::size_t visits, float wins, std::size_t visits_amaf, float wins_amaf, float policy, float parent_exploit);

    std::size_t select();

    bool expand(std::size_t node_idx);

    Move playout_move(unsigned random);

    float play();

    void update_counter_moves(std::size_t first_move);

    void backprop(std::size_t node_idx, Player turn, float score);

    bool iteration();

    std::size_t push_node(std::size_t parent_index, Move move, float policy = 0.0f);

    std::vector<Move> get_relevant_moves(bool root);

private:
    using Carrier = VirtualConnections<BOARD_SIZE>::Carrier;
    Board<BOARD_SIZE> board_, root_board_;
    std::vector<Node<Move>> tree_;
    std::size_t nodes_;
    AdjacentValues adj_values;
    const PolicyNetwork<BOARD_SIZE> *network_;
    std::array<std::array<Move, BOARD_SIZE * BOARD_SIZE>, 2> counter_move_;

    Move winning_move_;
    Carrier must_play_, bridge_cuts_;

    std::array<Player, BOARD_SIZE * BOARD_SIZE> playout_played_by_;
};
