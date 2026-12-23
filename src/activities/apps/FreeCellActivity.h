#pragma once
#include <memory>

#include "FreeCellGame.h"
#include "X3AppActivity.h"

// FreeCell with the smart cursor: B1/B2 step through the cards and runs that can move, S1 picks
// up and places (hold S1: undo), B3 sends the card to its foundation, B4 to a free cell, S2
// cancels or opens the menu. Safe cards go up by themselves. Numbered deals (the classic shuffle);
// the eight unwinnable deals in the first million are never dealt.
class FreeCellActivity final : public X3AppActivity {
 public:
  FreeCellActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("FreeCell", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;

 private:
  enum class Phase : uint8_t { Setup, Playing, Menu, Stuck, Over };
  using Spot = freecell::Spot;
  using Target = freecell::Target;
  using Move = freecell::Move;

  Phase phase = Phase::Setup;
  std::unique_ptr<freecell::Session> session;
  Spot cursor;
  bool picking = false;
  Spot source;
  int targetIndex = 0;
  uint32_t dealSetting = 1;
  int setupRow = 1, menuRow = 0;
  bool autoPlaying = false;
  unsigned long autoAt = 0;
  char message[48] = "";
  mutable char subtitleBuf[40] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "FreeCell"; }
  const char* subtitle() const override;

  const freecell::Game& game() const { return session->game; }
  bool inProgress() const { return session && session->movesMade > 0 && !game().isWon(); }
  int targetCount(Target* out) const;
  bool currentTarget(Target& out) const;
  int menuCount() const { return phase == Phase::Stuck ? 3 : 5; }
  const char* menuItem(int i) const;

  void pressSetup();
  void pressMenu();
  void pressPlaying();
  void pickOrPlace();
  void sendToFoundation();
  void sendToCell();
  void undo();
  void newGame();
  void commit(const Move& m);
  void afterChange();
  void settleCursor();
  void tickAuto();
  void finishGame();
  void save();
  static bool unwinnable(uint32_t n);

  int cardW() const { return 54; }
  int cardH() const { return 76; }
  int colX(const int c) const { return 6 + c * 59; }
  int topY() const { return content().y + 6; }
  int tabY() const { return topY() + cardH() + 14; }
  int statusY() const { return content().y + content().height - 28; }
  int tabBottom() const { return statusY() - 4; }
  int cardY(int i, int count) const;

  void drawSetup();
  void drawTable();
  void drawMenuOverlay();
  void drawOver();
};
