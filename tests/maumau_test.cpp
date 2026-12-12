// Tests fuer Mau-Mau: Geben, Zugregeln, Sonderkarten, Nachmischen, Spielende, Computergegner.
#include <cstdio>
#include <limits>
#include <random>
#include <set>

#include "../src/games/maumau/ai.hpp"
#include "../src/games/maumau/maumau.hpp"
#include "../src/games/maumau/protocol.hpp"

using namespace maumau;

static int failures = 0;
#define CHECK(cond, ...)                             \
    do {                                             \
        bool ok_ = (cond);                           \
        std::printf("%s ", ok_ ? "OK  " : "FEHLER"); \
        std::printf(__VA_ARGS__);                    \
        std::printf("\n");                           \
        if (!ok_) failures++;                        \
    } while (0)

// Alle 32 Karten sind genau einmal im Spiel
static bool complete(const Game& g) {
    std::set<Card> ids;
    size_t n = 0;
    for (const auto* v : {&g.hands[0], &g.hands[1], &g.stock, &g.discard})
        for (Card c : *v) { ids.insert(c); n++; }
    return n == DECK_SIZE && ids.size() == DECK_SIZE;
}

// Stellung von Hand aufbauen: Spieler 0 ist am Zug
static Game setup(std::vector<Card> h0, std::vector<Card> h1, Card top, Rules r = {}) {
    Game g;
    g.deal(1, r, 0);
    std::vector<Card> rest;
    for (int suit = 0; suit < 4; suit++)
        for (int rank : {7, 8, 9, 10, 11, 12, 13, 1}) {
            Card c = makeCard(suit, rank);
            bool used = c == top;
            for (Card x : h0) used |= x == c;
            for (Card x : h1) used |= x == c;
            if (!used) rest.push_back(c);
        }
    g.hands[0] = h0;
    g.hands[1] = h1;
    g.discard = {top};
    g.stock = rest;
    g.turn = 0;
    g.wish = -1;
    g.pending = 0;
    g.drew = false;
    g.winner = -1;
    return g;
}

static Move playCard(Card c, int wish = -1) { return {Move::PLAY, c, wish}; }
static const Move DRAW{Move::DRAW, NO_CARD, -1}, PASS{Move::PASS, NO_CARD, -1};

