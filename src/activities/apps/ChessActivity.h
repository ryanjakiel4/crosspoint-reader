#pragma once
#include <cstdint>

#include "ChessEngine.h"
#include "X3AppActivity.h"

// Chess against the engine. Rockers move the cursor, S1 selects a piece then a square, S2
// cancels or opens the menu. Promotion asks for the piece. Undo steps back to your last turn.
class ChessActivity final : public X3AppActivity {
 public:
  ChessActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Chess", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Phase : uint8_t { Setup, Playing, Promotion, Menu, Over };
  static constexpr int HISTORY = 24;

  Phase phase = Phase::Setup;
  chess::Difficulty difficulty = chess::Medium;
  bool humanIsWhite = true;
  int setupRow = 0, menuRow = 0, promoIndex = 0;
  chess::Position pos;
  chess::Position history[HISTORY];
  uint32_t hashes[HISTORY * 2];
  int historyCount = 0, hashCount = 0;
  int cursor = 12, selected = -1;
  chess::Move lastMove, pendingPromo;
  bool hasLastMove = false, thinking = false;
  unsigned long thinkAt = 0;
  char message[48] = "";
  char lastNotation[16] = "";
  mutable char subtitleBuf[48] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Chess"; }
  const char* subtitle() const override;

  int8_t humanSide() const { return humanIsWhite ? 1 : -1; }
  void newGame();
  void select();
  void commit(const chess::Move& m);
  bool checkGameOver();
  void aiMove();
  void undo();
  int repetitions() const;
  void pressSetup();
  void pressPlaying();
  void pressMenu();

  int cell() const { return 56; }
  int boardX() const { return (content().width - 8 * cell()) / 2; }
  int boardY() const { return content().y + 26; }
  void drawSetup();
  void drawGame();
  void drawMenu();
  void drawPromotion();
  void drawOver();
};
