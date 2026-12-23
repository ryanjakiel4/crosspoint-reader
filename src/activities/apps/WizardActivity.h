#pragma once
#include "TrickTable.h"
#include "WizardGame.h"

// Wizard against three bots: bid exactly, then make it. Left rocker moves along your hand (or
// changes your bid / the trump suit), S1 plays or confirms, B3 shows the scores, B4 toggles sort
// by rank, S2 opens the menu.
class WizardActivity final : public TrickTableActivity {
 public:
  WizardActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : TrickTableActivity("Wizard", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Phase : uint8_t { Title, TrumpPick, Bidding, Playing, RoundOver, GameOver };
  enum class Overlay : uint8_t { None, Menu, Scores };

  Phase phase = Phase::Title;
  Overlay overlay = Overlay::None;
  wizard::Match match;
  wizard::Round round;
  wizard::Trick shownTrick;
  int shownWinner = -1;
  int titleRow = 0, menuRow = 0, roundsIndex = 0;
  int bidValue = 0, trumpPick = 0;
  mutable char subtitleBuf[56] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Wizard"; }
  const char* subtitle() const override;

  bool myTurn() const { return phase == Phase::Playing && round.turn == 0 && !trickHeld && !round.isOver(); }
  bool myBidTurn() const { return phase == Phase::Bidding && round.isBidding() && round.turn == 0; }
  int roundsSetting() const { return roundsIndex == 0 ? 15 : (roundsIndex == 1 ? 10 : 5); }

  void pressTitle();
  void pressHand();
  void pressOverlay();
  void pressCommon();
  void tick();
  void startGame();
  void dealRound();
  void nextRound();
  void beginBidding();
  void scheduleBids();
  void makeBid(int tricks, int seat);
  void playSelected();
  void commit(cards::Card c);
  void collect();
  void endRound();
  void schedule();
  void focusLegal();
  void seatLine(int s, char* out, int cap) const;
  const char* trumpText() const;

  void drawTitle();
  void drawTable();
  void drawTrumpCorner();
  void drawTrumpPickPanel();
  void drawBidPanel();
  void drawBidsSoFar();
  void drawScores();
  void drawRoundOver();
  void drawGameOver();
};
