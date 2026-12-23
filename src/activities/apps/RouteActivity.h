#pragma once
#include "AxiomCommon.h"
#include "X3AppActivity.h"

// Shortest Route: claim dots to build a route S → your dots (in claim order) → E; the shortest wins.
// Puzzle mode compares your route with the exact shortest one; the exact solver (Held–Karp) needs
// 2^(n-2)·(n-2) floats, so on the ESP32-C3 the puzzle is capped at 10 dots (the X3 Sim allows 18).
class RouteActivity final : public X3AppActivity {
 public:
  RouteActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : X3AppActivity("Route", renderer, mappedInput) {}

 private:
  enum class Phase : uint8_t { Setup, Playing, Menu, Over };
  enum class Mode : uint8_t { Puzzle, Computer, PassPlay };
  static constexpr int MAX_DOTS = 20;
  static constexpr int MAX_PUZZLE = 10;
  static constexpr int MENU_COUNT = 5;
  static constexpr float BOARD_H = 0.9f;

  Phase phase = Phase::Setup;
  Mode mode = Mode::Computer;
  int players = 2;
  int dotCount = 12;
  int setupRow = 0, menuRow = 0;
  axiom::Pt dots[MAX_DOTS];
  int8_t owner[MAX_DOTS];  // -1 free
  int8_t claimOrder[4][MAX_DOTS];
  int8_t claimCount[4];
  int8_t history[MAX_DOTS];
  int historyCount = 0;
  int start = 0, end = 1;
  int current = 0;
  int cursor = 0;
  bool complete = false;
  int winner = -1;          // -1 tie / none
  int8_t answer[MAX_DOTS];  // puzzle: best route
  int answerLen = 0;
  float answerLength = 0;
  char message[64] = "";

  void handleInput() override;
  void draw() override;
  SoftKeys softKeys() const override;
  const char* title() const override { return "Shortest Route"; }
  const char* subtitle() const override;

  int playerCount() const { return mode == Mode::Puzzle ? 1 : players; }
  int dotsPerPlayer() const { return (dotCount - 2) / playerCount(); }
  bool isComputer(int p) const { return mode == Mode::Computer && p > 0; }
  void newBoard();
  void resetBoard();
  int routeLen(int p, int8_t* out) const;  // S, claims, E (if complete)
  float routeDistance(int p) const;
  int freeDots(int* out) const;
  int nearestFree(int from) const;
  void claim(int dot);
  int computerChoice() const;
  float estimateRemaining(int from, int count, const int* pool, int poolCount) const;
  void solvePuzzle();
  void finishGame();
  void fixDotCount();
  int toX(float x) const;
  int toY(float y) const;
  mutable char subtitleBuf[48] = {};
};
