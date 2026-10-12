#include "chess.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <sstream>

namespace chess {

// ---------------------------------------------------------------- Zobrist

namespace {
struct Zobrist {
    uint64_t piece[13][64];
    uint64_t side;
    uint64_t castle[16];
    uint64_t epFile[8];
    Zobrist() {
        uint64_t s = 0x9E3779B97F4A7C15ULL;
        auto next = [&s]() {
            uint64_t z = (s += 0x9E3779B97F4A7C15ULL);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        };
        for (auto& p : piece)
            for (auto& v : p) v = next();
        side = next();
        for (auto& v : castle) v = next();
        for (auto& v : epFile) v = next();
    }
};
const Zobrist Z;

inline uint64_t zp(int p, int sq) { return Z.piece[p + 6][sq]; }

// Rochaderechte, die beim Beruehren eines Feldes erhalten bleiben
uint8_t castleMask(int sq) {
    switch (sq) {
        case 0: return uint8_t(~WQ);
        case 7: return uint8_t(~WK);
        case 4: return uint8_t(~(WK | WQ));
        case 56: return uint8_t(~BQ);
        case 63: return uint8_t(~BK);
        case 60: return uint8_t(~(BK | BQ));
        default: return 0xFF;
    }
}

const int KNIGHT_D[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
const int KING_D[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
const int BISHOP_D[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
const int ROOK_D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

inline bool onBoard(int f, int r) { return f >= 0 && f < 8 && r >= 0 && r < 8; }
}  // namespace

std::string squareName(int sq) {
    std::string s;
    s += char('a' + fileOf(sq));
    s += char('1' + rankOf(sq));
    return s;
}

std::string toUci(const Move& m) {
    std::string s = squareName(m.from) + squareName(m.to);
    if (m.promo) s += " pnbrqk"[m.promo];
    return s;
}

// ---------------------------------------------------------------- Position

void Position::setStart() { setFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"); }

bool Position::setFen(const std::string& fen) {
    std::istringstream in(fen);
    std::string placement, stm, cast, eps;
    int hm = 0, fm = 1;
    in >> placement >> stm >> cast >> eps;
    if (!(in >> hm)) hm = 0;
    if (!(in >> fm)) fm = 1;
    board.fill(0);
    int f = 0, r = 7;
    for (char c : placement) {
        if (c == '/') { r--; f = 0; continue; }
        if (c >= '1' && c <= '8') { f += c - '0'; continue; }
        const char* types = " pnbrqk";
        const char* t = std::strchr(types, std::tolower(c));
        if (!t || f > 7 || r < 0) return false;
        int type = int(t - types);
        board[makeSquare(f, r)] = int8_t(makePiece(type, std::isupper(c) ? SIDE_WHITE : SIDE_BLACK));
        if (type == KING) kingSq[std::isupper(c) ? SIDE_WHITE : SIDE_BLACK] = makeSquare(f, r);
        f++;
    }
    side = stm == "b" ? SIDE_BLACK : SIDE_WHITE;
    castling = 0;
    for (char c : cast) {
        if (c == 'K') castling |= WK;
        if (c == 'Q') castling |= WQ;
        if (c == 'k') castling |= BK;
        if (c == 'q') castling |= BQ;
    }
    ep = (eps.size() == 2) ? makeSquare(eps[0] - 'a', eps[1] - '1') : -1;
    halfmove = hm;
    fullmove = fm;
    hash = computeHash();
    return true;
}

std::string Position::fen() const {
    std::string s;
    for (int r = 7; r >= 0; r--) {
        int empty = 0;
        for (int f = 0; f < 8; f++) {
            int p = board[makeSquare(f, r)];
            if (!p) { empty++; continue; }
            if (empty) { s += char('0' + empty); empty = 0; }
            char c = " pnbrqk"[typeOf(p)];
            s += colorOf(p) == SIDE_WHITE ? char(std::toupper(c)) : c;
        }
        if (empty) s += char('0' + empty);
        if (r) s += '/';
    }
    s += side == SIDE_WHITE ? " w " : " b ";
    std::string c;
    if (castling & WK) c += 'K';
    if (castling & WQ) c += 'Q';
    if (castling & BK) c += 'k';
    if (castling & BQ) c += 'q';
    s += c.empty() ? "-" : c;
    s += " " + (ep >= 0 ? squareName(ep) : std::string("-"));
    s += " " + std::to_string(halfmove) + " " + std::to_string(fullmove);
    return s;
}

uint64_t Position::computeHash() const {
    uint64_t h = 0;
    for (int sq = 0; sq < 64; sq++)
        if (board[sq]) h ^= zp(board[sq], sq);
    if (side == SIDE_BLACK) h ^= Z.side;
    h ^= Z.castle[castling];
    if (ep >= 0) h ^= Z.epFile[fileOf(ep)];
    return h;
}

bool Position::attacked(int sq, int by) const {
    int f = fileOf(sq), r = rankOf(sq);
    // Bauern
    int pr = by == SIDE_WHITE ? r - 1 : r + 1;
    int pawn = makePiece(PAWN, by);
    for (int df : {-1, 1})
        if (onBoard(f + df, pr) && board[makeSquare(f + df, pr)] == pawn) return true;
    int knight = makePiece(KNIGHT, by), king = makePiece(KING, by);
    for (auto& d : KNIGHT_D)
        if (onBoard(f + d[0], r + d[1]) && board[makeSquare(f + d[0], r + d[1])] == knight) return true;
    for (auto& d : KING_D)
        if (onBoard(f + d[0], r + d[1]) && board[makeSquare(f + d[0], r + d[1])] == king) return true;
    int bishop = makePiece(BISHOP, by), rook = makePiece(ROOK, by), queen = makePiece(QUEEN, by);
    for (auto& d : BISHOP_D) {
        int x = f + d[0], y = r + d[1];
        while (onBoard(x, y)) {
            int p = board[makeSquare(x, y)];
            if (p) {
                if (p == bishop || p == queen) return true;
                break;
            }
            x += d[0]; y += d[1];
        }
    }
    for (auto& d : ROOK_D) {
        int x = f + d[0], y = r + d[1];
        while (onBoard(x, y)) {
            int p = board[makeSquare(x, y)];
            if (p) {
                if (p == rook || p == queen) return true;
                break;
            }
            x += d[0]; y += d[1];
        }
    }
    return false;
}

void Position::generate(std::vector<Move>& out, bool capturesOnly) const {
    const int us = side, them = side ^ 1;
    auto add = [&](int from, int to, uint8_t flags, int promo = 0) {
        Move m;
        m.from = uint8_t(from); m.to = uint8_t(to); m.flags = flags; m.promo = int8_t(promo);
        out.push_back(m);
    };
    for (int sq = 0; sq < 64; sq++) {
        int p = board[sq];
        if (!p || colorOf(p) != us) continue;
        int f = fileOf(sq), r = rankOf(sq);
        switch (typeOf(p)) {
            case PAWN: {
                int dir = us == SIDE_WHITE ? 1 : -1;
                int startRank = us == SIDE_WHITE ? 1 : 6, lastRank = us == SIDE_WHITE ? 7 : 0;
                int r1 = r + dir;
                if (onBoard(f, r1) && !board[makeSquare(f, r1)]) {
                    int to = makeSquare(f, r1);
                    if (r1 == lastRank) {
                        for (int pr : {QUEEN, ROOK, BISHOP, KNIGHT}) add(sq, to, 0, pr);
                    } else if (!capturesOnly) {
                        add(sq, to, 0);
                        int to2 = makeSquare(f, r + 2 * dir);
                        if (r == startRank && !board[to2]) add(sq, to2, DOUBLE_PUSH);
                    }
                }
                for (int df : {-1, 1}) {
                    if (!onBoard(f + df, r1)) continue;
                    int to = makeSquare(f + df, r1);
                    int t = board[to];
                    if (t && colorOf(t) == them) {
                        if (r1 == lastRank)
                            for (int pr : {QUEEN, ROOK, BISHOP, KNIGHT}) add(sq, to, CAPTURE, pr);
                        else
                            add(sq, to, CAPTURE);
                    } else if (to == ep) {
                        add(sq, to, CAPTURE | EN_PASSANT);
                    }
                }
                break;
            }
            case KNIGHT:
            case KING: {
                auto& D = typeOf(p) == KNIGHT ? KNIGHT_D : KING_D;
                for (auto& d : D) {
                    int x = f + d[0], y = r + d[1];
                    if (!onBoard(x, y)) continue;
                    int to = makeSquare(x, y), t = board[to];
                    if (!t) {
                        if (!capturesOnly) add(sq, to, 0);
                    } else if (colorOf(t) == them) {
                        add(sq, to, CAPTURE);
                    }
                }
                if (typeOf(p) == KING && !capturesOnly) {
                    int home = us == SIDE_WHITE ? 4 : 60;
                    if (sq == home && !attacked(sq, them)) {
                        uint8_t kRight = us == SIDE_WHITE ? WK : BK, qRight = us == SIDE_WHITE ? WQ : BQ;
                        if ((castling & kRight) && !board[home + 1] && !board[home + 2] &&
                            board[home + 3] == makePiece(ROOK, us) &&
                            !attacked(home + 1, them) && !attacked(home + 2, them))
                            add(sq, home + 2, CASTLE);
                        if ((castling & qRight) && !board[home - 1] && !board[home - 2] && !board[home - 3] &&
                            board[home - 4] == makePiece(ROOK, us) &&
                            !attacked(home - 1, them) && !attacked(home - 2, them))
                            add(sq, home - 2, CASTLE);
                    }
                }
                break;
            }
            default: {
                int t = typeOf(p);
                auto slide = [&](const int (*D)[2], int n) {
                    for (int i = 0; i < n; i++) {
                        int x = f + D[i][0], y = r + D[i][1];
                        while (onBoard(x, y)) {
                            int to = makeSquare(x, y), q = board[to];
                            if (!q) {
                                if (!capturesOnly) add(sq, to, 0);
                            } else {
                                if (colorOf(q) == them) add(sq, to, CAPTURE);
                                break;
                            }
                            x += D[i][0]; y += D[i][1];
                        }
                    }
                };
                if (t == BISHOP || t == QUEEN) slide(BISHOP_D, 4);
                if (t == ROOK || t == QUEEN) slide(ROOK_D, 4);
            }
        }
    }
}

void Position::make(const Move& m, Undo& u) {
    const int us = side;
    u.captured = board[m.to];
    u.castling = castling;
    u.ep = int8_t(ep);
    u.halfmove = halfmove;
    u.hash = hash;

    int p = board[m.from];
    hash ^= Z.side ^ Z.castle[castling];
    if (ep >= 0) hash ^= Z.epFile[fileOf(ep)];

    if (m.flags & EN_PASSANT) {
        int capSq = m.to + (us == SIDE_WHITE ? -8 : 8);
        u.captured = board[capSq];
        hash ^= zp(board[capSq], capSq);
        board[capSq] = 0;
    } else if (board[m.to]) {
        hash ^= zp(board[m.to], m.to);
    }
    hash ^= zp(p, m.from);
    board[m.from] = 0;
    int np = m.promo ? makePiece(m.promo, us) : p;
    board[m.to] = int8_t(np);
    hash ^= zp(np, m.to);

    if (m.flags & CASTLE) {
        int rf, rt;
        if (m.to > m.from) { rf = m.from + 3; rt = m.from + 1; }
        else { rf = m.from - 4; rt = m.from - 1; }
        int rook = board[rf];
        hash ^= zp(rook, rf) ^ zp(rook, rt);
        board[rt] = int8_t(rook);
        board[rf] = 0;
    }
    if (typeOf(p) == KING) kingSq[us] = m.to;

    castling &= castleMask(m.from) & castleMask(m.to);
    ep = (m.flags & DOUBLE_PUSH) ? (m.from + m.to) / 2 : -1;
    halfmove = (typeOf(p) == PAWN || u.captured) ? 0 : halfmove + 1;
    if (us == SIDE_BLACK) fullmove++;
    side ^= 1;
    hash ^= Z.castle[castling];
    if (ep >= 0) hash ^= Z.epFile[fileOf(ep)];
}

void Position::unmake(const Move& m, const Undo& u) {
    side ^= 1;
    const int us = side;
    if (us == SIDE_BLACK) fullmove--;
    int p = board[m.to];
    if (m.promo) p = makePiece(PAWN, us);
    board[m.from] = int8_t(p);
    if (m.flags & EN_PASSANT) {
        board[m.to] = 0;
        board[m.to + (us == SIDE_WHITE ? -8 : 8)] = u.captured;
    } else {
        board[m.to] = u.captured;
    }
    if (m.flags & CASTLE) {
        int rf, rt;
        if (m.to > m.from) { rf = m.from + 3; rt = m.from + 1; }
        else { rf = m.from - 4; rt = m.from - 1; }
        board[rf] = board[rt];
        board[rt] = 0;
    }
    if (typeOf(p) == KING) kingSq[us] = m.from;
    castling = u.castling;
    ep = u.ep;
    halfmove = u.halfmove;
    hash = u.hash;
}

void Position::legalMoves(std::vector<Move>& out) {
    std::vector<Move> pseudo;
    pseudo.reserve(64);
    generate(pseudo);
    out.clear();
    for (const Move& m : pseudo) {
        Undo u;
        make(m, u);
        if (!attacked(kingSq[side ^ 1], side)) out.push_back(m);
        unmake(m, u);
    }
}

bool Position::insufficientMaterial() const {
    int minors[2] = {0, 0};
    int bishopColor[2] = {-1, -1};
    bool mixedBishops = false;
    for (int sq = 0; sq < 64; sq++) {
        int p = board[sq];
        if (!p) continue;
        int t = typeOf(p), c = colorOf(p);
        if (t == PAWN || t == ROOK || t == QUEEN) return false;
        if (t == KNIGHT || t == BISHOP) {
            minors[c]++;
            if (t == BISHOP) {
                int sc = (fileOf(sq) + rankOf(sq)) & 1;
                for (int k = 0; k < 2; k++)
                    if (bishopColor[k] >= 0 && bishopColor[k] != sc) mixedBishops = true;
                bishopColor[c] = sc;
            }
        }
    }
    if (minors[0] + minors[1] <= 1) return true;
    // je ein Laeufer auf gleichfarbigen Feldern
    if (minors[0] == 1 && minors[1] == 1 && bishopColor[0] >= 0 && bishopColor[1] >= 0 && !mixedBishops)
        return true;
    return false;
}

// ---------------------------------------------------------------- Game

void Game::reset() {
    pos.setStart();
    moves.clear();
    san.clear();
    undos.clear();
    hashes.assign(1, pos.hash);
    result = Result::Ongoing;
    reason = Reason::None;
}

std::vector<Move> Game::legal() {
    std::vector<Move> v;
    pos.legalMoves(v);
    return v;
}

std::string Game::makeSan(const Move& m) {
    if (m.flags & CASTLE) {
        std::string s = m.to > m.from ? "O-O" : "O-O-O";
        Undo u;
        pos.make(m, u);
        std::vector<Move> reply;
        pos.legalMoves(reply);
        if (pos.inCheck()) s += reply.empty() ? "#" : "+";
        pos.unmake(m, u);
        return s;
    }
    int p = pos.board[m.from], t = typeOf(p);
    std::string s;
    if (t == PAWN) {
        if (m.flags & CAPTURE) s += char('a' + fileOf(m.from));
    } else {
        s += " PNBRQK"[t];
        std::vector<Move> all = legal();
        bool ambiguous = false, sameFile = false, sameRank = false;
        for (const Move& o : all) {
            if (o.to != m.to || o.from == m.from || typeOf(pos.board[o.from]) != t) continue;
            ambiguous = true;
            if (fileOf(o.from) == fileOf(m.from)) sameFile = true;
            if (rankOf(o.from) == rankOf(m.from)) sameRank = true;
        }
        if (ambiguous) {
            if (!sameFile) s += char('a' + fileOf(m.from));
            else if (!sameRank) s += char('1' + rankOf(m.from));
            else s += squareName(m.from);
        }
    }
    if (m.flags & CAPTURE) s += 'x';
    s += squareName(m.to);
    if (m.promo) { s += '='; s += " PNBRQK"[m.promo]; }
    Undo u;
    pos.make(m, u);
    std::vector<Move> reply;
    pos.legalMoves(reply);
    if (pos.inCheck()) s += reply.empty() ? "#" : "+";
    pos.unmake(m, u);
    return s;
}

bool Game::play(Move m) {
    if (over()) return false;
    for (const Move& l : legal()) {
        if (l == m) {
            std::string s = makeSan(l);
            Undo u;
            pos.make(l, u);
            moves.push_back(l);
            undos.push_back(u);
            san.push_back(s);
            hashes.push_back(pos.hash);
            updateStatus();
            return true;
        }
    }
    return false;
}

bool Game::undo() {
    if (moves.empty()) return false;
    pos.unmake(moves.back(), undos.back());
    moves.pop_back();
    undos.pop_back();
    san.pop_back();
    hashes.pop_back();
    result = Result::Ongoing;
    reason = Reason::None;
    return true;
}

std::optional<Move> Game::parseUci(const std::string& s) {
    if (s.size() < 4) return std::nullopt;
    for (const Move& m : legal())
        if (toUci(m) == s) return m;
    return std::nullopt;
}

void Game::updateStatus() {
    std::vector<Move> l = legal();
    if (l.empty()) {
        if (pos.inCheck())
            finish(pos.side == SIDE_WHITE ? Result::BlackWins : Result::WhiteWins, Reason::Checkmate);
        else
            finish(Result::Draw, Reason::Stalemate);
        return;
    }
    if (pos.halfmove >= 100) { finish(Result::Draw, Reason::FiftyMoves); return; }
    if (pos.insufficientMaterial()) { finish(Result::Draw, Reason::Material); return; }
    int reps = (int)std::count(hashes.begin(), hashes.end(), pos.hash);
    if (reps >= 3) finish(Result::Draw, Reason::Repetition);
}

std::vector<int> Game::capturedOf(int color) const {
    int count[7] = {0, 8, 2, 2, 2, 1, 1};
    for (int sq = 0; sq < 64; sq++) {
        int p = pos.board[sq];
        if (p && colorOf(p) == color) count[typeOf(p)]--;
    }
    std::vector<int> out;
    for (int t : {QUEEN, ROOK, BISHOP, KNIGHT, PAWN})
        for (int i = 0; i < count[t]; i++) out.push_back(t);
    return out;  // bei Umwandlungen koennen Zaehler negativ werden -> ignoriert
}

int Game::materialBalance() const {
    static const int val[7] = {0, 1, 3, 3, 5, 9, 0};
    int s = 0;
    for (int sq = 0; sq < 64; sq++) {
        int p = pos.board[sq];
        if (p) s += colorOf(p) == SIDE_WHITE ? val[typeOf(p)] : -val[typeOf(p)];
    }
    return s;
}

std::string Game::pgn(const std::string& white, const std::string& black) const {
    std::time_t now = std::time(nullptr);
    char date[16];
    std::strftime(date, sizeof date, "%Y.%m.%d", std::localtime(&now));
    const char* res = result == Result::WhiteWins ? "1-0" : result == Result::BlackWins ? "0-1"
                    : result == Result::Draw ? "1/2-1/2" : "*";
    std::ostringstream o;
    o << "[Event \"3D Schach\"]\n[Site \"chess3d\"]\n[Date \"" << date << "\"]\n[Round \"-\"]\n"
      << "[White \"" << white << "\"]\n[Black \"" << black << "\"]\n[Result \"" << res << "\"]\n\n";
    int col = 0;
    for (size_t i = 0; i < san.size(); i++) {
        std::string tok;
        if (i % 2 == 0) tok = std::to_string(i / 2 + 1) + ". ";
        tok += san[i] + " ";
        if (col + tok.size() > 78) { o << "\n"; col = 0; }
        o << tok;
        col += (int)tok.size();
    }
    o << res << "\n";
    return o.str();
}

const char* resultText(Result r) {
    switch (r) {
        case Result::WhiteWins: return "Weiß gewinnt";
        case Result::BlackWins: return "Schwarz gewinnt";
        case Result::Draw: return "Remis";
        default: return "";
    }
}

const char* reasonText(Reason r) {
    switch (r) {
        case Reason::Checkmate: return "Schachmatt";
        case Reason::Stalemate: return "Patt";
        case Reason::Resignation: return "Aufgabe";
        case Reason::Timeout: return "Zeitüberschreitung";
        case Reason::Repetition: return "Dreifache Stellungswiederholung";
        case Reason::FiftyMoves: return "50-Züge-Regel";
        case Reason::Material: return "Ungenügendes Material";
        case Reason::Agreement: return "Remis vereinbart";
        case Reason::Abandoned: return "Verbindung abgebrochen";
        default: return "";
    }
}

}  // namespace chess
