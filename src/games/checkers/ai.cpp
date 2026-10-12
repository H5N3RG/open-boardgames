#include "ai.hpp"

#include <algorithm>
#include <chrono>
#include <random>
#include <vector>

namespace checkers {

const Level LEVELS[] = {
    {"Anfänger", 1, 100, 140}, {"Leicht", 2, 200, 60}, {"Mittel", 5, 600, 15},
    {"Stark", 9, 1500, 0},     {"Meister", 16, 3500, 0},
};
const int LEVEL_COUNT = sizeof(LEVELS) / sizeof(LEVELS[0]);

namespace {

constexpr int WIN = 100000;
constexpr int INF = 1000000;
constexpr int MAX_PLY = 48;

struct Searcher {
    const std::atomic<bool>* stop = nullptr;
    std::chrono::steady_clock::time_point deadline;
    long nodes = 0;
    bool aborted = false;

    bool timeUp() {
        if (aborted) return true;
        if ((++nodes & 1023) == 0 &&
            ((stop && stop->load()) || std::chrono::steady_clock::now() > deadline))
            aborted = true;
        return aborted;
    }

    // Bewertung aus Sicht der Seite am Zug
    static int evaluate(const State& s) {
        int score[2] = {0, 0};
        for (int sq = 0; sq < 64; sq++) {
            int p = s.at[sq];
            if (p == EMPTY) continue;
            int side = sideOf(p), f = fileOf(sq);
            int advance = side == SIDE_WHITE ? rankOf(sq) : 7 - rankOf(sq);
            int v;
            if (typeOf(p) == KING) {
                v = 330;
            } else {
                v = 100 + 5 * advance;
                if (advance == 0) v += 10;  // Grundreihe halten erschwert gegnerische Damen
            }
            if (f >= 2 && f <= 5) v += 4;   // Zentrum
            score[side] += v;
        }
        return score[s.side] - score[s.side ^ 1];
    }

    int negamax(const State& s, int depth, int ply, int alpha, int beta) {
        if (timeUp()) return 0;
        std::vector<Move> moves;
        s.legal(moves);
        if (moves.empty()) return -WIN + ply;
        // Schlagfolgen sind erzwungen: nicht mitten im Abtausch bewerten
        if (depth <= 0 && (moves[0].nCaptured == 0 || ply >= MAX_PLY)) return evaluate(s);
        std::stable_sort(moves.begin(), moves.end(),
                         [](const Move& a, const Move& b) { return a.nCaptured > b.nCaptured; });
        int best = -INF;
        for (const Move& m : moves) {
            State n = s;
            n.apply(m);
            int v = -negamax(n, depth - 1, ply + 1, -beta, -alpha);
            if (aborted) return 0;
            best = std::max(best, v);
            alpha = std::max(alpha, v);
            if (alpha >= beta) break;
        }
        return best;
    }
};

}  // namespace

Move search(const State& st, int maxDepth, int timeMs, int noise, const std::atomic<bool>* stop) {
    std::vector<Move> moves;
    st.legal(moves);
    if (moves.empty()) return Move{};
    if (moves.size() == 1) return moves[0];
    static thread_local std::mt19937 rng{std::random_device{}()};
    std::shuffle(moves.begin(), moves.end(), rng);  // Abwechslung bei gleichwertigen Zuegen

    Searcher se;
    se.stop = stop;
    se.deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeMs);
    std::uniform_int_distribution<int> jitter(-noise, noise);

    Move best = moves[0];
    for (int depth = 1; depth <= maxDepth; depth++) {
        Move bestHere = moves[0];
        int bestScore = -INF, alpha = -INF;
        for (const Move& m : moves) {
            State n = st;
            n.apply(m);
            // mit Rauschen wird jeder Wurzelzug exakt bewertet (volles Fenster)
            int v = -se.negamax(n, depth - 1, 1, -INF, noise ? INF : -alpha);
            if (se.aborted) break;
            if (noise && std::abs(v) < WIN / 2) v += jitter(rng);
            if (v > bestScore) {
                bestScore = v;
                bestHere = m;
            }
            alpha = std::max(alpha, v);
        }
        if (se.aborted) break;
        best = bestHere;
        auto it = std::find(moves.begin(), moves.end(), best);
        std::rotate(moves.begin(), it, it + 1);  // besten Zug zuerst: bessere Schnitte in der naechsten Tiefe
        if (bestScore > WIN / 2 || bestScore < -WIN / 2) break;
    }
    return best;
}

void AiJob::start(const Game& g, const Level& lv) {
    cancel();
    stop_ = false;
    done_ = false;
    active_ = true;
    State st = g.st;
    Level level = lv;
    thread_ = std::thread([this, st, level] {
        result_ = search(st, level.maxDepth, level.timeMs, level.noise, &stop_);
        done_ = true;
    });
}

Move AiJob::take() {
    if (thread_.joinable()) thread_.join();
    active_ = false;
    return result_;
}

void AiJob::cancel() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    active_ = false;
    done_ = false;
}

}  // namespace checkers
