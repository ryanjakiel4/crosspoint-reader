#pragma once
#include "X3AppActivity.h"

// Outbid: both sides have the same units; each round both commit some in secret, the higher bid
// wins the round and both spend what they bid; first to a majority of rounds wins. The computer
// models the player's bids as a share of their "fair share" and picks by softmax over its chance
// of winning the game.
class OutbidActivity final : public X3AppActivity {
 public:
  OutbidActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Outbid", renderer, mappedInput) {}

 private:
  enum class Phase : uint8_t { Setup, Bid, Pass, Reveal, Over, Menu };
  static constexpr int MAX_ROUNDS = 9;
  static constexpr int MENU_COUNT = 3;

  Phase phase = Phase::Setup;
  bool vsComputer = true;
  int difficulty = 1;
  int unitsSetting = 100;
  int rounds = 5;
  int setupRow = 0, menuRow = 0;
  int units[2] = {0, 0};
  int wins[2] = {0, 0};
  int bids[MAX_ROUNDS][2];
  int8_t roundWinner[MAX_ROUNDS];
  int played = 0;
  int winsNeeded = 3;
  bool over = false;
  int winner = -1;
  int bidder = 0;
  int bid = 0;
  int pending[2] = {0, 0};
  // What the computer has learned about the human's bids (ratio to fair share), newest last.
  float observed[10];
  int observedCount = 0;

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Outbid"; }
  const char* subtitle() const override;

  void newGame();
  int winsToGo(int p) const { return winsNeeded - wins[p] > 0 ? winsNeeded - wins[p] : 0; }
  int fairShare(int p) const;
  void lockIn();
  void resolve();
  int computerBid();
  static float positionValue(int aUnits, int bUnits, int aNeed, int bNeed, int left);
  mutable char subtitleBuf[48] = {};
};
