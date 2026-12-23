#include "CheckersEngine.h"

#include <Arduino.h>

#include <cstring>

#include "AxiomCommon.h"

namespace checkers {

namespace {
inline int sqIndex(const int f, const int r) { return (f >= 0 && f < 8 && r >= 0 && r < 8) ? r * 8 + f : -1; }
inline int absi(const int v) { return v < 0 ? -v : v; }

int dirCount(const int8_t piece, int8_t dirs[4][2]) {
  if (absi(piece) == 2) {
    const int8_t all[4][2] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
    memcpy(dirs, all, sizeof all);
    return 4;
  }
  const int8_t dr = piece > 0 ? 1 : -1;
  dirs[0][0] = 1, dirs[0][1] = dr;
  dirs[1][0] = -1, dirs[1][1] = dr;
  return 2;
}

void collectJumps(const int from, const int8_t piece, int8_t* board, Move& path, Move* out, int& n, const int cap) {
  bool extended = false;
  int8_t dirs[4][2];
  const int nd = dirCount(piece, dirs);
  for (int k = 0; k < nd; ++k) {
    const int mid = sqIndex(from % 8 + dirs[k][0], from / 8 + dirs[k][1]);
    const int land = sqIndex(from % 8 + 2 * dirs[k][0], from / 8 + 2 * dirs[k][1]);
    if (mid < 0 || land < 0) continue;
    const int8_t m = board[mid];
    if (m == 0 || (m > 0) == (piece > 0) || board[land] != 0) continue;
    if (path.pathLen >= MAX_PATH) continue;
    const int8_t savedMid = board[mid];
    board[from] = 0;
    board[mid] = 0;
    board[land] = piece;
    extended = true;
    path.path[path.pathLen++] = land;
    path.captures[path.captureCount++] = mid;
    const bool crowned = absi(piece) == 1 && land / 8 == (piece > 0 ? 7 : 0);
    if (crowned) {
      if (n < cap) out[n++] = path;
    } else {
      collectJumps(land, piece, board, path, out, n, cap);
    }
    --path.pathLen;
    --path.captureCount;
    board[land] = 0;
    board[mid] = savedMid;
    board[from] = piece;
  }
  if (!extended && path.pathLen > 1 && n < cap) out[n++] = path;
}

}  // namespace

void Position::start(Position& p) {
  p = Position{};
  memset(p.b, 0, sizeof p.b);
  for (int s = 0; s < 64; ++s) {
    if (!isDark(s)) continue;
    if (s / 8 <= 2) p.b[s] = 1;
    if (s / 8 >= 5) p.b[s] = -1;
  }
}

int Position::moves(Move* out, const int cap) const {
  int jumps = 0;
  int8_t board[64];
  memcpy(board, b, sizeof board);
  for (int from = 0; from < 64; ++from) {
    const int8_t p = b[from];
    if (p == 0 || (p > 0) != (side > 0)) continue;
    Move path;
    path.path[0] = from;
    path.pathLen = 1;
    collectJumps(from, p, board, path, out, jumps, cap);
  }
  if (jumps > 0) return jumps;
  int n = 0;
  for (int from = 0; from < 64; ++from) {
    const int8_t p = b[from];
    if (p == 0 || (p > 0) != (side > 0)) continue;
    int8_t dirs[4][2];
    const int nd = dirCount(p, dirs);
    for (int k = 0; k < nd; ++k) {
      const int q = sqIndex(from % 8 + dirs[k][0], from / 8 + dirs[k][1]);
      if (q >= 0 && b[q] == 0 && n < cap) {
        Move m;
        m.path[0] = from;
        m.path[1] = q;
        m.pathLen = 2;
        out[n++] = m;
      }
    }
  }
  return n;
}

void Position::make(const Move& m) {
  int8_t p = b[m.from()];
  const bool wasKing = absi(p) == 2;
  b[m.from()] = 0;
  for (int i = 0; i < m.captureCount; ++i) b[m.captures[i]] = 0;
  if (absi(p) == 1 && m.to() / 8 == (p > 0 ? 7 : 0)) p *= 2;
  b[m.to()] = p;
  quietPlies = (m.captureCount == 0 && wasKing) ? quietPlies + 1 : 0;
  side = -side;
}

int Position::count(const int8_t s, int& men, int& kings) const {
  men = kings = 0;
  for (int i = 0; i < 64; ++i) {
    const int8_t p = b[i];
    if (p == 0 || (p > 0) != (s > 0)) continue;
    if (absi(p) == 1) {
      ++men;
    } else {
      ++kings;
    }
  }
  return men + kings;
}

// ---- AI ----

namespace {

constexpr int WIN = 100000;

int kingMobility(const Position& p, const int s) {
  int n = 0;
  const int8_t d[4][2] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
  for (int k = 0; k < 4; ++k) {
    const int q = sqIndex(s % 8 + d[k][0], s / 8 + d[k][1]);
    if (q >= 0 && p.b[q] == 0) ++n;
  }
  return n;
}

int evaluate(const Position& p, const bool rich) {
  int score = 0;
  for (int s = 0; s < 64; ++s) {
    const int8_t pc = p.b[s];
    if (pc == 0) continue;
    const bool mine = pc > 0;
    int v = absi(pc) == 1 ? 100 : 160;
    if (rich) {
      const int r = s / 8, f = s % 8;
      if (absi(pc) == 1) {
        v += (mine ? r : 7 - r) * 3;
        if ((mine && r == 0) || (!mine && r == 7)) v += 12;
      } else {
        v += kingMobility(p, s) * 3;
      }
      if (f >= 2 && f <= 5 && r >= 2 && r <= 5) v += 6;
      if (f == 0 || f == 7) v -= 3;
    }
    score += mine ? v : -v;
  }
  if (rich) {
    int hm, hk, am, ak;
    p.count(1, hm, hk);
    p.count(-1, am, ak);
    const int h = hm + hk * 2, a = am + ak * 2;
    if (h != a && h + a > 0) score += (h - a) * 120 / (h + a);
  }
  return p.side > 0 ? score : -score;
}

struct Search {
  unsigned long deadline;
  bool aborted = false;
  int nodes = 0;
};

int negamax(const Position& p, const int depth, int alpha, const int beta, const int ply, const bool rich, Search& st) {
  if ((++st.nodes & 255) == 0 && millis() > st.deadline) st.aborted = true;
  if (st.aborted) return 0;
  Move* moves = new Move[40];
  if (!moves) return evaluate(p, rich);
  const int n = p.moves(moves, 40);
  if (n == 0) {
    delete[] moves;
    return -WIN + ply;
  }
  if (p.quietPlies >= 80) {
    delete[] moves;
    return 0;
  }
  if (depth <= 0 && (moves[0].captureCount == 0 || depth < -4)) {
    delete[] moves;
    return evaluate(p, rich);
  }
  // Captures first (longest first).
  for (int i = 1; i < n; ++i) {
    const Move m = moves[i];
    int j = i - 1;
    while (j >= 0 && moves[j].captureCount < m.captureCount) {
      moves[j + 1] = moves[j];
      --j;
    }
    moves[j + 1] = m;
  }
  for (int i = 0; i < n; ++i) {
    Position next = p;
    next.make(moves[i]);
    const int s = -negamax(next, depth - 1, -beta, -alpha, ply + 1, rich, st);
    if (st.aborted) break;
    if (s >= beta) {
      delete[] moves;
      return s;
    }
    if (s > alpha) alpha = s;
  }
  delete[] moves;
  return alpha;
}

int search(const Position& p, Move* moves, const int n, const int depth, const bool rich, Search& st) {
  int alpha = -WIN - 1, best = -1;
  for (int i = 0; i < n; ++i) {
    Position next = p;
    next.make(moves[i]);
    const int s = -negamax(next, depth - 1, -WIN - 1, -alpha, 1, rich, st);
    if (st.aborted) break;
    if (s > alpha || best < 0) {
      alpha = s;
      best = i;
    }
  }
  return best;
}

}  // namespace

bool bestMove(const Position& p, const Difficulty d, const uint32_t seed, const unsigned long timeLimitMs, Move& out) {
  Move* moves = new Move[40];
  if (!moves) return false;
  const int n = p.moves(moves, 40);
  if (n == 0) {
    delete[] moves;
    return false;
  }
  axiom::Rng rng(seed);
  for (int i = n - 1; i > 0; --i) {
    const int j = rng.below(i + 1);
    const Move t = moves[i];
    moves[i] = moves[j];
    moves[j] = t;
  }
  if (n == 1) {
    out = moves[0];
    delete[] moves;
    return true;
  }
  if (d == Easy) {
    int best = 0;
    float bestScore = -1e9f;
    for (int i = 0; i < n; ++i) {
      float s = rng.unit() * 40 + moves[i].captureCount * 30;
      const int adv = p.side > 0 ? moves[i].to() / 8 - moves[i].from() / 8 : moves[i].from() / 8 - moves[i].to() / 8;
      s += adv * 8;
      if (s > bestScore) {
        bestScore = s;
        best = i;
      }
    }
    out = moves[best];
    delete[] moves;
    return true;
  }
  Search st;
  st.deadline = millis() + timeLimitMs;
  int best;
  if (d == Medium) {
    best = search(p, moves, n, 3, false, st);
  } else {
    best = search(p, moves, n, 5, true, st);
    if (!st.aborted && millis() < st.deadline - timeLimitMs / 2) {
      const int deeper = search(p, moves, n, 6, true, st);
      if (!st.aborted && deeper >= 0) best = deeper;
    }
  }
  out = moves[best >= 0 ? best : 0];
  delete[] moves;
  return true;
}

}  // namespace checkers
