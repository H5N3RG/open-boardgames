#include "maumau.hpp"

#include <algorithm>

namespace maumau {

const char* const SUIT_NAME[4] = {"Kreuz", "Karo", "Herz", "Pik"};
const char* const SUIT_SYMBOL[4] = {"♣", "♦", "♥", "♠"};
const char SUIT_CODE[4] = {'c', 'd', 'h', 's'};

namespace {
const int RANKS[8] = {SEVEN, EIGHT, NINE, TEN, JACK, QUEEN, KING, ACE};
const char* RANK_CODE[8] = {"7", "8", "9", "10", "J", "Q", "K", "A"};
const char* RANK_NAME[8] = {"7", "8", "9", "10", "Bube", "Dame", "König", "Ass"};

int rankIndex(int rank) {
    for (int i = 0; i < 8; i++)
        if (RANKS[i] == rank) return i;
    return -1;
}
}  // namespace

std::string cardCode(Card c) {
    int r = c >= 0 && c < 52 ? rankIndex(rankOf(c)) : -1;
    return r < 0 ? "?" : std::string(1, SUIT_CODE[suitOf(c)]) + RANK_CODE[r];
}

std::optional<Card> parseCard(const std::string& s) {
    if (s.size() < 2) return std::nullopt;
    for (int suit = 0; suit < 4; suit++)
        if (s[0] == SUIT_CODE[suit])
            for (int r = 0; r < 8; r++)
                if (s.compare(1, std::string::npos, RANK_CODE[r]) == 0) return makeCard(suit, RANKS[r]);
    return std::nullopt;
}

std::string cardName(Card c) {
    int r = c >= 0 && c < 52 ? rankIndex(rankOf(c)) : -1;
    return r < 0 ? "?" : std::string(SUIT_NAME[suitOf(c)]) + " " + RANK_NAME[r];
}

bool fits(Card c, Card top, int wish, int pending, const Rules& rules) {
    if (c == NO_CARD || top == NO_CARD) return false;
    if (pending > 0) return rankOf(c) == SEVEN;  // nur eine Sieben reicht die Strafe weiter
    if (rankOf(c) == JACK) return rules.jackOnJack || rankOf(top) != JACK;
    if (wish >= 0) return suitOf(c) == wish;
    return suitOf(c) == suitOf(top) || rankOf(c) == rankOf(top);
}

void Game::deal(uint32_t seed, const Rules& r, int starter) {
    rules = r;
    rules.handSize = std::clamp(rules.handSize, 3, 8);
    rng_.seed(seed);
    stock.clear();
    discard.clear();
    for (int suit = 0; suit < 4; suit++)
        for (int rank : RANKS) stock.push_back(makeCard(suit, rank));
    std::shuffle(stock.begin(), stock.end(), rng_);
    for (auto& h : hands) h.clear();
    for (int i = 0; i < rules.handSize; i++)
        for (int seat = 0; seat < 2; seat++) drawCard(seat);
    // Die aufgedeckte Startkarte loest nichts aus; ein Bube gilt als seine Farbe
    discard.push_back(stock.back());
    stock.pop_back();
    turn = starter & 1;
    wish = -1;
    pending = 0;
    drew = false;
    winner = -1;
}

bool Game::drawCard(int seat) {
    if (stock.empty()) {
        // Ablage bis auf die oberste Karte neu mischen
        if (discard.size() < 2) return false;
        stock.assign(discard.begin(), discard.end() - 1);
        discard.erase(discard.begin(), discard.end() - 1);
        std::shuffle(stock.begin(), stock.end(), rng_);
    }
    hands[seat].push_back(stock.back());
    stock.pop_back();
    return true;
}

bool Game::anyPlayable(int seat) const {
    for (Card c : hands[seat])
        if (fits(c, top(), wish, pending, rules)) return true;
    return false;
}

bool Game::legal(const Move& m) const {
    if (over()) return false;
    switch (m.type) {
        case Move::PLAY: {
            const auto& h = hands[turn];
            if (std::find(h.begin(), h.end(), m.card) == h.end()) return false;
            if (!fits(m.card, top(), wish, pending, rules)) return false;
            return rankOf(m.card) != JACK || (m.wish >= 0 && m.wish < 4);
        }
        case Move::DRAW: return pending > 0 || !drew;
        case Move::PASS: return drew && pending == 0;
    }
    return false;
}

bool Game::play(const Move& m) {
    if (!legal(m)) return false;
    auto next = [&](int steps) {
        turn = (turn + steps) & 1;
        drew = false;
    };
    switch (m.type) {
        case Move::PLAY: {
            auto& h = hands[turn];
            h.erase(std::find(h.begin(), h.end(), m.card));
            discard.push_back(m.card);
            wish = rankOf(m.card) == JACK ? m.wish : -1;
            if (rankOf(m.card) == SEVEN) pending += 2;
            if (h.empty()) {
                winner = turn;
                break;
            }
            next(rankOf(m.card) == EIGHT ? 2 : 1);  // Acht: der Naechste setzt aus
            break;
        }
        case Move::DRAW:
            if (pending > 0) {  // Strafkarten ziehen beendet den Zug
                for (; pending > 0; pending--) drawCard(turn);
                next(1);
            } else {
                drawCard(turn);
                drew = true;
                if (!anyPlayable(turn)) next(1);  // nichts passt: der Zug geht von selbst weiter
            }
            break;
        case Move::PASS: next(1); break;
    }
    return true;
}

Table Game::view(int seat) const {
    Table t;
    t.hand = hands[seat];
    t.oppCount = int(hands[seat ^ 1].size());
    t.top = top();
    t.discardCount = int(discard.size());
    t.stockCount = int(stock.size());
    t.wish = wish;
    t.pending = pending;
    t.myTurn = !over() && turn == seat;
    t.drew = drew;
    t.winner = over() ? (winner == seat ? 0 : 1) : -1;
    return t;
}

}  // namespace maumau
