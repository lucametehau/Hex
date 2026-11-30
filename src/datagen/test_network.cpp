#include "data.h"
#include "../network/network.h"
#include <fstream>

int main() {
    const auto file_path = "data_shuffled.bin";

    std::ifstream in_file(file_path, std::ios::binary);
    if (!in_file.is_open()) {
        return 1; 
    }

    constexpr int TEST_POS = 0;

    Network *nn = new Network();

    nn->load(std::string("../network/quantised_copy.bin"));

    for (int i = 0; i < TEST_POS; i++) {
        HexBoard hex_board;
        in_file.read(reinterpret_cast<char*>(&hex_board), sizeof(HexBoard));

        std::cout << std::format(
            "Position #{}, stm {}, result {}, eval {}\n", 
            i, (hex_board.stm == 1 ? "WHITE" : "BLACK"), (hex_board.result == 0 ? "LOSS" : "WIN"), nn->evaluate(hex_board.board, hex_board.stm)
        );
    }

    std::array<std::array<int, 2>, 2> counts;

    constexpr int STATS_POS = 10'000'000;
    for (int i = 0; i < STATS_POS; i++) {
        HexBoard hex_board;
        in_file.read(reinterpret_cast<char*>(&hex_board), sizeof(HexBoard));

        counts[hex_board.stm-1][hex_board.result/2]++;
    }

    for (int i = 0; i < 2; i++) {
        std::cout << (i == 0 ? "WHITE" : "BLACK") << ": ";
        for (int j = 0; j < 2; j++)
            std::cout << counts[i][j] << " " << (j == 0 ? "losses" : "wins") << "; ";
        std::cout << "\n";
    }

    return 0;
}