#pragma once
#include <cassert>
#include <cstdint>
#include <string>
#include <type_traits>

template<int Size>
class BoardMove {
    static constexpr int NONE = Size * Size;
    using Position = std::conditional_t<NONE <= UINT8_MAX, std::uint8_t,
                     std::conditional_t<NONE <= UINT16_MAX, std::uint16_t, std::uint32_t>>;

public:
    BoardMove() = default;

    explicit BoardMove(const std::string &move) : BoardMove(move[0] - 'a', std::stoi(move.substr(1)) - 1) {}

    BoardMove(int row, int col) : BoardMove(row * Size + col) {}

    explicit BoardMove(int pos) {
        assert(pos >= 0 && pos < NONE);
        pos_ = static_cast<Position>(pos);
    }

    bool operator == (const BoardMove&) const = default;

    bool is_valid() const {
        return pos_ < NONE;
    }

    int get_pos() const {
        return pos_;
    }

    std::string to_string() const {
        std::string cell;
        cell += char('a' + pos_ / Size);
        cell += std::to_string(1 + pos_ % Size);
        return cell;
    }

private:
    Position pos_ = NONE;
};