#pragma once
#include <cstdint>

#include "CheckersEngine.h"
#include "X3AppActivity.h"

// Checkers against the engine (dark pieces are yours, moving up). Rockers move the cursor, S1
// picks a piece then each landing square (multi-jumps step by step), S2 cancels or opens the menu.
class CheckersActivity final : public X3AppActivity {
 public:
  CheckersActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Checkers", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Phase : uint8_t { Setup, Playing, Menu, Over };
  static constexpr int HISTORY = 24;

  Phase phase = Phase::Setup;
  checkers::Difficulty difficulty = checkers::Medium;
  int setupRow = 0, menuRow = 0;
  checkers::Position pos;
  checkers::Position history[HISTORY];
  int historyCount = 0;
  int cursor = 18;
  uint8_t partial[checkers::MAX_PATH];
  int partialCount = 0;
  checkers::Move lastMove;
  bool hasLastMove = false, thinking = false;
  unsigned long thinkAt = 0;
  char message[48] = "";
  mutable char subtitleBuf[48] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Checkers"; }
  const char* subtitle() const override;

  int matching(checkers::Move* out, int cap) const;
  bool movable(int square) const;
  void newGame();
  void select();
  void commit(const checkers::Move& m);
  bool checkOver();
  void aiMove();
  void undo();
  void pressSetup();
  void pressPlaying();
  void pressMenu();

  int cell() const { return 56; }
  int boardX() const { return (content().width - 8 * cell()) / 2; }
  int boardY() const { return content().y + 26; }
  void drawSetup();
  void drawGame();
  void drawMenu();
  void drawOver();
};
