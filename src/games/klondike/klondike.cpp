#include "klondike.hpp"

#include <algorithm>
#include <random>

namespace klondike {

void Game::deal(uint32_t s, int draw) {
    seed = s;
    drawCount = draw == 3 ? 3 : 1;
    st = State{};
    history_.clear();
    std::vector<Card> deck;
    for (int suit = 0; suit < 4; suit++)
        for (int rank = 1; rank <= 13; rank++) deck.push_back({int8_t(rank), int8_t(suit), false});
    // eigener Fisher-Yates, damit ein Startwert auf jeder Plattform dasselbe Blatt ergibt
    std::mt19937 rng(seed);
    for (int i = int(deck.size()) - 1; i > 0; i--) std::swap(deck[i], deck[rng() % uint32_t(i + 1)]);
    for (int t = 0; t < 7; t++) {
        for (int i = 0; i <= t; i++) {
            st.piles[TABLEAU + t].push_back(deck.back());
            deck.pop_back();
        }
        st.piles[TABLEAU + t].back().faceUp = true;
    }
    st.piles[STOCK] = deck;
}

int Game::movableCount(int from, int index) const {
    const auto& p = st.piles[from];
    int n = int(p.size()) - index;
    if (index < 0 || n <= 0 || from == STOCK) return 0;
    if (!isTableau(from)) return n == 1 ? 1 : 0;  // Ablage und Zielstapel: nur die oberste Karte
    for (int i = index; i < int(p.size()); i++) {
        if (!p[i].faceUp) return 0;
        if (i > index && (p[i].rank != p[i - 1].rank - 1 || p[i].red() == p[i - 1].red())) return 0;
    }
    return n;
}

bool Game::canMove(int from, int count, int to) const {
    if (from == to || to == STOCK || to == WASTE || from < 0 || to < 0) return false;
    const auto& src = st.piles[from];
    const auto& dst = st.piles[to];
    if (count < 1 || movableCount(from, int(src.size()) - count) != count) return false;
    const Card& c = src[src.size() - count];  // unterste der bewegten Karten
    if (isFoundation(to)) {
        if (count != 1) return false;
        return dst.empty() ? c.rank == 1 : (dst.back().suit == c.suit && dst.back().rank == c.rank - 1);
    }
    if (dst.empty()) return c.rank == 13;
    return dst.back().faceUp && dst.back().rank == c.rank + 1 && dst.back().red() != c.red();
}

void Game::flipTop(int pile) {
    auto& p = st.piles[pile];
    if (isTableau(pile) && !p.empty() && !p.back().faceUp) {
        p.back().faceUp = true;
        st.score += 5;
    }
}

bool Game::move(int from, int count, int to) {
    if (!canMove(from, count, to)) return false;
    push();
    auto& src = st.piles[from];
    auto& dst = st.piles[to];
    dst.insert(dst.end(), src.end() - count, src.end());
    src.erase(src.end() - count, src.end());
    if (isFoundation(to) && !isFoundation(from)) st.score += 10;
    else if (from == WASTE) st.score += 5;
    else if (isFoundation(from)) st.score = std::max(0, st.score - 15);
    flipTop(from);
    st.moves++;
    return true;
}

bool Game::canDraw() const { return !st.piles[STOCK].empty() || !st.piles[WASTE].empty(); }

bool Game::draw() {
    if (!canDraw()) return false;
    push();
    auto& stock = st.piles[STOCK];
    auto& waste = st.piles[WASTE];
    if (stock.empty()) {  // Ablage umgedreht zurueck auf den Talon
        while (!waste.empty()) {
            stock.push_back(waste.back());
            stock.back().faceUp = false;
            waste.pop_back();
        }
        if (drawCount == 1) st.score = std::max(0, st.score - 100);
    } else {
        for (int i = 0; i < drawCount && !stock.empty(); i++) {
            waste.push_back(stock.back());
            waste.back().faceUp = true;
            stock.pop_back();
        }
    }
    st.moves++;
    return true;
}

bool Game::undo() {
    if (history_.empty()) return false;
    st = history_.back();
    history_.pop_back();
    return true;
}

int Game::autoTarget(int from, int count) const {
    // Zielstapel: ein Ass bevorzugt auf den Platz seiner Farbe
    if (count == 1 && !st.piles[from].empty()) {
        int own = FOUNDATION + st.piles[from].back().suit;
        if (canMove(from, 1, own)) return own;
    }
    for (int f = FOUNDATION; f < TABLEAU; f++)
        if (canMove(from, count, f)) return f;
    // Spielstapel: lieber auf eine Karte als auf einen leeren Platz
    int empty = -1;
    for (int t = TABLEAU; t < PILE_COUNT; t++) {
        if (!canMove(from, count, t)) continue;
        if (!st.piles[t].empty()) return t;
        if (empty < 0) empty = t;
    }
    // einen Koenig, der schon ganz unten liegt, nicht sinnlos auf einen anderen leeren Platz schieben
    if (empty >= 0 && isTableau(from) && int(st.piles[from].size()) == count) return -1;
    return empty;
}

bool Game::won() const {
    for (int f = FOUNDATION; f < TABLEAU; f++)
        if (st.piles[f].size() != 13) return false;
    return true;
}

bool Game::canAutoComplete() const {
    if (won() || !st.piles[STOCK].empty() || !st.piles[WASTE].empty()) return false;
    for (int t = TABLEAU; t < PILE_COUNT; t++)
        for (const Card& c : st.piles[t])
            if (!c.faceUp) return false;
    return true;
}

bool Game::autoStep() {
    for (int t = TABLEAU; t < PILE_COUNT; t++)
        for (int f = FOUNDATION; f < TABLEAU; f++)
            if (canMove(t, 1, f)) return move(t, 1, f);
    return false;
}

}  // namespace klondike
