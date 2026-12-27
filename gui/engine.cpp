#include "../src/search/search.h"
#include <algorithm>
#include <format>
#include <iostream>

// One request per process: time in milliseconds, then the occupied cells in play order.
int main(int argc, char **argv) {
    if (argc < 2)
        return 1;
    const int ms = std::stoi(argv[1]);
    Board<BOARD_SIZE> board;
    for (int i = 2; i < argc; ++i) {
        const int pos = std::stoi(argv[i]);
        if (pos < 0 || pos >= BOARD_SIZE * BOARD_SIZE || !board.is_empty(pos) || board.is_game_over())
            return 1;
        board.make_move(Move(pos));
    }
    if (board.is_game_over())
        return 1;

    SearchLimits limits;
    limits.set_max_time(ms - 1);
    limits.set_max_nodes(std::min(8'000'000, 250'000 + 2400 * ms));
    Searcher searcher;
    searcher.search(board, limits);
    const auto elapsed = limits.get_time_elapsed();
    auto [nodes, playouts, moves] = searcher.get_analysis();
    if (moves.empty())
        return 1;

    // Preserve the engine's first-child tiebreak for equal visit counts.
    std::stable_sort(moves.begin(), moves.end(), [](const auto &a, const auto &b) {
        return a.get_visits() > b.get_visits();
    });
    std::cout << std::format(R"({{"nodes":{},"playouts":{},"ms":{},"moves":[)", nodes, playouts, elapsed);
    for (std::size_t i = 0; i < moves.size() && i < 3; ++i) {
        const auto &move = moves[i];
        if (i)
            std::cout << ',';
        std::cout << std::format(R"({{"pos":{},"visits":{},"score":{}}})",
            move.get_move().get_pos(), move.get_visits(), move.get_wins() / move.get_visits());
    }
    std::cout << "]}\n";
}
