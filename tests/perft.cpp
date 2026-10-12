// Perft-Test des Zuggenerators gegen bekannte Referenzwerte.
#include <cstdio>
#include "../src/games/chess/chess.hpp"
using namespace chess;

static uint64_t perft(Position& p, int depth) {
    std::vector<Move> moves;
    p.legalMoves(moves);
    if (depth == 1) return moves.size();
    uint64_t n = 0;
    for (const Move& m : moves) {
        Undo u;
        p.make(m, u);
        n += perft(p, depth - 1);
        p.unmake(m, u);
    }
    return n;
}

int main() {
    struct Case { const char* fen; int depth; uint64_t nodes; } cases[] = {
        {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603},
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624},
        {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333},
        {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487},
    };
    int fails = 0;
    for (auto& c : cases) {
        Position p;
        p.setFen(c.fen);
        uint64_t h = p.hash;
        uint64_t n = perft(p, c.depth);
        bool ok = n == c.nodes && p.hash == h && p.hash == p.computeHash();
        std::printf("%s perft(%d) = %llu (erwartet %llu)\n", ok ? "OK  " : "FAIL", c.depth,
                    (unsigned long long)n, (unsigned long long)c.nodes);
        fails += !ok;
    }
    return fails ? 1 : 0;
}
