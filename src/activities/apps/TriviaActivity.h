#pragma once
#include <cstdint>

#include "X3AppActivity.h"

// Bible Trivia: rounds of 10 multiple-choice questions answered with B1-B4. Questions do not
// repeat until a section is used up; missed ones can be reviewed. Progress is saved.
class TriviaActivity final : public X3AppActivity {
 public:
  TriviaActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Trivia", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;

 private:
  enum class Screen : uint8_t { Home, Sections, Difficulty, Question, Feedback, Menu, End, Progress };
  static constexpr int ROUND = 10;

  Screen screen = Screen::Home;
  int homeRow = 0, sectionRow = 0, difficultyRow = 0, menuRow = 0;
  int difficulty = 0;  // 0 mixed, 1..3 level
  int section = -1;    // -1 all
  bool review = false;
  uint16_t items[ROUND];
  uint8_t choiceOrder[ROUND][4];  // choice slot -> 0 answer, 1..3 wrong
  int count = 0, index = 0, picked = -1, score = 0;
  uint16_t missedThisRound[ROUND];
  int missedCount = 0;
  char notice[64] = "";
  mutable char subtitleBuf[48] = {};

  // Seen bitmap over the bank (heap).
  uint8_t* seen = nullptr;
  int seenBytes = 0;

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Bible Trivia"; }
  const char* subtitle() const override;

  bool isSeen(int q) const { return seen && (seen[q >> 3] >> (q & 7)) & 1; }
  void setSeen(int q, bool v);
  void loadProgress();
  void saveProgress();
  bool matches(int q) const;
  void startRound();
  void startReview();
  void answer(int slot);
  void next();
  void recordMissed(int q, bool missed);
  int correctSlot() const;
  int bankCountIn(int sec) const;

  void drawHome();
  void drawList(const char* heading, const char* const* rows, int n, int selected);
  void drawQuestion();
  void drawEnd();
  void drawProgress();
  void drawMenu();
};
