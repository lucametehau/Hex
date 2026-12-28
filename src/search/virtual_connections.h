#pragma once
#include "../hex/board.h"
#include <array>
#include <bitset>
#include <queue>
#include <tuple>
#include <utility>
#include <vector>

template<int Size>
class VirtualConnections {
    static constexpr int CELLS = Size * Size;
    static constexpr int GROUPS = CELLS + 4;
    static constexpr int CONNECTED = -1;

public:
    using Move = Board<Size>::Move;
    using Carrier = std::bitset<GROUPS>; // empty cells needed for a connection

    VirtualConnections(const Board<Size> &board, Player player) : connections_(GROUPS) {
        constexpr int initial_links = 32;
        semi_.reserve((CELLS - board.get_move_count()) * initial_links);

        const auto [start, end] = board.get_goal_groups(player);
        edges_[start] = edges_[end] = true;

        for (int pos = 0; pos < CELLS; pos++) {
            if (!board.is_empty(pos))
                continue;

            links_[pos].reserve(initial_links);
            empty_[pos] = true;
            int row = pos / Size, col = pos % Size;
            int axis = player == Player::WHITE ? row : col;
            if (axis == 0) connect(pos, start);
            if (axis == Size - 1) connect(pos, end);

            for (auto [dx, dy] : Board<Size>::directions) {
                int x = row + dx, y = col + dy;
                if (!board.is_inside(x, y))
                    continue;

                int next = x * Size + y;
                if (empty_[next] || board.get_cell(x, y) == player)
                    connect(pos, board.get_group(next));
            }
        }

        must_play = empty_;
        while (!pending_.empty()) {
            const auto &[a, b, path] = pending_.front();
            extend(a, b, path);
            extend(b, a, path);
            pending_.pop();
        }
    }

    Move win;
    Carrier must_play, bridges;

private:
    Carrier empty_, edges_;
    std::size_t best_size_ = CELLS + 1;

    // Each pair is unseen (0), has a one-based index into semi_, or is CONNECTED.
    std::vector<std::array<int, GROUPS>> connections_;
    std::vector<Carrier> semi_;
    std::array<std::vector<std::pair<int, Carrier>>, GROUPS> links_;
    std::queue<std::tuple<int, int, Carrier>> pending_;

    void connect(int a, int b, const Carrier &path = {}) {
        if (connections_[a][b] == CONNECTED)
            return;
        connections_[a][b] = connections_[b][a] = CONNECTED;
        pending_.emplace(a, b, path);
    }

    // join a -> mid with each previously found mid -> b
    void extend(int mid, int a, const Carrier &left) {
        auto &row = connections_[a];
        for (const auto &[b, right] : links_[mid]) {
            // AND requires disjoint paths
            int index = row[b];
            if (index == CONNECTED || left[b] || right[a] || (left & right).any())
                continue;

            auto path = left | right;
            if (!empty_[mid]) {
                connect(a, b, path);
                continue;
            }

            // we have to play mid first, so a defense must hit every winning path
            path[mid] = true;
            if (edges_[a] && edges_[b]) {
                if (auto size = path.count(); size < best_size_) {
                    best_size_ = size;
                    win = Move(mid);
                }
                must_play &= path;
            }

            // OR works because the opponent can only block one path
            if (!index) {
                semi_.push_back(path);
                row[b] = connections_[b][a] = static_cast<int>(semi_.size());
                continue;
            }

            const auto &semi = semi_[index - 1];
            if ((semi & path).any())
                continue;
            path |= semi;
            if (!empty_[a] && !empty_[b] && !edges_[a] && !edges_[b] && path.count() == 2)
                bridges |= path;
            connect(a, b, path);
        }
        links_[mid].emplace_back(a, left);
    }
};
