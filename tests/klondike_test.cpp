// Tests fuer Klondike: Geben, Zugregeln, Wertung, Zuruecknehmen, Spielende.
#include <cstdio>
#include <random>
#include <set>

#include "../src/games/klondike/klondike.hpp"

using namespace klondike;

static int failures = 0;
#define CHECK(cond, ...)                             \
    do {                                             \
        bool ok_ = (cond);                           \
        std::printf("%s ", ok_ ? "OK  " : "FEHLER"); \
        std::printf(__VA_ARGS__);                    \
        std::printf("\n");                           \
        if (!ok_) failures++;                        \
    } while (0)

static bool complete(const State& s) {
    std::set<int> ids;
    int n = 0;
    for (auto& p : s.piles)
        for (const Card& c : p) { ids.insert(c.id()); n++; }
    return n == 52 && ids.size() == 52;
}

static Card card(int rank, int suit, bool up = true) { return {int8_t(rank), int8_t(suit), up}; }

int main() {
    Game g;
    g.deal(12345, 1);
    bool sizes = g.st.piles[STOCK].size() == 24 && g.st.piles[WASTE].empty();
    bool faces = true;
    for (int t = 0; t < 7; t++) {
        auto& p = g.st.piles[TABLEAU + t];
        sizes &= int(p.size()) == t + 1;
        for (size_t i = 0; i < p.size(); i++) faces &= p[i].faceUp == (i + 1 == p.size());
    }
    CHECK(complete(g.st) && sizes && faces, "Geben: 52 verschiedene Karten, 1-7 auf den Spielstapeln, oberste offen");

    Game h;
    h.deal(12345, 1);
    bool same = true;
    for (int p = 0; p < PILE_COUNT; p++)
        for (size_t i = 0; i < g.st.piles[p].size(); i++) same &= g.st.piles[p][i].id() == h.st.piles[p][i].id();
    h.deal(54321, 1);
    bool differs = false;
    for (size_t i = 0; i < 24; i++) differs |= g.st.piles[STOCK][i].id() != h.st.piles[STOCK][i].id();
    CHECK(same && differs, "gleicher Startwert ergibt dasselbe Blatt, ein anderer ein anderes");

    // --- Talon: eine bzw. drei Karten, danach zurueck
    g.deal(1, 1);
    for (int i = 0; i < 24; i++) g.draw();
    CHECK(g.st.piles[STOCK].empty() && g.st.piles[WASTE].size() == 24, "Talon einzeln durchgezogen");
    g.draw();
    CHECK(g.st.piles[STOCK].size() == 24 && g.st.piles[WASTE].empty() && !g.st.piles[STOCK].back().faceUp,
          "leere Ablage wandert verdeckt zurueck auf den Talon");
    g.deal(1, 3);
    g.draw();
    CHECK(g.st.piles[WASTE].size() == 3 && g.st.piles[WASTE].back().faceUp, "Drei-Karten-Ziehen");

    // --- Zugregeln auf gestellten Stapeln
    g.deal(1, 1);
    for (auto& p : g.st.piles) p.clear();
    g.st.piles[TABLEAU + 0] = {card(5, SPADES, false), card(9, HEARTS), card(8, SPADES)};
    g.st.piles[TABLEAU + 1] = {card(10, CLUBS)};
    g.st.piles[TABLEAU + 2] = {card(10, DIAMONDS)};
    g.st.piles[TABLEAU + 4] = {card(13, HEARTS, false), card(13, CLUBS)};
    g.st.piles[WASTE] = {card(1, HEARTS)};
    g.st.piles[FOUNDATION + 1] = {card(1, DIAMONDS)};
    g.st.piles[TABLEAU + 5] = {card(2, DIAMONDS), card(2, HEARTS)};
    CHECK(g.canMove(TABLEAU, 2, TABLEAU + 1), "Folge 9-8 passt auf die schwarze 10");
    CHECK(!g.canMove(TABLEAU, 2, TABLEAU + 2), "rote 9 nicht auf rote 10");
    CHECK(!g.canMove(TABLEAU, 3, TABLEAU + 1), "verdeckte Karten koennen nicht mitgenommen werden");
    CHECK(g.canMove(TABLEAU + 4, 1, TABLEAU + 3) && !g.canMove(TABLEAU, 1, TABLEAU + 3), "nur ein Koenig auf den leeren Platz");
    CHECK(g.canMove(WASTE, 1, FOUNDATION) && !g.canMove(TABLEAU + 5, 1, FOUNDATION), "Zielstapel beginnt mit dem Ass");
    CHECK(!g.canMove(TABLEAU + 5, 1, FOUNDATION + 1), "Zielstapel nimmt nur die eigene Farbe");
    CHECK(g.autoTarget(WASTE, 1) == FOUNDATION + int(HEARTS), "Klick-Ziel: Ass auf den Zielstapel seiner Farbe");
    CHECK(g.autoTarget(TABLEAU, 2) == TABLEAU + 1, "Klick-Ziel: Folge auf den passenden Spielstapel");

    int before = g.st.score;
    CHECK(g.move(TABLEAU, 2, TABLEAU + 1) && g.st.piles[TABLEAU].back().faceUp && g.st.score == before + 5,
          "Zug deckt die naechste Karte auf (+5 Punkte)");
    CHECK(g.move(WASTE, 1, FOUNDATION) && g.st.score == before + 15, "Ablage auf Zielstapel (+10 Punkte)");
    CHECK(g.move(TABLEAU + 5, 1, FOUNDATION) && g.st.piles[FOUNDATION].size() == 2, "Herz 2 folgt auf Herz Ass");
    CHECK(g.undo() && g.undo() && g.undo() && g.st.score == before && !g.st.piles[TABLEAU][0].faceUp &&
              g.st.piles[TABLEAU].size() == 3 && g.st.piles[WASTE].size() == 1,
          "Zuruecknehmen stellt Stapel, Aufdecken und Punkte wieder her");

    // --- Spielende und automatisches Fertigspielen
    for (auto& p : g.st.piles) p.clear();
    for (int s = 0; s < 4; s++)
        for (int r = 1; r <= 11; r++) g.st.piles[FOUNDATION + s].push_back(card(r, s));
    g.st.piles[TABLEAU + 0] = {card(13, CLUBS), card(12, DIAMONDS)};
    g.st.piles[TABLEAU + 1] = {card(13, DIAMONDS), card(12, CLUBS)};
    g.st.piles[TABLEAU + 2] = {card(13, HEARTS), card(12, SPADES)};
    g.st.piles[TABLEAU + 3] = {card(13, SPADES), card(12, HEARTS)};
    CHECK(complete(g.st) && g.canAutoComplete() && !g.won(), "alles offen: automatisches Fertigspielen moeglich");
    int steps = 0;
    while (g.autoStep()) steps++;
    CHECK(steps == 8 && g.won() && !g.canAutoComplete(), "nach %d Schritten gewonnen", steps);

    // --- Zufallspartien: es gehen nie Karten verloren, jede Rueckname stimmt
    std::mt19937 rng(7);
    bool intact = true;
    int wins = 0;
    for (int n = 0; n < 200; n++) {
        Game r;
        r.deal(rng(), n % 2 ? 3 : 1);
        for (int step = 0; step < 400 && !r.won(); step++) {
            int from = rng() % PILE_COUNT, to = rng() % PILE_COUNT, count = 1 + rng() % 3;
            if (rng() % 4 == 0) {
                State s = r.st;
                if (r.draw() && rng() % 5 == 0) {
                    r.undo();
                    intact &= s.piles[STOCK].size() == r.st.piles[STOCK].size() && s.score == r.st.score;
                }
            } else if (int t = r.autoTarget(from, count); t >= 0 && rng() % 2) {
                r.move(from, count, t);
            } else {
                r.move(from, count, to);
            }
            intact &= complete(r.st);
        }
        while (r.canAutoComplete() && r.autoStep()) {}
        wins += r.won();
    }
    CHECK(intact, "200 Zufallspartien: Kartenbestand bleibt vollstaendig (%d davon gewonnen)", wins);

    std::printf(failures ? "\n%d Test(s) fehlgeschlagen\n" : "\nAlle Tests bestanden\n", failures);
    return failures ? 1 : 0;
}
