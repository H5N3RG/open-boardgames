// KI-Test: findet erzwungene Matts und haelt Zeitlimits ein.
#include <chrono>
#include <cstdio>
#include "../src/games/chess/ai.hpp"
using namespace chess;

int main() {
    struct Case { const char* fen; const char* best; int depth; } cases[] = {
        {"6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", "d1d8", 3},                        // Grundreihenmatt
        {"r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4", "h5f7", 3}, // Schaefermatt
        {"6k1/8/6K1/8/8/8/8/R7 w - - 0 1", "a1a8", 3},
        {"2r3k1/5ppp/8/8/8/8/5PPP/6K1 b - - 0 1", "c8c1", 3},                         // Matt fuer Schwarz
        {"k7/8/1K6/8/8/8/8/7R w - - 0 1", "h1h8", 3},
    };
    int fails = 0;
    for (auto& c : cases) {
        Game g;
        g.reset();
        g.pos.setFen(c.fen);
        g.hashes = {g.pos.hash};
        Move m = ai::search(g, c.depth, 5000, 0);
        bool ok = toUci(m) == c.best;
        std::printf("%s %s -> %s\n", ok ? "OK  " : "FAIL", c.best, toUci(m).c_str());
        fails += !ok;
    }
    for (int lv = 0; lv < ai::LEVEL_COUNT; lv++) {
        Game g;
        g.reset();
        for (const char* u : {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6"}) g.play(*g.parseUci(u));
        auto t0 = std::chrono::steady_clock::now();
        Move m = ai::search(g, ai::LEVELS[lv].maxDepth, ai::LEVELS[lv].timeMs, ai::LEVELS[lv].noise);
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        bool ok = !m.isNull() && ms < ai::LEVELS[lv].timeMs * 1.5 + 50;
        std::printf("%s Stufe %-9s Zug %s in %.0f ms\n", ok ? "OK  " : "FAIL", ai::LEVELS[lv].name,
                    toUci(m).c_str(), ms);
        fails += !ok;
    }
    return fails ? 1 : 0;
}
