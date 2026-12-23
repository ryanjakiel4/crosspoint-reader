#pragma once
#include "X3AppActivity.h"

// Game stats: wins and losses, bests and solved counts for every app, from the saved store.
class StatsActivity final : public X3AppActivity {
 public:
  StatsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Stats", renderer, mappedInput) {}
  void onEnter() override;

 private:
  int page = 0;
  bool confirmReset = false;

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Stats"; }
  const char* subtitle() const override {
    return page == 0 ? "Games against the device" : (page == 1 ? "Solitaire and puzzles" : "Learning");
  }
  void resetAll();
  int rowAt(int& y, const char* name, const char* value, bool strong = false);
};
