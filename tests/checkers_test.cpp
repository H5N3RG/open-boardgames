// Tests fuer Dame: Zuggenerator (Perft), Schlagregeln, Damen, Spielende, Computergegner.
#include <cstdio>
#include <string>

#include "../src/games/checkers/ai.hpp"
#include "../src/games/checkers/checkers.hpp"

using namespace checkers;

static int failures = 0;
#define CHECK(cond, ...)                             \
    do {                                             \
        bool ok_ = (cond);                           \
        std::printf("%s ", ok_ ? "OK  " : "FEHLER"); \
        std::printf(__VA_ARGS__);                    \
        std::printf("\n");                           \
        if (!ok_) failures++;                        \
    } while (0)

static long perft(const State& s, int depth) {
    std::vector<Move> v;
    s.legal(v);
    if (depth == 1) return long(v.size());
    long n = 0;
    for (const Move& m : v) {
        State c = s;
        c.apply(m);
        n += perft(c, depth - 1);
    }
    return n;
}

static State position(std::initializer_list<const char*> white, std::initializer_list<const char*> black, int side) {
    State s;
    auto put = [&](const char* t, int sgn) {
        std::string name = t;
        bool king = name[0] == 'K';
        if (king) name.erase(0, 1);
        s.at[squareByName(name)] = int8_t(sgn * (king ? KING : MAN));
    };
    for (const char* t : white) put(t, 1);
    for (const char* t : black) put(t, -1);
    s.side = int8_t(side);
    return s;
}

static bool has(const std::vector<Move>& v, const char* text) {
    for (const Move& m : v)
        if (toText(m) == text) return true;
    return false;
}

