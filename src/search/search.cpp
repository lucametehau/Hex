#include "search.h"
#include "limits.h"
#include "adjacent.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <random>
#include <iostream>

std::uniform_int_distribution<> rng;
const auto seed = std::chrono::high_resolution_clock::now().time_since_epoch().count() ^ (uintptr_t)&rng;
std::mt19937 sed(seed);

std::size_t Searcher::push_node(std::size_t parent_index, Move move) {
    auto idx = nodes_++;
    tree_[idx] = Node(parent_index, move);
    return idx;
}

void Searcher::iteration() {
    board_ = root_board_;
    std::fill(playout_played_by_.begin(), playout_played_by_.end(), Player::NONE);

    const auto node_idx = select();

    if (!board_.is_game_over() && tree_[node_idx].get_visits() && !expand(node_idx))
        return;

    const auto node_turn = board_.get_turn();

    auto score = play();

    backprop(node_idx, node_turn, score);
}

float Searcher::get_score(
    std::size_t parent_visits, std::size_t visits, float wins, std::size_t visits_amaf, float wins_amaf, 
    float policy,  float parent_exploit
) {
    // UCT + RAVE + FPU
    const float fpu_constant = !parent_visits ? FPU_CONSTANT : 1.0f - parent_exploit;
    float exploit = fpu_constant;

    if (visits || visits_amaf) {
        const float exploit_normal = !visits ? fpu_constant : wins / visits;
        const float exploit_amaf = !visits_amaf ? fpu_constant : wins_amaf / visits_amaf;
        const float beta = visits_amaf / (visits_amaf + visits + visits_amaf * visits / 10000.0);

        exploit = (1.0 - beta) * exploit_normal + beta * exploit_amaf;
    }

    const float exploration = EXPLORATION_CONSTANT * policy * std::sqrt(static_cast<float>(parent_visits)) / (visits + 1);

    return exploit + exploration;
}

std::size_t Searcher::select() {
    /*
    Explore a non-terminal path and select it for expansion.
    */

    std::size_t node_idx = 0;

    while (true) {
        const auto node = tree_[node_idx];
        if (board_.is_game_over() || !node.is_expanded())
            return node_idx;

        // pick next best children
        std::size_t best_child = 0;
        float best_score = -1;
        auto parent_visits = node.get_visits();
        for (std::size_t i = 0; i < node.size(); i++) {
            const auto child_node_idx = node.at(i);
            const auto &child_node = tree_[child_node_idx];
            const auto visits = child_node.get_visits();
            const auto wins = child_node.get_wins();
            const auto visits_amaf = child_node.get_visits_amaf();
            const auto wins_amaf = child_node.get_wins_amaf();
            const auto policy = 1.0f / node.size();

            if (!parent_visits) {
                best_child = child_node_idx;
                break;
            }

            float score = get_score(parent_visits, visits, wins, visits_amaf, wins_amaf, policy, 1.0 * node.get_wins() / node.get_visits());
            // A bridge cut can force a reply now even when it scores poorly later in a playout.
            if (node_idx == 0 && bridge_cuts_[child_node.get_move().get_pos()])
                score += BRIDGE_CUT_BONUS / (1.0f + visits / BRIDGE_CUT_DECAY);

            if (score > best_score) {
                best_score = score;
                best_child = child_node_idx;
            }
        }

        const auto new_node_idx = best_child;
        const auto move = tree_[new_node_idx].get_move();
        
        playout_played_by_[move.get_pos()] = board_.get_turn();
        board_.make_move(move);
        node_idx = new_node_idx;
    }
}

bool Searcher::expand(std::size_t node_idx) {
    /*
    Add sons of selected leaf to the search tree.
    */
    auto &node = tree_[node_idx];

    const auto moves = get_relevant_moves();

    if (nodes_ + moves.size() >= tree_.size())
        return false;

    bool set_first = false;
    for (auto &move : moves) {
        const auto child_node_idx = push_node(node_idx, move);
        if (!set_first) {
            node.add_first_child(child_node_idx);
            set_first = true;
        }
        node.add_child();
    }

    return true;
}

std::vector<Move> Searcher::get_relevant_moves() {
    auto moves = board_.get_legal_moves();
    if (board_.get_move_count() == root_board_.get_move_count() && must_play_.any())
        std::erase_if(moves, [&](Move m) { return !must_play_[m.get_pos()]; });

    std::vector<Move> relevant_moves;
    relevant_moves.reserve(moves.size());
    for (auto &move : moves) {
        if (adj_values.get_value(board_.get_adjacent(move)) > -INF)
            relevant_moves.emplace_back(move);
    }
    if (relevant_moves.empty())
        return moves;
    return relevant_moves;
}

