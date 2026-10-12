#pragma once
// Muehle (Nine Men's Morris): Brett, Zugregeln, Spielverlauf, Notation.
//
// 24 Punkte auf drei Ringen. Koordinaten wie ueblich a1..g7 auf einem
// 7x7-Raster; Punktindex 0 = a7 (oben links), zeilenweise bis 23 = g1.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mill {

constexpr int POINTS = 24;
constexpr int STONES = 9;
enum Side : int { SIDE_WHITE = 0, SIDE_BLACK = 1 };  // (WHITE/BLACK sind raylib-Makros)
constexpr int8_t EMPTY = -1;

extern const int8_t MILLS[16][3];       // die 16 Muehlen (je drei Punkte in Linie)
const std::vector<int>& neighbours(int p);
const int* millsAt(int p);              // Indizes der beiden Muehlen durch p
int fileOf(int p);                      // 0..6 = a..g
int rankOf(int p);                      // 0..6 = 1..7
std::string pointName(int p);
int pointByName(const std::string& s);  // -1 falls ungueltig

// Ein vollstaendiger Zug: setzen (from < 0) oder ziehen/springen, und falls
// dadurch eine Muehle schliesst, der zu nehmende Stein.
struct Move {
    int8_t from = -1, to = -1, remove = -1;
    bool operator==(const Move& o) const { return from == o.from && to == o.to && remove == o.remove; }
    bool isNull() const { return to < 0; }
};

struct Rules {
    bool flying = true;  // mit nur noch drei Steinen darf gesprungen werden
};

struct State {
    std::array<int8_t, POINTS> at;  // EMPTY oder Side
    int8_t side = SIDE_WHITE;
    int8_t inHand[2] = {STONES, STONES};
    int8_t onBoard[2] = {0, 0};

    State() { at.fill(EMPTY); }
    bool placing() const { return inHand[side] > 0; }
    bool flying(const Rules& r) const { return r.flying && inHand[side] == 0 && onBoard[side] == 3; }
    bool inMill(int p) const;                           // Stein auf p steht in einer geschlossenen Muehle
    bool closesMill(int from, int to, int s) const;     // Stein von s kaeme nach to (aus from oder der Hand)
    void legal(const Rules& r, std::vector<Move>& out) const;
    void apply(const Move& m);
    uint64_t key() const;
};

std::string toText(const Move& m);  // "d2", "d2-d3", mit Schlag "d2-d3xa1"

enum class Result { Ongoing, WhiteWins, BlackWins, Draw };
enum class Reason { None, TooFewStones, Blocked, Resignation, Repetition, NoProgress, Agreement, Abandoned };

class Game {
public:
    Rules rules;
    State st;
    std::vector<State> history;  // Stellungen vor jedem Zug
    std::vector<Move> moves;
    std::vector<std::string> notation;
    Result result = Result::Ongoing;
    Reason reason = Reason::None;

    void reset(const Rules& r = Rules{});
    std::vector<Move> legal() const;
    bool play(const Move& m);  // prueft Legalitaet
    bool undo();
    std::optional<Move> parse(const std::string& text) const;
    void finish(Result r, Reason why) { result = r; reason = why; }
    bool over() const { return result != Result::Ongoing; }

private:
    int quiet_ = 0;  // Halbzuege der Zugphase ohne geschlossene Muehle
    std::vector<int> quietHistory_;
    void updateStatus();
};

const char* resultText(Result r);
const char* reasonText(Reason r);

}  // namespace mill
