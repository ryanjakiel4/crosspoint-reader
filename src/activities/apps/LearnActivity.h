#pragma once
#include <cstdint>

#include "X3AppActivity.h"

// Learn (preschool): Count & Match (count the dots, pick the number), Shapes & Patterns (name a
// shape, say what comes next) and Story Order (put the steps in order). Ten items a round, a
// sticker for every round.
class LearnActivity final : public X3AppActivity {
 public:
  LearnActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Learn", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Screen : uint8_t { Home, Count, Pattern, Story, Done };
  struct Item {
    uint8_t kind = 0;   // shape 0..7 or dot group when dots > 0
    uint8_t style = 0;  // 0 filled, 1 outline, 2 gray
    bool big = true;
    uint8_t dots = 0;
    bool operator==(const Item& o) const {
      return kind == o.kind && style == o.style && big == o.big && dots == o.dots;
    }
  };

  Screen screen = Screen::Home;
  int activity = 0, level = 1, homeRow = 0;
  int asked = 0, firstTry = 0;
  bool firstAttempt = true;
  int picked = -1;
  bool revealed = false;
  // Count
  int countKind = 0, countA = 0, countB = 0, countChoices[3] = {0, 0, 0}, countAnswer = 0, thing = 0;
  // Pattern
  int patternRule = 0, patternTarget = 0;
  Item sequence[6], patternChoices[3], patternAnswer;
  int sequenceLen = 0;
  // Story
  int story = 0, storyOrder[4], storyPlaced = 0, storyCount = 3;
  char notice[48] = "";

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Learn"; }
  const char* subtitle() const override;

  void startRound();
  void nextItem();
  void makeCount();
  void makePattern();
  void makeStory();
  void answer(int slot);
  void record(bool ok);
  void finishRound();
  static int stars(int firstTry) { return firstTry >= 9 ? 3 : (firstTry >= 6 ? 2 : 1); }
  void drawShape(const Item& it, int cx, int cy, int size) const;
  void drawDots(int n, int x, int y, int w, int h) const;

  void drawHome();
  void drawCount();
  void drawPattern();
  void drawStory();
  void drawDone();
};
