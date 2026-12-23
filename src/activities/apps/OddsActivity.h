#pragma once
#include "X3AppActivity.h"

// What Are the Odds?: a 1-in-X thing tried Z times; estimate the chance of at least / fewer than /
// exactly / never. Scoring compares log-odds (100 for exact). After each round the exact binomial
// distribution is drawn next to 200 played-out runs.
class OddsActivity final : public X3AppActivity {
 public:
  OddsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : X3AppActivity("Odds", renderer, mappedInput) {}

 private:
  enum class Phase : uint8_t { Setup, Guess, Reveal, Over, Menu };
  enum class Kind : uint8_t { Once, Never, AtLeast, Fewer, Exactly };
  static constexpr int MAX_TRIES = 200;
  static constexpr int RUNS = 200;
  static constexpr int MENU_COUNT = 3;

  Phase phase = Phase::Setup;
  int mode = 1;  // 0 puzzle, 1 vs computer, 2 pass & play (2 players)
  int difficulty = 1;
  int question = 0;   // 0 atLeast, 1 never, 2 fewer, 3 exactly, 4 mixed
  int oddsRange = 0;  // 0 everyday, 1 long, 2 any
  int rounds = 5;
  int setupRow = 0, menuRow = 0;
  // current round
  int x = 6, z = 6, y = 1;
  Kind kind = Kind::Once;
  float answer = 0;  // percent
  float dist[MAX_TRIES + 1];
  uint8_t tally[MAX_TRIES + 1];
  int simHits = 0;
  bool simulated = false;
  int roundNumber = 0;
  int turn = 0;
  float guess[2] = {-1, -1};
  int points[2] = {0, 0};
  int lastPoints[2] = {0, 0};
  int value = 50;

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "What Are the Odds?"; }
  const char* subtitle() const override;

  int playerCount() const { return mode == 0 ? 1 : 2; }
  bool isComputer(int p) const { return mode == 1 && p == 1; }
  void newGame();
  void startRound();
  bool counts(int k) const;
  float exactChance(int ex, int ez, Kind ek, int ey) const;
  static float logit(float percent);
  static int score(float g, float ans);
  float computerChoice() const;
  float bellChance(float sdFactor) const;
  void lockIn();
  void reveal();
  void drawThing(int cx, int cy, int r);
  const char* thingLabel(char* buf, size_t n) const;
  void questionText(char* buf, size_t n) const;
  mutable char subtitleBuf[48] = {};
};
