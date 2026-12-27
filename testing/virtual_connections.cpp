#include "../src/search/virtual_connections.h"
#include <cassert>
#include <sstream>
#include <unordered_map>

// Solve every legal continuation independently of the connection search.
template<int Size>
bool solve(Board<Size> &board) {
    if (board.is_game_over())
        return false;

    static std::unordered_map<std::string, bool> solved;
    std::ostringstream key;
    key << board;
    if (auto it = solved.find(key.str()); it != solved.end())
        return it->second;

    auto turn = board.get_turn();
    const VirtualConnections<Size> us(board, turn);
    const VirtualConnections<Size> them(board, turn == Player::WHITE ? Player::BLACK : Player::WHITE);
    bool can_win = false;
    for (auto move : board.get_legal_moves()) {
        board.make_move(move);
        bool wins = !solve(board);
        board.undo();
        if (us.win == move)
            assert(wins);
        if (wins)
            assert(them.must_play[move.get_pos()]);
        can_win |= wins;
    }
    solved.emplace(key.str(), can_win);
    return can_win;
}

int main() {
    Board<2> two;
    Board<3> three;
    solve(two);
    solve(three);

    Board<11> board;
    using Move = BoardMove<11>;
    for (auto cell : {"g5", "f7", "d5", "d8", "h6", "g8", "i7", "h9", "j8",
                      "i10", "b9", "c7", "a8", "b6", "e7", "e8", "a6"})
        board.make_move(Move(cell));
    assert(VirtualConnections<11>(board, Player::WHITE).win == Move("a7"));

    board.make_move(Move("j10"));
    const auto defenses = VirtualConnections<11>(board, Player::WHITE).must_play;
    assert(defenses[Move("a7").get_pos()] && !defenses[Move("a1").get_pos()]);

    for (auto cell : {"a7", "b10", "c9", "b5", "a5", "c10", "d9", "d10", "e9",
                      "b4", "a4", "a3", "b3", "e10", "g9", "f9", "h8", "g4", "f11"})
        board.make_move(Move(cell));
    const auto cuts = VirtualConnections<11>(board, Player::BLACK).bridges;
    assert(cuts[Move("i6").get_pos()] && cuts[Move("h5").get_pos()]);
}
