#pragma once
#include <cstdint>

#include "X3AppActivity.h"

// Math cards for kids: twelve kinds of question, three levels, rounds of ten answered with
// B1-B4. Best round per kind is saved.
class MathActivity final : public X3AppActivity {
 public:
  MathActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : X3AppActivity("Math", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Phase : uint8_t { Setup, Question, Feedback, Done };
  static constexpr int ROUND = 10, MODES = 12;

  Phase phase = Phase::Setup;
  int mode = 0, level = 0, setupRow = 0;
  int asked = 0, right = 0, streak = 0, bestStreak = 0, picked = -1;
  char caption[40] = "", prompt[48] = "";
  int choices[4] = {0, 0, 0, 0};
  int answerIndex = 0;
  bool compare = false;
  int answerValue = 0;

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Math"; }
  const char* subtitle() const override;

  static const char* modeLabel(int m);
  static int levelCount(int m) { return m == 8 ? 12 : 3; }
  static const char* levelLabel(int m, int level, char* buf, int cap);
  void nextQuestion();
  void makeChoices(int answer, const int* near, int nearCount);
  void answer(int slot);
  int stars() const;

  void drawSetup();
  void drawQuestion();
  void drawDone();
};
