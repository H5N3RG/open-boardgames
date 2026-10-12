#include "ai.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <random>
#include <vector>

using namespace chess;

namespace ai {

const Level LEVELS[] = {
    {"Anfänger", 1, 300, 220},
    {"Leicht", 2, 500, 70},
    {"Mittel", 5, 1200, 12},
    {"Schwer", 10, 2500, 0},
    {"Meister", 64, 5000, 0},
};
const int LEVEL_COUNT = sizeof(LEVELS) / sizeof(LEVELS[0]);

namespace {

constexpr int INF = 1000000;
constexpr int MATE = 100000;
const int VALUE[7] = {0, 100, 320, 330, 500, 900, 0};
const int PHASE[7] = {0, 0, 1, 1, 2, 4, 0};

// Figurentabellen aus Sicht von Weiss, Index 0 = a8
const int PST[7][64] = {
    {},
    {0, 0, 0, 0, 0, 0, 0, 0, 50, 50, 50, 50, 50, 50, 50, 50, 10, 10, 20, 30, 30, 20, 10, 10,
     5, 5, 10, 25, 25, 10, 5, 5, 0, 0, 0, 20, 20, 0, 0, 0, 5, -5, -10, 0, 0, -10, -5, 5,
     5, 10, 10, -20, -20, 10, 10, 5, 0, 0, 0, 0, 0, 0, 0, 0},
    {-50, -40, -30, -30, -30, -30, -40, -50, -40, -20, 0, 0, 0, 0, -20, -40,
     -30, 0, 10, 15, 15, 10, 0, -30, -30, 5, 15, 20, 20, 15, 5, -30,
     -30, 0, 15, 20, 20, 15, 0, -30, -30, 5, 10, 15, 15, 10, 5, -30,
     -40, -20, 0, 5, 5, 0, -20, -40, -50, -40, -30, -30, -30, -30, -40, -50},
    {-20, -10, -10, -10, -10, -10, -10, -20, -10, 0, 0, 0, 0, 0, 0, -10,
     -10, 0, 5, 10, 10, 5, 0, -10, -10, 5, 5, 10, 10, 5, 5, -10,
     -10, 0, 10, 10, 10, 10, 0, -10, -10, 10, 10, 10, 10, 10, 10, -10,
     -10, 5, 0, 0, 0, 0, 5, -10, -20, -10, -10, -10, -10, -10, -10, -20},
    {0, 0, 0, 0, 0, 0, 0, 0, 5, 10, 10, 10, 10, 10, 10, 5, -5, 0, 0, 0, 0, 0, 0, -5,
     -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5,
     -5, 0, 0, 0, 0, 0, 0, -5, 0, 0, 0, 5, 5, 0, 0, 0},
    {-20, -10, -10, -5, -5, -10, -10, -20, -10, 0, 0, 0, 0, 0, 0, -10,
     -10, 0, 5, 5, 5, 5, 0, -10, -5, 0, 5, 5, 5, 5, 0, -5,
     0, 0, 5, 5, 5, 5, 0, -5, -10, 5, 5, 5, 5, 5, 0, -10,
     -10, 0, 5, 0, 0, 0, 0, -10, -20, -10, -10, -5, -5, -10, -10, -20},
    {-30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30,
     -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30,
     -20, -30, -30, -40, -40, -30, -30, -20, -10, -20, -20, -20, -20, -20, -20, -10,
     20, 20, 0, 0, 0, 0, 20, 20, 20, 30, 10, 0, 0, 10, 30, 20},
};
const int KING_END[64] = {
    -50, -40, -30, -20, -20, -30, -40, -50, -30, -20, -10, 0, 0, -10, -20, -30,
    -30, -10, 20, 30, 30, 20, -10, -30, -30, -10, 30, 40, 40, 30, -10, -30,
    -30, -10, 30, 40, 40, 30, -10, -30, -30, -10, 20, 30, 30, 20, -10, -30,
    -30, -30, 0, 0, 0, 0, -30, -30, -50, -30, -30, -30, -30, -30, -30, -50};

inline int pstIndex(int sq, int color) {
    return color == SIDE_WHITE ? (7 - rankOf(sq)) * 8 + fileOf(sq) : rankOf(sq) * 8 + fileOf(sq);
}

int evaluate(const Position& p) {
    int score = 0, phase = 0, kingMid = 0, kingEnd = 0, bishops[2] = {0, 0};
    for (int sq = 0; sq < 64; sq++) {
        int pc = p.board[sq];
        if (!pc) continue;
        int t = typeOf(pc), c = colorOf(pc), s = c == SIDE_WHITE ? 1 : -1, idx = pstIndex(sq, c);
        phase += PHASE[t];
        if (t == KING) {
            kingMid += s * PST[KING][idx];
            kingEnd += s * KING_END[idx];
        } else {
            score += s * (VALUE[t] + PST[t][idx]);
        }
        if (t == BISHOP) bishops[c]++;
    }
    phase = std::min(phase, 24);
    score += (kingMid * phase + kingEnd * (24 - phase)) / 24;
    if (bishops[SIDE_WHITE] >= 2) score += 30;
    if (bishops[SIDE_BLACK] >= 2) score -= 30;
    return p.side == SIDE_WHITE ? score : -score;
}

enum : uint8_t { EXACT = 0, LOWER = 1, UPPER = 2 };
struct TTEntry {
    uint64_t key = 0;
    int32_t score = 0;
    int8_t depth = -1;
    uint8_t flag = 0;
    Move move;
};

class Searcher {
public:
    Searcher(const Game& g, const std::atomic<bool>* stop) : pos_(g.pos), stop_(stop) {
        path_ = g.hashes;
        if (!path_.empty()) path_.pop_back();  // aktuelle Stellung wird in search() ergaenzt
        tt_.resize(1u << 19);
        std::memset(history_, 0, sizeof history_);
    }

