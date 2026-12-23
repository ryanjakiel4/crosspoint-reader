#pragma once
#include "FourRowEngine.h"
#include "X3AppActivity.h"

// Four Row: left rocker moves the column cursor, S1 drops, B3 undoes (your move and the reply),
// S2 opens the menu. The AI thinks on the main loop; Hard is capped at 1.5 s per move.
class FourRowActivity final : public X3AppActivity {
 public:
  FourRowActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("FourRow", renderer, mappedInput) {}

 private:
  enum class Phase : uint8_t { Setup, Playing, Menu, Over };
  static constexpr int MENU_COUNT = 4;

  fourrow::Board board;
  fourrow::Board history[42];
  int historyCount = 0;
  Phase phase = Phase::Setup;
  int difficulty = 1;
  bool aiFirst = false;
  int setupRow = 0;
  int menuRow = 0;
  int cursor = 3;
  int lastCol = -1, lastRow = -1;
  uint64_t winMask = 0;
  bool thinking = false;
  char message[48] = "";

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Four Row"; }
  const char* subtitle() const override;

  void newGame();
  void drop();
  void commit(int c);
  void aiMove();
  void undo();
  void finishGame();
  Rect boardRect() const;
  mutable char subtitleBuf[40] = {};
};
