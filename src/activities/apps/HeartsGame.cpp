#include "HeartsGame.h"

#include <cstring>

namespace hearts {

const char* passLabel(const Pass p) {
  static const char* const L[] = {"left", "right", "across", "none"};
  return L[p & 3];
}

void Hand::deal(const int handNumber, const uint32_t seed) {
  *this = Hand{};
  cards::deal4(seed, hands);
  pass = passForHand(handNumber);
  if (pass == Keep) startPlay();
}

void Hand::startPlay() {
  int leader = 0;
  for (int s = 0; s < 4; ++s) {
    if (hands[s].contains(TWO_OF_CLUBS)) leader = s;
  }
  trick = Trick{};
  trick.leader = leader;
  turn = leader;
}

void Hand::applyPasses(const Set picks[4]) {
  for (int s = 0; s < 4; ++s) passed[s] = picks[s];
  Set next[4];
  for (int s = 0; s < 4; ++s) next[s] = hands[s].minus(passed[s]);
  for (int s = 0; s < 4; ++s) {
    const int t = passTarget(pass, s);
    next[t] = next[t] | passed[s];
  }
  for (int s = 0; s < 4; ++s) hands[s] = next[s];
  startPlay();
}

Set Hand::legal(const int seat) const {
  const Set h = hands[seat];
  const int led = trick.ledSuit();
  if (led < 0) {
    if (tricksPlayed == 0) {
      if (h.contains(TWO_OF_CLUBS)) {
        Set only;
        only.insert(TWO_OF_CLUBS);
        return only;
      }
      return h;
    }
    if (!heartsBroken) {
      const Set nonHearts = h.minus(Set::suit(cards::Hearts));
      if (!nonHearts.empty()) return nonHearts;
    }
    return h;
  }
  const Set follow = h.of(led);
  if (!follow.empty()) return follow;
  if (tricksPlayed == 0) {
    const Set safe = h.minus(Set::suit(cards::Hearts)).minus(QUEEN_OF_SPADES);
    if (!safe.empty()) return safe;
    const Set hs = h.of(cards::Hearts);
    if (!hs.empty()) return hs;
  }
  return h;
}

int Hand::play(const Card c) {
  const int seat = turn;
  const int led = trick.ledSuit();
  if (led >= 0 && c.suit != led) voids[seat] |= 1 << led;
  hands[seat].remove(c);
  played.insert(c);
  trick.played[trick.count++] = c;
  if (c.suit == cards::Hearts) heartsBroken = true;
  if (!trick.complete()) {
    turn = (seat + 1) & 3;
    return -1;
  }
  const int w = trick.winningSeat(-1);
  for (int i = 0; i < 4; ++i) pts[w] += points(trick.played[i]);
  lastTrick = trick;
  hasLastTrick = true;
  ++tricksPlayed;
  trick = Trick{};
  trick.leader = w;
  turn = w;
  return w;
}

int Hand::moonShooter() const {
  for (int s = 0; s < 4; ++s) {
    if (pts[s] == 26) return s;
  }
  return -1;
}

void Hand::handScores(int out[4]) const {
  const int m = moonShooter();
  for (int s = 0; s < 4; ++s) out[s] = m >= 0 ? (s == m ? 0 : 26) : pts[s];
}

void Match::record(const int scores[4]) {
  if (handNumber < 40) {
    for (int s = 0; s < 4; ++s) history[handNumber][s] = static_cast<int8_t>(scores[s]);
  }
  for (int s = 0; s < 4; ++s) totals[s] += scores[s];
  ++handNumber;
}

bool Match::isOver() const {
  bool reached = false;
  int lo = totals[0];
  for (int s = 0; s < 4; ++s) {
    if (totals[s] >= target) reached = true;
    if (totals[s] < lo) lo = totals[s];
  }
  if (!reached) return false;
  int n = 0;
  for (int s = 0; s < 4; ++s) n += totals[s] == lo;
  return n == 1;
}

int Match::winner() const {
  if (!isOver()) return -1;
  int best = 0;
  for (int s = 1; s < 4; ++s) {
    if (totals[s] < totals[best]) best = s;
  }
  return best;
}

// ---- Bots ----

namespace ai {

namespace {

float passDanger(const Card c, const Set h, const Card* passedSoFar, const int passedCount) {
  const Set spades = h.of(cards::Spades);
  const int lowSpades = spades.below(12, cards::Spades).count();
  bool passedQ = false;
  for (int i = 0; i < passedCount; ++i) passedQ |= passedSoFar[i] == QUEEN_OF_SPADES;
  switch (c.suit) {
    case cards::Spades:
      if (c.rank == 12) return lowSpades >= 4 ? 4 : 120;
      if (c.rank > 12) {
        const bool holdsQ = h.contains(QUEEN_OF_SPADES) || passedQ;
        if (lowSpades >= 4) return 6;
        return holdsQ && !passedQ ? 70 + c.rank : 90 + c.rank;
      }
      return c.rank - 30.0f;
    case cards::Hearts: {
      const int n = h.countSuit(cards::Hearts);
      const float base = (c.rank - 6) * 6.0f;
      return n >= 6 && c.rank < 11 ? base - 20 : base;
    }
    default: {
      const int n = h.countSuit(c.suit);
      float d = (c.rank - 2) * 3.5f;
      if (n <= 3) d += 18 + (3 - n) * 10;
      if (c == TWO_OF_CLUBS) d -= 40;
      if (c.rank <= 4 && n > 3) d -= 15;
      return d;
    }
  }
}

int moonThreat(const Hand& g, const int seat) {
  int takers = 0, x = -1;
  for (int s = 0; s < 4; ++s) {
    if (g.pts[s] > 0) {
      ++takers;
      x = s;
    }
  }
  if (takers != 1 || x == seat) return -1;
  const int p = g.pts[x];
  if (p >= 16) return x;
  if (p >= 13 && g.tricksPlayed >= 4) return x;
  if (p >= 7 && g.tricksPlayed >= 7) return x;
  if (p >= 4 && g.tricksPlayed >= 9) return x;
  return -1;
}

float discardDanger(const Card c, const Set hand, const bool qOut) {
  if (c == QUEEN_OF_SPADES) return 1000;
  if (c.suit == cards::Spades && c.rank > 12 && qOut) return 500.0f + c.rank;
  if (c.suit == cards::Hearts) return 30.0f + c.rank * 3;
  float d = c.rank * 3.0f;
  if (hand.countSuit(c.suit) <= 2) d += 15;
  return d;
}

Card maxBy(const Set s, float (*f)(Card, Set, bool), const Set hand, const bool flag) {
  Card best{};
  float bestV = -1e30f;
  Card list[52];
  const int n = s.list(list, 52);
  for (int i = 0; i < n; ++i) {
    const float v = f(list[i], hand, flag);
    if (v > bestV) {
      bestV = v;
      best = list[i];
    }
  }
  return best;
}

Card chooseDiscard(const Hand& g, const int seat, const Set legal, const bool qOut, const int threat,
                   const int winnerSeat) {
  if (threat >= 0) {
    if (winnerSeat != threat) {
      if (legal.contains(QUEEN_OF_SPADES)) return QUEEN_OF_SPADES;
      const Card h = legal.of(cards::Hearts).highest();
      if (h.valid()) return h;
    } else {
      const Set clean = legal.minus(Set::suit(cards::Hearts)).minus(QUEEN_OF_SPADES);
      if (!clean.empty()) return maxBy(clean, discardDanger, legal, qOut);
    }
  }
  return maxBy(legal, discardDanger, g.hands[seat], qOut);
}

Card chooseLead(const Hand& g, const int seat, const Set legal, const Set outstanding, const int threat) {
  const Set hand = g.hands[seat];
  if (threat >= 0) {
    const int order[4] = {cards::Hearts, cards::Spades, cards::Diamonds, cards::Clubs};
    for (int k = 0; k < 4; ++k) {
      const int s = order[k];
      const Card topC = legal.of(s).highest();
      if (topC.valid() && outstanding.above(topC.rank, s).empty() && !(s == cards::Spades && topC == QUEEN_OF_SPADES)) {
        return topC;
      }
    }
    const Card h = legal.of(cards::Hearts).highest();
    if (h.valid()) return h;
  }
  const bool qOut = outstanding.contains(QUEEN_OF_SPADES);
  Set topSpades;
  topSpades.insert(QUEEN_OF_SPADES);
  topSpades.insert(Card{13, cards::Spades});
  topSpades.insert(Card{14, cards::Spades});
  if (qOut && (hand & topSpades).empty()) {
    const Card s = legal.of(cards::Spades).below(12, cards::Spades).highest();
    if (s.valid()) return s;
  }
  Card best{};
  float bestCost = 1e30f;
  for (int s = 0; s < 4; ++s) {
    const Set mine = legal.of(s);
    const Card c = mine.lowest();
    if (!c.valid()) continue;
    const int higher = outstanding.above(c.rank, s).count();
    const int lower = outstanding.below(c.rank, s).count();
    float cost;
    if (higher == 0) {
      cost = 60;
      for (int o = 0; o < 4; ++o) {
        if (o != seat && (g.voids[o] & (1 << s))) {
          cost += 25;
          break;
        }
      }
      if (s == cards::Hearts) cost += 10;
    } else {
      cost = lower * 4.0f - higher;
      if (outstanding.countSuit(s) == 0) cost += 30;
    }
    if (s == cards::Spades) {
      if (hand.contains(QUEEN_OF_SPADES)) {
        cost += 40;
      } else if (qOut && !(hand & topSpades).empty()) {
        cost += 20;
      }
    }
    if (s == cards::Hearts && c.rank > 6) cost += 6;
    const int mc = mine.count() < 4 ? mine.count() : 4;
    cost -= (4 - mc) * 1.5f;
    if (cost < bestCost) {
      bestCost = cost;
      best = c;
    }
  }
  return best.valid() ? best : legal.lowest();
}

}  // namespace

void choosePass(Set hand, Card out[3]) {
  Set h = hand;
  for (int k = 0; k < 3; ++k) {
    Card list[13];
    const int n = h.list(list, 13);
    Card pick = list[0];
    float best = -1e30f;
    for (int i = 0; i < n; ++i) {
      const float d = passDanger(list[i], h, out, k);
      if (d > best) {
        best = d;
        pick = list[i];
      }
    }
    out[k] = pick;
    h.remove(pick);
  }
}

Card choosePlay(const Hand& g, const int seat) {
  const Set legal = g.legal(seat);
  if (legal.count() == 1) return legal.lowest();
  const Set hand = g.hands[seat];
  const Set outstanding = Set{Set::FULL}.minus(g.played).minus(hand);
  const bool qOut = outstanding.contains(QUEEN_OF_SPADES);
  const int threat = moonThreat(g, seat);
  const int led = g.trick.ledSuit();
  if (led < 0) return chooseLead(g, seat, legal, outstanding, threat);

  const Set follow = legal.of(led);
  const Card w = g.trick.winningCard(-1);
  const int winnerSeat = g.trick.winningSeat(-1);
  int trickPts = 0;
  for (int i = 0; i < g.trick.count; ++i) trickPts += points(g.trick.played[i]);
  const int after = 3 - g.trick.count;
  const bool last = after == 0;

  if (follow.empty()) return chooseDiscard(g, seat, legal, qOut, threat, winnerSeat);

  if (threat >= 0) {
    bool shooterStillToPlay = false;
    for (int k = 1; k <= (after > 1 ? after : 1); ++k) shooterStillToPlay |= ((seat + k) & 3) == threat;
    shooterStillToPlay = shooterStillToPlay && !last;
    if (winnerSeat == threat || shooterStillToPlay || trickPts > 0) {
      const Card hi = follow.above(w.rank, led).minus(QUEEN_OF_SPADES).highest();
      if (hi.valid()) return hi;
    }
  }
  if (g.tricksPlayed == 0) return follow.highest();

  const Set belowW = follow.below(w.rank, led);
  const bool hasQ = follow.contains(QUEEN_OF_SPADES);
  const Set nonQ = follow.minus(QUEEN_OF_SPADES);

  if (last && trickPts == 0) {
    if (led == cards::Spades && hasQ && w.rank > 12) return QUEEN_OF_SPADES;
    const Card hi = nonQ.highest();
    if (hi.valid() && hi.rank > w.rank) return hi;
  }
  if (!belowW.empty()) {
    if (led == cards::Spades && hasQ && w.rank > 12) return QUEEN_OF_SPADES;
    return belowW.highest();
  }
  if (last) return nonQ.empty() ? QUEEN_OF_SPADES : nonQ.highest();
  if (led == cards::Spades && qOut) return nonQ.empty() ? follow.lowest() : nonQ.lowest();
  const int suitOut = outstanding.countSuit(led);
  bool laterVoid = false;
  for (int k = 1; k <= after; ++k) laterVoid |= (g.voids[(seat + k) & 3] & (1 << led)) != 0;
  if (trickPts == 0 && !laterVoid && suitOut >= after * 2 && led != cards::Hearts) {
    return nonQ.empty() ? follow.lowest() : nonQ.highest();
  }
  return nonQ.empty() ? follow.lowest() : nonQ.lowest();
}

}  // namespace ai
}  // namespace hearts
