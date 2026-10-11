#pragma once
// Schachregeln: Brettdarstellung, Zuggenerator, Spielverlauf, Notation.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace chess {

enum PieceType : int { EMPTY = 0, PAWN = 1, KNIGHT, BISHOP, ROOK, QUEEN, KING };
enum Side : int { SIDE_WHITE = 0, SIDE_BLACK = 1 };

// Feldinhalt: positiv = Weiss, negativ = Schwarz, 0 = leer
inline int typeOf(int p) { return p < 0 ? -p : p; }
inline int colorOf(int p) { return p < 0 ? SIDE_BLACK : SIDE_WHITE; }
inline int makePiece(int type, int color) { return color == SIDE_WHITE ? type : -type; }
inline int fileOf(int sq) { return sq & 7; }
inline int rankOf(int sq) { return sq >> 3; }  // 0 = 1. Reihe
inline int makeSquare(int file, int rank) { return rank * 8 + file; }
std::string squareName(int sq);

enum MoveFlag : uint8_t { CAPTURE = 1, EN_PASSANT = 2, CASTLE = 4, DOUBLE_PUSH = 8 };

struct Move {
    uint8_t from = 0, to = 0;
    int8_t promo = 0;  // Figurentyp bei Umwandlung
    uint8_t flags = 0;
    bool operator==(const Move& o) const { return from == o.from && to == o.to && promo == o.promo; }
    bool isNull() const { return from == to; }
};

struct Undo {
    int8_t captured;
    uint8_t castling;
    int8_t ep;
    int halfmove;
    uint64_t hash;
};

enum CastleRight : uint8_t { WK = 1, WQ = 2, BK = 4, BQ = 8 };

class Position {
public:
    std::array<int8_t, 64> board{};
    int side = SIDE_WHITE;
    uint8_t castling = 0;
    int ep = -1;  // En-passant-Zielfeld
    int halfmove = 0;
    int fullmove = 1;
    int kingSq[2] = {4, 60};
    uint64_t hash = 0;

    void setStart();
    bool setFen(const std::string& fen);
    std::string fen() const;

    void generate(std::vector<Move>& out, bool capturesOnly = false) const;  // pseudolegal
    void legalMoves(std::vector<Move>& out);
    bool attacked(int sq, int byColor) const;
    bool inCheck() const { return attacked(kingSq[side], side ^ 1); }
    void make(const Move& m, Undo& u);
    void unmake(const Move& m, const Undo& u);
    uint64_t computeHash() const;
    bool insufficientMaterial() const;
};

std::string toUci(const Move& m);

enum class Result { Ongoing, WhiteWins, BlackWins, Draw };
enum class Reason { None, Checkmate, Stalemate, Resignation, Timeout, Repetition, FiftyMoves,
                    Material, Agreement, Abandoned };

class Game {
public:
    Position pos;
    std::vector<Move> moves;
    std::vector<std::string> san;
    std::vector<Undo> undos;
    std::vector<uint64_t> hashes;  // Hash jeder Stellung inkl. Start
    Result result = Result::Ongoing;
    Reason reason = Reason::None;

    void reset();
    std::vector<Move> legal();
    bool play(Move m);  // prueft Legalitaet, ergaenzt Flags
    bool undo();
    std::optional<Move> parseUci(const std::string& s);
    std::string makeSan(const Move& m);  // vor dem Ausfuehren aufrufen
    void finish(Result r, Reason why) { result = r; reason = why; }
    bool over() const { return result != Result::Ongoing; }
    std::string pgn(const std::string& white, const std::string& black) const;
    // geschlagene Figuren einer Farbe (Typen)
    std::vector<int> capturedOf(int color) const;
    int materialBalance() const;  // aus Sicht von Weiss

private:
    void updateStatus();
};

const char* resultText(Result r);
const char* reasonText(Reason r);

}  // namespace chess
