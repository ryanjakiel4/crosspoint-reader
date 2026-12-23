#pragma once
#include <cstdint>

#include "X3AppActivity.h"

// Memorize scripture: rebuild a verse from shuffled word chunks. B1/B2 move along the word bank,
// S1 places the chunk, B3 undoes, B4 gives a hint (-5), mistakes cost 10. Score 100 is perfect.
class MemorizeActivity final : public X3AppActivity {
 public:
  MemorizeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Memorize", renderer, mappedInput) {}
  void onEnter() override;

 private:
  enum class Phase : uint8_t { Pick, Play, Done };
  static constexpr int MAX_CHUNKS = 16;

  Phase phase = Phase::Pick;
  int listRow = 0;
  int verse = 0;
  // Chunk k is the word range [chunkStart[k], chunkEnd[k]) of the verse text.
  uint16_t chunkStart[MAX_CHUNKS], chunkEnd[MAX_CHUNKS];
  int chunkCount = 0;
  uint8_t bank[MAX_CHUNKS], placed[MAX_CHUNKS];
  int bankCount = 0, placedCount = 0;
  bool wrongPending = false;
  int bankCursor = 0, mistakes = 0, hints = 0, hintChunk = -1;
  char message[64] = "";
  mutable char subtitleBuf[40] = {};

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Memorize"; }
  const char* subtitle() const override;

  int score() const { return mistakes * 10 + hints * 5 > 100 ? 0 : 100 - mistakes * 10 - hints * 5; }
  int stars() const { return score() >= 90 ? 3 : (score() >= 70 ? 2 : 1); }
  void start(int v);
  void place();
  void undo();
  void hint();
  void chunkText(int k, char* out, int cap) const;
  bool sameText(int a, int b) const;

  void drawPick();
  void drawPlay();
  void drawDone();
};
