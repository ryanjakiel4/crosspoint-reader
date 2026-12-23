#pragma once
#include <memory>

#include "EnclosureGame.h"
#include "X3AppActivity.h"

// Enclosure: rockers step through the points in reading order, S1 selects a point (then the cursor
// visits only the points it can legally reach) and draws the line, S2 cancels or opens the menu.
class EnclosureActivity final : public X3AppActivity {
 public:
  EnclosureActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Enclosure", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;

 private:
  enum class Phase : uint8_t { Setup, Playing, Menu, Over };
  static constexpr int MENU_COUNT = 4;
  static constexpr int POINT_CHOICES[4] = {10, 14, 18, 24};

  std::unique_ptr<EnclosureGame> game;
  Phase phase = Phase::Setup;
  bool vsComputer = true;
  int difficulty = 1;
  int pointChoice = 1;
  bool trianglesOnly = false;
  bool bonusTurn = true;
  int setupRow = 0, menuRow = 0;
  int cursor = 0;
  int selected = -1;
  char message[64] = "";

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Enclosure"; }
  const char* subtitle() const override;

  bool isComputerTurn() const { return game && !game->over && vsComputer && game->current == 1; }
  void newGame();
  void makeMove(int u, int v);
  void computerMove();
  void undo();
  int toX(float x) const;
  int toY(float y) const;
  mutable char subtitleBuf[48] = {};
};
