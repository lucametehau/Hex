#pragma once
#include "../hex/board.h"
#include <algorithm>
#include <array>
#include <bitset>
#include <tuple>
#include <unordered_map>
#include <vector>

// One virtual connection per pair of endpoints. Its carrier is the set
// of empty cells needed to connect even when the opponent moves first.
template<int Size>
class VirtualConnections {
    static constexpr int cells = Size * Size;
    static constexpr int vertices = cells + 4; // Includes the board's edge groups.

public:
    using Carrier = std::bitset<vertices>;
    using Move = BoardMove<Size>;
    Move win;
    Carrier must_play, bridges;

private:
    struct Link {
        int to;
        Carrier carrier;
    };

    int start, end;
    Carrier empty;
    std::size_t best_size = cells + 1;
    std::array<std::vector<Link>, vertices> links;
    std::array<Carrier, vertices> connected;
    std::vector<std::pair<int, int>> queue;
    std::unordered_map<int, Carrier> semi;

    void connect(int a, int b, Carrier carrier = {}) {
        if (connected[a][b])
            return;
        connected[a].set(b);
        connected[b].set(a);
        links[a].push_back({b, carrier});
        links[b].push_back({a, carrier});
        queue.emplace_back(a, b);
    }

    bool is_goal(int group) const {
        return group == start || group == end;
    }

    void combine(int mid, const Link &first, const Link &second) {
        const auto &[a, left] = first;
        const auto &[b, right] = second;
        if (connected[a][b] || left[b] || right[a] || (left & right).any())
            return;

        // AND rule. Disjoint paths through a friendly group compose.
        Carrier path = left | right;
        if (!empty[mid]) {
            connect(a, b, path);
            return;
        }

        // An empty joint must be played first. A defense must intersect
        // every such path between the two goals.
        path.set(mid);
        if (is_goal(a) && is_goal(b)) {
            if (path.count() < best_size) {
                best_size = path.count();
                win = Move(mid);
            }
            must_play &= path;
        }

        // OR rule. The opponent cannot cut two disjoint paths at once.
        int key = std::min(a, b) * vertices + std::max(a, b);
        auto [it, added] = semi.try_emplace(key, path);
        if (added || (it->second & path).any())
            return;

        if (!empty[a] && !empty[b] && !is_goal(a) && !is_goal(b) &&
            path.count() == 1 && it->second.count() == 1)
            bridges |= it->second | path;
        connect(a, b, it->second | path);
    }

public:
    VirtualConnections(const Board<Size> &board, Player color) {
        std::tie(start, end) = board.get_goal_groups(color);
        for (int p = 0; p < cells; ++p) {
            if (!board.is_empty(p))
                continue;
            empty.set(p);
            int r = p / Size, c = p % Size;
            int axis = color == Player::WHITE ? r : c;
            if (axis == 0) connect(p, start);
            if (axis == Size - 1) connect(p, end);
            for (auto [dr, dc] : Board<Size>::directions) {
                int x = r + dr, y = c + dc;
                if (!board.is_inside(x, y))
                    continue;
                int q = x * Size + y;
                if (empty[q] || board.get_cell(x, y) == color)
                    connect(p, board.get_group(q));
            }
        }

        // Process each new link together with the older links at both ends.
        std::array<int, vertices> used{};
        must_play = empty;
        for (std::size_t n = 0; n < queue.size(); ++n) {
            auto [u, v] = queue[n];
            for (int mid : {u, v}) {
                int i = used[mid]++;
                for (int j = 0; j < i; ++j)
                    combine(mid, links[mid][i], links[mid][j]);
            }
        }
    }
};
