#include "SudokuGame.h"

#include <cstring>

namespace {
int bitCount(uint16_t m) {
  int n = 0;
  while (m) {
    m &= m - 1;
    ++n;
  }
  return n;
}
}  // namespace

uint32_t SudokuGame::next() {
  // xorshift32: plenty for shuffling, no heap, no libc state.
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return rng;
}

uint16_t SudokuGame::candidates(const uint8_t* g, const int i) {
  uint16_t used = 0;
  const int r = i / 9, c = i % 9, br = r / 3 * 3, bc = c / 3 * 3;
  for (int k = 0; k < 9; ++k) {
    used |= 1u << g[r * 9 + k];
    used |= 1u << g[k * 9 + c];
    used |= 1u << g[(br + k / 3) * 9 + bc + k % 3];
  }
  return static_cast<uint16_t>(~used & 0x3FE);
}

bool SudokuGame::fill(uint8_t* g) {
  int i = 0;
  while (i < 81 && g[i] != 0) ++i;
  if (i == 81) return true;
  uint8_t order[9];
  int n = 0;
  const uint16_t cand = candidates(g, i);
  for (int v = 1; v <= 9; ++v) {
    if (cand & (1u << v)) order[n++] = v;
  }
  for (int k = n - 1; k > 0; --k) {
    const int j = next() % (k + 1);
    const uint8_t t = order[k];
    order[k] = order[j];
    order[j] = t;
  }
  for (int k = 0; k < n; ++k) {
    g[i] = order[k];
    if (fill(g)) return true;
  }
  g[i] = 0;
  return false;
}

int SudokuGame::countSolutions(uint8_t* g, const int limit) {
  int best = -1, bestCount = 10;
  uint16_t bestCand = 0;
  for (int i = 0; i < 81; ++i) {
    if (g[i] != 0) continue;
    const uint16_t c = candidates(g, i);
    if (c == 0) return 0;
    const int n = bitCount(c);
    if (n < bestCount) {
      best = i;
      bestCount = n;
      bestCand = c;
      if (n == 1) break;
    }
  }
  if (best == -1) return 1;
  int total = 0;
  for (int v = 1; v <= 9 && total < limit; ++v) {
    if (!(bestCand & (1u << v))) continue;
    g[best] = v;
    total += countSolutions(g, limit - total);
  }
  g[best] = 0;
  return total;
}

void SudokuGame::generate(const int difficulty, const uint32_t seed) {
  rng = seed ? seed : 0x9E3779B9u;
  memset(solution, 0, sizeof solution);
  fill(solution);
  memcpy(puzzle, solution, sizeof puzzle);
  int filled = 81;
  // Visit the 41 symmetric pairs in random order; keep the pair only if the puzzle stays unique.
  uint8_t order[41];
  for (int i = 0; i < 41; ++i) order[i] = i;
  for (int k = 40; k > 0; --k) {
    const int j = next() % (k + 1);
    const uint8_t t = order[k];
    order[k] = order[j];
    order[j] = t;
  }
  uint8_t copy[81];
  const int clues = CLUES[difficulty < 0 ? 0 : difficulty > 2 ? 2 : difficulty];
  for (int k = 0; k < 41 && filled > clues; ++k) {
    const int i = order[k], j = 80 - i;
    const uint8_t a = puzzle[i], b = puzzle[j];
    puzzle[i] = 0;
    puzzle[j] = 0;
    memcpy(copy, puzzle, sizeof copy);
    if (countSolutions(copy, 2) == 1) {
      filled -= (i == j ? 1 : 2);
    } else {
      puzzle[i] = a;
      puzzle[j] = b;
    }
  }
  memcpy(cells, puzzle, sizeof cells);
  memset(pencil, 0, sizeof pencil);
}

bool SudokuGame::conflicts(const int i) const {
  const uint8_t v = cells[i];
  if (v == 0) return false;
  const int r = i / 9, c = i % 9, br = r / 3 * 3, bc = c / 3 * 3;
  for (int k = 0; k < 9; ++k) {
    const int a = r * 9 + k, b = k * 9 + c, d = (br + k / 3) * 9 + bc + k % 3;
    if (a != i && cells[a] == v) return true;
    if (b != i && cells[b] == v) return true;
    if (d != i && cells[d] == v) return true;
  }
  return false;
}

bool SudokuGame::isComplete() const {
  for (int i = 0; i < 81; ++i) {
    if (cells[i] == 0 || conflicts(i)) return false;
  }
  return true;
}

int SudokuGame::filledCount() const {
  int n = 0;
  for (int i = 0; i < 81; ++i) n += cells[i] != 0;
  return n;
}
