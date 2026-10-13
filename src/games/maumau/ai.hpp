#pragma once
// Computergegner fuer Mau-Mau. Er sieht nur, was ein Spieler am Tisch sieht.
#include <random>

#include "maumau.hpp"

namespace maumau {

extern const char* const LEVEL_NAMES[];
extern const int LEVEL_COUNT;

// Zug fuer den Spieler, dem 't' gehoert und der am Zug ist.
Move chooseMove(const Table& t, const Rules& rules, int level, std::mt19937& rng);

}  // namespace maumau
