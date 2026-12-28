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

    const auto turn = board.get_turn();
    const VirtualConnections us(board, turn);
    const VirtualConnections them(board, turn == Player::WHITE ? Player::BLACK : Player::WHITE);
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

    // Visiting links in cell order would change the winning move to A4.
    Board<4> four;
    four.make_move(Board<4>::Move("b2"));
    four.make_move(Board<4>::Move("c3"));
    assert(VirtualConnections(four, Player::BLACK).win == Board<4>::Move("b3"));

    // The goals connect before the D2-E3 bridge is processed.
    Board<5> five;
    for (auto cell : {"b1", "a1", "b2", "a2", "a4", "b5", "a5", "c5", "d2", "d5", "e3", "e1"})
        five.make_move(Board<5>::Move(cell));
    const VirtualConnections black(five, Player::BLACK);
    assert(black.win == Board<5>::Move("a3"));
    assert(black.bridges[Board<5>::Move("d3").get_pos()] && black.bridges[Board<5>::Move("e2").get_pos()]);

    Board<11> board;
    using Move = Board<11>::Move;
    auto play = [&](const char *moves) {
        std::istringstream input(moves);
        for (std::string cell; input >> cell;)
            board.make_move(Move(cell));
    };

    play("g5 f7 d5 d8 h6 g8 i7 h9 j8 i10 b9 c7 a8 b6 e7 e8 a6");
    assert(VirtualConnections(board, Player::WHITE).win == Move("a7"));

    play("j10");
    const auto defenses = VirtualConnections(board, Player::WHITE).must_play;
    assert(defenses[Move("a7").get_pos()] && !defenses[Move("a1").get_pos()]);

    play("a7 b10 c9 b5 a5 c10 d9 d10 e9 b4 a4 a3 b3 e10 g9 f9 h8 g4 f11");
    const auto cuts = VirtualConnections(board, Player::BLACK).bridges;
    assert(cuts[Move("i6").get_pos()] && cuts[Move("h5").get_pos()]);
}
