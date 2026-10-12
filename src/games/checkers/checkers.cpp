#include "checkers.hpp"

#include <algorithm>

namespace checkers {

std::string squareName(int sq) { return {char('a' + fileOf(sq)), char('1' + rankOf(sq))}; }

int squareByName(const std::string& s) {
    if (s.size() != 2 || s[0] < 'a' || s[0] > 'h' || s[1] < '1' || s[1] > '8') return -1;
    return makeSquare(s[0] - 'a', s[1] - '1');
}

bool Move::operator==(const Move& o) const {
    return n == o.n && std::equal(path, path + n, o.path);
}

namespace {

// Richtungen: 0, 1 vorwaerts fuer Weiss, 2, 3 vorwaerts fuer Schwarz
const int DF[4] = {1, -1, 1, -1};
const int DR[4] = {1, 1, -1, -1};

bool onBoard(int f, int r) { return f >= 0 && f < 8 && r >= 0 && r < 8; }

// Erzeugt alle vollstaendigen Schlagfolgen eines Steins per Tiefensuche.
struct Jumper {
    const State& s;
    std::vector<Move>& out;
    int side, origin;
    Move cur;

    // Das Startfeld ist waehrend der Folge frei; geschlagene Steine stehen noch.
    int at(int sq) const { return sq == origin ? int(EMPTY) : s.at[sq]; }
    bool alreadyCaptured(int sq) const {
        return std::find(cur.captured, cur.captured + cur.nCaptured, sq) != cur.captured + cur.nCaptured;
    }

