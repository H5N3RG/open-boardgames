#include "mill.hpp"

#include <algorithm>

namespace mill {

const int8_t MILLS[16][3] = {
    {0, 1, 2},    {3, 4, 5},    {6, 7, 8},    {9, 10, 11},  {12, 13, 14}, {15, 16, 17},
    {18, 19, 20}, {21, 22, 23}, {0, 9, 21},   {3, 10, 18},  {6, 11, 15},  {1, 4, 7},
    {16, 19, 22}, {8, 12, 17},  {5, 13, 20},  {2, 14, 23},
};

namespace {

// (Spalte, Reihe) jedes Punktes, beide 0-basiert
const int8_t XY[POINTS][2] = {
    {0, 6}, {3, 6}, {6, 6}, {1, 5}, {3, 5}, {5, 5}, {2, 4}, {3, 4}, {4, 4}, {0, 3}, {1, 3}, {2, 3},
    {4, 3}, {5, 3}, {6, 3}, {2, 2}, {3, 2}, {4, 2}, {1, 1}, {3, 1}, {5, 1}, {0, 0}, {3, 0}, {6, 0},
};

struct Tables {
    std::vector<int> adj[POINTS];
    int mills[POINTS][2];
    Tables() {
        int count[POINTS] = {};
        for (int m = 0; m < 16; m++) {
            for (int k = 0; k < 3; k++) mills[MILLS[m][k]][count[MILLS[m][k]]++] = m;
            // Nachbarn sind genau die aufeinanderfolgenden Punkte einer Linie
            for (int k = 0; k < 2; k++) {
                adj[MILLS[m][k]].push_back(MILLS[m][k + 1]);
                adj[MILLS[m][k + 1]].push_back(MILLS[m][k]);
            }
        }
    }
};
const Tables& tables() {
    static const Tables t;
    return t;
}

}  // namespace

const std::vector<int>& neighbours(int p) { return tables().adj[p]; }
const int* millsAt(int p) { return tables().mills[p]; }
int fileOf(int p) { return XY[p][0]; }
int rankOf(int p) { return XY[p][1]; }

std::string pointName(int p) { return {char('a' + XY[p][0]), char('1' + XY[p][1])}; }

int pointByName(const std::string& s) {
    if (s.size() != 2) return -1;
    for (int p = 0; p < POINTS; p++)
        if (s[0] == 'a' + XY[p][0] && s[1] == '1' + XY[p][1]) return p;
    return -1;
}

// ================================================================ Stellung

bool State::inMill(int p) const {
    int s = at[p];
    if (s == EMPTY) return false;
    for (int k = 0; k < 2; k++) {
        const int8_t* m = MILLS[millsAt(p)[k]];
        if (at[m[0]] == s && at[m[1]] == s && at[m[2]] == s) return true;
    }
    return false;
}

bool State::closesMill(int from, int to, int s) const {
    for (int k = 0; k < 2; k++) {
        const int8_t* m = MILLS[millsAt(to)[k]];
        bool all = true;
        for (int i = 0; i < 3; i++)
            if (m[i] != to && (m[i] == from || at[m[i]] != s)) all = false;
        if (all) return true;
    }
    return false;
}

void State::legal(const Rules& r, std::vector<Move>& out) const {
    out.clear();
    int opp = side ^ 1;
    // Steine des Gegners, die genommen werden duerfen: nicht aus einer Muehle,
    // es sei denn, alle stehen in Muehlen
    int8_t removable[POINTS];
    int nRemovable = 0;
    auto collect = [&] {
        if (nRemovable) return;
        for (int p = 0; p < POINTS; p++)
            if (at[p] == opp && !inMill(p)) removable[nRemovable++] = int8_t(p);
        if (!nRemovable)
            for (int p = 0; p < POINTS; p++)
                if (at[p] == opp) removable[nRemovable++] = int8_t(p);
    };
    auto add = [&](int from, int to) {
        if (closesMill(from, to, side)) {
            collect();
            for (int i = 0; i < nRemovable; i++) out.push_back({int8_t(from), int8_t(to), removable[i]});
            if (nRemovable) return;
        }
        out.push_back({int8_t(from), int8_t(to), -1});
    };
    if (placing()) {
        for (int p = 0; p < POINTS; p++)
            if (at[p] == EMPTY) add(-1, p);
    } else if (flying(r)) {
        for (int q = 0; q < POINTS; q++)
            if (at[q] == side)
                for (int p = 0; p < POINTS; p++)
                    if (at[p] == EMPTY) add(q, p);
    } else {
        for (int q = 0; q < POINTS; q++)
            if (at[q] == side)
                for (int p : neighbours(q))
                    if (at[p] == EMPTY) add(q, p);
    }
}

void State::apply(const Move& m) {
    if (m.from >= 0) {
        at[m.from] = EMPTY;
    } else {
        inHand[side]--;
        onBoard[side]++;
    }
    at[m.to] = side;
    if (m.remove >= 0) {
        at[m.remove] = EMPTY;
        onBoard[side ^ 1]--;
    }
    side ^= 1;
}

uint64_t State::key() const {
    uint64_t k = 0;
    for (int p = 0; p < POINTS; p++) k = k * 3 + uint64_t(at[p] + 1);
    k = k * 2 + uint64_t(side);
    k = k * 10 + uint64_t(inHand[0]);
    k = k * 10 + uint64_t(inHand[1]);
    return k;
}

std::string toText(const Move& m) {
    std::string s = m.from >= 0 ? pointName(m.from) + "-" + pointName(m.to) : pointName(m.to);
    if (m.remove >= 0) s += "x" + pointName(m.remove);
    return s;
}

// ================================================================ Partie

void Game::reset(const Rules& r) {
    rules = r;
    st = State{};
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
    if (!over()) st.legal(rules, v);
    return v;
}

bool Game::play(const Move& m) {
    auto moves_ = legal();
    if (std::find(moves_.begin(), moves_.end(), m) == moves_.end()) return false;
    history.push_back(st);
    quietHistory_.push_back(quiet_);
    moves.push_back(m);
    notation.push_back(toText(m));
    quiet_ = (m.from < 0 || m.remove >= 0) ? 0 : quiet_ + 1;
    st.apply(m);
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
    int s = st.side;
    auto win = [&](Reason why) { finish(s == SIDE_WHITE ? Result::BlackWins : Result::WhiteWins, why); };
    if (st.inHand[s] == 0 && st.onBoard[s] < 3) return win(Reason::TooFewStones);
    std::vector<Move> v;
    st.legal(rules, v);
    if (v.empty()) return win(Reason::Blocked);
    if (st.inHand[0] == 0 && st.inHand[1] == 0) {
        int same = 1;
        uint64_t k = st.key();
        for (const State& h : history)
            if (h.key() == k) same++;
        if (same >= 3) return finish(Result::Draw, Reason::Repetition);
        if (quiet_ >= 100) return finish(Result::Draw, Reason::NoProgress);
    }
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
        case Reason::TooFewStones: return "Weniger als drei Steine";
        case Reason::Blocked: return "Eingeschlossen";
        case Reason::Resignation: return "Aufgabe";
        case Reason::Repetition: return "Stellungswiederholung";
        case Reason::NoProgress: return "50 Züge ohne Mühle";
        case Reason::Agreement: return "Einigung";
        case Reason::Abandoned: return "Verbindung abgebrochen";
        default: return "";
    }
}

}  // namespace mill
