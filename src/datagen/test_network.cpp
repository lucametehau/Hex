#include <algorithm>
#include "data.h"
#include "../network/network.h"
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>

int main(int argc, char **argv) {
    if (argc > 3) {
        std::cerr << "Usage: test_network [data.bin] [network.nn]\n";
        return 1;
    }

    const auto file_path = argc > 1 ? argv[1] : "data_shuffled.bin";
    auto network_path = argc > 2 ? argv[2] : "src/network/quantised_copy.nn";
    if (argc <= 2 && !std::filesystem::exists(network_path))
        network_path = "../network/quantised_copy.nn";

    std::ifstream in_file(file_path, std::ios::binary);
    if (!in_file.is_open()) {
        std::cerr << "Cannot open " << file_path << "\n";
        return 1;
    }

    std::error_code error;
    const auto network_size = std::filesystem::file_size(network_path, error);
    if (error || network_size < sizeof(Network)) {
        std::cerr << "Missing or incomplete network: " << network_path << "\n";
        return 1;
    }

    auto nn = std::make_unique<Network>();
    nn->load(network_path);

    constexpr std::size_t TEST_POS = 0; // Number of individual evaluations to print
    std::array<std::array<std::size_t, 2>, 2> counts{};
    std::size_t total = 0, correct = 0;
    double squared_error = 0;
    HexBoard hex_board;
    while (in_file.read(reinterpret_cast<char*>(&hex_board), sizeof(HexBoard))) {
        if ((hex_board.stm != 1 && hex_board.stm != 2) ||
            (hex_board.result != 0 && hex_board.result != 2) ||
            std::any_of(hex_board.board.begin(), hex_board.board.end(), [](uint8_t cell) { return cell > 2; })) {
            std::cerr << "Invalid position at index " << total << "\n";
            return 1;
        }

        const int turn = hex_board.stm - 1;
        const int result = hex_board.result / 2;
        const double eval = nn->evaluate(hex_board.board, turn);
        const double probability = 1.0 / (1.0 + std::exp(-eval));
        if (total < TEST_POS) {
            std::cout << std::format("Position #{}, stm {}, result {}, eval {}\n",
                total, turn == 0 ? "WHITE" : "BLACK", result == 0 ? "LOSS" : "WIN", eval);
        }

        counts[turn][result]++;
        correct += (probability >= 0.5) == result;
        squared_error += (probability - result) * (probability - result);
        total++;
    }

    if (in_file.bad() || !in_file.eof() || in_file.gcount() != 0 || !total) {
        std::cerr << "Empty, truncated or unreadable data file: " << file_path << "\n";
        return 1;
    }

    for (int i = 0; i < 2; i++) {
        std::cout << (i == 0 ? "WHITE" : "BLACK") << ": ";
        for (int j = 0; j < 2; j++)
            std::cout << counts[i][j] << " " << (j == 0 ? "losses" : "wins") << "; ";
        std::cout << "\n";
    }

    std::cout << std::format("{} positions, accuracy {:.2f}%, Brier score {:.6f}\n",
                             total, 100.0 * correct / total, squared_error / total);
    return 0;
}
