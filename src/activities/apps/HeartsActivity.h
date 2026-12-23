#pragma once
#include "HeartsGame.h"
#include "TrickTable.h"

// Hearts against three bots. Left rocker moves along your hand, S1 plays (or picks a card to
// pass), B3 shows the scores, B4 passes the three picked cards or toggles sort by rank, S2 opens
// the menu. Holding S2 returns home (base class).
class HeartsActivity final : public TrickTableActivity {
 public:
  HeartsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : TrickTableActivity("Hearts", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Phase : uint8_t { Title, Passing, Playing, HandOver, GameOver };
  enum class Overlay : uint8_t { None, Menu, Scores };

  Phase phase = Phase::Title;
  Overlay overlay = Overlay::None;
  hearts::Match match;
  hearts::Hand hand;
  cards::Set picks, received;
  cards::Trick shownTrick;
  int shownWinner = -1;
  int titleRow = 0, menuRow = 0, targetIndex = 1;
  int lastScores[4] = {0, 0, 0, 0};
  mutable char subtitleBuf[48] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Hearts"; }
  const char* subtitle() const override;

  bool myTurn() const { return phase == Phase::Playing && hand.turn == 0 && !trickHeld && !hand.isOver(); }
  int target() const { return targetIndex == 0 ? 50 : (targetIndex == 1 ? 100 : 150); }

  void pressTitle();
  void pressTable();
  void pressOverlay();
  void pressCommon();
  void tick();
  void startGame();
  void dealHand();
  void nextHand();
  void togglePick();
  void confirmPass();
  void playSelected();
  void commit(cards::Card c);
  void collect();
  void endHand();
  void schedule();
  void focusLegal();
  void yourTurnText(char* out, int cap) const;

  void drawTitle();
  void drawTable();
  void drawPassPanel();
  void drawScores();
  void drawHandOver();
  void drawGameOver();
};
