#pragma once
#include <cstdint>

#include "X3AppActivity.h"

// Letters for little ones: browse the alphabet (big letter, sound and a word), a quiz (which
// letter makes this sound / starts this word / matches this capital), and a memory match of
// capitals with small letters. Missed letters come up more often.
class LettersActivity final : public X3AppActivity {
 public:
  LettersActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Letters", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Screen : uint8_t { Home, Browse, Quiz, QuizFeedback, Memory, MemoryDone };
  Screen screen = Screen::Home;
  int homeRow = 0, letter = 0, letterSet = 3;
  // Quiz
  int quizKind = 0, target = 0, choices[3] = {0, 1, 2}, picked = -1, asked = 0, firstTryRight = 0, lastTarget = -1;
  bool firstTry = true;
  // Memory
  uint8_t memCards[16];  // letter index * 2 + face (0 upper, 1 lower)
  bool memMatched[16];
  int memCount = 12, memCursor = 0, memUp[2], memUpCount = 0, memTurns = 0;
  bool memAwaiting = false;
  unsigned long memHideAt = 0;
  char notice[48] = "";

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Letters"; }
  const char* subtitle() const override;

  int poolCount() const;
  int poolAt(int i) const;
  int letterOfTheDay() const;
  void newQuestion();
  void answerQuiz(int slot);
  void newMemory();
  void memoryFlip();
  void memoryHide();
  void drawBigLetter(int idx, int cx, int cy, int size, bool lower, bool ink) const;

  void drawHome();
  void drawBrowse();
  void drawQuiz();
  void drawMemory();
};
