#include "FourRowEngine.h"

#include <Arduino.h>

#include <memory>

namespace fourrow {

namespace {
constexpr int WIN = 100000;
constexpr int ORDER[7] = {3, 2, 4, 1, 5, 0, 6};
constexpr uint64_t ODD_ROWS = BOTTOM | (BOTTOM << 2) | (BOTTOM << 4);

struct Window {
  uint64_t m;
};
// All 69 four-cell windows, built once.
int windowCount = 0;
uint64_t windows[69];

void buildWindows() {
  if (windowCount) return;
  const int dirs[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
  for (int c = 0; c < COLS; ++c) {
    for (int r = 0; r < ROWS; ++r) {
      for (const auto& d : dirs) {
        const int ec = c + 3 * d[0], er = r + 3 * d[1];
        if (ec < 0 || ec >= COLS || er < 0 || er >= ROWS) continue;
        uint64_t m = 0;
        for (int k = 0; k < 4; ++k) m |= cellBit(c + k * d[0], r + k * d[1]);
        windows[windowCount++] = m;
      }
    }
  }
}

struct Entry {
  uint64_t key;
  int16_t value;
  int8_t depth;
  int8_t flag;  // 0 exact, 1 lower, 2 upper
  int8_t best;
};

struct Search {
  Entry* table = nullptr;
  uint32_t tableMask = 0;
  uint32_t nodes = 0;
  unsigned long deadline = 0;
  bool aborted = false;

  int evaluate(uint64_t cur, uint64_t opp, uint64_t mask, int moves) const {
    int s = 0;
    for (int i = 0; i < windowCount; ++i) {
      const uint64_t w = windows[i];
      const int m = popcount(cur & w), o = popcount(opp & w);
      if (o == 0)
        s += m == 3 ? 12 : m == 2 ? 4 : m == 1 ? 1 : 0;
      else if (m == 0)
        s -= o == 3 ? 12 : o == 2 ? 4 : o == 1 ? 1 : 0;
    }
    const uint64_t centre = column(3), inner = column(2) | column(4);
    s += 6 * (popcount(cur & centre) - popcount(opp & centre));
    s += 2 * (popcount(cur & inner) - popcount(opp & inner));
    const bool curIsFirst = moves % 2 == 0;
    const uint64_t even = FULL & ~ODD_ROWS;
    const uint64_t mine = winningCells(cur, mask), theirs = winningCells(opp, mask);
    const uint64_t myGood = curIsFirst ? ODD_ROWS : even, theirGood = curIsFirst ? even : ODD_ROWS;
    s += 30 * popcount(mine & myGood) + 10 * popcount(mine & ~myGood);
    s -= 30 * popcount(theirs & theirGood) + 10 * popcount(theirs & ~theirGood);
    return s;
  }

  // Fills `out` with the candidate columns, best first. Returns the count.
  int orderedMoves(uint64_t cur, uint64_t mask, uint64_t possible, int ttBest, int* out) const {
    int cols[7], keys[7], n = 0;
    for (int i = 0; i < 7; ++i) {
      const int c = ORDER[i];
      const uint64_t m = possible & column(c);
      if (!m) continue;
      int key = popcount(winningCells(cur | m, mask | m)) * 16 + (7 - i);
      if (c == ttBest) key += 10000;
      cols[n] = c;
      keys[n] = key;
      ++n;
    }
    for (int i = 1; i < n; ++i) {  // insertion sort, descending
      const int c = cols[i], k = keys[i];
      int j = i - 1;
      while (j >= 0 && keys[j] < k) {
        cols[j + 1] = cols[j];
        keys[j + 1] = keys[j];
        --j;
      }
      cols[j + 1] = c;
      keys[j + 1] = k;
    }
    for (int i = 0; i < n; ++i) out[i] = cols[i];
    return n;
  }

  int negamax(uint64_t cur, uint64_t mask, int moves, int depth, int alpha, int beta, int ply) {
    ++nodes;
    if ((nodes & 1023) == 0 && deadline && millis() > deadline) aborted = true;
    if (aborted) return 0;
    if (moves >= 42) return 0;
    const uint64_t possible = playable(mask);
    if (winningCells(cur, mask) & possible) return WIN - ply;
    const uint64_t opp = cur ^ mask;
    const uint64_t oppWins = winningCells(opp, mask);
    uint64_t candidates = possible;
    const uint64_t forced = possible & oppWins;
    if (forced) {
      if (forced & (forced - 1)) return -(WIN - ply - 1);
      candidates = forced;
    }
    candidates &= ~(oppWins >> 1);
    if (!candidates) return -(WIN - ply - 1);
    if (moves >= 41) return 0;
    if (depth <= 0) return evaluate(cur, opp, mask, moves);

    int a = alpha, bt = beta;
    const uint64_t key = cur + mask + BOTTOM;
    Entry* e = nullptr;
    int ttBest = -1;
    if (table) {
      e = &table[static_cast<uint32_t>((key * 0x9E3779B97F4A7C15ULL) >> 40) & tableMask];
      if (e->key == key) {
        ttBest = e->best;
        if (e->depth >= depth) {
          const int v = e->value;
          if (e->flag == 0) return v;
          if (e->flag == 1)
            a = a > v ? a : v;
          else
            bt = bt < v ? bt : v;
          if (a >= bt) return v;
        }
      }
    }
    const int alphaIn = a;
    int best = -WIN * 2, bestCol = -1;
    int cols[7];
    const int n = orderedMoves(cur, mask, candidates, ttBest, cols);
    for (int i = 0; i < n; ++i) {
      const int c = cols[i];
      const uint64_t m = candidates & column(c);
      const int s = -negamax(opp, mask | m, moves + 1, depth - 1, -bt, -a, ply + 1);
      if (aborted) return 0;
      if (s > best) {
        best = s;
        bestCol = c;
      }
      if (s > a) a = s;
      if (a >= bt) break;
    }
    if (e) {
      e->key = key;
      e->value = static_cast<int16_t>(best > 32000 ? 32000 : best < -32000 ? -32000 : best);
      e->depth = static_cast<int8_t>(depth);
      e->best = static_cast<int8_t>(bestCol);
      e->flag = best <= alphaIn ? 2 : best >= bt ? 1 : 0;
    }
    return best;
  }

  // Score of every legal move at a fixed depth. Returns the count.
  int scoreRoot(const Board& b, int depth, int* cols, int* scores) {
    const uint64_t cur = b.stones[b.toMove], mask = b.mask();
    int n = 0;
    for (int i = 0; i < 7; ++i) {
      const int c = ORDER[i];
      if (!b.canPlay(c)) continue;
      const uint64_t m = (mask + bottomBit(c)) & column(c);
      int s;
      if (hasFour(cur | m))
        s = WIN - 1;
      else
        s = -negamax(cur ^ mask, mask | m, b.moves + 1, depth - 1, -WIN * 2, WIN * 2, 1);
      cols[n] = c;
      scores[n] = s;
      ++n;
    }
    return n;
  }
};

uint32_t xorshift(uint32_t& s) {
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return s;
}
}  // namespace

int popcount(uint64_t v) { return __builtin_popcountll(v); }

bool hasFour(const uint64_t p) {
  const int shifts[4] = {1, 7, 6, 8};
  for (const int s : shifts) {
    const uint64_t m = p & (p >> s);
    if (m & (m >> (2 * s))) return true;
  }
  return false;
}

uint64_t winningCells(const uint64_t p, const uint64_t mask) {
  uint64_t r = (p << 1) & (p << 2) & (p << 3);
  const int shifts[3] = {7, 6, 8};
  for (const int s : shifts) {
    uint64_t p2 = (p << s) & (p << (2 * s));
    r |= p2 & (p << (3 * s));
    r |= p2 & (p >> s);
    p2 = (p >> s) & (p >> (2 * s));
    r |= p2 & (p << s);
    r |= p2 & (p >> (3 * s));
  }
  return r & (FULL ^ mask);
}

int Board::owner(const int c, const int r) const {
  const uint64_t b = cellBit(c, r);
  if (stones[0] & b) return 0;
  if (stones[1] & b) return 1;
  return -1;
}

int Board::play(const int c) {
  const int r = height(c);
  stones[toMove] |= cellBit(c, r);
  toMove ^= 1;
  ++moves;
  return r;
}

int Board::winner() const {
  if (hasFour(stones[0])) return 0;
  if (hasFour(stones[1])) return 1;
  return -1;
}

uint64_t Board::winningLine(const int player) const {
  buildWindows();
  uint64_t out = 0;
  for (int i = 0; i < windowCount; ++i) {
    if ((stones[player] & windows[i]) == windows[i]) out |= windows[i];
  }
  return out;
}

Result bestMove(const Board& b, const Difficulty d, const uint32_t seed, const unsigned long timeLimitMs) {
  buildWindows();
  // Every level takes a win that is on the board right now.
  for (const int c : ORDER) {
    if (!b.canPlay(c)) continue;
    Board t = b;
    t.play(c);
    if (t.winner() == b.toMove) return {c, WIN - 1, 1};
  }
  if (d == Difficulty::Hard && b.moves <= 1 && b.canPlay(3)) return {3, 0, 0};
  Search ai;
  uint32_t rng = seed ? seed : 1;
  int cols[7], scores[7];
  if (d == Difficulty::Easy) {
    const int n = ai.scoreRoot(b, 2, cols, scores);
    int best = -1, bestJ = -WIN * 4;
    for (int i = 0; i < n; ++i) {
      const int j = scores[i] + static_cast<int>(xorshift(rng) % 241) - 120;
      if (j > bestJ) {
        bestJ = j;
        best = i;
      }
    }
    return {cols[best], scores[best], 2};
  }
  if (d == Difficulty::Medium) {
    const int n = ai.scoreRoot(b, 4, cols, scores);
    int top = -WIN * 4;
    for (int i = 0; i < n; ++i) top = scores[i] > top ? scores[i] : top;
    int ties[7], nt = 0;
    for (int i = 0; i < n; ++i) {
      if (scores[i] >= top - 3) ties[nt++] = i;
    }
    const int pick = ties[xorshift(rng) % nt];
    return {cols[pick], scores[pick], 4};
  }
  // Hard: iterative deepening with a small transposition table while the search runs.
  constexpr uint32_t TT_ENTRIES = 2048;  // 24 KB
  std::unique_ptr<Entry[]> table(new (std::nothrow) Entry[TT_ENTRIES]);
  if (table) {
    memset(table.get(), 0, sizeof(Entry) * TT_ENTRIES);
    ai.table = table.get();
    ai.tableMask = TT_ENTRIES - 1;
  }
  ai.deadline = millis() + timeLimitMs;
  const uint64_t cur = b.stones[b.toMove], mask = b.mask();
  int rootOrder[7];
  int n = ai.orderedMoves(cur, mask, playable(mask), -1, rootOrder);
  Result result{rootOrder[0], 0, 0};
  const int remaining = 42 - b.moves;
  for (int depth = 1; depth <= (remaining < 20 ? remaining : 20); ++depth) {
    int alpha = -WIN * 2;
    const int beta = WIN * 2;
    int bestCol = -1, bestScore = -WIN * 2;
    for (int i = 0; i < n; ++i) {
      const int c = rootOrder[i];
      const uint64_t m = (mask + bottomBit(c)) & column(c);
      const int s = -ai.negamax(cur ^ mask, mask | m, b.moves + 1, depth - 1, -beta, -alpha, 1);
      if (ai.aborted) break;
      if (s > bestScore) {
        bestScore = s;
        bestCol = c;
      }
      if (s > alpha) alpha = s;
    }
    if (ai.aborted) break;
    result = {bestCol, bestScore, depth};
    // Search the best move first next iteration.
    for (int i = 0; i < n; ++i) {
      if (rootOrder[i] == bestCol) {
        for (int j = i; j > 0; --j) rootOrder[j] = rootOrder[j - 1];
        rootOrder[0] = bestCol;
        break;
      }
    }
    if (bestScore >= WIN - 100 || bestScore <= -(WIN - 100)) break;
  }
  return result;
}

}  // namespace fourrow
