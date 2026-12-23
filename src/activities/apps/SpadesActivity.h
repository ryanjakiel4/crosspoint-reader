#pragma once
#include "SpadesGame.h"
#include "TrickTable.h"

// Partnership Spades: you and North against West and East. Left rocker moves along your hand
// (or changes your bid), S1 plays or bids, B3 shows the table and bids, B4 toggles sort by rank
// (hold B4: last trick), S2 opens the menu.
class SpadesActivity final : public TrickTableActivity {
 public:
  SpadesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : TrickTableActivity("Spades", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Phase : uint8_t { Title, BlindOffer, Bidding, Playing, HandOver, GameOver };
  enum class Overlay : uint8_t { None, Menu, Table, LastTrick };

  Phase phase = Phase::Title;
  Overlay overlay = Overlay::None;
  spades::Match match;
  spades::Hand hand;
  spades::HandResult lastResults[2];
  cards::Trick shownTrick;
  int shownWinner = -1;
  int titleRow = 0, menuRow = 0, targetIndex = 1;
  int bidValue = 3;
  bool blindYes = false, blindChosen = false;
  mutable char subtitleBuf[56] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Spades"; }
  const char* subtitle() const override;

  bool myTurn() const { return phase == Phase::Playing && hand.turn == 0 && !trickHeld && !hand.isOver(); }
  bool myBidTurn() const { return phase == Phase::Bidding && hand.isBidding() && hand.turn == 0; }
  int target() const { return targetIndex == 0 ? 250 : 500; }

  void pressTitle();
  void pressHand();
  void pressOverlay();
  void pressCommon();
  void tick();
  void startGame();
  void dealHand();
  void nextHand();
  void scheduleBids();
  void makeBid(spades::Bid b, int seat);
  void playSelected();
  void commit(cards::Card c);
  void collect();
  void endHand();
  void schedule();
  void focusLegal();
  void seatLine(int s, char* out, int cap) const;

  void drawTitle();
  void drawTable();
  void drawBlindPanel();
  void drawBidPanel();
  void drawBidsSoFar();
  void drawTableOverlay();
  void drawLastTrick();
  void drawHandOver();
  void drawGameOver();
};
