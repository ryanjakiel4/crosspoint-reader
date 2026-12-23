#pragma once
#include <cstdint>

#include "Cards.h"

// Contract bridge for four: you (South) and North against West and East. Natural bidding
// (1NT 15-17, five-card majors, weak twos, 2C strong, limit raises, simple rebids and overcalls),
// play with a trick-taking bot, duplicate-style scoring per deal, vulnerability rotating by deal.
namespace bridge {

using cards::Card;
using cards::Set;
using cards::Trick;

enum Strain : uint8_t { CLUBS = 0, DIAMONDS = 1, HEARTS = 2, SPADES = 3, NOTRUMP = 4 };
// Card suit (cards::Suit order) for a strain; -1 for notrump.
inline int strainSuit(const int s) { return s == HEARTS ? 3 : (s == SPADES ? 2 : (s == NOTRUMP ? -1 : s)); }
inline int suitStrain(const int suit) { return suit == 3 ? HEARTS : (suit == 2 ? SPADES : suit); }
const char* strainName(int s);  // "C" "D" "H" "S" "NT"
const char* strainLong(int s);  // "clubs" ...

struct Call {
  uint8_t level = 0;  // 0 = pass
  uint8_t strain = 0;
  bool isPass() const { return level == 0; }
  int rank() const { return level == 0 ? -1 : (level - 1) * 5 + strain; }
  bool operator==(const Call& o) const { return level == o.level && strain == o.strain; }
};
void callLabel(Call c, char* out, int cap);

struct Deal {
  Set hands[4];
  uint8_t dealer = 0;
  uint8_t vulnerable = 0;  // bit 0 NS, bit 1 EW
  Call auction[40];
  uint8_t auctionLen = 0;
  uint8_t turn = 0;
  // Contract (valid once bidding is over and not passed out).
  int8_t level = 0, strain = -1, declarer = -1;
  bool passedOut = false;
  // Play.
  Trick trick, lastTrick;
  bool hasLastTrick = false;
  uint8_t tricksPlayed = 0;
  uint8_t won[4] = {0, 0, 0, 0};
  uint8_t voids[4] = {0, 0, 0, 0};
  Set played;

  void deal(int dealNumber, int dealerSeat, uint32_t seed);
  bool bidding() const { return !biddingOver(); }
  bool biddingOver() const;
  Call highestBid(int& bySeat) const;
  bool legalCall(Call c) const;
  void makeCall(Call c);
  int trump() const { return strainSuit(strain); }
  int dummy() const { return declarer < 0 ? -1 : (declarer + 2) & 3; }
  Set legal(int seat) const;
  int play(Card c);  // winner when the trick completes, else -1
  bool isOver() const { return tricksPlayed == 13 || passedOut; }
  int declarerTricks() const { return declarer < 0 ? 0 : won[declarer] + won[(declarer + 2) & 3]; }
  bool vulnerableFor(const int seat) const { return (vulnerable >> (seat & 1)) & 1; }
  // Score for the declaring side (positive = made), duplicate style without doubles.
  int score() const;
  static int scoreFor(int level, int strain, int tricksWon, bool vul);
  // Seat on turn is declarer's side and plays dummy's cards too.
  int handOnTurn() const { return turn; }
  int controller(const int seat) const { return seat == dummy() ? declarer : seat; }
};

namespace ai {
int hcp(Set hand);
Call chooseCall(const Deal& d, int seat);
Card choosePlay(const Deal& d, int seat);
}  // namespace ai

}  // namespace bridge
