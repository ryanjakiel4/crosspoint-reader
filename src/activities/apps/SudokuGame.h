#pragma once
#include <cstdint>

// Sudoku rules and generator, ported from the X3 Sim. Pure logic; the generator fills a grid by
// randomised backtracking, then digs symmetric holes while the solution stays unique.
class SudokuGame {
 public:
  static constexpr uint8_t CLUES[3] = {40, 32, 25};
  static const char* difficultyLabel(int d) { return d == 0 ? "Easy" : d == 1 ? "Medium" : "Hard"; }

  uint8_t puzzle[81] = {};
  uint8_t solution[81] = {};
  uint8_t cells[81] = {};
  uint16_t pencil[81] = {};

  // Generates a new puzzle. Takes up to a few seconds on the ESP32-C3 for Hard.
  void generate(int difficulty, uint32_t seed);
  bool isGiven(int i) const { return puzzle[i] != 0; }
  // Row/column/box conflict for the player's entries (givens included).
  bool conflicts(int i) const;
  bool isComplete() const;
  int filledCount() const;

  // Candidate bitmask (bit v set = digit v allowed) for grid g at cell i.
  static uint16_t candidates(const uint8_t* g, int i);
  // Counts solutions up to `limit`; most-constrained cell first.
  static int countSolutions(uint8_t* g, int limit);

 private:
  uint32_t rng = 1;
  uint32_t next();
  bool fill(uint8_t* g);
};