    void jumps(int sq, bool king) {
        bool any = false;
        int d0 = king ? 0 : (side == SIDE_WHITE ? 0 : 2), d1 = king ? 4 : d0 + 2;
        for (int d = d0; d < d1 && cur.n < MAX_PATH; d++) {
            int f = fileOf(sq) + DF[d], r = rankOf(sq) + DR[d];
            if (king)
                while (onBoard(f, r) && at(makeSquare(f, r)) == EMPTY) { f += DF[d]; r += DR[d]; }
            if (!onBoard(f, r)) continue;
            int mid = makeSquare(f, r);
            if (at(mid) == EMPTY || sideOf(at(mid)) == side || alreadyCaptured(mid)) continue;
            f += DF[d];
            r += DR[d];
            while (onBoard(f, r) && at(makeSquare(f, r)) == EMPTY) {
                any = true;
                cur.captured[cur.nCaptured++] = int8_t(mid);
                cur.path[cur.n++] = int8_t(makeSquare(f, r));
                if (!king && r == (side == SIDE_WHITE ? 7 : 0)) {  // Umwandlung beendet den Zug
                    cur.promotes = true;
                    out.push_back(cur);
                    cur.promotes = false;
                } else {
                    jumps(makeSquare(f, r), king);
                }
                cur.n--;
                cur.nCaptured--;
                if (!king) break;  // Steine landen direkt hinter dem geschlagenen Stein
                f += DF[d];
                r += DR[d];
            }
        }
        if (!any && cur.nCaptured > 0) out.push_back(cur);
    }
};

}  // namespace

// ================================================================ Stellung

void State::setStart() {
    at.fill(EMPTY);
    side = SIDE_WHITE;
    for (int sq = 0; sq < 64; sq++) {
        if (!isDark(sq)) continue;
        if (rankOf(sq) < 3) at[sq] = MAN;
        else if (rankOf(sq) > 4) at[sq] = -MAN;
    }
}

void State::legal(std::vector<Move>& out) const {
    out.clear();
    // Schlagzwang: gibt es Schlagzuege, sind nur sie erlaubt
    for (int sq = 0; sq < 64; sq++) {
        if (at[sq] == EMPTY || sideOf(at[sq]) != side) continue;
        Jumper j{*this, out, side, sq, Move{}};
        j.cur.path[0] = int8_t(sq);
        j.cur.n = 1;
        j.jumps(sq, typeOf(at[sq]) == KING);
    }
    if (!out.empty()) return;

    for (int sq = 0; sq < 64; sq++) {
        if (at[sq] == EMPTY || sideOf(at[sq]) != side) continue;
        bool king = typeOf(at[sq]) == KING;
        int d0 = king ? 0 : (side == SIDE_WHITE ? 0 : 2), d1 = king ? 4 : d0 + 2;
        for (int d = d0; d < d1; d++) {
            int f = fileOf(sq) + DF[d], r = rankOf(sq) + DR[d];
            while (onBoard(f, r) && at[makeSquare(f, r)] == EMPTY) {
                Move m;
                m.n = 2;
                m.path[0] = int8_t(sq);
                m.path[1] = int8_t(makeSquare(f, r));
                m.promotes = !king && r == (side == SIDE_WHITE ? 7 : 0);
                out.push_back(m);
                if (!king) break;
                f += DF[d];
                r += DR[d];
            }
        }
    }
}

void State::apply(const Move& m) {
    int piece = at[m.from()];
    at[m.from()] = EMPTY;
    for (int i = 0; i < m.nCaptured; i++) at[m.captured[i]] = EMPTY;
    at[m.to()] = int8_t(m.promotes ? makePiece(KING, side) : piece);
    side ^= 1;
}

int State::count(int s, int type) const {
    int n = 0;
    for (int sq = 0; sq < 64; sq++)
        if (at[sq] != EMPTY && sideOf(at[sq]) == s && (type == 0 || typeOf(at[sq]) == type)) n++;
    return n;
}

uint64_t State::key() const {
    uint64_t h = 1469598103934665603ull;  // FNV-1a
    for (int sq = 0; sq < 64; sq++) h = (h ^ uint64_t(at[sq] + 2)) * 1099511628211ull;
    return (h ^ uint64_t(side)) * 1099511628211ull;
}

std::string toText(const Move& m) {
    std::string s = squareName(m.path[0]);
    for (int i = 1; i < m.n; i++) s += (m.nCaptured ? "x" : "-") + squareName(m.path[i]);
    return s;
}

// ================================================================ Partie

void Game::reset() {
    st.setStart();
    history.clear();
    moves.clear();
    notation.clear();
    quietHistory_.clear();
    quiet_ = 0;
    result = Result::Ongoing;
    reason = Reason::None;
}

std::vector<Move> Game::legal() const {
    std::vector<Move> v;
    if (!over()) st.legal(v);
    return v;
}

bool Game::play(const Move& m) {
    auto all = legal();
    auto it = std::find(all.begin(), all.end(), m);
    if (it == all.end()) return false;
    Move full = *it;  // geschlagene Steine und Umwandlung aus dem Generator uebernehmen
    history.push_back(st);
    quietHistory_.push_back(quiet_);
    moves.push_back(full);
    notation.push_back(toText(full));
    quiet_ = (full.nCaptured || typeOf(st.at[full.from()]) == MAN) ? 0 : quiet_ + 1;
    st.apply(full);
    updateStatus();
    return true;
}

bool Game::undo() {
    if (history.empty()) return false;
    st = history.back();
    quiet_ = quietHistory_.back();
    history.pop_back();
    quietHistory_.pop_back();
    moves.pop_back();
    notation.pop_back();
    result = Result::Ongoing;
    reason = Reason::None;
    return true;
}

std::optional<Move> Game::parse(const std::string& text) const {
    for (const Move& m : legal())
        if (toText(m) == text) return m;
    return std::nullopt;
}

void Game::updateStatus() {
    std::vector<Move> v;
    st.legal(v);
    if (v.empty())
        return finish(st.side == SIDE_WHITE ? Result::BlackWins : Result::WhiteWins,
                      st.count(st.side) == 0 ? Reason::NoPieces : Reason::Blocked);
    int same = 1;
    uint64_t k = st.key();
    for (const State& h : history)
        if (h.key() == k) same++;
    if (same >= 3) return finish(Result::Draw, Reason::Repetition);
    if (quiet_ >= 80) return finish(Result::Draw, Reason::NoProgress);
}

const char* resultText(Result r) {
    switch (r) {
        case Result::WhiteWins: return "Weiß gewinnt";
        case Result::BlackWins: return "Schwarz gewinnt";
        case Result::Draw: return "Unentschieden";
        default: return "";
    }
}

const char* reasonText(Reason r) {
    switch (r) {
        case Reason::NoPieces: return "Alle Steine geschlagen";
        case Reason::Blocked: return "Eingeschlossen";
        case Reason::Resignation: return "Aufgabe";
        case Reason::Repetition: return "Stellungswiederholung";
        case Reason::NoProgress: return "40 Züge ohne Fortschritt";
        case Reason::Agreement: return "Einigung";
        case Reason::Abandoned: return "Verbindung abgebrochen";
        default: return "";
    }
}

}  // namespace checkers
