#pragma once
#include <cstdint>

// American checkers (draughts) on the dark squares. index = rank * 8 + file, rank 0 at the
// bottom. Human (+) starts on ranks 0-2 and moves up; the AI (-) starts on ranks 5-7.
// 1 = man, 2 = king, sign = owner.
namespace checkers {

constexpr int MAX_PATH = 10;

struct Move {
  uint8_t path[MAX_PATH];
  uint8_t pathLen = 0;
  uint8_t captures[MAX_PATH];
  uint8_t captureCount = 0;
  int from() const { return path[0]; }
  int to() const { return path[pathLen - 1]; }
};

struct Position {
  int8_t b[64];
  int8_t side = 1;
  uint8_t quietPlies = 0;

  static bool isDark(const int s) { return ((s / 8) + (s % 8)) % 2 == 0; }
  static void start(Position& out);
  // Legal moves (jumps are forced). Returns the count.
  int moves(Move* out, int cap) const;
  void make(const Move& m);
  int count(int8_t s, int& men, int& kings) const;
};

enum Difficulty : uint8_t { Easy = 0, Medium = 1, Hard = 2 };
bool bestMove(const Position& p, Difficulty d, uint32_t seed, unsigned long timeLimitMs, Move& out);

}  // namespace checkers
