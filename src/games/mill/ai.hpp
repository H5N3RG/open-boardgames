#pragma once
// Computergegner fuer Muehle: Alpha-Beta mit iterativer Vertiefung im Hintergrund-Thread.
#include <atomic>
#include <thread>

#include "mill.hpp"

namespace mill {

struct Level {
    const char* name;
    int maxDepth;
    int timeMs;
    int noise;  // Zufallsrauschen an der Wurzel (Bewertungseinheiten, 100 = ein Stein)
};
extern const Level LEVELS[];
extern const int LEVEL_COUNT;

// Synchrone Suche (Menue-Hintergrund, Tests, Thread)
Move search(const State& st, const Rules& rules, int maxDepth, int timeMs, int noise,
            const std::atomic<bool>* stop = nullptr);

class AiJob {
public:
    ~AiJob() { cancel(); }
    void start(const Game& g, const Level& lv);
    bool running() const { return active_; }
    bool ready() const { return active_ && done_; }
    Move take();  // Ergebnis abholen, Job beenden
    void cancel();

private:
    std::thread thread_;
    std::atomic<bool> stop_{false}, done_{false};
    bool active_ = false;
    Move result_;
};

}  // namespace mill
