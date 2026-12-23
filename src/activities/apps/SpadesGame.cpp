#include "SpadesGame.h"

#include <cstdio>
#include <cstring>

namespace spades {

void Bid::label(char* out, const int cap) const {
  if (blind) {
    snprintf(out, cap, "Blind Nil");
  } else if (tricks == 0) {
    snprintf(out, cap, "Nil");
  } else {
    snprintf(out, cap, "%d", tricks);
  }
}

void Bid::shortLabel(char* out, const int cap) const {
  if (blind) {
    snprintf(out, cap, "BN");
  } else if (tricks == 0) {
    snprintf(out, cap, "Nil");
  } else {
    snprintf(out, cap, "%d", tricks);
  }
}

void Hand::deal(const int dealerSeat, const uint32_t seed) {
  *this = Hand{};
  cards::deal4(seed, hands);
  dealer = dealerSeat;
  const int first = (dealer + 1) & 3;
  trick = Trick{};
  trick.leader = first;
  turn = first;
}

bool Hand::isBidding() const {
  for (int s = 0; s < 4; ++s) {
    if (!bids[s].made()) return true;
  }
  return false;
}

void Hand::bid(const Bid b) {
  bids[turn] = b;
  turn = (turn + 1) & 3;
  if (!isBidding()) {
    turn = (dealer + 1) & 3;
    trick = Trick{};
    trick.leader = turn;
  }
}

Set Hand::legal(const int seat) const {
  const Set h = hands[seat];
  const int led = trick.ledSuit();
  if (led < 0) {
    if (!spadesBroken) {
      const Set side = h.minus(Set::suit(cards::Spades));
      if (!side.empty()) return side;
    }
    return h;
  }
  const Set follow = h.of(led);
  return follow.empty() ? h : follow;
}

int Hand::play(const Card c) {
  const int seat = turn;
  const int led = trick.ledSuit();
  if (led >= 0 && c.suit != led) voids[seat] |= 1 << led;
  hands[seat].remove(c);
  played.insert(c);
  trick.played[trick.count++] = c;
  if (c.suit == cards::Spades) spadesBroken = true;
  if (!trick.complete()) {
    turn = (seat + 1) & 3;
    return -1;
  }
  const int w = trick.winningSeat(cards::Spades);
  ++won[w];
  lastTrick = trick;
  hasLastTrick = true;
  ++tricksPlayed;
  trick = Trick{};
  trick.leader = w;
  turn = w;
  return w;
}

int Hand::contract(const int t) const {
  int c = 0;
  for (int s = t; s < 4; s += 2) {
    if (bids[s].made() && !bids[s].isNil()) c += bids[s].tricks;
  }
  return c;
}

int Match::winner() const {
  const int a = teams[0].score, b = teams[1].score;
  if (a <= floor && b > floor) return 1;
  if (b <= floor && a > floor) return 0;
  if (a >= target || b >= target || (a <= floor && b <= floor)) return a == b ? -1 : (a > b ? 0 : 1);
  return -1;
}

void Match::record(const Hand& g, HandResult out[2]) {
  TeamScore next[2] = {teams[0], teams[1]};
  for (int t = 0; t < 2; ++t) {
    HandResult r;
    r.contract = g.contract(t);
    r.tricks = g.teamTricks(t);
    const bool hasContract =
        (g.bids[t].made() && !g.bids[t].isNil()) || (g.bids[t + 2].made() && !g.bids[t + 2].isNil());
    if (hasContract) {
      if (r.tricks >= r.contract) {
        r.bagsAdded = r.tricks - r.contract;
        r.contractPoints = 10 * r.contract + r.bagsAdded;
        snprintf(r.lines[r.lineCount++], 40, "Bid %d, took %d: +%d", r.contract, r.tricks, r.contractPoints);
      } else {
        r.made = false;
        r.contractPoints = -10 * r.contract;
        snprintf(r.lines[r.lineCount++], 40, "Set! %d of %d: %d", r.tricks, r.contract, r.contractPoints);
      }
    } else {
      r.bagsAdded = r.tricks;
      r.contractPoints = r.tricks;
    }
    for (int s = t; s < 4; s += 2) {
      const Bid b = g.bids[s];
      if (!b.made() || !b.isNil()) continue;
      const int v = b.blind ? 200 : 100;
      const bool made = g.won[s] == 0;
      r.nilPoints += made ? v : -v;
      if (r.lineCount < 4) {
        snprintf(r.lines[r.lineCount++], 40, "%s %s %s %d", cards::SEAT_NAMES[s], b.blind ? "Blind Nil" : "Nil",
                 made ? "made: +" : "failed: -", v);
      }
    }
    TeamScore ts = next[t];
    ts.bags += r.bagsAdded;
    while (ts.bags >= 10) {
      ts.bags -= 10;
      r.bagPenalty -= 100;
      if (r.lineCount < 4) snprintf(r.lines[r.lineCount++], 40, "10 bags: -100");
    }
    ts.score += r.total();
    next[t] = ts;
    out[t] = r;
  }
  if (handNumber < 40) {
    history[handNumber][0] = static_cast<int16_t>(next[0].score - teams[0].score);
    history[handNumber][1] = static_cast<int16_t>(next[1].score - teams[1].score);
  }
  teams[0] = next[0];
  teams[1] = next[1];
  ++handNumber;
  dealer = (dealer + 1) & 3;
}

// ---- Bots ----

namespace ai {

namespace {

const int SIDE[3] = {cards::Clubs, cards::Diamonds, cards::Hearts};

bool isTop(const Card c, const Set outstanding) { return outstanding.above(c.rank, c.suit).empty(); }

struct Ctx {
  int seat, partner, team;
  Set hand, outstanding;
  bool myNil, partnerNil;
  int oppNil;  // seat or -1
  int need, oppNeed, remaining;
};

Set winners(const Hand& g, const Set legal) {
  const int led = g.trick.ledSuit();
  if (led < 0) return legal;
  const Card w = g.trick.winningCard(cards::Spades);
  const Set follow = legal.of(led);
  if (w.suit == led) return follow.empty() ? legal.of(cards::Spades) : follow.above(w.rank, led);
  if (!follow.empty()) return Set{};
  return legal.of(cards::Spades).above(w.rank, cards::Spades);
}

bool canBeOvertaken(const Hand& g, const Ctx& ctx, const Card card) {
  const int n = g.trick.count;
  if (n >= 3) return false;
  const int led = g.trick.ledSuit() >= 0 ? g.trick.ledSuit() : card.suit;
  bool laterHoldsSuit = false, laterRuffs = false;
  for (int i = n + 1; i <= 3; ++i) {
    const int s = g.trick.seatAt(i);
    if ((g.voids[s] & (1 << card.suit)) == 0) laterHoldsSuit = true;
    if ((g.voids[s] & (1 << led)) != 0 && (g.voids[s] & (1 << cards::Spades)) == 0) laterRuffs = true;
  }
  if (!ctx.outstanding.above(card.rank, card.suit).empty() && laterHoldsSuit) return true;
  if (card.suit != cards::Spades && !ctx.outstanding.of(cards::Spades).empty()) return laterRuffs;
  return false;
}

Card lowestByRank(const Set s) {
  Card list[13];
  const int n = s.list(list, 13);
  Card best = list[0];
  for (int i = 1; i < n; ++i) {
    if (list[i].rank < best.rank) best = list[i];
  }
  return best;
}

Card highestByRank(const Set s) {
  Card list[13];
  const int n = s.list(list, 13);
  Card best = list[0];
  for (int i = 1; i < n; ++i) {
    if (list[i].rank > best.rank) best = list[i];
  }
  return best;
}

Card lowestSide(const Set c) {
  const Set side = c.minus(Set::suit(cards::Spades));
  return lowestByRank(side.empty() ? c : side);
}

int power(const Card c) { return (c.suit == cards::Spades ? 100 : 0) + c.rank; }

Card nilPlay(const Hand& g, const Ctx& ctx, const Set legal) {
  const int led = g.trick.ledSuit();
  if (led < 0) {
    Card list[13];
    const int n = legal.list(list, 13);
    Card best = list[0];
    int bestRisk = 1 << 20;
    for (int i = 0; i < n; ++i) {
      const int risk =
          (list[i].suit == cards::Spades ? 20 : 0) - ctx.outstanding.above(list[i].rank, list[i].suit).count();
      if (risk < bestRisk) {
        bestRisk = risk;
        best = list[i];
      }
    }
    return best;
  }
  const Card w = g.trick.winningCard(cards::Spades);
  const Set follow = legal.of(led);
  const bool last = g.trick.count == 3;
  if (!follow.empty()) {
    if (w.suit != led) return follow.highest();
    const Card under = follow.below(w.rank, led).highest();
    if (under.valid()) return under;
    return last ? follow.highest() : follow.lowest();
  }
  const Set side = legal.minus(Set::suit(cards::Spades));
  if (!side.empty()) return highestByRank(side);
  const Set sp = legal.of(cards::Spades);
  if (w.suit == cards::Spades) {
    const Card under = sp.below(w.rank, cards::Spades).highest();
    if (under.valid()) return under;
  }
  return last ? sp.highest() : sp.lowest();
}

Card normalPlay(const Hand& g, const Ctx& ctx, Set legal);

Card lead(const Hand& g, const Ctx& ctx, const Set legal, const bool want) {
  const int opps[2] = {(ctx.seat + 1) & 3, (ctx.seat + 3) & 3};
  const int spadesOut = ctx.outstanding.countSuit(cards::Spades);
  auto oppRuffs = [&](const int s) {
    if (spadesOut == 0) return false;
    for (int k = 0; k < 2; ++k) {
      const int o = opps[k];
      if ((g.voids[o] & (1 << s)) != 0 && (g.voids[o] & (1 << cards::Spades)) == 0) return true;
    }
    return false;
  };
  Card list[13];
  const int n = legal.list(list, 13);
  if (!want) {
    Card best = list[0];
    int bestV = 1 << 20;
    for (int i = 0; i < n; ++i) {
      const Card c = list[i];
      const int v = c.rank * 2 + (c.suit == cards::Spades ? 30 : 0) - ctx.outstanding.above(c.rank, c.suit).count();
      if (v < bestV) {
        bestV = v;
        best = c;
      }
    }
    return best;
  }
  const Set side = legal.minus(Set::suit(cards::Spades));
  {
    Card best{};
    for (int i = 0; i < n; ++i) {
      const Card c = list[i];
      if (c.suit == cards::Spades || !isTop(c, ctx.outstanding) || oppRuffs(c.suit)) continue;
      if (!best.valid() || c.rank > best.rank) best = c;
    }
    if (best.valid()) return best;
  }
  const Set sp = legal.of(cards::Spades);
  const Card hs = sp.highest();
  if (hs.valid() && isTop(hs, ctx.outstanding) && sp.count() * 2 >= spadesOut) return hs;
  const bool partnerHasSpades = (g.voids[ctx.partner] & (1 << cards::Spades)) == 0 && spadesOut > 0;
  if (partnerHasSpades) {
    for (int s = 0; s < 4; ++s) {
      if (s == cards::Spades || !legal.has(s)) continue;
      if ((g.voids[ctx.partner] & (1 << s)) != 0 && !oppRuffs(s)) return legal.of(s).lowest();
    }
  }
  if (!side.empty()) {
    Card best{};
    int bestV = 1 << 20;
    for (int i = 0; i < n; ++i) {
      const Card c = list[i];
      if (c.suit == cards::Spades) continue;
      const int v = side.countSuit(c.suit) * 10 + c.rank + (oppRuffs(c.suit) ? 40 : 0);
      if (v < bestV) {
        bestV = v;
        best = c;
      }
    }
    return best;
  }
  return legal.lowest();
}

Card coverPlay(const Hand& g, const Ctx& ctx, const Set legal) {
  if (g.trick.ledSuit() < 0) {
    Card list[13];
    const int n = legal.list(list, 13);
    Card best{};
    for (int i = 0; i < n; ++i) {
      if (isTop(list[i], ctx.outstanding) && (!best.valid() || list[i].rank > best.rank)) best = list[i];
    }
    return best.valid() ? best : highestByRank(legal);
  }
  const bool partnerPlayed = g.trick.cardOf(ctx.partner).valid();
  const bool partnerWinning = g.trick.winningSeat(cards::Spades) == ctx.partner;
  const Set win = winners(g, legal);
  if (!partnerPlayed || partnerWinning) {
    if (win.empty()) return lowestSide(legal);
    Card list[13];
    const int n = win.list(list, 13);
    Card high = list[0];
    for (int i = 1; i < n; ++i) {
      if (power(list[i]) > power(high)) high = list[i];
    }
    if (!partnerPlayed) return high;
    Card cheap{};
    for (int i = 0; i < n; ++i) {
      if (!canBeOvertaken(g, ctx, list[i]) && (!cheap.valid() || power(list[i]) < power(cheap))) cheap = list[i];
    }
    return cheap.valid() ? cheap : high;
  }
  return normalPlay(g, ctx, legal);
}

Card setNilPlay(const Hand& g, const Ctx& ctx, const Set legal, const int nilSeat) {
  const int led = g.trick.ledSuit();
  if (led < 0) {
    Card list[13];
    const int n = legal.list(list, 13);
    Card best{};
    for (int i = 0; i < n; ++i) {
      const Card c = list[i];
      if ((g.voids[nilSeat] & (1 << c.suit)) != 0 || c.suit == cards::Spades) continue;
      if (!best.valid() || c.rank < best.rank) best = c;
    }
    return best.valid() ? best : lowestByRank(legal);
  }
  const bool nilPlayed = g.trick.cardOf(nilSeat).valid();
  const bool nilWinning = g.trick.winningSeat(cards::Spades) == nilSeat;
  const Set follow = legal.of(led);
  if (!nilPlayed) return follow.empty() ? lowestSide(legal) : follow.lowest();
  if (nilWinning) {
    const Card w = g.trick.winningCard(cards::Spades);
    if (!follow.empty()) {
      if (w.suit == led) {
        const Card under = follow.below(w.rank, led).highest();
        if (under.valid()) return under;
      }
      return follow.lowest();
    }
    const Set side = legal.minus(Set::suit(cards::Spades));
    if (!side.empty()) return highestByRank(side);
    if (w.suit == cards::Spades) {
      const Card under = legal.below(w.rank, cards::Spades).highest();
      if (under.valid()) return under;
    }
  }
  return normalPlay(g, ctx, legal);
}

Card normalPlay(const Hand& g, const Ctx& ctx, const Set legal) {
  const bool setChance = ctx.oppNeed > 0 && ctx.remaining - ctx.oppNeed <= 1;
  const bool avoid = ctx.need <= 0 && !setChance;
  const int led = g.trick.ledSuit();
  if (led < 0) return lead(g, ctx, legal, !avoid);
  const Card w = g.trick.winningCard(cards::Spades);
  const bool partnerWinning = g.trick.winningSeat(cards::Spades) == ctx.partner;
  const Set follow = legal.of(led);
  const Set win = winners(g, legal);
  const bool last = g.trick.count == 3;

  if (avoid) {
    if (!follow.empty()) {
      if (w.suit != led) return follow.highest();
      const Card under = follow.below(w.rank, led).highest();
      if (under.valid()) return under;
      return last ? follow.highest() : follow.lowest();
    }
    const Set side = legal.minus(Set::suit(cards::Spades));
    if (!side.empty()) return highestByRank(side);
    if (w.suit == cards::Spades) {
      const Card under = legal.below(w.rank, cards::Spades).highest();
      if (under.valid()) return under;
    }
    return legal.lowest();
  }

  const bool partnerSafe = partnerWinning && (last || !canBeOvertaken(g, ctx, w));
  if (!follow.empty()) {
    if (partnerSafe || win.empty()) return follow.lowest();
    if (last) return win.lowest();
    Card list[13];
    const int n = win.list(list, 13);
    Card sure{};
    for (int i = 0; i < n; ++i) {
      if (!canBeOvertaken(g, ctx, list[i]) && (!sure.valid() || list[i].rank < sure.rank)) sure = list[i];
    }
    if (sure.valid()) return sure;
    if (g.trick.count == 1 || partnerWinning) return follow.lowest();
    return win.highest();
  }
  if (partnerSafe) return lowestSide(legal);
  const Set spadesWin = win.of(cards::Spades);
  const Card c = spadesWin.lowest();
  if (c.valid()) {
    if (!last) {
      Card list[13];
      const int n = spadesWin.list(list, 13);
      Card safe{};
      for (int i = 0; i < n; ++i) {
        if (!canBeOvertaken(g, ctx, list[i]) && (!safe.valid() || list[i].rank < safe.rank)) safe = list[i];
      }
      if (safe.valid()) return safe;
    }
    return c;
  }
  const Set side = legal.minus(Set::suit(cards::Spades));
  if (!side.empty()) {
    Card list[13];
    const int n = side.list(list, 13);
    Card best = list[0];
    int bestV = 1 << 20;
    for (int i = 0; i < n; ++i) {
      const int v = list[i].rank * 2 + side.countSuit(list[i].suit);
      if (v < bestV) {
        bestV = v;
        best = list[i];
      }
    }
    return best;
  }
  return legal.lowest();
}

bool nilWorthy(const Set h) {
  const Set sp = h.of(cards::Spades);
  if (sp.count() > 3) return false;
  const Card hi = sp.highest();
  if (hi.valid() && hi.rank >= 11) return false;
  if (sp.count() == 3 && hi.valid() && hi.rank >= 9) return false;
  for (int k = 0; k < 3; ++k) {
    const int s = SIDE[k];
    const Set cs = h.of(s);
    if (cs.contains(Card{14, static_cast<uint8_t>(s)})) return false;
    const int high = cs.above(10, s).count();
    const int low = cs.below(7, s).count();
    if (high > 0 && cs.count() <= 2) return false;
    if (high > low) return false;
  }
  return estimateTricks(h) <= 1.5f;
}

}  // namespace

float estimateTricks(const Set h) {
  float t = 0;
  const Set sp = h.of(cards::Spades);
  const int ns = sp.count();
  int used = 0;
  if (sp.contains(Card{14, cards::Spades})) {
    t += 1;
    ++used;
  }
  if (sp.contains(Card{13, cards::Spades})) {
    t += ns >= 2 ? 0.95f : 0.5f;
    ++used;
  }
  if (sp.contains(Card{12, cards::Spades})) {
    t += ns >= 3 ? 0.75f : 0.3f;
    ++used;
  }
  if (sp.contains(Card{11, cards::Spades}) && ns >= 4) {
    t += 0.4f;
    ++used;
  }
  if (ns > 3) t += (ns - 3) * 0.85f;
  int spare = (ns < 3 ? ns : 3) - used;
  if (spare < 0) spare = 0;
  for (int k = 0; k < 3; ++k) {
    const int s = SIDE[k];
    const Set cs = h.of(s);
    const int n = cs.count();
    const bool ace = cs.contains(Card{14, static_cast<uint8_t>(s)});
    if (ace) t += n <= 5 ? 0.95f : 0.7f;
    if (cs.contains(Card{13, static_cast<uint8_t>(s)})) t += n == 1 ? 0.15f : (n <= 4 ? (ace ? 0.85f : 0.6f) : 0.35f);
    if (cs.contains(Card{12, static_cast<uint8_t>(s)}) && n >= 3 && n <= 4) t += 0.2f;
    if (spare > 0) {
      if (n == 0) {
        const int r = spare < 2 ? spare : 2;
        t += r * 0.75f;
        spare -= r;
      } else if (n == 1) {
        t += 0.55f;
        spare -= 1;
      }
    }
  }
  return t;
}

Bid chooseBid(const Hand& g, const int seat) {
  const Set h = g.hands[seat];
  const Bid pb = g.bids[(seat + 2) & 3];
  const float est = estimateTricks(h);
  if (nilWorthy(h) && !(pb.made() && pb.isNil()) && (!pb.made() || pb.tricks >= 2)) return Bid{0, false};
  int bid = static_cast<int>(est + 0.1f + 0.5f);
  if (pb.made() && pb.isNil()) ++bid;
  if (bid < 1) bid = 1;
  if (bid > 13) bid = 13;
  return Bid{static_cast<int8_t>(bid), false};
}

Card choosePlay(const Hand& g, const int seat) {
  const Set legal = g.legal(seat);
  if (legal.count() == 1) return legal.lowest();
  Ctx ctx;
  ctx.seat = seat;
  ctx.partner = (seat + 2) & 3;
  ctx.team = team(seat);
  ctx.hand = g.hands[seat];
  ctx.outstanding = Set{Set::FULL}.minus(g.played).minus(ctx.hand);
  auto nilAlive = [&](const int s) { return g.bids[s].made() && g.bids[s].isNil() && g.won[s] == 0; };
  ctx.myNil = nilAlive(seat);
  ctx.partnerNil = nilAlive(ctx.partner);
  ctx.oppNil = nilAlive((seat + 1) & 3) ? (seat + 1) & 3 : (nilAlive((seat + 3) & 3) ? (seat + 3) & 3 : -1);
  ctx.need = g.contract(ctx.team) - g.teamTricks(ctx.team);
  ctx.oppNeed = g.contract(1 - ctx.team) - g.teamTricks(1 - ctx.team);
  ctx.remaining = 13 - g.tricksPlayed;
  if (ctx.myNil) return nilPlay(g, ctx, legal);
  if (ctx.partnerNil) return coverPlay(g, ctx, legal);
  if (ctx.oppNil >= 0 && ctx.need < ctx.remaining - 1) return setNilPlay(g, ctx, legal, ctx.oppNil);
  return normalPlay(g, ctx, legal);
}

}  // namespace ai
}  // namespace spades
