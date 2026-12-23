#pragma once
#include <cstdint>

#include "X3AppActivity.h"

// 2048: the left rocker slides left/right, the right rocker up/down, S1 starts over (or keeps
// playing after reaching 2048), S2 exits. Best score is saved.
class Game2048Activity final : public X3AppActivity {
 public:
  Game2048Activity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("2048", renderer, mappedInput) {}
  void onEnter() override;

 private:
  uint16_t grid[16] = {};
  uint32_t score = 0;
  bool over = false, won = false, keepPlaying = false;
  int lastSpawn = -1;

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "2048"; }
  const char* subtitle() const override;

  void newGame();
  void spawn();
  bool move(int dx, int dy);
  bool canMove() const;
  mutable char subtitleBuf[40] = {};
};
