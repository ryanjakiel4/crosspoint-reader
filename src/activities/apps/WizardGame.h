#pragma once
#include <cstdint>

#include "Cards.h"

// Wizard (Ken Fisher's trick-taking game) for four players. The 60-card deck is the 52 standard
// cards plus four Wizards and four Jesters; those use suit 4 (rank 2..5 Wizard, 6..9 Jester).
// Round n deals n cards each; the next card sets trump (Jester: none, Wizard: the dealer picks).
// Exact bid: 20 + 10 per trick; otherwise -10 per trick over or under.
namespace wizard {

using cards::Card;
using cards::Set;

constexpr int SPECIAL = 4;
inline bool isWizard(const Card c) { return c.suit == SPECIAL && c.rank <= 5; }
inline bool isJester(const Card c) { return c.suit == SPECIAL && c.rank >= 6; }
inline bool isSpecial(const Card c) { return c.suit == SPECIAL; }
inline Card cardAt(const int deckIndex) {
  return deckIndex < 52 ? cards::fromIndex(deckIndex) : Card{static_cast<uint8_t>(deckIndex - 52 + 2), SPECIAL};
}

struct Trick {
  uint8_t leader = 0, count = 0;
  Card played[4];
  bool complete() const { return count == 4; }
  int seatAt(const int i) const { return (leader + i) & 3; }
  Card cardOf(const int seat) const {
    const int i = (seat - leader + 4) & 3;
    return i < count ? played[i] : Card{};
  }
  // Suit that must be followed: the first non-Jester card's suit, or -1 when none yet or when a
  // Wizard was led (then anything goes).
  int ledSuit() const;
  bool wizardLed() const { return count > 0 && isWizard(played[0]); }
  int winningIndex(int trump) const;
  int winningSeat(const int trump) const { return seatAt(winningIndex(trump)); }
  Card winningCard(const int trump) const { return count ? played[winningIndex(trump)] : Card{}; }
};

struct Round {
  Set hands[4];
  uint8_t number = 1;  // cards each
  uint8_t dealer = 3;
  int8_t trump = -1;  // -1 none
  Card trumpCard;     // invalid when the deck ran out
  bool dealerPicksTrump = false;
  int8_t bids[4] = {-1, -1, -1, -1};
  uint8_t won[4] = {0, 0, 0, 0};
  uint8_t turn = 0;
  uint8_t tricksPlayed = 0;
  Trick trick, lastTrick;
  bool hasLastTrick = false;
  Set played;
  uint8_t voids[4] = {0, 0, 0, 0};

  void deal(int roundNumber, int dealerSeat, uint32_t seed);
  void setTrump(int suit) {
    trump = static_cast<int8_t>(suit);
    dealerPicksTrump = false;
  }
  bool isBidding() const;
  bool isOver() const { return tricksPlayed == number; }
  void bid(int tricks);
  Set legal(int seat) const;
  int play(Card c);  // winner when the trick completes, else -1
  int bidTotal() const;
  static int score(const int bid, const int won) {
    return bid == won ? 20 + 10 * won : -10 * (bid > won ? bid - won : won - bid);
  }
};

struct Match {
  int rounds = 15;
  int totals[4] = {0, 0, 0, 0};
  int16_t history[15][4];
  uint8_t roundNumber = 0;  // rounds finished
  uint8_t dealer = 3;
  void record(const Round& r);
  bool isOver() const { return roundNumber >= rounds; }
  int leader() const;
};

namespace ai {
int chooseTrump(Set hand);
int chooseBid(const Round& r, int seat);
Card choosePlay(const Round& r, int seat);
}  // namespace ai

}  // namespace wizard