int main() {
    const Card H7 = makeCard(HEARTS, 7), H8 = makeCard(HEARTS, 8), H9 = makeCard(HEARTS, 9), HJ = makeCard(HEARTS, JACK);
    const Card S7 = makeCard(SPADES, 7), S9 = makeCard(SPADES, 9), SJ = makeCard(SPADES, JACK), SK = makeCard(SPADES, KING);
    const Card C9 = makeCard(CLUBS, 9), C10 = makeCard(CLUBS, 10), CA = makeCard(CLUBS, ACE), D10 = makeCard(DIAMONDS, 10);

    {
        Game g;
        g.deal(12345, {}, 1);
        CHECK(complete(g) && g.hands[0].size() == 5 && g.hands[1].size() == 5 && g.discard.size() == 1 &&
                  g.stock.size() == 21 && g.turn == 1,
              "Geben: 32 verschiedene Karten, je 5 auf der Hand, eine offen, 21 im Talon");
        Game h;
        h.deal(12345, {}, 1);
        CHECK(g.hands[0] == h.hands[0] && g.stock == h.stock, "Geben: gleicher Startwert, gleiches Blatt");
        Rules seven;
        seven.handSize = 7;
        g.deal(7, seven, 0);
        CHECK(complete(g) && g.hands[0].size() == 7 && g.stock.size() == 17, "Geben: Handgröße 7");
    }
    {
        bool codes = true;
        for (int suit = 0; suit < 4; suit++)
            for (int rank : {7, 8, 9, 10, 11, 12, 13, 1}) {
                auto c = parseCard(cardCode(makeCard(suit, rank)));
                codes &= c && *c == makeCard(suit, rank);
            }
        CHECK(codes && cardCode(H7) == "h7" && cardCode(C10) == "c10" && cardCode(SJ) == "sJ", "Kartenkürzel hin und zurück");
        CHECK(!parseCard("h2") && !parseCard("x7") && !parseCard("h") && !parseCard("h77"), "Kartenkürzel: Unsinn abgelehnt");
        CHECK(cardName(SJ) == "Pik Bube" && cardName(H7) == "Herz 7", "Kartennamen");
    }
    {
        Rules r;
        CHECK(fits(H9, H7, -1, 0, r) && fits(S9, H9, -1, 0, r) && !fits(SK, H9, -1, 0, r), "Farbe auf Farbe, Wert auf Wert");
        CHECK(fits(SJ, H9, -1, 0, r) && fits(SJ, C10, -1, 0, r), "Bube passt auf alles");
        CHECK(!fits(SJ, HJ, HEARTS, 0, r), "Bube nicht auf Bube");
        r.jackOnJack = true;
        CHECK(fits(SJ, HJ, HEARTS, 0, r), "Bube auf Bube, wenn die Regel es erlaubt");
        r.jackOnJack = false;
        CHECK(fits(C9, HJ, CLUBS, 0, r) && !fits(H9, HJ, CLUBS, 0, r), "Nach dem Wunsch zählt nur die gewünschte Farbe");
        CHECK(fits(S7, H7, -1, 2, r) && !fits(H9, H7, -1, 2, r) && !fits(SJ, H7, -1, 2, r),
              "Offene Sieben: nur eine Sieben darf darauf");
    }
    {
        Game g = setup({H9, SK}, {S9, C10}, H7);
        CHECK(!g.play(playCard(SK)) && !g.play(playCard(C10)) && !g.play(PASS) && g.turn == 0,
              "Unerlaubtes wird abgelehnt: falsche Karte, fremde Karte, Passen ohne Ziehen");
        CHECK(g.play(playCard(H9)) && g.turn == 1 && g.top() == H9 && g.hands[0].size() == 1 && complete(g),
              "Karte legen: Zug wechselt");
    }
    {
        Game g = setup({H7, SK}, {S7, C10}, H9);
        g.play(playCard(H7));
        CHECK(g.pending == 2 && g.turn == 1, "Sieben: zwei Karten stehen an");
        CHECK(!g.legal(playCard(C10)) && g.legal(playCard(S7)), "Sieben: nur ziehen oder eigene Sieben");
        g.play(playCard(S7));
        CHECK(g.pending == 4 && g.turn == 0, "Sieben auf Sieben: vier Karten stehen an");
        g.play(DRAW);
        CHECK(g.pending == 0 && g.hands[0].size() == 5 && g.turn == 1 && complete(g), "Strafkarten ziehen beendet den Zug");
    }
    {
        Game g = setup({H8, H9, SK}, {S9, C10}, H7);
        g.play(playCard(H8));
        CHECK(g.turn == 0 && !g.drew, "Acht: der Gegner setzt aus");
    }
    {
        Game g = setup({SJ, SK}, {H9, C9, C10}, H7);
        CHECK(!g.play(playCard(SJ)) && !g.play(playCard(SJ, 7)), "Bube braucht einen gültigen Wunsch");
        g.play(playCard(SJ, CLUBS));
        CHECK(g.wish == CLUBS && g.turn == 1 && !g.legal(playCard(H9)) && g.legal(playCard(C9)), "Bube: Farbwunsch gilt");
        g.play(playCard(C9));
        CHECK(g.wish == -1, "Wunsch erlischt mit der nächsten Karte");
    }
    {
        // Ziehen: passt die gezogene Karte, darf gelegt oder gepasst werden
        Game g = setup({SK}, {C10, CA}, H7);
        g.stock.push_back(H9);  // oberste Talonkarte
        for (auto it = g.stock.begin(); it + 1 != g.stock.end(); ++it)
            if (*it == H9) { g.stock.erase(it); break; }
        g.play(DRAW);
        CHECK(g.turn == 0 && g.drew && !g.legal(DRAW) && g.legal(PASS) && g.legal(playCard(H9)) && complete(g),
              "Gezogene Karte passt: legen oder passen, nicht noch einmal ziehen");
        g.play(PASS);
        CHECK(g.turn == 1 && !g.drew, "Passen gibt den Zug weiter");
    }
    {
        // Ziehen: passt nichts, geht der Zug von selbst weiter
        Game g = setup({SK}, {C10, CA}, H7);
        g.stock.push_back(D10);
        for (auto it = g.stock.begin(); it + 1 != g.stock.end(); ++it)
            if (*it == D10) { g.stock.erase(it); break; }
        g.play(DRAW);
        CHECK(g.turn == 1 && !g.drew && g.hands[0].size() == 2, "Gezogene Karte passt nicht: Zug geht weiter");
    }
    {
        // Leerer Talon: Ablage bis auf die oberste Karte wird neu gemischt
        Game g = setup({SK}, {C10}, H7);
        g.discard.insert(g.discard.begin(), g.stock.begin(), g.stock.end());
        g.stock.clear();
        size_t pile = g.discard.size();
        g.play(DRAW);
        CHECK(g.discard.size() == 1 && g.top() == H7 && g.stock.size() == pile - 2 && g.hands[0].size() == 2 && complete(g),
              "Leerer Talon: Ablage wird neu gemischt, oberste Karte bleibt liegen");
    }
    {
        Game g = setup({H9}, {S9, C10}, H7);
        g.play(playCard(H9));
        CHECK(g.over() && g.winner == 0 && !g.play(DRAW), "Letzte Karte gelegt: gewonnen, danach kein Zug mehr");
        Table me = g.view(0), opp = g.view(1);
        CHECK(me.winner == 0 && opp.winner == 1 && !me.myTurn && !opp.myTurn, "Sicht: Sieger aus eigener Warte");
    }
    {
        Game g;
        g.deal(99, {}, 0);
        Table t = g.view(1);
        CHECK(t.hand == g.hands[1] && t.oppCount == 5 && t.top == g.top() && t.stockCount == 21 && !t.myTurn,
              "Sicht: eigene Hand, vom Gegner nur die Anzahl");
        CHECK(validNetworkState(t, t.myTurn ? 1 : 0, t.drew ? 1 : 0), "Netzwerkzustand: gültiger Tisch wird akzeptiert");
        Table bad = t;
        bad.stockCount = std::numeric_limits<int>::max();
        CHECK(!validNetworkState(bad, 0, 0), "Netzwerkzustand: übergroßer Talon wird abgelehnt");
        bad = t;
        bad.discardCount = std::numeric_limits<int>::max();
        CHECK(!validNetworkState(bad, 0, 0), "Netzwerkzustand: übergroße Ablage wird abgelehnt");
        bad = t;
        bad.pending = std::numeric_limits<int>::max();
        CHECK(!validNetworkState(bad, 0, 0), "Netzwerkzustand: übergroße Strafkartenzahl wird abgelehnt");
        bad = t;
        bad.stockCount--;
        CHECK(!validNetworkState(bad, 0, 0), "Netzwerkzustand: unmögliche Kartenzahl wird abgelehnt");
        CHECK(!validNetworkState(t, 2, 0), "Netzwerkzustand: ungültiges Zugflag wird abgelehnt");
    }
    {
        // Computer gegen Computer: jede Partie endet, keine Karte geht verloren
        std::mt19937 rng(4711);
        bool ok = true;
        int wins[2] = {0, 0}, longest = 0;
        for (int n = 0; n < 400 && ok; n++) {
            Rules r;
            r.handSize = 5 + n % 3;
            r.jackOnJack = n % 2;
            Game g;
            g.deal(1000 + n, r, n & 1);
            int steps = 0;
            while (!g.over() && steps < 5000) {
                Move m = chooseMove(g.view(g.turn), g.rules, g.turn == 0 ? 2 : 0, rng);
                ok &= g.play(m) && complete(g);
                steps++;
            }
            ok &= g.over();
            if (g.over()) wins[g.winner]++;
            longest = std::max(longest, steps);
        }
        CHECK(ok, "400 Partien Computer gegen Computer enden regelgerecht (längste: %d Züge)", longest);
        CHECK(wins[0] > wins[1], "Stark schlägt Leicht öfter als umgekehrt (%d : %d)", wins[0], wins[1]);
    }

    std::printf("\n%s\n", failures ? "FEHLGESCHLAGEN" : "Alle Tests bestanden");
    return failures ? 1 : 0;
}
