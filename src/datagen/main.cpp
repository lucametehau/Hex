#include "data.h"
#include "../search/search.h"
#include <atomic>
#include <charconv>
#include <chrono>
#include <fstream>
#include <iostream>
#include <optional>
#include <random>
#include <sstream>
#include <string_view>
#include <thread>
#include <vector>

constexpr int BOOK_MOVES = 4;

// Check every legal square before pruning. Undo on a copy keeps the search move order intact.
std::optional<Move> winning_move(const Board<BOARD_SIZE> &board, std::mt19937 &rng) {
    if (board.get_move_count() < 2 * (BOARD_SIZE - 1))
        return std::nullopt;

    auto probe = board;
    std::vector<Move> wins;
    for (auto move : board.get_legal_moves()) {
        probe.make_move(move);
        if (probe.is_game_over())
            wins.push_back(move);
        probe.undo();
    }
    if (wins.empty())
        return std::nullopt;
    return wins[std::uniform_int_distribution<std::size_t>(0, wins.size() - 1)(rng)];
}

void datagen_thread(std::atomic<std::size_t> &total_positions, std::atomic<bool> &failed,
                    std::size_t positions_goal, std::size_t nodes_limit) {
    std::ostringstream ss;
    ss << "data_thread_" << std::this_thread::get_id() << ".bin";

    std::ofstream out_file(ss.str(), std::ios::binary | std::ios::app);
    out_file.exceptions(std::ios::failbit | std::ios::badbit);

    std::size_t positions = 0;
    std::array<HexBoard, BOARD_SIZE * BOARD_SIZE> records;
    std::mt19937 rng(std::random_device{}());
    Searcher searcher;
    SearchLimits limits;
    limits.set_max_nodes(nodes_limit);

    while (positions < positions_goal && !failed) {
        Board<BOARD_SIZE> board;

        // Play four random moves, then let the engine play both sides.
        for (int i = 0; i < BOOK_MOVES; i++)
            board.make_move(board.get_random_move(rng()));

        std::size_t record_count = 0;
        while (!board.is_game_over()) {
            const auto win = winning_move(board, rng);
            const auto move = win ? *win : searcher.search(board, limits, false).first;
            auto &record = records[record_count++];
            record.board = board.get_raw_board();
            record.stm = static_cast<uint8_t>(board.get_turn()) + 1;
            record.best_move = move.get_pos();
            board.make_move(move);
        }

        // At game end the side to move has lost.
        const int winner = 2 - static_cast<int>(board.get_turn());
        for (std::size_t i = 0; i < record_count; i++)
            records[i].result = records[i].stm == winner ? 2 : 0;

        out_file.write(reinterpret_cast<const char*>(records.data()), record_count * sizeof(HexBoard));
        positions += record_count;
        total_positions += record_count;
    }
    out_file.close();
}

bool parse_positive(std::string_view arg, std::size_t &value) {
    const auto end = arg.data() + arg.size();
    const auto [ptr, error] = std::from_chars(arg.data(), end, value);
    return error == std::errc{} && ptr == end && value > 0;
}

int main(int argc, char **argv) {
    std::size_t positions, num_threads, nodes;
    if (argc != 4 || !parse_positive(argv[1], positions) ||
        !parse_positive(argv[2], num_threads) || !parse_positive(argv[3], nodes)) {
        std::cerr << "Usage: ./hex-datagen <positions> <threads> <nodes>\n";
        return 1;
    }
    constexpr int min_nodes = BOARD_SIZE * BOARD_SIZE - BOOK_MOVES + 2;
    if (nodes < min_nodes) {
        std::cerr << "Need at least " << min_nodes << " nodes to expand the root\n";
        return 1;
    }
    const auto cores = std::thread::hardware_concurrency();
    if (cores && num_threads > cores) {
        std::cerr << "Requested more than " << cores << " threads\n";
        return 1;
    }

    std::atomic<std::size_t> total_positions{};
    std::atomic<bool> failed{};
    const auto positions_per_thread = 1 + (positions - 1) / num_threads;
    const auto start = std::chrono::steady_clock::now();
    std::vector<std::jthread> threads;
    for (std::size_t i = 0; i < num_threads; i++) {
        threads.emplace_back([&] {
            try {
                datagen_thread(total_positions, failed, positions_per_thread, nodes);
            } catch (const std::exception &error) {
                failed = true;
                std::cerr << "Datagen failed: " << error.what() << '\n';
            }
        });
    }

    auto progress = [&] {
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        const auto count = total_positions.load();
        std::cout << "Generated " << count << " positions in " << seconds
                  << " seconds at " << count / seconds << " positions/s\r" << std::flush;
    };
    while (!failed && total_positions < positions) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        progress();
    }
    for (auto &thread : threads)
        thread.join();
    progress();
    std::cout << '\n';
    return failed ? 1 : 0;
}