Move Searcher::playout_move(unsigned random) {
    struct Replies {
        int count;
        int offsets[3];
    };
    static constexpr auto replies = [] {
        constexpr int offsets[] = {-1, -BOARD_SIZE, 1 - BOARD_SIZE, 1, BOARD_SIZE, BOARD_SIZE - 1};
        std::array<Replies, 729> table{};
        for (int code = 0; code < 729; ++code) {
            int cells[6];
            int x = code;
            for (int i = 5; i >= 0; --i) {
                cells[i] = x % 3;
                x /= 3;
            }
            // Clockwise around the cut, look for friendly, empty, friendly.
            //  x x
            // x O x
            //  x x
            auto &entry = table[code];
            for (int i = 0; i < 6; ++i) {
                if (cells[i] == 0 && cells[(i + 5) % 6] == 1 && cells[(i + 1) % 6] == 1)
                    entry.offsets[entry.count++] = offsets[i];
            }
        }
        return table;
    }();

    if (const auto last = board_.get_last_move()) {
        // bridge connection
        const auto &entry = replies[board_.get_adjacent(*last)];
        if (entry.count)
            return Move(last->get_pos() + entry.offsets[random % entry.count]);

        // counter move
        const auto player = static_cast<int>(board_.get_turn());
        const auto reply = counter_move_[player][last->get_pos()];
        if (reply.is_valid() && board_.is_empty(reply.get_pos()))
            return reply;
    }
    return board_.get_random_move(random);
}

float Searcher::play() {
    /*
    Play out random game starting from selected leaf.
    */
    const auto cur = board_.get_turn();
    const auto first_move = board_.get_move_count();

    while (!board_.is_game_over()) {
        const auto move = playout_move(rng(sed));
        playout_played_by_[move.get_pos()] = board_.get_turn();
        board_.make_move(move);
    }

    update_counter_moves(first_move);
    return cur == board_.get_turn() ? 1.0f : 0.0f;
}

void Searcher::update_counter_moves(std::size_t first_move) {
    const auto loser = board_.get_turn();
    const auto first_reply = std::max<std::size_t>(1, first_move);

    for (auto i = first_reply; i < board_.get_move_count(); ++i) {
        const auto previous = board_.get_move(i - 1).get_pos();
        const auto move = board_.get_move(i);
        const auto player = playout_played_by_[move.get_pos()];
        auto &reply = counter_move_[static_cast<int>(player)][previous];

        if (player != loser)
            reply = move;
        else if (reply == move)
            reply = {};
    }
}

void Searcher::backprop(std::size_t node_idx, Player turn, float score) {
    /*
    Backpropagate result of playout on the move chain.
    */
    while (node_idx != inf) {
        tree_[node_idx].update_stats(score);
        const auto parent_idx = tree_[node_idx].get_parent();

        // RAVE updates / AMAF updates
        // look at siblings which play a move we played in the playout
        // and update the move's stats
        // kind of like history heuristic in chess, but more local, not global
        if (parent_idx != inf) {
            turn = turn == Player::WHITE ? Player::BLACK : Player::WHITE;

            auto &parent_node = tree_[parent_idx];
            for (std::size_t i = 0; i < parent_node.size(); i++) {
                const auto child_node_idx = parent_node.at(i);
                const auto pos = tree_[child_node_idx].get_move().get_pos();

                if (playout_played_by_[pos] == turn)
                    tree_[child_node_idx].update_amaf_stats(score);
            }
        }

        node_idx = parent_idx;
        score = 1.0 - score;
    }
}

Searcher::Analysis Searcher::get_analysis() const {
    if (tree_.empty())
        return {};

    const auto &root = tree_.front();
    Analysis analysis{nodes_, root.get_visits(), {}};
    for (std::size_t i = 0; i < root.size(); ++i) {
        const auto &child = tree_[root.at(i)];
        if (child.get_visits())
            analysis.moves.push_back(child);
    }
    return analysis;
}

std::pair<Move, float> Searcher::search(const Board<BOARD_SIZE> &board, SearchLimits &limits) {
    limits.set_start_time();
    nodes_ = 0;
    counter_move_ = {};
    board_ = root_board_ = board;
    const auto turn = board.get_turn();
    const auto win = VirtualConnections<BOARD_SIZE>(board, turn).win;
    if (win.is_valid()) {
        // One proven child, no random playouts.
        if (tree_.size() < 2)
            tree_.resize(2);
        push_node(inf, Move(0));
        tree_[0].add_first_child(push_node(0, win));
        tree_[0].add_child();
        tree_[1].update_stats(1.0f);
        return {win, 1.0f};
    }

    const auto opponent = turn == Player::WHITE ? Player::BLACK : Player::WHITE;
    const VirtualConnections<BOARD_SIZE> threats(board, opponent);
    must_play_ = threats.must_play;
    bridge_cuts_ = threats.bridges;
    if (threats.win.is_valid())
        bridge_cuts_.reset();
    else
        must_play_.reset();
    tree_.resize(limits.get_max_nodes());

    // root node
    push_node(inf, Move(0));

    int iterations = 0;
    constexpr int max_iterations = 1'000'000;

    // Visit the root, expand it, then visit a child even on a very short clock.
    while (iterations < max_iterations && (iterations < 3 || !limits.check_time_elapsed())) {
        iteration();
        iterations++;
    }

    std::size_t most_visits = 0;
    std::size_t best_child = 0;
    const auto &root_node = tree_[0];
    for (std::size_t i = 0; i < root_node.size(); i++) {
        auto child_node_idx = root_node.at(i);
        auto visits = tree_[child_node_idx].get_visits();

        if (visits > most_visits) {
            most_visits = visits;
            best_child = child_node_idx;
        }
    }

    std::cerr << std::format(
        "Searched {} nodes and {} iterations for {} seconds\n", nodes_, iterations, limits.get_time_elapsed() / 1000.0
    );
    
    return std::make_pair(tree_[best_child].get_move(), 1.0 * tree_[best_child].get_wins() / tree_[best_child].get_visits());
}