    Move run(int maxDepth, int timeMs, int noise) {
        deadline_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeMs);
        std::vector<Move> root;
        pos_.legalMoves(root);
        if (root.empty()) return Move{};
        if (root.size() == 1) return root[0];

        std::mt19937 rng((unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
        std::vector<int> bonus(root.size(), 0);
        if (noise > 0)
            for (auto& b : bonus) b = int(rng() % (2 * noise + 1)) - noise;

        Move best = root[0];
        for (int depth = 1; depth <= maxDepth; depth++) {
            int alpha = -INF;
            Move iterBest = root[0];
            // bester Zug der letzten Iteration zuerst
            auto it = std::find(root.begin(), root.end(), best);
            if (it != root.end()) {
                std::iter_swap(root.begin(), it);
                std::swap(bonus[0], bonus[it - root.begin()]);
            }
            for (size_t i = 0; i < root.size(); i++) {
                Undo u;
                path_.push_back(pos_.hash);
                pos_.make(root[i], u);
                int floor = alpha - bonus[i];
                int sc = -negamax(depth - 1, -INF, -floor, 1);
                pos_.unmake(root[i], u);
                path_.pop_back();
                if (aborted_) break;
                sc += bonus[i];
                if (sc > alpha) {
                    alpha = sc;
                    iterBest = root[i];
                }
            }
            if (aborted_) break;
            best = iterBest;
            if (alpha > MATE - 1000) break;  // Matt gefunden
            if (std::chrono::steady_clock::now() > deadline_) break;
        }
        return best;
    }

private:
    Position pos_;
    const std::atomic<bool>* stop_;
    std::vector<uint64_t> path_;
    std::vector<TTEntry> tt_;
    std::chrono::steady_clock::time_point deadline_;
    long nodes_ = 0;
    bool aborted_ = false;
    Move killers_[128][2];
    int history_[64][64];

    bool checkAbort() {
        if ((++nodes_ & 2047) == 0) {
            if ((stop_ && stop_->load()) || std::chrono::steady_clock::now() > deadline_) aborted_ = true;
        }
        return aborted_;
    }

    bool repetition() const {
        int limit = pos_.halfmove;
        for (int i = (int)path_.size() - 2, n = 2; i >= 0 && n <= limit; i -= 2, n += 2)
            if (path_[i] == pos_.hash) return true;
        return false;
    }

    int score(const Move& m, const Move& ttMove, int ply) const {
        if (m == ttMove) return 10000000;
        if (m.flags & CAPTURE) {
            int victim = (m.flags & EN_PASSANT) ? PAWN : typeOf(pos_.board[m.to]);
            return 1000000 + VALUE[victim] * 10 - VALUE[typeOf(pos_.board[m.from])] / 10;
        }
        if (m.promo) return 900000 + VALUE[m.promo];
        if (ply < 128 && (m == killers_[ply][0] || m == killers_[ply][1])) return 800000;
        return history_[m.from][m.to];
    }

    static void pickNext(std::vector<Move>& mv, std::vector<int>& sc, size_t i) {
        size_t best = i;
        for (size_t j = i + 1; j < mv.size(); j++)
            if (sc[j] > sc[best]) best = j;
        std::swap(mv[i], mv[best]);
        std::swap(sc[i], sc[best]);
    }

    int quiesce(int alpha, int beta, int ply) {
        if (checkAbort()) return 0;
        int stand = evaluate(pos_);
        if (stand >= beta) return stand;
        if (stand > alpha) alpha = stand;
        if (ply > 100) return stand;
        std::vector<Move> mv;
        mv.reserve(32);
        pos_.generate(mv, true);
        std::vector<int> sc(mv.size());
        for (size_t i = 0; i < mv.size(); i++) sc[i] = score(mv[i], Move{}, ply);
        for (size_t i = 0; i < mv.size(); i++) {
            pickNext(mv, sc, i);
            Undo u;
            pos_.make(mv[i], u);
            if (pos_.attacked(pos_.kingSq[pos_.side ^ 1], pos_.side)) {
                pos_.unmake(mv[i], u);
                continue;
            }
            int s = -quiesce(-beta, -alpha, ply + 1);
            pos_.unmake(mv[i], u);
            if (aborted_) return 0;
            if (s >= beta) return s;
            if (s > alpha) alpha = s;
        }
        return alpha;
    }

    int negamax(int depth, int alpha, int beta, int ply) {
        if (checkAbort()) return 0;
        if (pos_.halfmove >= 100 || repetition()) return 0;
        bool inCheck = pos_.inCheck();
        if (inCheck) depth++;
        if (depth <= 0) return quiesce(alpha, beta, ply);

        TTEntry& e = tt_[pos_.hash & (tt_.size() - 1)];
        Move ttMove;
        if (e.key == pos_.hash) {
            ttMove = e.move;
            if (e.depth >= depth) {
                int s = e.score;
                if (s > MATE - 1000) s -= ply;
                if (s < -MATE + 1000) s += ply;
                if (e.flag == EXACT) return s;
                if (e.flag == LOWER && s >= beta) return s;
                if (e.flag == UPPER && s <= alpha) return s;
            }
        }

        std::vector<Move> mv;
        mv.reserve(48);
        pos_.generate(mv);
        std::vector<int> sc(mv.size());
        for (size_t i = 0; i < mv.size(); i++) sc[i] = score(mv[i], ttMove, ply);

        int origAlpha = alpha, best = -INF, legal = 0;
        Move bestMove;
        for (size_t i = 0; i < mv.size(); i++) {
            pickNext(mv, sc, i);
            const Move m = mv[i];
            Undo u;
            path_.push_back(pos_.hash);
            pos_.make(m, u);
            if (pos_.attacked(pos_.kingSq[pos_.side ^ 1], pos_.side)) {
                pos_.unmake(m, u);
                path_.pop_back();
                continue;
            }
            legal++;
            int s;
            if (legal == 1) {
                s = -negamax(depth - 1, -beta, -alpha, ply + 1);
            } else {
                // Principal Variation Search mit Nullfenster, spaete ruhige Zuege reduziert
                int r = (depth >= 3 && legal > 4 && !inCheck && !(m.flags & CAPTURE) && !m.promo) ? 1 : 0;
                s = -negamax(depth - 1 - r, -alpha - 1, -alpha, ply + 1);
                if (s > alpha && (r || s < beta)) s = -negamax(depth - 1, -beta, -alpha, ply + 1);
            }
            pos_.unmake(m, u);
            path_.pop_back();
            if (aborted_) return 0;
            if (s > best) {
                best = s;
                bestMove = m;
            }
            if (s > alpha) alpha = s;
            if (alpha >= beta) {
                if (!(m.flags & CAPTURE) && ply < 128) {
                    killers_[ply][1] = killers_[ply][0];
                    killers_[ply][0] = m;
                    history_[m.from][m.to] += depth * depth;
                }
                break;
            }
        }
        if (!legal) return inCheck ? -MATE + ply : 0;

        int stored = best;
        if (stored > MATE - 1000) stored += ply;
        if (stored < -MATE + 1000) stored -= ply;
        e.key = pos_.hash;
        e.score = stored;
        e.depth = int8_t(depth);
        e.flag = best <= origAlpha ? UPPER : best >= beta ? LOWER : EXACT;
        e.move = bestMove;
        return best;
    }
};

}  // namespace

Move search(Game game, int maxDepth, int timeMs, int noise, const std::atomic<bool>* stop) {
    Searcher s(game, stop);
    return s.run(maxDepth, timeMs, noise);
}

void Job::start(const Game& g, const Level& lv, int timeCapMs) {
    cancel();
    stop_ = false;
    done_ = false;
    active_ = true;
    int t = std::max(100, std::min(lv.timeMs, timeCapMs));
    thread_ = std::thread([this, g, lv, t]() {
        auto t0 = std::chrono::steady_clock::now();
        result_ = search(g, lv.maxDepth, t, lv.noise, &stop_);
        // kurze Mindest-Bedenkzeit, damit Zuege nicht "aufploppen"
        while (!stop_ && std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(350))
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        done_ = true;
    });
}

Move Job::take() {
    if (thread_.joinable()) thread_.join();
    active_ = false;
    return result_;
}

void Job::cancel() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    active_ = false;
}

}  // namespace ai
