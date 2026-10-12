// Tests fuer Muehle: Brettgeometrie, Zugregeln, Spielende, Computergegner.
#include <cstdio>
#include <set>

#include "../src/games/mill/ai.hpp"
#include "../src/games/mill/mill.hpp"

using namespace mill;

static int failures = 0;
#define CHECK(cond, ...)                         \
    do {                                         \
        bool ok_ = (cond);                       \
        std::printf("%s ", ok_ ? "OK  " : "FEHLER"); \
        std::printf(__VA_ARGS__);                \
        std::printf("\n");                       \
        if (!ok_) failures++;                    \
    } while (0)

static bool playAll(Game& g, std::initializer_list<const char*> texts) {
    for (const char* t : texts) {
        auto m = g.parse(t);
        if (!m || !g.play(*m)) {
            std::printf("     Zug nicht spielbar: %s\n", t);
            return false;
        }
    }
    return true;
}

int main() {
    // --- Geometrie
    int edges = 0;
    bool symmetric = true, twoMills = true;
    for (int p = 0; p < POINTS; p++) {
        edges += int(neighbours(p).size());
        for (int q : neighbours(p)) {
            bool back = false;
            for (int r : neighbours(q)) back |= r == p;
            symmetric &= back;
        }
        int n = 0;
        for (int m = 0; m < 16; m++)
            for (int k = 0; k < 3; k++) n += MILLS[m][k] == p;
        twoMills &= n == 2;
        if (pointByName(pointName(p)) != p) symmetric = false;
    }
    CHECK(edges == 64 && symmetric, "32 Kanten, Nachbarschaft symmetrisch, Punktnamen eindeutig");
    CHECK(twoMills, "jeder Punkt liegt in genau zwei Muehlen");

    // --- Setzphase
    Game g;
    g.reset();
    CHECK(g.legal().size() == 24, "Anfang: 24 Setzzuege");
    CHECK(playAll(g, {"a7", "a1", "d7", "d1"}), "vier Steine gesetzt");
    {
        // Weiss schliesst a7-d7-g7: jeder schwarze Stein ist schlagbar
        int closing = 0;
        for (const Move& m : g.legal())
            if (pointName(m.to) == "g7") closing++;
        CHECK(closing == 2, "Muehle auf g7 bietet genau die zwei schwarzen Steine zum Schlagen (%d)", closing);
        CHECK(!g.parse("g7"), "Muehle ohne Schlag ist nicht spielbar");
        CHECK(playAll(g, {"g7xa1"}) && g.st.at[pointByName("a1")] == EMPTY && g.st.onBoard[SIDE_BLACK] == 1,
              "Schlag entfernt den Stein");
    }
    {
        // Steine in einer Muehle sind geschuetzt, solange es andere gibt
        Game h;
        h.reset();
        playAll(h, {"a7", "a1", "d7", "d1", "b4", "g1xb4", "b6"});
        // Schwarz: a1 d1 g1 (Muehle). Schwarz setzt f2 (frei), Weiss schliesst spaeter
        playAll(h, {"f2", "d6"});
        playAll(h, {"e3"});  // Schwarz
        bool onlyFree = true;
        int n = 0;
        for (const Move& m : h.legal())
            if (pointName(m.to) == "f6" && m.remove >= 0) {
                n++;
                std::string r = pointName(m.remove);
                onlyFree &= (r == "f2" || r == "e3");
            }
        CHECK(n == 2 && onlyFree, "Steine in geschlossener Muehle sind geschuetzt (%d Schlaege)", n);
    }

    // --- Zugphase, Springen, Spielende
    {
        State s;
        auto put = [&](const char* name, int side) {
            s.at[pointByName(name)] = int8_t(side);
            s.onBoard[side]++;
        };
        s.inHand[0] = s.inHand[1] = 0;
        put("a7", SIDE_WHITE); put("d7", SIDE_WHITE); put("g4", SIDE_WHITE); put("g1", SIDE_WHITE);
        put("a1", SIDE_BLACK); put("d1", SIDE_BLACK); put("b2", SIDE_BLACK);
        s.side = SIDE_WHITE;
        std::vector<Move> v;
        s.legal(Rules{}, v);
        bool hasMill = false, adjacentOnly = true;
        for (const Move& m : v) {
            if (pointName(m.from) == "g4" && pointName(m.to) == "g7" && m.remove >= 0) hasMill = true;
            bool adj = false;
            for (int q : neighbours(m.from)) adj |= q == m.to;
            adjacentOnly &= adj;
        }
        CHECK(hasMill && adjacentOnly, "Zugphase: nur Nachbarpunkte, g4-g7 schliesst Muehle");

        s.side = SIDE_BLACK;  // drei Steine: darf springen
        s.legal(Rules{true}, v);
        size_t fly = v.size();
        s.legal(Rules{false}, v);
        CHECK(fly > v.size() && fly >= 3 * 17, "Springen mit drei Steinen (%zu statt %zu Zuege)", fly, v.size());

        Move best = search(s, Rules{}, 4, 2000, 0);
        s.side = SIDE_WHITE;
        best = search(s, Rules{}, 4, 2000, 0);
        CHECK(pointName(best.to) == "g7" && best.remove >= 0, "KI schliesst die Muehle und gewinnt (%s)",
              toText(best).c_str());
        Game e;
        e.reset();
        e.st = s;
        CHECK(e.play(best) && e.result == Result::WhiteWins && e.reason == Reason::TooFewStones,
              "Spielende bei weniger als drei Steinen");
        CHECK(e.undo() && !e.over() && e.st.onBoard[SIDE_BLACK] == 3, "Zuruecknehmen stellt die Stellung wieder her");
    }
    {
        // Eingeschlossen: Schwarz am Zug ohne freien Nachbarpunkt
        State s;
        s.inHand[0] = s.inHand[1] = 0;
        auto put = [&](const char* name, int side) {
            s.at[pointByName(name)] = int8_t(side);
            s.onBoard[side]++;
        };
        put("a7", SIDE_BLACK); put("a1", SIDE_BLACK); put("g7", SIDE_BLACK); put("g1", SIDE_BLACK);
        put("d7", SIDE_WHITE); put("a4", SIDE_WHITE); put("g4", SIDE_WHITE); put("d1", SIDE_WHITE); put("b4", SIDE_WHITE);
        s.side = SIDE_WHITE;
        Game e;
        e.reset();
        e.st = s;
        CHECK(playAll(e, {"b4-b6"}) && e.result == Result::WhiteWins && e.reason == Reason::Blocked,
              "Spielende durch Einschliessen");
    }

    // --- Computer gegen sich selbst: Partien enden regulaer, Zaehler bleiben stimmig
    int finished = 0;
    bool consistent = true;
    for (int n = 0; n < 6; n++) {
        Game s;
        s.reset();
        while (!s.over() && s.moves.size() < 400) {
            Move m = search(s.st, s.rules, 3, 50, 40);
            if (!s.play(m)) { consistent = false; break; }
            int cnt[2] = {0, 0};
            for (int p = 0; p < POINTS; p++)
                if (s.st.at[p] != EMPTY) cnt[s.st.at[p]]++;
            consistent &= cnt[0] == s.st.onBoard[0] && cnt[1] == s.st.onBoard[1];
        }
        finished += s.over();
    }
    CHECK(consistent, "Selbstspiel: nur legale Zuege, Steinzaehler stimmen");
    CHECK(finished >= 5, "Selbstspiel: %d von 6 Partien regulaer beendet", finished);

    std::printf(failures ? "\n%d Test(s) fehlgeschlagen\n" : "\nAlle Tests bestanden\n", failures);
    return failures ? 1 : 0;
}
