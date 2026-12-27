#include "data.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <vector>

constexpr int NUM_BINS = 16;

struct Bin {
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> file{std::tmpfile(), &std::fclose};
    std::size_t count = 0;
};

int main(int argc, char **argv) {
    if (argc != 3) {
        std::cerr << "Usage: ./shuffle <input.bin> <output.bin>\n";
        return 1;
    }

    std::ifstream in_file(argv[1], std::ios::binary);
    if (!in_file || (std::filesystem::exists(argv[2]) && std::filesystem::equivalent(argv[1], argv[2]))) {
        std::cerr << "Expected readable input and a different output file\n";
        return 1;
    }

    // Scatter into private temporary files so only one bin needs to fit in RAM.
    std::array<Bin, NUM_BINS> bins;
    std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<int> bin_dist(0, NUM_BINS - 1);
    HexBoard record;
    std::size_t total = 0;
    while (in_file.read(reinterpret_cast<char*>(&record), sizeof(record))) {
        auto &bin = bins[bin_dist(rng)];
        if (!bin.file || std::fwrite(&record, sizeof(record), 1, bin.file.get()) != 1) {
            std::cerr << "Could not write temporary bin\n";
            return 1;
        }
        ++bin.count;
        ++total;
    }
    if (in_file.bad() || !in_file.eof() || in_file.gcount() != 0 || !total) {
        std::cerr << "Empty, truncated or unreadable data file: " << argv[1] << '\n';
        return 1;
    }

    std::ofstream out_file(argv[2], std::ios::binary);
    for (auto &bin : bins) {
        if (!bin.count)
            continue;
        std::vector<HexBoard> data(bin.count);
        auto file = bin.file.get();
        if (std::fseek(file, 0, SEEK_SET) ||
            std::fread(data.data(), sizeof(HexBoard), bin.count, file) != bin.count) {
            std::cerr << "Could not read temporary bin\n";
            return 1;
        }
        bin.file.reset();
        std::shuffle(data.begin(), data.end(), rng);
        out_file.write(reinterpret_cast<const char*>(data.data()), data.size() * sizeof(HexBoard));
        if (!out_file)
            break;
    }
    out_file.close();
    if (!out_file) {
        std::cerr << "Could not write " << argv[2] << '\n';
        return 1;
    }
    std::cout << "Shuffled " << total << " positions\n";
}
