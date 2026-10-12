#include "ai.hpp"

#include <algorithm>
#include <chrono>
#include <random>
#include <vector>

namespace mill {

const Level LEVELS[] = {
    {"Anfänger", 1, 100, 120}, {"Leicht", 2, 200, 50}, {"Mittel", 4, 600, 15},
    {"Stark", 7, 1500, 0},     {"Meister", 12, 3500, 0},
};
const int LEVEL_COUNT = sizeof(LEVELS) / sizeof(LEVELS[0]);

namespace {

constexpr int WIN = 100000;
constexpr int INF = 1000000;

struct Searcher {
    Rules rules;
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
    int evaluate(const State& s) const {
        int me = s.side, op = me ^ 1;
        int score = 100 * ((s.onBoard[me] + s.inHand[me]) - (s.onBoard[op] + s.inHand[op]));
        for (int m = 0; m < 16; m++) {
            int n[2] = {0, 0}, empty = 0;
            for (int k = 0; k < 3; k++) {
                int v = s.at[MILLS[m][k]];
                if (v == EMPTY) empty++;
                else n[v]++;
            }
            if (n[me] == 3) score += 14;
            else if (n[op] == 3) score -= 14;
            else if (n[me] == 2 && empty == 1) score += 10;  // offene Zwickmuehle/Drohung
            else if (n[op] == 2 && empty == 1) score -= 12;
        }
        if (s.inHand[0] == 0 && s.inHand[1] == 0) {
            int mob[2] = {0, 0};
            for (int p = 0; p < POINTS; p++)
                if (s.at[p] != EMPTY)
                    for (int q : neighbours(p))
                        if (s.at[q] == EMPTY) mob[s.at[p]]++;
            score += 4 * (mob[me] - mob[op]);
        }
        return score;
    }

    int negamax(const State& s, int depth, int ply, int alpha, int beta) {
        if (timeUp()) return 0;
        if (s.inHand[s.side] == 0 && s.onBoard[s.side] < 3) return -WIN + ply;
        std::vector<Move> moves;
        s.legal(rules, moves);
        if (moves.empty()) return -WIN + ply;
        if (depth <= 0) return evaluate(s);
        // Schlagzuege zuerst
        std::stable_partition(moves.begin(), moves.end(), [](const Move& m) { return m.remove >= 0; });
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

Move search(const State& st, const Rules& rules, int maxDepth, int timeMs, int noise,
            const std::atomic<bool>* stop) {
    std::vector<Move> moves;
    st.legal(rules, moves);
    if (moves.empty()) return Move{};
    static thread_local std::mt19937 rng{std::random_device{}()};
    std::shuffle(moves.begin(), moves.end(), rng);  // Abwechslung bei gleichwertigen Zuegen
    std::stable_partition(moves.begin(), moves.end(), [](const Move& m) { return m.remove >= 0; });

    Searcher se;
    se.rules = rules;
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
        // besten Zug der Runde nach vorn: bessere Schnitte in der naechsten Tiefe
        auto it = std::find(moves.begin(), moves.end(), best);
        std::rotate(moves.begin(), it, it + 1);
        if (bestScore > WIN / 2 || bestScore < -WIN / 2) break;  // erzwungenes Ergebnis gefunden
    }
    return best;
}

void AiJob::start(const Game& g, const Level& lv) {
    cancel();
    stop_ = false;
    done_ = false;
    active_ = true;
    State st = g.st;
    Rules rules = g.rules;
    Level level = lv;
    thread_ = std::thread([this, st, rules, level] {
        result_ = search(st, rules, level.maxDepth, level.timeMs, level.noise, &stop_);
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

}  // namespace mill
