#include "ai.hpp"

#include <algorithm>

namespace maumau {

const char* const LEVEL_NAMES[] = {"Leicht", "Mittel", "Stark"};
const int LEVEL_COUNT = sizeof(LEVEL_NAMES) / sizeof(LEVEL_NAMES[0]);

namespace {

// Farbe, von der nach dem Ausspielen am meisten auf der Hand bleibt
int bestWish(const std::vector<Card>& hand, Card played) {
    int count[4] = {0, 0, 0, 0};
    for (Card c : hand)
        if (c != played && rankOf(c) != JACK) count[suitOf(c)]++;
    int best = suitOf(played);
    for (int s = 0; s < 4; s++)
        if (count[s] > count[best]) best = s;
    return best;
}

// Wie viele der uebrigen Handkarten spaeter auf 'played' passen wuerden
int followUps(const std::vector<Card>& hand, Card played, int wish, const Rules& rules) {
    int n = 0;
    for (Card c : hand)
        if (c != played && fits(c, played, rankOf(played) == JACK ? wish : -1, 0, rules)) n++;
    return n;
}

}  // namespace

Move chooseMove(const Table& t, const Rules& rules, int level, std::mt19937& rng) {
    std::vector<Card> playable;
    for (Card c : t.hand)
        if (t.canPlay(c, rules)) playable.push_back(c);
    if (playable.empty()) return {t.canDraw() ? Move::DRAW : Move::PASS, NO_CARD, -1};

    if (level <= 0) {  // Leicht: irgendeine passende Karte, irgendein Wunsch
        Card c = playable[rng() % playable.size()];
        return {Move::PLAY, c, rankOf(c) == JACK ? int(rng() % 4) : -1};
    }

    Card best = NO_CARD;
    int bestScore = -1000000, bestWishSuit = -1;
    for (Card c : playable) {
        int rank = rankOf(c);
        int wish = rank == JACK ? bestWish(t.hand, c) : -1;
        int score = int(rng() % 4);
        if (t.hand.size() == 1) score += 10000;
        if (rank == SEVEN) score += t.oppCount <= 3 ? 70 : 30;  // den Gegner aufhalten, wenn er fast fertig ist
        else if (rank == EIGHT) score += 35;                    // zu zweit: gleich noch einmal dran
        else if (rank == JACK) score += t.hand.size() <= 2 ? 40 : 4;  // Buben aufheben, sie passen immer
        else score += 20;
        if (level >= 2) {
            int follow = followUps(t.hand, c, wish, rules);
            score += follow * 6;
            // eine Acht ohne Anschlusskarte bringt nur einen Zug zum Ziehen
            if (rank == EIGHT && follow == 0 && t.hand.size() > 1) score -= 30;
            // mit der vorletzten Karte so legen, dass die letzte darauf passt
            if (t.hand.size() == 2 && follow == 1) score += 25;
        }
        if (score > bestScore) {
            bestScore = score;
            best = c;
            bestWishSuit = wish;
        }
    }
    return {Move::PLAY, best, bestWishSuit};
}

}  // namespace maumau
