#pragma once
// Computergegner: Alpha-Beta-Suche mit iterativer Vertiefung, laeuft im Hintergrund-Thread.
#include <atomic>
#include <thread>

#include "chess.hpp"

namespace ai {

struct Level {
    const char* name;
    int maxDepth;
    int timeMs;
    int noise;  // Zufallsrauschen in Centipawns an der Wurzel
};
extern const Level LEVELS[];
extern const int LEVEL_COUNT;

// Synchrone Suche (fuer die Demo im Menue-Hintergrund und den Thread)
chess::Move search(chess::Game game, int maxDepth, int timeMs, int noise,
                   const std::atomic<bool>* stop = nullptr);

class Job {
public:
    ~Job() { cancel(); }
    void start(const chess::Game& g, const Level& lv, int timeCapMs);
    bool running() const { return active_; }
    bool ready() const { return active_ && done_; }
    chess::Move take();  // Ergebnis abholen, Job beenden
    void cancel();

private:
    std::thread thread_;
    std::atomic<bool> stop_{false}, done_{false};
    bool active_ = false;
    chess::Move result_;
};

}  // namespace ai
