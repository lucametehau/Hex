#include "data.h"
#include "../search/search.h"
#include <thread>
#include <atomic>
#include <random>
#include <sstream>
#include <format>

static_assert(BOARD_SIZE <= MAX_BOARD_SIZE);

auto get_time() {
    return std::chrono::high_resolution_clock::now();
}

void datagen_thread(std::atomic<std::size_t> &total_positions, std::size_t positions_goal, std::size_t nodes_limit) {
    // Datagen loop for a thread
    // we will generate 4 random moves and then let the engine play

    std::ostringstream ss;
    ss << "data_thread_" << std::this_thread::get_id() << ".bin";

    std::ofstream out_file(ss.str(), std::ios::binary | std::ios::app);
    out_file.exceptions(std::ios::failbit | std::ios::badbit);

    std::size_t positions = 0;
    std::array<HexBoard, BOARD_SIZE * BOARD_SIZE> records{};
    Searcher searcher;
    SearchLimits limits;

    limits.set_max_nodes(nodes_limit);

    while (positions < positions_goal) {
        Board<BOARD_SIZE> board;

        // book
        constexpr int BOOK_MOVES = 4;
        const auto seed = get_time().time_since_epoch().count() ^ (uintptr_t)&board;
        std::mt19937 rng(seed);
        for (int i = 0; i < BOOK_MOVES; i++)
            board.make_move(board.get_random_move(rng()));

        // play game
        std::size_t record_count = 0;
        while (!board.is_game_over()) {
            auto &record = records[record_count++];
            for (int i = 0; i < BOARD_SIZE * BOARD_SIZE; i++)
                record.board[i] = static_cast<uint8_t>(board.get_cell(i / BOARD_SIZE, i % BOARD_SIZE));
            record.stm = static_cast<uint8_t>(board.get_turn()) + 1;
            record.size = BOARD_SIZE;
            const auto ply = board.get_move_count();
            record.last = board.get_move(ply - 1).get_pos();
            record.previous = board.get_move(ply - 2).get_pos();

            const auto move = searcher.search(board, limits).first;
            record.best_move = move.get_pos();
            board.make_move(move);
        }

        auto winner = 3 - (static_cast<int>(board.get_turn()) + 1); // opposite of stm
        for (std::size_t i = 0; i < record_count; i++)
            records[i].result = records[i].stm == winner ? 2 : 0;

        // record game
        positions += record_count;
        total_positions += record_count;

        out_file.write(
            reinterpret_cast<const char*>(records.data()),
            record_count * sizeof(HexBoard)
        );
    }
}

int main(int argc, char **argv) {
    // usage ./datagen <positions> <threads> <nodes>
    std::cout << "Datagen mode\n";

    if (argc != 4) {
        std::cout << "Incorrect usage! Use ./datagen <positions> <threads> <nodes>\n";
        return 1;
    }

    std::size_t positions = std::stoull(argv[1]);
    std::size_t num_threads = std::stoull(argv[2]);
    std::size_t nodes_lim = std::stoull(argv[3]);

    // The engine's playout RNG is shared. Run separate processes for parallel games.
    if (!positions || num_threads != 1 || nodes_lim <= BOARD_SIZE * BOARD_SIZE - 3)
        return 1;

    std::vector<std::thread> threads;
    std::atomic<std::size_t> total_positions{};
    auto positions_per_thread = (positions + num_threads - 1) / num_threads;

    for (std::size_t i = 0; i < num_threads; i++) {
        threads.emplace_back(datagen_thread, std::ref(total_positions), positions_per_thread, nodes_lim);
    }

    auto start_time = get_time();

    while (total_positions < positions) {
        auto now_time = get_time();
        auto time_diff = std::chrono::duration<double>(now_time - start_time).count();
        auto cur_positions = total_positions.load();
        std::cout << std::format(
            "Generated {} positions in {} seconds; speed: {}\r",
            cur_positions, time_diff, 1.0 * cur_positions / time_diff
        );
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }

    std::cout << "\n";

    for (auto &thread : threads) {
        thread.join();
    }

    return 0;
}
