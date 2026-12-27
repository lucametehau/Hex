#include "data.h"
#include "../network/policy.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <iostream>
#include <vector>

struct Metrics {
    double top1 = 0, top5 = 0, cross_entropy = 0;

    void print(const char *name, std::size_t count) const {
        std::cout << std::format("{} top-1 {:.2f}%  top-5 {:.2f}%  cross-entropy {:.6f}\n",
                                 name, 100 * top1 / count, 100 * top5 / count, cross_entropy / count);
    }
};

int main(int argc, char **argv) {
    if (argc > 3) {
        std::cerr << "Usage: ./test_network [data.bin] [policy.nn]\n";
        return 1;
    }

    const auto file_path = argc > 1 ? argv[1] : "data_shuffled.bin";
    const auto network_path = argc > 2 ? argv[2] : "src/network/policy-64.nn";
    std::ifstream in_file(file_path, std::ios::binary);
    if (!in_file) {
        std::cerr << "Cannot open " << file_path << '\n';
        return 1;
    }

    PolicyNetwork network;
    if (!network.load(network_path)) {
        std::cerr << "Cannot load policy network: " << network_path << '\n';
        return 1;
    }

    Metrics policy, uniform;
    std::size_t total = 0;
    HexBoard record;
    std::vector<Move> moves;
    while (in_file.read(reinterpret_cast<char*>(&record), sizeof(record))) {
        if ((record.stm != 1 && record.stm != 2) ||
            (record.result != 0 && record.result != 2) ||
            std::any_of(record.board.begin(), record.board.end(), [](uint8_t cell) { return cell > 2; }) ||
            record.best_move >= record.board.size() || record.board[record.best_move] != 2) {
            std::cerr << "Invalid position or move at index " << total << '\n';
            return 1;
        }

        moves.clear();
        for (std::size_t sq = 0; sq < record.board.size(); ++sq)
            if (record.board[sq] == 2)
                moves.emplace_back(sq);

        const auto turn = static_cast<Player>(record.stm - 1);
        const auto probabilities = network.evaluate(record.board, turn, moves);
        const auto target = probabilities[record.best_move];

        // Split credit equally across moves tied at the cutoff.
        int ahead = 0, tied = 0;
        for (auto move : moves) {
            const auto p = probabilities[move.get_pos()];
            ahead += p > target;
            tied += p == target;
        }
        policy.top1 += ahead == 0 ? 1.0 / tied : 0.0;
        policy.top5 += std::clamp((5.0 - ahead) / tied, 0.0, 1.0);
        policy.cross_entropy -= std::log(target);

        uniform.top1 += 1.0 / moves.size();
        uniform.top5 += std::min(5.0 / moves.size(), 1.0);
        uniform.cross_entropy += std::log(moves.size());
        ++total;
    }

    if (in_file.bad() || !in_file.eof() || in_file.gcount() != 0 || !total) {
        std::cerr << "Empty, truncated or unreadable data file: " << file_path << '\n';
        return 1;
    }

    std::cout << total << " positions\n";
    policy.print("Policy ", total);
    uniform.print("Uniform", total);
}
