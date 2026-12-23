#pragma once
#include <cstdint>

#include "Cards.h"

// Partnership Spades rules and bots, ported from the X3 Sim. Seats 0 (you) and 2 (North) are
// team 0; 1 (West) and 3 (East) are team 1. Spades are trump.
namespace spades {

using cards::Card;
using cards::Set;
using cards::Trick;

struct Bid {
  int8_t tricks = -1;  // -1 = not bid yet
  bool blind = false;
  bool made() const { return tricks >= 0; }
  bool isNil() const { return tricks == 0; }
  void label(char* out, int cap) const;
  void shortLabel(char* out, int cap) const;
};

inline int team(const int seat) { return seat & 1; }

struct Hand {
  Set hands[4];
  uint8_t dealer = 3;
  Bid bids[4];
  Trick trick;
  Trick lastTrick;
  bool hasLastTrick = false;
  uint8_t turn = 0;
  uint8_t tricksPlayed = 0;
  bool spadesBroken = false;
  Set played;
  uint8_t voids[4] = {0, 0, 0, 0};
  uint8_t won[4] = {0, 0, 0, 0};

  void deal(int dealerSeat, uint32_t seed);
  bool isBidding() const;
  bool isOver() const { return tricksPlayed == 13; }
  void bid(Bid b);
  Set legal(int seat) const;
  int play(Card c);  // winner seat when a trick completes, else -1
  int contract(int t) const;
  int teamTricks(const int t) const { return won[t] + won[t + 2]; }
};

struct TeamScore {
  int score = 0;
  int bags = 0;
};

struct HandResult {
  int contract = 0, tricks = 0;
  bool made = true;
  int contractPoints = 0, bagsAdded = 0, bagPenalty = 0, nilPoints = 0;
  char lines[4][40];
  uint8_t lineCount = 0;
  int total() const { return contractPoints + bagPenalty + nilPoints; }
};

struct Match {
  int target = 500;
  int floor = -200;
  TeamScore teams[2];
  int16_t history[40][2];
  uint8_t handNumber = 0;
  uint8_t dealer = 3;
  bool blindNilAllowed(const int t) const { return teams[1 - t].score - teams[t].score >= 100; }
  int winner() const;  // -1 none
  bool isOver() const { return winner() >= 0; }
  void record(const Hand& g, HandResult out[2]);
};

namespace ai {
float estimateTricks(Set h);
Bid chooseBid(const Hand& g, int seat);
Card choosePlay(const Hand& g, int seat);
}  // namespace ai

}  // namespace spades
