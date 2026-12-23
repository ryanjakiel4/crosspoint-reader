#include "BridgeGame.h"

#include <cstdio>
#include <cstring>

namespace bridge {

const char* strainName(const int s) {
  static const char* const N[5] = {"C", "D", "H", "S", "NT"};
  return s >= 0 && s < 5 ? N[s] : "?";
}

const char* strainLong(const int s) {
  static const char* const N[5] = {"clubs", "diamonds", "hearts", "spades", "notrump"};
  return s >= 0 && s < 5 ? N[s] : "?";
}

void callLabel(const Call c, char* out, const int cap) {
  if (c.isPass()) {
    snprintf(out, cap, "Pass");
  } else {
    snprintf(out, cap, "%d%s", c.level, strainName(c.strain));
  }
}

void Deal::deal(const int dealNumber, const int dealerSeat, const uint32_t seed) {
  *this = Deal{};
  cards::deal4(seed, hands);
  dealer = dealerSeat;
  static const uint8_t VUL[4] = {0, 1, 2, 3};  // none, NS, EW, both
  vulnerable = VUL[(dealNumber - 1) & 3];
  turn = dealer;
}

bool Deal::biddingOver() const {
  if (auctionLen >= 4) {
    bool allPass = true;
    for (int i = 0; i < auctionLen && allPass; ++i) allPass = auction[i].isPass();
    if (allPass) return true;
  }
  if (auctionLen < 4) return false;
  bool anyBid = false;
  for (int i = 0; i < auctionLen; ++i) anyBid |= !auction[i].isPass();
  if (!anyBid) return false;
  return auction[auctionLen - 1].isPass() && auction[auctionLen - 2].isPass() && auction[auctionLen - 3].isPass();
}

Call Deal::highestBid(int& bySeat) const {
  bySeat = -1;
  Call best;
  for (int i = 0; i < auctionLen; ++i) {
    if (!auction[i].isPass()) {
      best = auction[i];
      bySeat = (dealer + i) & 3;
    }
  }
  return best;
}

bool Deal::legalCall(const Call c) const {
  if (c.isPass()) return true;
  if (c.level < 1 || c.level > 7 || c.strain > NOTRUMP) return false;
  int by;
  const Call h = highestBid(by);
  return c.rank() > h.rank();
}

void Deal::makeCall(const Call c) {
  if (auctionLen >= 40) return;
  auction[auctionLen++] = c;
  turn = (turn + 1) & 3;
  if (!biddingOver()) return;
  int by;
  const Call h = highestBid(by);
  if (by < 0) {
    passedOut = true;
    return;
  }
  level = h.level;
  strain = h.strain;
  // Declarer: the first player of that side who bid the strain.
  for (int i = 0; i < auctionLen; ++i) {
    const int s = (dealer + i) & 3;
    if (!auction[i].isPass() && auction[i].strain == h.strain && (s & 1) == (by & 1)) {
      declarer = s;
      break;
    }
  }
  turn = (declarer + 1) & 3;
  trick = Trick{};
  trick.leader = turn;
}

Set Deal::legal(const int seat) const {
  const Set h = hands[seat];
  const int led = trick.ledSuit();
  if (led < 0) return h;
  const Set follow = h.of(led);
  return follow.empty() ? h : follow;
}

int Deal::play(const Card c) {
  const int seat = turn;
  const int led = trick.ledSuit();
  if (led >= 0 && c.suit != led) voids[seat] |= 1 << led;
  hands[seat].remove(c);
  played.insert(c);
  trick.played[trick.count++] = c;
  if (!trick.complete()) {
    turn = (seat + 1) & 3;
    return -1;
  }
  const int w = trick.winningSeat(trump());
  ++won[w];
  lastTrick = trick;
  hasLastTrick = true;
  ++tricksPlayed;
  trick = Trick{};
  trick.leader = w;
  turn = w;
  return w;
}

int Deal::scoreFor(const int level, const int strain, const int tricksWon, const bool vul) {
  const int need = 6 + level;
  if (tricksWon < need) return -(need - tricksWon) * (vul ? 100 : 50);
  int per = strain == NOTRUMP ? 30 : (strain >= HEARTS ? 30 : 20);
  int contract = per * level + (strain == NOTRUMP ? 10 : 0);
  int total = contract + (tricksWon - need) * per;
  total += contract >= 100 ? (vul ? 500 : 300) : 50;
  if (level == 6) total += vul ? 750 : 500;
  if (level == 7) total += vul ? 1500 : 1000;
  return total;
}

int Deal::score() const {
  if (declarer < 0) return 0;
  return scoreFor(level, strain, declarerTricks(), vulnerableFor(declarer));
}

// ---- Bidding bot ----

namespace ai {

int hcp(const Set hand) {
  int p = 0;
  for (int s = 0; s < 4; ++s) {
    for (int r = 11; r <= 14; ++r) {
      if (hand.contains(Card{static_cast<uint8_t>(r), static_cast<uint8_t>(s)})) p += r - 10;
    }
  }
  return p;
}

namespace {

struct Shape {
  int len[4];  // by cards suit
  int hcp;
  bool balanced;
  int longest;  // cards suit
  int longestLen;
  int shortness;  // distribution points: 3 void, 2 singleton, 1 doubleton
};

Shape shapeOf(const Set hand) {
  Shape s;
  s.hcp = hcp(hand);
  int single = 0, doubles = 0, voids = 0;
  s.longest = 2;
  s.longestLen = -1;
  s.shortness = 0;
  // Prefer spades, then hearts, then diamonds, then clubs when lengths tie (majors first).
  const int order[4] = {2, 3, 1, 0};
  for (int k = 0; k < 4; ++k) {
    const int su = order[k];
    s.len[su] = hand.countSuit(su);
    if (s.len[su] > s.longestLen) {
      s.longestLen = s.len[su];
      s.longest = su;
    }
    if (s.len[su] == 0) {
      ++voids;
      s.shortness += 3;
    } else if (s.len[su] == 1) {
      ++single;
      s.shortness += 2;
    } else if (s.len[su] == 2) {
      ++doubles;
      s.shortness += 1;
    }
  }
  s.balanced = voids == 0 && single == 0 && doubles <= 1;
  return s;
}

// Calls made by each seat in order, for reading the auction.
struct Auction {
  Call bySeat[4][8];
  int count[4] = {0, 0, 0, 0};
  int opener = -1;  // first seat that bid
  Call opening;
  int highBy = -1;
  Call high;
};

Auction readAuction(const Deal& d) {
  Auction a;
  for (int i = 0; i < d.auctionLen; ++i) {
    const int s = (d.dealer + i) & 3;
    if (a.count[s] < 8) a.bySeat[s][a.count[s]++] = d.auction[i];
    if (!d.auction[i].isPass()) {
      if (a.opener < 0) {
        a.opener = s;
        a.opening = d.auction[i];
      }
      a.high = d.auction[i];
      a.highBy = s;
    }
  }
  return a;
}

Call lastBidOf(const Auction& a, const int seat) {
  for (int i = a.count[seat] - 1; i >= 0; --i) {
    if (!a.bySeat[seat][i].isPass()) return a.bySeat[seat][i];
  }
  return Call{};
}

int bidsMade(const Auction& a, const int seat) {
  int n = 0;
  for (int i = 0; i < a.count[seat]; ++i) n += !a.bySeat[seat][i].isPass();
  return n;
}

Call make(const int level, const int strain) { return Call{static_cast<uint8_t>(level), static_cast<uint8_t>(strain)}; }

// Lowest legal level for a strain.
int cheapestLevel(const Deal& d, const int strain) {
  for (int l = 1; l <= 7; ++l) {
    if (d.legalCall(make(l, strain))) return l;
  }
  return 8;
}

Call gameIn(const int strain) {
  return strain == NOTRUMP ? make(3, NOTRUMP) : (strain >= HEARTS ? make(4, strain) : make(5, strain));
}

// Partner's point range midpoint from their last call in context.
int partnerEstimate(const Call partnerCall, const Call myOpening, const bool partnerRaised) {
  if (partnerCall.isPass()) return 0;
  if (partnerRaised) {
    if (partnerCall.level == 2) return 7;
    if (partnerCall.level == 3) return 11;
    return 14;
  }
  if (partnerCall.strain == NOTRUMP) {
    if (partnerCall.level == 1) return 7;
    if (partnerCall.level == 2) return myOpening.strain == NOTRUMP ? 9 : 12;
    return 14;
  }
  return partnerCall.level == 1 ? 8 : 12;
}

Call opening(const Deal& d, const Shape& s) {
  if (s.hcp >= 22) return make(2, CLUBS);
  if (s.balanced && s.hcp >= 20 && s.hcp <= 21) return make(2, NOTRUMP);
  if (s.balanced && s.hcp >= 15 && s.hcp <= 17) return make(1, NOTRUMP);
  if (s.hcp >= 12 || (s.hcp >= 11 && s.longestLen >= 6)) {
    if (s.len[2] >= 5 && s.len[2] >= s.len[3]) return make(1, SPADES);
    if (s.len[3] >= 5) return make(1, HEARTS);
    // Minors: the longer; 3-3 clubs, 4-4 diamonds.
    if (s.len[1] > s.len[0]) return make(1, DIAMONDS);
    if (s.len[0] > s.len[1]) return make(1, CLUBS);
    return s.len[1] == 4 ? make(1, DIAMONDS) : make(1, CLUBS);
  }
  if (s.hcp >= 6 && s.hcp <= 10 && s.longestLen >= 6 && s.longest != 0) return make(2, suitStrain(s.longest));
  (void)d;
  return Call{};
}

Call response(const Deal& d, const Shape& s, const Call open) {
  if (open.strain == NOTRUMP && open.level == 1) {
    if (s.hcp >= 10 && (s.len[2] >= 5 || s.len[3] >= 5)) return gameIn(s.len[2] >= s.len[3] ? SPADES : HEARTS);
    if (s.hcp >= 10) return make(3, NOTRUMP);
    if (s.hcp >= 8) return make(2, NOTRUMP);
    return Call{};
  }
  if (open.strain == NOTRUMP && open.level == 2) {
    if (s.hcp >= 5 && (s.len[2] >= 5 || s.len[3] >= 5)) return gameIn(s.len[2] >= s.len[3] ? SPADES : HEARTS);
    return s.hcp >= 5 ? make(3, NOTRUMP) : Call{};
  }
  if (open.level == 2 && open.strain == CLUBS) {
    if (s.hcp >= 8 && s.longestLen >= 5)
      return make(2 + (suitStrain(s.longest) < DIAMONDS ? 1 : 0),
                  suitStrain(s.longest) == CLUBS ? 3 : suitStrain(s.longest));
    return make(2, DIAMONDS);
  }
  if (open.level == 2) {  // weak two
    const int su = strainSuit(open.strain);
    if (s.hcp >= 14 && s.len[su] >= 2) return gameIn(open.strain);
    if (s.hcp >= 8 && s.len[su] >= 3) return make(3, open.strain);
    return Call{};
  }
  // One of a suit.
  const int su = strainSuit(open.strain);
  const bool major = open.strain >= HEARTS;
  const bool support = s.len[su] >= (major ? 3 : 4);
  if (support) {
    const int pts = s.hcp + s.shortness;
    if (pts >= 13) return major ? gameIn(open.strain) : (s.balanced ? make(3, NOTRUMP) : gameIn(open.strain));
    if (pts >= 10) return make(3, open.strain);
    if (pts >= 6) return make(2, open.strain);
    return Call{};
  }
  if (s.hcp < 6) return Call{};
  // New suit at the one level, up the line, four cards or more.
  for (int st = open.strain + 1; st < NOTRUMP; ++st) {
    if (s.len[strainSuit(st)] >= 4 && d.legalCall(make(1, st))) return make(1, st);
  }
  if (s.hcp >= 10) {
    // Two over one: a five-card suit below the opened suit, else the longest.
    for (int st = open.strain - 1; st >= CLUBS; --st) {
      if (s.len[strainSuit(st)] >= 5 && d.legalCall(make(2, st))) return make(2, st);
    }
    if (s.hcp >= 13 && s.balanced) return make(3, NOTRUMP);
    if (s.longestLen >= 4 && suitStrain(s.longest) != open.strain) {
      const int st = suitStrain(s.longest);
      const int lvl = cheapestLevel(d, st);
      if (lvl <= 2) return make(lvl, st);
    }
    return make(s.hcp >= 13 ? 3 : 2, NOTRUMP);
  }
  return make(1, NOTRUMP);
}

Call openerRebid(const Deal& d, const Shape& s, const Auction& a, const int seat) {
  const int partner = (seat + 2) & 3;
  const Call mine = a.opening;
  const Call resp = lastBidOf(a, partner);
  if (resp.isPass()) return Call{};
  const bool raised = resp.strain == mine.strain && mine.strain != NOTRUMP;
  const int est = partnerEstimate(resp, mine, raised);
  const int total = s.hcp + est;
  const bool gameAlready = resp.rank() >= gameIn(resp.strain).rank();
  if (gameAlready) {
    if (total >= 33 && d.legalCall(make(6, resp.strain))) return make(6, resp.strain);
    return Call{};
  }
  if (raised) {
    if (total >= 25) return gameIn(mine.strain);
    if (resp.level == 2 && s.hcp >= 16 && d.legalCall(make(3, mine.strain))) return make(3, mine.strain);
    return Call{};
  }
  if (mine.strain == NOTRUMP) {
    if (resp.strain == NOTRUMP) {
      // 2NT invite.
      return s.hcp >= 17 ? make(3, NOTRUMP) : Call{};
    }
    return Call{};
  }
  if (resp.strain == NOTRUMP) {
    if (resp.level == 1) {
      if (s.hcp >= 19 && s.balanced) return make(3, NOTRUMP);
      if (s.hcp >= 16 && s.balanced && d.legalCall(make(2, NOTRUMP))) return make(2, NOTRUMP);
      if (s.longestLen >= 6 && d.legalCall(make(2, suitStrain(s.longest)))) return make(2, suitStrain(s.longest));
      return Call{};
    }
    if (total >= 25) return make(3, NOTRUMP);
    return Call{};
  }
  // Partner bid a new suit: raise with four, else rebid.
  const int rsu = strainSuit(resp.strain);
  if (s.len[rsu] >= 4) {
    if (total >= 25) return gameIn(resp.strain);
    const int lvl = cheapestLevel(d, resp.strain);
    return lvl <= 3 ? make(lvl, resp.strain) : Call{};
  }
  if (s.balanced) {
    if (s.hcp >= 19) return make(3, NOTRUMP);
    const int lvl = cheapestLevel(d, NOTRUMP);
    return lvl <= 2 ? make(lvl, NOTRUMP) : Call{};
  }
  if (s.longestLen >= 6 || s.len[strainSuit(mine.strain)] >= 6) {
    const int st = suitStrain(s.longest);
    const int lvl = cheapestLevel(d, st);
    if (lvl <= 3) return make(lvl, st);
  }
  // Second suit at a cheap level.
  for (int st = CLUBS; st < NOTRUMP; ++st) {
    if (st == mine.strain || st == resp.strain) continue;
    if (s.len[strainSuit(st)] >= 4 && cheapestLevel(d, st) <= 2) return make(cheapestLevel(d, st), st);
  }
  const int lvl = cheapestLevel(d, NOTRUMP);
  return lvl <= 2 ? make(lvl, NOTRUMP) : Call{};
}

Call responderRebid(const Deal& d, const Shape& s, const Auction& a, const int seat) {
  const int partner = (seat + 2) & 3;
  const Call last = lastBidOf(a, partner);
  if (last.isPass()) return Call{};
  const Call myFirst = a.bySeat[seat][0].isPass() ? lastBidOf(a, seat) : a.bySeat[seat][0];
  if (last.rank() >= gameIn(last.strain).rank()) return Call{};
  // Opener's estimate: 13-15 after a minimum rebid, 16-18 after a jump / 2NT, 19+ after 3NT.
  int est = 13;
  if (last.strain == NOTRUMP && last.level == 2) est = 17;
  if (last.level >= 3) est = 17;
  const int total = s.hcp + est;
  // An agreed suit: the suit both of us have bid, or partner raised my suit.
  int agreed = -1;
  if (last.strain != NOTRUMP && last.strain == myFirst.strain) agreed = last.strain;
  if (last.strain != NOTRUMP && s.len[strainSuit(last.strain)] >= 3 && last.strain == a.opening.strain)
    agreed = last.strain;
  if (total >= 25) {
    if (agreed >= 0 && agreed >= HEARTS) return gameIn(agreed);
    if (s.balanced || agreed < 0) return make(3, NOTRUMP);
    return gameIn(agreed);
  }
  if (total >= 23 && agreed >= 0 && cheapestLevel(d, agreed) <= 3) return make(cheapestLevel(d, agreed), agreed);
  return Call{};
}

Call competing(const Deal& d, const Shape& s, const Auction& a, const int seat) {
  const int partner = (seat + 2) & 3;
  const Call partnerBid = lastBidOf(a, partner);
  if (!partnerBid.isPass()) {
    // Support partner's overcall.
    if (partnerBid.strain != NOTRUMP) {
      const int su = strainSuit(partnerBid.strain);
      if (s.len[su] >= 3) {
        if (s.hcp >= 12 && partnerBid.strain >= HEARTS) return gameIn(partnerBid.strain);
        if (s.hcp >= 8) {
          const int lvl = cheapestLevel(d, partnerBid.strain);
          if (lvl <= 3) return make(lvl, partnerBid.strain);
        }
      }
    }
    return Call{};
  }
  if (bidsMade(a, seat) > 0) return Call{};
  // Overcall.
  if (s.balanced && s.hcp >= 15 && s.hcp <= 18 && d.legalCall(make(1, NOTRUMP))) return make(1, NOTRUMP);
  if (s.longestLen >= 5 && s.hcp >= 8) {
    const int st = suitStrain(s.longest);
    const int lvl = cheapestLevel(d, st);
    if (lvl == 1 || (lvl == 2 && s.hcp >= 10) || (lvl == 3 && s.hcp >= 13 && s.longestLen >= 6)) return make(lvl, st);
  }
  return Call{};
}

}  // namespace

Call chooseCall(const Deal& d, const int seat) {
  const Shape s = shapeOf(d.hands[seat]);
  const Auction a = readAuction(d);
  Call c;
  if (a.opener < 0) {
    c = opening(d, s);
  } else if ((a.opener & 1) == (seat & 1)) {
    // Our side opened.
    if (a.opener == seat) {
      c = openerRebid(d, s, a, seat);
    } else if (bidsMade(a, seat) == 0 && a.count[seat] == 0) {
      c = response(d, s, a.opening);
    } else if (bidsMade(a, seat) == 0) {
      // Passed once already: only compete with a fit.
      c = Call{};
    } else {
      c = responderRebid(d, s, a, seat);
    }
    // A bid must still beat the opponents' interference.
    if (!c.isPass() && !d.legalCall(c)) {
      const int lvl = cheapestLevel(d, c.strain);
      c = lvl <= c.level + 1 && lvl <= 4 ? make(lvl, c.strain) : Call{};
    }
  } else {
    c = competing(d, s, a, seat);
  }
  if (!c.isPass() && !d.legalCall(c)) c = Call{};
  return c;
}

// ---- Play bot ----

namespace {

bool isTop(const Card c, const Set outstanding) { return outstanding.above(c.rank, c.suit).empty(); }

Set winners(const Deal& d, const Set legal) {
  const int led = d.trick.ledSuit();
  if (led < 0) return legal;
  const int trump = d.trump();
  const Card w = d.trick.winningCard(trump);
  const Set follow = legal.of(led);
  if (w.suit == led) {
    if (!follow.empty()) return follow.above(w.rank, led);
    return trump >= 0 ? legal.of(trump) : Set{};
  }
  // The trick is already trumped.
  if (!follow.empty()) return Set{};
  return trump >= 0 ? legal.of(trump).above(w.rank, trump) : Set{};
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

Card cheapest(const Set s, const int trump) {
  Card list[13];
  const int n = s.list(list, 13);
  Card best = list[0];
  int bestV = 1 << 20;
  for (int i = 0; i < n; ++i) {
    const int v = list[i].rank + (list[i].suit == trump ? 20 : 0);
    if (v < bestV) {
      bestV = v;
      best = list[i];
    }
  }
  return best;
}

// Longest side suit (not trump) in the hand, cards suit; -1 when none.
int longestSide(const Set hand, const int trump) {
  int best = -1, bestLen = 0;
  for (int s = 0; s < 4; ++s) {
    if (s == trump) continue;
    const int n = hand.countSuit(s);
    if (n > bestLen) {
      bestLen = n;
      best = s;
    }
  }
  return best;
}

Card lead(const Deal& d, const int seat, const Set legal, const Set outstanding, const bool declaring) {
  const int trump = d.trump();
  const Set hand = d.hands[seat];
  if (declaring && trump >= 0) {
    // Draw trumps while the opponents may still hold some and we are not short.
    const int partner = (seat + 2) & 3;
    const int ours = hand.countSuit(trump) + d.hands[partner].countSuit(trump);
    const int theirs = outstanding.countSuit(trump) - d.hands[partner].countSuit(trump);
    if (theirs > 0 && ours >= theirs && legal.has(trump)) {
      const Card hi = legal.of(trump).highest();
      return isTop(hi, outstanding.minus(d.hands[partner])) ? hi : legal.of(trump).lowest();
    }
  }
  // Cash a sure winner in a side suit.
  Card list[13];
  const int n = legal.list(list, 13);
  Card top{};
  for (int i = 0; i < n; ++i) {
    if (list[i].suit == trump) continue;
    if (isTop(list[i], outstanding) && (!top.valid() || list[i].rank > top.rank)) top = list[i];
  }
  if (top.valid() && (declaring || trump < 0 || outstanding.countSuit(top.suit) > 0)) return top;
  // Defender: a sequence top or fourth best of the longest suit; declarer the same.
  const int side = longestSide(legal, trump);
  if (side >= 0) {
    const Set suit = legal.of(side);
    const Card hi = suit.highest();
    if (hi.rank >= 10 && suit.contains(Card{static_cast<uint8_t>(hi.rank - 1), static_cast<uint8_t>(side)})) return hi;
    Card cards[13];
    const int m = suit.list(cards, 13);
    if (m >= 4) return cards[m - 4];
    return suit.lowest();
  }
  return legal.lowest();
}

}  // namespace

Card choosePlay(const Deal& d, const int seat) {
  const Set legal = d.legal(seat);
  if (legal.count() == 1) return legal.lowest();
  const int trump = d.trump();
  const int partner = (seat + 2) & 3;
  const bool declaring = seat == d.declarer || seat == d.dummy();
  const Set outstanding = Set{Set::FULL}.minus(d.played).minus(d.hands[seat]);
  const int led = d.trick.ledSuit();
  if (led < 0) return lead(d, seat, legal, outstanding, declaring);

  const Card w = d.trick.winningCard(trump);
  const int winnerSeat = d.trick.winningSeat(trump);
  const bool partnerWinning = winnerSeat == partner;
  const Set follow = legal.of(led);
  const Set win = winners(d, legal);
  const bool last = d.trick.count == 3;
  // Can a later player beat `card`?
  auto overtakable = [&](const Card card) {
    if (last) return false;
    Set later;
    for (int i = d.trick.count + 1; i <= 3; ++i) later = later | d.hands[d.trick.seatAt(i)];
    later = later.minus(d.hands[partner]);  // partner will not overtake on purpose
    if (!later.above(card.rank, card.suit).empty()) return true;
    if (trump >= 0 && card.suit != trump) {
      for (int i = d.trick.count + 1; i <= 3; ++i) {
        const int s = d.trick.seatAt(i);
        if (s != partner && !d.hands[s].has(led) && d.hands[s].has(trump)) return true;
      }
    }
    return false;
  };
  const bool partnerSafe = partnerWinning && !overtakable(w);
  if (!follow.empty()) {
    if (partnerSafe || win.empty()) return follow.lowest();
    if (last) return win.lowest();
    Card list[13];
    const int n = win.list(list, 13);
    Card sure{};
    for (int i = 0; i < n; ++i) {
      if (!overtakable(list[i]) && (!sure.valid() || list[i].rank < sure.rank)) sure = list[i];
    }
    if (sure.valid()) return sure;
    if (d.trick.count == 1 || partnerWinning) return follow.lowest();  // second hand low
    return win.highest();                                              // third hand high
  }
  // Void in the led suit.
  if (partnerSafe) return cheapest(legal, trump);
  const Set trumpWin = trump >= 0 ? win.of(trump) : Set{};
  if (!trumpWin.empty()) {
    Card list[13];
    const int n = trumpWin.list(list, 13);
    Card safe{};
    for (int i = 0; i < n; ++i) {
      if (!overtakable(list[i]) && (!safe.valid() || list[i].rank < safe.rank)) safe = list[i];
    }
    return safe.valid() ? safe : trumpWin.lowest();
  }
  // Discard: lowest of the shortest side suit.
  const Set side = trump >= 0 ? legal.minus(Set::suit(trump)) : legal;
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
  return lowestByRank(legal);
  (void)highestByRank;
}

}  // namespace ai
}  // namespace bridge
