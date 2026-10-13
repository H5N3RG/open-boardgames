#pragma once
// Mau-Mau mit 32 Blatt fuer zwei Spieler: Karten, Zugregeln, Sicht eines Spielers.
//
// Wer zuerst alle Karten abgelegt hat, gewinnt. Gelegt wird Farbe auf Farbe
// oder Wert auf Wert. Sieben: der Naechste zieht zwei (mit eigener Sieben
// weiterreichen). Acht: der Naechste setzt aus. Bube: passt immer und wuenscht
// eine Farbe.
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace maumau {

enum Suit : int { CLUBS = 0, DIAMONDS = 1, HEARTS = 2, SPADES = 3 };  // Reihenfolge wie im Kartenatlas
enum Rank : int { ACE = 1, SEVEN = 7, EIGHT = 8, NINE = 9, TEN = 10, JACK = 11, QUEEN = 12, KING = 13 };

using Card = int;  // Farbe * 13 + Wert - 1, zugleich die Zelle im Kartenatlas
constexpr Card NO_CARD = -1;
constexpr int DECK_SIZE = 32;
inline int suitOf(Card c) { return c / 13; }
inline int rankOf(Card c) { return c % 13 + 1; }
inline Card makeCard(int suit, int rank) { return suit * 13 + rank - 1; }

std::string cardCode(Card c);                       // h7, sJ – fuer das Netzwerkprotokoll
std::optional<Card> parseCard(const std::string& s);
std::string cardName(Card c);                       // "Herz 7", "Pik Bube"
extern const char* const SUIT_NAME[4];
extern const char* const SUIT_SYMBOL[4];
extern const char SUIT_CODE[4];

struct Rules {
    int handSize = 5;
    bool jackOnJack = false;  // Bube darf auf Bube
};

// Darf die Karte auf 'top' gelegt werden? wish: gewuenschte Farbe oder -1,
// pending: Karten, die wegen offener Siebenen zu ziehen sind.
bool fits(Card c, Card top, int wish, int pending, const Rules& rules);

struct Move {
    enum Type { PLAY, DRAW, PASS } type = DRAW;
    Card card = NO_CARD;
    int wish = -1;  // nur beim Buben
};

// Was ein Spieler am Tisch sieht. Computergegner, Bedienung und Netzwerk
// arbeiten nur hiermit, die Hand des Gegners kommt darin nicht vor.
struct Table {
    std::vector<Card> hand;
    int oppCount = 0;
    Card top = NO_CARD;
    int discardCount = 0, stockCount = 0;
    int wish = -1, pending = 0;
    bool myTurn = false;
    bool drew = false;  // der Spieler am Zug hat schon gezogen
    int winner = -1;    // -1 offen, 0 ich, 1 Gegner

    bool over() const { return winner >= 0; }
    bool canPlay(Card c, const Rules& r) const { return fits(c, top, wish, pending, r); }
    bool canDraw() const { return pending > 0 || !drew; }
    bool canPass() const { return drew && pending == 0; }
};

class Game {
public:
    Rules rules;
    std::vector<Card> hands[2], stock, discard;  // oberste Karte jeweils hinten
    int turn = 0;
    int wish = -1, pending = 0;
    bool drew = false;
    int winner = -1;

    void deal(uint32_t seed, const Rules& rules, int starter);
    bool over() const { return winner >= 0; }
    Card top() const { return discard.empty() ? NO_CARD : discard.back(); }

    bool legal(const Move& m) const;
    bool play(const Move& m);  // false: Zug nicht erlaubt, nichts geaendert
    Table view(int seat) const;

private:
    std::mt19937 rng_;
    bool drawCard(int seat);  // false: es gibt keine Karte mehr zu ziehen
    bool anyPlayable(int seat) const;
};

}  // namespace maumau
