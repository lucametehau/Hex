#pragma once
#include "../hex/board.h"
#include <algorithm>
#include <array>
#include <bit>
#include <bitset>
#include <cstdint>
#include <vector>

template<int Size>
class VirtualConnections {
    static constexpr int CELLS = Size * Size;
    static constexpr int GROUPS = CELLS + 4;
    static constexpr int WORDS = (GROUPS + 63) / 64;

public:
    using Move = Board<Size>::Move;
    using Carrier = std::bitset<GROUPS>; // empty cells needed for a connection

    VirtualConnections(const Board<Size> &board, Player player) : groups_(GROUPS) {
        constexpr int initial_links = 32;
        const auto capacity = (CELLS - board.get_move_count()) * initial_links;
        semi_.reserve(capacity);
        links_.reserve(capacity);

        const auto [start, end] = board.get_goal_groups(player);
        edges_[start] = edges_[end] = true;

        for (int pos = 0; pos < CELLS; pos++) {
            if (!board.is_empty(pos))
                continue;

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
        const auto direct = links_.size();
        for (std::size_t i = 0; i < links_.size(); i++) {
            // Direct links find all two-cell bridges. Once the goals are linked,
            // no further join can update win or must_play.
            if (i >= direct && groups_[start].connected_to(end))
                break;

            // extend can reallocate links_, so copy the current link.
            const auto [a, b, path] = links_[i];
            extend(a, b, path);
            extend(b, a, path);
            groups_[a].visit(b, i);
            groups_[b].visit(a, i);
        }
    }

    Move win;
    Carrier must_play, bridges;

private:
    Carrier empty_, edges_;
    std::size_t best_size_ = CELLS + 1;

    struct Link {
        int a, b;
        Carrier path;
    };

    struct Group {
        std::array<std::uint64_t, WORDS> connected{}, processed{};

        // Processed pairs index links_. Other pairs store 0 or a one-based index into semi_.
        std::array<int, GROUPS> index{};

        bool connected_to(int b) const {
            return connected[b / 64] & (1ULL << (b % 64));
        }

        void add(int b) {
            connected[b / 64] |= 1ULL << (b % 64);
        }

        void visit(int b, std::size_t link) {
            processed[b / 64] |= 1ULL << (b % 64);
            index[b] = static_cast<int>(link);
        }
    };

    std::vector<Group> groups_;
    std::vector<Carrier> semi_;
    std::vector<Link> links_;

    void connect(int a, int b, const Carrier &path = {}) {
        if (groups_[a].connected_to(b))
            return;
        groups_[a].add(b);
        groups_[b].add(a);
        links_.push_back({a, b, path});
    }

    // Join a -> mid with each processed mid -> b where a and b are still unconnected.
    void extend(int mid, int a, const Carrier &left) {
        const auto &from = groups_[a];
        const auto &via = groups_[mid];
        const auto first = links_.size();
        for (int i = 0; i < WORDS; i++) {
            auto candidates = via.processed[i] & ~from.connected[i];
            while (candidates) {
                int b = i * 64 + std::countr_zero(candidates);
                candidates &= candidates - 1;
                const auto &right = links_[via.index[b]].path;
                if (left[b] || right[a] || (left & right).any())
                    continue;

                auto path = left | right;
                if (!empty_[mid])
                    connect(a, b, path);
                else
                    add_semi(a, b, mid, path);
            }
        }

        // Restore discovery order because we keep the first carrier for each pair.
        if (links_.size() > first + 1)
            std::sort(links_.begin() + first, links_.end(), [&](const Link &x, const Link &y) {
                return via.index[x.b] < via.index[y.b];
            });
    }

    void add_semi(int a, int b, int mid, Carrier path) {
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
        auto &index = groups_[a].index[b];
        if (!index) {
            semi_.push_back(path);
            index = groups_[b].index[a] = static_cast<int>(semi_.size());
            return;
        }

        const auto &semi = semi_[index - 1];
        if ((semi & path).any())
            return;
        path |= semi;
        if (!empty_[a] && !empty_[b] && !edges_[a] && !edges_[b] && path.count() == 2)
            bridges |= path;
        connect(a, b, path);
    }
};
