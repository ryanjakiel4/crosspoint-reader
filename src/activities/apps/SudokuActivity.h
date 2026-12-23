#pragma once
#include "SudokuGame.h"
#include "X3AppActivity.h"

// Sudoku: rockers move the cursor, S1 cycles 1-9 (pen) or opens the pencil pad, hold S1 switches
// pen/pencil, S2 opens the menu. The game in progress is saved to the SD card on every change.
class SudokuActivity final : public X3AppActivity {
 public:
  SudokuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Sudoku", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;

 private:
  enum class Phase : uint8_t { Setup, Playing, Pad, Menu, Won };
  static constexpr int MENU_COUNT = 3;

  SudokuGame game;
  Phase phase = Phase::Setup;
  int difficulty = 0;
  int cursor = 40;
  int padDigit = 5;
  int menuRow = 0;
  bool pencilMode = false;
  bool generating = false;

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Sudoku"; }
  const char* subtitle() const override;

  void newPuzzle();
  void save() const;
  void moveCursor(int dc, int dr);
  void checkWin();
  Rect boardRect() const;
  Rect cellRect(int i) const;
  void drawSetup();
  void drawBoard();
  void drawPad();
  void drawMenu();
  mutable char subtitleBuf[32] = {};
};
