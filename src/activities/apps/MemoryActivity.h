#pragma once
#include <cstdint>

#include "X3AppActivity.h"

// Memory (concentration) with playing cards: turn two cards, keep the pair. Rockers move the
// cursor, S1 flips, S2 menu. Pairs match by rank and colour (easy: same card twice).
class MemoryActivity final : public X3AppActivity {
 public:
  MemoryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Memory", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Phase : uint8_t { Setup, Playing, Menu, Over };
  static constexpr int MAX_CARDS = 24;

  Phase phase = Phase::Setup;
  int sizeIndex = 1;  // 0: 4x3, 1: 4x4, 2: 4x5, 3: 4x6
  int setupRow = 1, menuRow = 0;
  uint8_t cards[MAX_CARDS];  // card index 0..51
  bool matched[MAX_CARDS];
  int cols = 4, rows = 4, count = 16;
  int cursor = 0;
  int faceUp[2];
  int faceUpCount = 0;
  bool awaitingHide = false;
  unsigned long hideAt = 0;
  int turns = 0, pairsFound = 0;
  bool twoPlayer = false;
  int player = 0, scores[2] = {0, 0};
  char message[48] = "";
  mutable char subtitleBuf[48] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Memory"; }
  const char* subtitle() const override;

  void newGame();
  void flip();
  void hideMismatch();
  bool isPair(int a, int b) const;
  void pressSetup();
  void pressMenu();
  void pressPlaying();
  int cardW() const { return 96; }
  int cardH() const;
  int gridX() const { return (content().width - cols * (cardW() + 8) + 8) / 2; }
  int gridY() const { return content().y + 40; }

  void drawSetup();
  void drawGame();
  void drawMenu();
  void drawOver();
};
