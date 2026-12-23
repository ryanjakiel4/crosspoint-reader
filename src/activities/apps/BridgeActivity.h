#pragma once
#include "BridgeGame.h"
#include "TrickTable.h"

// Bridge: you (South) and North against West and East. Bid from a list of legal calls (left
// rocker steps, right rocker jumps a level, S1 bids), then play; when you declare you also play
// dummy's cards from the fan at the top. B3 shows the auction and scores, S2 opens the menu.
class BridgeActivity final : public TrickTableActivity {
 public:
  BridgeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : TrickTableActivity("Bridge", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Phase : uint8_t { Title, Bidding, Playing, DealOver, GameOver };
  enum class Overlay : uint8_t { None, Menu, Auction };

  Phase phase = Phase::Title;
  Overlay overlay = Overlay::None;
  bridge::Deal deal;
  int dealNumber = 0, dealsSetting = 8, dealsIndex = 1;
  int totals[2] = {0, 0};  // NS, EW
  int16_t history[16][2];
  int titleRow = 0, menuRow = 0;
  // Bidding picker: index into the legal call list (0 = pass).
  int callIndex = 0;
  // Dummy cursor when you play dummy's cards.
  int dummyCursor = 0;
  cards::Trick shownTrick;
  int shownWinner = -1;
  int lastScore = 0;
  mutable char subtitleBuf[56] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Bridge"; }
  const char* subtitle() const override;

  bool myBidTurn() const { return phase == Phase::Bidding && deal.bidding() && deal.turn == 0; }
  bool iControl() const { return deal.controller(deal.turn) == 0; }
  bool myPlayTurn() const { return phase == Phase::Playing && !trickHeld && !deal.isOver() && iControl(); }
  bool dummyTurn() const { return deal.turn == deal.dummy(); }
  int legalCallCount() const;
  bridge::Call callAt(int i) const;

  void pressTitle();
  void pressBidding();
  void pressHand();
  void pressOverlay();
  void pressCommon();
  void tick();
  void startGame();
  void newDeal();
  void nextDeal();
  void makeCall(bridge::Call c, int seat);
  void startPlay();
  void playSelected();
  void commit(cards::Card c);
  void collect();
  void endDeal();
  void schedule();
  void focusLegal();
  void contractText(char* out, int cap) const;

  void drawTitle();
  void drawTable();
  void drawDummy();
  void drawBidPicker();
  void drawAuction(bool overlayPanel);
  void drawDealOver();
  void drawGameOver();
};
