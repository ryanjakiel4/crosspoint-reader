#pragma once
#include <cstdint>

// Four Row (7x6 four-in-a-row) bitboards and AI, ported from the X3 Sim. Column c owns bits
// c*7..c*7+6 (bit c*7+r is row r, 0 = bottom); the 7th bit of each column is a sentinel.
namespace fourrow {

constexpr int COLS = 7, ROWS = 6;
constexpr uint64_t BOTTOM = 0x0040810204081ULL;  // bit c*7 for every column
constexpr uint64_t FULL = BOTTOM * ((1ULL << 6) - 1);

constexpr uint64_t column(int c) { return ((1ULL << 6) - 1) << (c * 7); }
constexpr uint64_t topBit(int c) { return 1ULL << (c * 7 + 5); }
constexpr uint64_t bottomBit(int c) { return 1ULL << (c * 7); }
constexpr uint64_t cellBit(int c, int r) { return 1ULL << (c * 7 + r); }

bool hasFour(uint64_t p);
uint64_t winningCells(uint64_t p, uint64_t mask);
inline uint64_t playable(uint64_t mask) { return (mask + BOTTOM) & FULL; }
int popcount(uint64_t v);

struct Board {
  uint64_t stones[2] = {0, 0};
  uint8_t toMove = 0;
  uint8_t moves = 0;

  uint64_t mask() const { return stones[0] | stones[1]; }
  bool canPlay(int c) const { return c >= 0 && c < COLS && (mask() & topBit(c)) == 0; }
  int height(int c) const { return popcount(mask() & column(c)); }
  int owner(int c, int r) const;  // -1 empty
  int play(int c);                // returns the row
  int winner() const;             // -1 none
  bool isFull() const { return moves >= 42; }
  bool isOver() const { return winner() >= 0 || isFull(); }
  uint64_t winningLine(int player) const;
};

enum class Difficulty : uint8_t { Easy, Medium, Hard };

struct Result {
  int column;
  int score;
  int depth;
};

// Negamax with alpha-beta and threat-aware ordering. Easy = 2 ply with noise, Medium = 4 ply, Hard =
// iterative deepening under timeLimitMs. The transposition table is heap-allocated only while a
// Hard search runs (ttEntries * 12 bytes) and skipped when the allocation fails.
Result bestMove(const Board& b, Difficulty d, uint32_t seed, unsigned long timeLimitMs = 1500);

}  // namespace fourrow
