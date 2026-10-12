#pragma once
// Klondike (Solitaer): Karten, Stapel, Zugregeln, Wertung, Zuruecknehmen.
//
// 13 Stapel: Talon, Ablage, vier Zielstapel, sieben Spielstapel. Ziel ist, alle
// Karten nach Farben getrennt vom Ass bis zum Koenig auf die Zielstapel zu legen.
#include <cstdint>
#include <vector>

namespace klondike {

enum Suit : int { CLUBS = 0, DIAMONDS = 1, HEARTS = 2, SPADES = 3 };  // Reihenfolge wie im Kartenatlas

struct Card {
    int8_t rank = 0;  // 1 = Ass … 13 = Koenig
    int8_t suit = 0;
    bool faceUp = false;
    int id() const { return suit * 13 + rank - 1; }  // 0..51
    bool red() const { return suit == DIAMONDS || suit == HEARTS; }
};

enum Pile : int { STOCK = 0, WASTE = 1, FOUNDATION = 2, TABLEAU = 6, PILE_COUNT = 13 };
inline bool isFoundation(int p) { return p >= FOUNDATION && p < TABLEAU; }
inline bool isTableau(int p) { return p >= TABLEAU && p < PILE_COUNT; }

struct State {
    std::vector<Card> piles[PILE_COUNT];
    int score = 0;
    int moves = 0;
};

class Game {
public:
    State st;
    int drawCount = 1;  // Karten pro Zug vom Talon: 1 oder 3
    uint32_t seed = 0;

    void deal(uint32_t seed, int drawCount);
    void restart() { deal(seed, drawCount); }

    // Die obersten 'count' Karten von 'from' nach 'to' legen
    bool canMove(int from, int count, int to) const;
    bool move(int from, int count, int to);
    bool canDraw() const;  // Karte ziehen oder Ablage zurueck auf den Talon
    bool draw();
    bool undo();
    bool canUndo() const { return !history_.empty(); }

    // Bestes Ziel fuer einen Klick auf die obersten 'count' Karten von 'from' (-1 = keins)
    int autoTarget(int from, int count) const;
    // Wie viele Karten von 'from' ab Index 'index' als Folge aufgenommen werden duerfen (0 = keine)
    int movableCount(int from, int index) const;

    bool won() const;
    bool canAutoComplete() const;  // alles aufgedeckt, Talon und Ablage leer
    bool autoStep();               // legt eine Karte auf einen Zielstapel

private:
    std::vector<State> history_;
    void push() { history_.push_back(st); }
    void flipTop(int pile);
};

}  // namespace klondike
