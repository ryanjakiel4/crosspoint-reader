#include "WizardGame.h"

#include "AxiomCommon.h"

namespace wizard {

int Trick::ledSuit() const {
  if (count == 0 || isWizard(played[0])) return -1;
  for (int i = 0; i < count; ++i) {
    if (!isSpecial(played[i])) return played[i].suit;
  }
  return -1;
}

int Trick::winningIndex(const int trump) const {
  if (count == 0) return 0;
  for (int i = 0; i < count; ++i) {
    if (isWizard(played[i])) return i;
  }
  const int led = ledSuit();
  int best = -1;
  for (int i = 0; i < count; ++i) {
    const Card c = played[i];
    if (isSpecial(c)) continue;
    if (best < 0) {
      best = i;
      continue;
    }
    const Card b = played[best];
    const bool cT = c.suit == trump, bT = b.suit == trump;
    if (cT && !bT) {
      best = i;
    } else if (cT == bT && c.suit == b.suit && c.rank > b.rank) {
      best = i;
    } else if (!cT && !bT && b.suit != led && c.suit == led) {
      best = i;
    }
  }
  return best < 0 ? 0 : best;  // all Jesters: the leader wins
}

void Round::deal(const int roundNumber, const int dealerSeat, const uint32_t seed) {
  *this = Round{};
  number = roundNumber;
  dealer = dealerSeat;
  uint8_t deck[60];
  for (int i = 0; i < 60; ++i) deck[i] = i;
  axiom::Rng rng(seed);
  for (int i = 59; i > 0; --i) {
    const int j = rng.below(i + 1);
    const uint8_t t = deck[i];
    deck[i] = deck[j];
    deck[j] = t;
  }
  int k = 0;
  for (int s = 0; s < 4; ++s) {
    for (int i = 0; i < number; ++i) hands[s].insert(cardAt(deck[k++]));
  }
  if (k < 60) {
    trumpCard = cardAt(deck[k]);
    if (isJester(trumpCard)) {
      trump = -1;
    } else if (isWizard(trumpCard)) {
      trump = -1;
      dealerPicksTrump = true;
    } else {
      trump = trumpCard.suit;
    }
  }
  turn = (dealer + 1) & 3;
  trick.leader = turn;
}

bool Round::isBidding() const {
  for (int s = 0; s < 4; ++s) {
    if (bids[s] < 0) return true;
  }
  return false;
}

void Round::bid(const int tricks) {
  bids[turn] = static_cast<int8_t>(tricks);
  turn = (turn + 1) & 3;
  if (!isBidding()) {
    turn = (dealer + 1) & 3;
    trick = Trick{};
    trick.leader = turn;
  }
}

int Round::bidTotal() const {
  int t = 0;
  for (int s = 0; s < 4; ++s) t += bids[s] > 0 ? bids[s] : 0;
  return t;
}

Set Round::legal(const int seat) const {
  const Set h = hands[seat];
  const int led = trick.ledSuit();
  if (led < 0) return h;
  const Set follow = h.of(led);
  if (follow.empty()) return h;
  return follow | h.of(SPECIAL);
}

int Round::play(const Card c) {
  const int seat = turn;
  const int led = trick.ledSuit();
  if (led >= 0 && !isSpecial(c) && c.suit != led) voids[seat] |= 1 << led;
  hands[seat].remove(c);
  played.insert(c);
  trick.played[trick.count++] = c;
  if (!trick.complete()) {
    turn = (seat + 1) & 3;
    return -1;
  }
  const int w = trick.winningSeat(trump);
  ++won[w];
  lastTrick = trick;
  hasLastTrick = true;
  ++tricksPlayed;
  trick = Trick{};
  trick.leader = w;
  turn = w;
  return w;
}

void Match::record(const Round& r) {
  for (int s = 0; s < 4; ++s) {
    const int sc = Round::score(r.bids[s], r.won[s]);
    if (roundNumber < 15) history[roundNumber][s] = static_cast<int16_t>(sc);
    totals[s] += sc;
  }
  ++roundNumber;
  dealer = (dealer + 1) & 3;
}

int Match::leader() const {
  int best = 0;
  for (int s = 1; s < 4; ++s) {
    if (totals[s] > totals[best]) best = s;
  }
  return best;
}

// ---- Bots ----

namespace ai {

namespace {

// Chance a card wins a trick, roughly, given the round size and trump.
float winChance(const Card c, const Round& r, const int seat) {
  if (isWizard(c)) return 1.0f;
  if (isJester(c)) return 0.0f;
  const int n = r.number;
  const Set hand = r.hands[seat];
  if (c.suit == r.trump) {
    const int tc = hand.countSuit(r.trump);
    float v;
    switch (c.rank) {
      case 14:
        v = 0.92f;
        break;
      case 13:
        v = 0.78f;
        break;
      case 12:
        v = 0.62f;
        break;
      case 11:
        v = 0.48f;
        break;
      case 10:
        v = 0.38f;
        break;
      default:
        v = 0.18f + (c.rank - 2) * 0.02f;
        break;
    }
    if (tc >= 4) v += 0.1f;
    return v > 1 ? 1 : v;
  }
  const float big = n >= 8 ? 1.0f : (n >= 4 ? 0.8f : 0.6f);  // more cards: more ruffing
  switch (c.rank) {
    case 14:
      return 0.72f - 0.2f * big;
    case 13:
      return 0.42f - 0.15f * big;
    case 12:
      return 0.2f - 0.1f * big;
    default:
      return 0.03f;
  }
}

bool wouldWin(const Round& r, const Card c) {
  Trick t = r.trick;
  t.played[t.count++] = c;
  return t.winningIndex(r.trump) == t.count - 1;
}

// A card that wins now and that nobody behind can realistically beat.
bool safeWinner(const Round& r, const Card c, const Set outstanding) {
  if (isWizard(c)) return true;
  if (r.trick.count == 3) return true;
  if (!outstanding.of(SPECIAL).minus(outstanding.of(SPECIAL).below(6, SPECIAL)).empty()) {
    // Wizards still out: nothing but a Wizard is safe.
    bool wizOut = false;
    for (int k = 2; k <= 5; ++k) wizOut |= outstanding.contains(Card{static_cast<uint8_t>(k), SPECIAL});
    if (wizOut) return false;
  }
  if (r.trump >= 0 && c.suit != r.trump) return false;
  return outstanding.above(c.rank, c.suit).empty();
}

Card lowestLoser(const Set s, const int trump) {
  // Lowest-value card: non-trump low ranks first, Jesters are kept for later unless nothing else.
  Card list[16];
  const int n = s.list(list, 16);
  Card best{};
  int bestV = 1 << 20;
  for (int i = 0; i < n; ++i) {
    const Card c = list[i];
    int v;
    if (isJester(c)) {
      v = 500;
    } else if (isWizard(c)) {
      v = 1000;
    } else {
      v = c.rank + (c.suit == trump ? 40 : 0);
    }
    if (v < bestV) {
      bestV = v;
      best = c;
    }
  }
  return best;
}

}  // namespace

int chooseTrump(const Set hand) {
  int best = 0, bestV = -1;
  for (int s = 0; s < 4; ++s) {
    const Set cs = hand.of(s);
    const int v = cs.count() * 10 + (cs.highest().valid() ? cs.highest().rank : 0);
    if (v > bestV) {
      bestV = v;
      best = s;
    }
  }
  return best;
}

int chooseBid(const Round& r, const int seat) {
  Card list[16];
  const int n = r.hands[seat].list(list, 16);
  float t = 0;
  for (int i = 0; i < n; ++i) t += winChance(list[i], r, seat);
  int bid = static_cast<int>(t + 0.5f);
  if (bid > r.number) bid = r.number;
  if (bid < 0) bid = 0;
  return bid;
}

Card choosePlay(const Round& r, const int seat) {
  const Set legal = r.legal(seat);
  if (legal.count() == 1) return legal.lowest();
  Set full;
  for (int i = 0; i < 60; ++i) full.insert(cardAt(i));
  const Set outstanding = full.minus(r.played).minus(r.hands[seat]);
  const int need = r.bids[seat] - r.won[seat];
  const int remaining = r.number - r.tricksPlayed;
  Card list[16];
  const int n = legal.list(list, 16);

  if (r.trick.count == 0) {
    if (need > 0) {
      // Lead a sure winner when every remaining trick is needed, else the best non-Wizard card.
      Card wiz{}, bestNormal{};
      float bestChance = -1;
      for (int i = 0; i < n; ++i) {
        if (isWizard(list[i])) wiz = list[i];
        if (isSpecial(list[i])) continue;
        const float ch = winChance(list[i], r, seat);
        if (ch > bestChance) {
          bestChance = ch;
          bestNormal = list[i];
        }
      }
      if (wiz.valid() && (need >= remaining || bestChance < 0.5f)) return wiz;
      if (bestNormal.valid()) return bestNormal;
      return legal.lowest();
    }
    // Enough tricks: lead something that loses.
    for (int i = 0; i < n; ++i) {
      if (isJester(list[i])) return list[i];
    }
    return lowestLoser(legal, r.trump);
  }

  // Following.
  Card cheapestWin{}, safeWin{}, bestLoser{};
  int cheapV = 1 << 20, safeV = 1 << 20, loserV = -1;
  for (int i = 0; i < n; ++i) {
    const Card c = list[i];
    const int v = isWizard(c) ? 1000 : (isJester(c) ? -1 : c.rank + (c.suit == r.trump ? 40 : 0));
    if (wouldWin(r, c)) {
      if (v < cheapV) {
        cheapV = v;
        cheapestWin = c;
      }
      if (safeWinner(r, c, outstanding) && v < safeV) {
        safeV = v;
        safeWin = c;
      }
    } else {
      // Highest losing card (dump value), Jesters kept unless they are all that loses.
      const int lv = isJester(c) ? 0 : v + 1;
      if (lv > loserV) {
        loserV = lv;
        bestLoser = c;
      }
    }
  }
  if (need > 0) {
    if (safeWin.valid()) {
      if (isWizard(safeWin) && need < remaining && cheapestWin.valid() && !isWizard(cheapestWin) && r.trick.count < 3) {
        return cheapestWin;  // save the Wizard; try the ordinary winner first
      }
      return safeWin;
    }
    if (cheapestWin.valid() && (r.trick.count == 3 || need >= remaining)) return cheapestWin;
    if (cheapestWin.valid() && !isWizard(cheapestWin)) return cheapestWin;
    if (bestLoser.valid())
      return lowestLoser(legal.minus(legal.of(SPECIAL)).empty() ? legal : legal.minus(legal.of(SPECIAL)), r.trump);
    return cheapestWin.valid() ? cheapestWin : legal.lowest();
  }
  // Have enough: lose if at all possible.
  if (bestLoser.valid()) return bestLoser;
  return cheapestWin.valid() ? cheapestWin : legal.lowest();
}

}  // namespace ai
}  // namespace wizard
