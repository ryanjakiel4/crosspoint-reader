#pragma once
#include <cstdint>

#include "X3AppActivity.h"

// Vocabulary flash cards with spaced repetition: see the word, recall the meaning, flip (S1),
// then rate Again / Good / Easy (B1 / B2 / B3). Progress is saved per word.
class WordsActivity final : public X3AppActivity {
 public:
  WordsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Words", renderer, mappedInput) {}
  void onEnter() override;

 private:
  static constexpr int WORDS = 46;
  uint8_t queue[WORDS];
  int queueCount = 0;
  bool flipped = false;
  int reviewed = 0;
  char lastRating[48] = "";

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Words"; }
  const char* subtitle() const override;

  static uint16_t today();
  void buildQueue();
  void studyAhead();
  void rate(int r);
  int learned() const;
};
