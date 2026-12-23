#pragma once
#include <memory>

#include "KlondikeGame.h"
#include "X3AppActivity.h"

// Klondike with the X3 Sim's smart cursor: the left rocker steps through only the places that
// have a legal move (plus the stock); S1 picks the run up, then the rocker steps through its legal
// destinations and S1 puts it down (hold S1: undo). B3 sends the card to its foundation, B4
// draws, S2 cancels a pick-up or opens the menu. "Winning deals only" (default on) draws from the
// deal numbers the host solver proved winnable.
class KlondikeActivity final : public X3AppActivity {
 public:
  KlondikeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Klondike", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;

 private:
  enum class Phase : uint8_t { Setup, Playing, Menu, Over };
  using Spot = klondike::Spot;
  using Target = klondike::Target;
  using Move = klondike::Move;

  Phase phase = Phase::Setup;
  std::unique_ptr<klondike::Session> session;
  Spot cursor;
  bool picking = false;
  Spot source;
  int targetIndex = 0;
  int drawSetting = 1;
  bool winningOnly = true;
  int setupRow = 2, menuRow = 0;
  bool autoPlaying = false;
  unsigned long autoAt = 0;
  uint32_t dealSeed = 0;
  char message[48] = "";
  mutable char subtitleBuf[40] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Klondike"; }
  const char* subtitle() const override;

  const klondike::Game& game() const { return session->game; }
  bool inProgress() const { return session && game().moves > 0 && !game().isWon(); }
  int targetCount(Target* out) const;
  bool currentTarget(Target& out) const;

  void pressSetup();
  void pressMenu();
  void pressPlaying();
  void pickOrPlace();
  void sendToFoundation();
  void drawCard();
  void undo();
  void newGame();
  void commit(const Move& m);
  void afterChange();
  void settleCursor();
  void tickAuto();
  void finishGame();
  void save();

  // Layout
  int cardW() const { return 62; }
  int cardH() const { return 88; }
  int colX(const int c) const { return 6 + c * 66; }
  int topY() const { return content().y + 8; }
  int tabY() const { return topY() + cardH() + 14; }
  int statusY() const { return content().y + content().height - 28; }
  int tabBottom() const { return statusY() - 6; }
  void steps(int hidden, int count, int& down, int& up) const;
  int cardY(int i, int hidden, int count) const;

  void drawSetup();
  void drawTable();
  void drawMenuOverlay();
  void drawOver();
};
