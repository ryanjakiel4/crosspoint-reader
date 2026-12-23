#include "Cards.h"

#include <cstdio>
#include <cstring>

#include "AxiomCommon.h"

namespace cards {

const char* const SEAT_NAMES[4] = {"You", "West", "North", "East"};
const char* const SEAT_SHORT[4] = {"S", "W", "N", "E"};

const char* rankLabel(const int rank) {
  static const char* const L[] = {"2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K", "A"};
  return rank >= 2 && rank <= 14 ? L[rank - 2] : "?";
}

const char* suitName(const int suit) {
  static const char* const N[] = {"clubs", "diamonds", "spades", "hearts"};
  return suit >= 0 && suit < 4 ? N[suit] : "";
}

void shortName(const Card c, char* out) {
  static const char S[] = {'C', 'D', 'S', 'H'};
  if (!c.valid()) {
    out[0] = 0;
    return;
  }
  snprintf(out, 4, "%s%c", rankLabel(c.rank), S[c.suit & 3]);
}

int Set::list(Card* out, const int cap) const {
  int n = 0;
  for (uint64_t b = bits; b && n < cap; b &= b - 1) out[n++] = fromIndex(__builtin_ctzll(b));
  return n;
}

int Trick::winningIndex(const int trump) const {
  if (count == 0) return 0;
  int best = 0;
  for (int i = 1; i < count; ++i) {
    const Card c = played[i], b = played[best];
    if ((c.suit == b.suit && c.rank > b.rank) || (c.suit == trump && b.suit != trump)) best = i;
  }
  return best;
}

void deal4(const uint32_t seed, Set hands[4]) {
  uint8_t deck[52];
  for (int i = 0; i < 52; ++i) deck[i] = i;
  axiom::Rng rng(seed);
  for (int i = 51; i > 0; --i) {
    const int j = rng.below(i + 1);
    const uint8_t t = deck[i];
    deck[i] = deck[j];
    deck[j] = t;
  }
  for (int s = 0; s < 4; ++s) {
    hands[s] = Set{};
    for (int k = 0; k < 13; ++k) hands[s].insert(fromIndex(deck[s * 13 + k]));
  }
}

int sortedHand(const Set hand, const bool byRank, Card* out) {
  const int n = hand.list(out, 52);
  if (byRank) {
    // Insertion sort by rank then suit (13 cards at most).
    for (int i = 1; i < n; ++i) {
      const Card c = out[i];
      int j = i - 1;
      while (j >= 0 && (out[j].rank > c.rank || (out[j].rank == c.rank && out[j].suit > c.suit))) {
        out[j + 1] = out[j];
        --j;
      }
      out[j + 1] = c;
    }
  }
  return n;
}

}  // namespace cards
