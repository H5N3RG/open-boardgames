#pragma once
// Dame (Deutsche Dame, 8x8): Brett, Zugregeln, Spielverlauf, Notation.
//
// Regeln: gespielt wird auf den dunklen Feldern (a1 ist dunkel), Weiss beginnt.
// Steine ziehen ein Feld diagonal vorwaerts und schlagen nur vorwaerts. Die Dame
// zieht und schlaegt diagonal beliebig weit und darf hinter dem geschlagenen
// Stein auf jedem freien Feld landen. Es herrscht Schlagzwang; eine Schlagfolge
// muss zu Ende gefuehrt werden, die laengste muss aber nicht gewaehlt werden.
// Geschlagene Steine bleiben bis zum Ende der Folge stehen und duerfen nicht
// zweimal uebersprungen werden. Erreicht ein Stein die letzte Reihe, wird er zur
// Dame und der Zug endet. Verloren hat, wer keinen Zug mehr hat.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace checkers {

enum Side : int { SIDE_WHITE = 0, SIDE_BLACK = 1 };  // (WHITE/BLACK sind raylib-Makros)
enum : int8_t { EMPTY = 0, MAN = 1, KING = 2 };      // Feldinhalt: positiv = Weiss, negativ = Schwarz

inline int typeOf(int p) { return p < 0 ? -p : p; }
inline int sideOf(int p) { return p < 0 ? SIDE_BLACK : SIDE_WHITE; }
inline int makePiece(int type, int side) { return side == SIDE_WHITE ? type : -type; }
inline int fileOf(int sq) { return sq & 7; }
inline int rankOf(int sq) { return sq >> 3; }  // 0 = 1. Reihe
inline int makeSquare(int file, int rank) { return rank * 8 + file; }
inline bool isDark(int sq) { return ((fileOf(sq) + rankOf(sq)) & 1) == 0; }
std::string squareName(int sq);
int squareByName(const std::string& s);  // -1 falls ungueltig

constexpr int MAX_PATH = 13;

// Ein vollstaendiger Zug: Startfeld, alle Landefelder und die dabei geschlagenen Steine.
struct Move {
    int8_t n = 0;  // Felder im Pfad (>= 2)
    int8_t path[MAX_PATH] = {};
    int8_t nCaptured = 0;
    int8_t captured[MAX_PATH - 1] = {};
    bool promotes = false;

    int from() const { return path[0]; }
    int to() const { return path[n - 1]; }
    bool isNull() const { return n < 2; }
    bool operator==(const Move& o) const;  // gleicher Pfad
};

struct State {
    std::array<int8_t, 64> at{};
    int8_t side = SIDE_WHITE;

    void setStart();
    void legal(std::vector<Move>& out) const;
    void apply(const Move& m);
    int count(int side, int type = 0) const;  // type 0 = alle Steine der Seite
    uint64_t key() const;
};

std::string toText(const Move& m);  // "c3-d4", Schlagen "c3xe5xg7"

enum class Result { Ongoing, WhiteWins, BlackWins, Draw };
enum class Reason { None, NoPieces, Blocked, Resignation, Repetition, NoProgress, Agreement, Abandoned };

class Game {
public:
    State st;
    std::vector<State> history;  // Stellungen vor jedem Zug
    std::vector<Move> moves;
    std::vector<std::string> notation;
    Result result = Result::Ongoing;
    Reason reason = Reason::None;

    void reset();
    std::vector<Move> legal() const;
    bool play(const Move& m);  // prueft Legalitaet
    bool undo();
    std::optional<Move> parse(const std::string& text) const;
    void finish(Result r, Reason why) { result = r; reason = why; }
    bool over() const { return result != Result::Ongoing; }

private:
    int quiet_ = 0;  // Halbzuege ohne Schlag und ohne Steinzug
    std::vector<int> quietHistory_;
    void updateStatus();
};

const char* resultText(Result r);
const char* reasonText(Reason r);

}  // namespace checkers
