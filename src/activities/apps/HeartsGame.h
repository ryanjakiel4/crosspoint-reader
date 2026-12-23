#pragma once
#include <cstdint>

#include "Cards.h"

// Hearts rules and the heuristic bot, ported from the X3 Sim (the Monte Carlo refinement is left
// out: a playout costs about 100 ms on the ESP32-C3). Seats: 0 you, 1 West, 2 North, 3 East.
namespace hearts {

using cards::Card;
using cards::Set;
using cards::Trick;

enum Pass : uint8_t { Left = 0, Right = 1, Across = 2, Keep = 3 };
inline Pass passForHand(const int n) { return static_cast<Pass>(n % 4); }
inline int passTarget(const Pass p, const int seat) {
  switch (p) {
    case Left:
      return (seat + 1) & 3;
    case Right:
      return (seat + 3) & 3;
    case Across:
      return (seat + 2) & 3;
    default:
      return seat;
  }
}
const char* passLabel(Pass p);

const Card QUEEN_OF_SPADES{12, cards::Spades};
const Card TWO_OF_CLUBS{2, cards::Clubs};
inline int points(const Card c) { return c.suit == cards::Hearts ? 1 : (c == QUEEN_OF_SPADES ? 13 : 0); }

struct Hand {
  Set hands[4];
  Pass pass = Keep;
  Set passed[4];  // cards each seat passed
  Trick trick;
  Trick lastTrick;
  bool hasLastTrick = false;
  uint8_t turn = 0;
  uint8_t tricksPlayed = 0;
  bool heartsBroken = false;
  Set played;
  uint8_t voids[4] = {0, 0, 0, 0};  // bit per suit a seat has shown out of
  int8_t pts[4] = {0, 0, 0, 0};

  void deal(int handNumber, uint32_t seed);
  bool isPassing() const { return pass != Keep && passed[0].empty() && passed[1].empty(); }
  bool isOver() const { return tricksPlayed == 13; }
  void applyPasses(const Set picks[4]);
  Set legal(int seat) const;
  // Plays a card for the seat on turn; returns the winner when a trick completes, else -1.
  int play(Card c);
  int moonShooter() const;
  void handScores(int out[4]) const;

 private:
  void startPlay();
};

struct Match {
  int target = 100;
  int totals[4] = {0, 0, 0, 0};
  int8_t history[40][4];
  uint8_t handNumber = 0;
  void record(const int scores[4]);
  bool isOver() const;
  int winner() const;
};

namespace ai {
// Three cards to pass (written to out[3]).
void choosePass(Set hand, Card out[3]);
Card choosePlay(const Hand& g, int seat);
}  // namespace ai

}  // namespace hearts