int main() {
    // --- Perft aus der Grundstellung. Solange keine Dame entsteht, stimmen die
    // Regeln mit dem englischen Damespiel ueberein; dessen Zaehlwerte sind bekannt.
    State start;
    start.setStart();
    const long expected[] = {7, 49, 302, 1469, 7361, 36768};
    for (int d = 1; d <= 6; d++) {
        long n = perft(start, d);
        CHECK(n == expected[d - 1], "perft(%d) = %ld (erwartet %ld)", d, n, expected[d - 1]);
    }

    std::vector<Move> v;
    // --- Schlagzwang und Mehrfachschlag
    position({"c3"}, {"d4", "f6"}, SIDE_WHITE).legal(v);
    CHECK(v.size() == 1 && has(v, "c3xe5xg7"), "Schlagzwang: Doppelschlag ist der einzige Zug (%zu)", v.size());

    position({"c3", "a1"}, {"d4", "d6", "f6"}, SIDE_WHITE).legal(v);
    CHECK(v.size() == 2 && has(v, "c3xe5xc7") && has(v, "c3xe5xg7"), "Wahl zwischen zwei Schlagfolgen (%zu)", v.size());

    position({"e3"}, {"d2", "f4"}, SIDE_WHITE).legal(v);
    CHECK(v.size() == 1 && has(v, "e3xg5"), "Steine schlagen nur vorwaerts");

    // --- Umwandlung beendet die Schlagfolge
    State s = position({"b6"}, {"c7", "e7"}, SIDE_WHITE);
    s.legal(v);
    CHECK(v.size() == 1 && has(v, "b6xd8") && v[0].promotes, "Umwandlung beendet den Zug");
    s.apply(v[0]);
    CHECK(s.at[squareByName("d8")] == KING && s.at[squareByName("c7")] == EMPTY && s.count(SIDE_BLACK) == 1,
          "aus dem Stein wird eine Dame");

    // --- Dame: weite Zuege, Schlagen aus der Ferne, freie Wahl des Landefelds
    position({"Ka1"}, {"h2"}, SIDE_WHITE).legal(v);
    CHECK(v.size() == 7, "Dame zieht die ganze Diagonale (%zu Zuege)", v.size());

    position({"Ka1"}, {"d4"}, SIDE_WHITE).legal(v);
    CHECK(v.size() == 4 && has(v, "a1xe5") && has(v, "a1xh8"), "Dame schlaegt aus der Ferne, vier Landefelder (%zu)", v.size());

    position({"Ka1"}, {"d4", "e5"}, SIDE_WHITE).legal(v);
    CHECK(v.empty() == false && v[0].nCaptured == 0, "zwei Steine hintereinander koennen nicht geschlagen werden");

    // Landefeld e5 erlaubt den zweiten Schlag; von dort muss weitergeschlagen werden
    position({"Ka1"}, {"d4", "f6", "h2"}, SIDE_WHITE).legal(v);
    CHECK(has(v, "a1xe5xg7") && !has(v, "a1xe5"), "Schlagfolge der Dame muss zu Ende gefuehrt werden");

    // geschlagener Stein bleibt bis zum Zugende stehen und sperrt den Rueckweg
    position({"Kb2"}, {"d4", "e7", "c7", "b4"}, SIDE_WHITE).legal(v);
    bool twice = false;
    for (const Move& m : v)
        for (int i = 0; i < m.nCaptured; i++)
            for (int j = i + 1; j < m.nCaptured; j++) twice |= m.captured[i] == m.captured[j];
    CHECK(!v.empty() && !twice, "kein Stein wird in einer Folge zweimal geschlagen (%zu Folgen)", v.size());

    // --- Partie: Notation, Zuruecknehmen, Spielende
    Game g;
    g.reset();
    bool ok = true;
    for (const char* t : {"c3-d4", "f6-e5", "d4xf6"}) {
        auto m = g.parse(t);
        ok &= m && g.play(*m);
    }
    CHECK(ok && g.st.count(SIDE_BLACK) == 11, "Zuege per Notation, Schlag entfernt den Stein");
    CHECK(g.undo() && g.st.count(SIDE_BLACK) == 12 && g.st.side == SIDE_WHITE, "Zuruecknehmen stellt die Stellung wieder her");

    Game e;
    e.reset();
    e.st = position({"c3"}, {"d4"}, SIDE_WHITE);
    CHECK(e.play(*e.parse("c3xe5")) && e.result == Result::WhiteWins && e.reason == Reason::NoPieces,
          "Spielende: alle Steine geschlagen");
    e.reset();
    // Schwarz a3 ist eingeschlossen: b2 ist besetzt, und der Schlag scheitert am besetzten c1
    e.st = position({"b2", "c1", "g1"}, {"a3"}, SIDE_WHITE);
    CHECK(e.play(*e.parse("g1-h2")) && e.result == Result::WhiteWins && e.reason == Reason::Blocked,
          "Spielende: eingeschlossen");

    // --- Computergegner
    Move best = search(position({"c3", "g1"}, {"d4", "h8"}, SIDE_WHITE), 4, 1000, 0);
    CHECK(toText(best) == "c3xe5", "KI schlaegt (%s)", toText(best).c_str());
    // Weiss kann mit c1-d2 einen Stein opfern oder ihn mit e1-f2 behalten
    best = search(position({"c1", "e1"}, {"c3", "h8"}, SIDE_WHITE), 6, 2000, 0);
    CHECK(toText(best) != "c1-d2" && toText(best) != "e1-d2", "KI stellt keinen Stein ein (%s)", toText(best).c_str());

    int finished = 0;
    bool consistent = true;
    for (int n = 0; n < 4; n++) {
        Game sp;
        sp.reset();
        while (!sp.over() && sp.moves.size() < 300) {
            Move m = search(sp.st, 4, 40, 40);
            if (!sp.play(m)) { consistent = false; break; }
            for (int sq = 0; sq < 64; sq++) consistent &= sp.st.at[sq] == EMPTY || isDark(sq);
        }
        finished += sp.over();
    }
    CHECK(consistent, "Selbstspiel: nur legale Zuege, Steine bleiben auf dunklen Feldern");
    CHECK(finished >= 3, "Selbstspiel: %d von 4 Partien regulaer beendet", finished);

    std::printf(failures ? "\n%d Test(s) fehlgeschlagen\n" : "\nAlle Tests bestanden\n", failures);
    return failures ? 1 : 0;
}
