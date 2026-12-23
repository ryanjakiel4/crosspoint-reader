#include "ChessEngine.h"

#include <Arduino.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "AxiomCommon.h"

namespace chess {

int lastDepth = 0, lastNodes = 0;

namespace {
const int VALUE[7] = {0, 100, 320, 330, 500, 900, 0};
const int8_t KNIGHT_D[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
const int8_t KING_D[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
const int8_t DIAG_D[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
const int8_t ORTHO_D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

inline int sqIndex(const int f, const int r) { return (f >= 0 && f < 8 && r >= 0 && r < 8) ? r * 8 + f : -1; }
inline int absi(const int v) { return v < 0 ? -v : v; }

// Piece-square tables from White's view, a8 first.
const int8_t PST[7][64] = {
    {},
    {0,  0,   0,  0, 0,  0,  0,  0,   50,  50, 50, 50, 50, 50, 50, 50, 10, 10, 20, 30, 30,  20,
     10, 10,  5,  5, 10, 25, 25, 10,  5,   5,  0,  0,  0,  20, 20, 0,  0,  0,  5,  -5, -10, 0,
     0,  -10, -5, 5, 5,  10, 10, -20, -20, 10, 10, 5,  0,  0,  0,  0,  0,  0,  0,  0},
    {-50, -40, -30, -30, -30, -30, -40, -50, -40, -20, 0,   0,   0,   0,   -20, -40, -30, 0,   10,  15, 15, 10,
     0,   -30, -30, 5,   15,  20,  20,  15,  5,   -30, -30, 0,   15,  20,  20,  15,  0,   -30, -30, 5,  10, 15,
     15,  10,  5,   -30, -40, -20, 0,   5,   5,   0,   -20, -40, -50, -40, -30, -30, -30, -30, -40, -50},
    {-20, -10, -10, -10, -10, -10, -10, -20, -10, 0,   0,   0,   0,   0,   0,   -10, -10, 0,   5,   10, 10, 5,
     0,   -10, -10, 5,   5,   10,  10,  5,   5,   -10, -10, 0,   10,  10,  10,  10,  0,   -10, -10, 10, 10, 10,
     10,  10,  10,  -10, -10, 5,   0,   0,   0,   0,   5,   -10, -20, -10, -10, -10, -10, -10, -10, -20},
    {0,  0, 0, 0, 0, 0, 0, 0,  5,  10, 10, 10, 10, 10, 10, 5,  -5, 0, 0, 0, 0, 0, 0, -5, -5, 0, 0, 0, 0, 0, 0, -5,
     -5, 0, 0, 0, 0, 0, 0, -5, -5, 0,  0,  0,  0,  0,  0,  -5, -5, 0, 0, 0, 0, 0, 0, -5, 0,  0, 0, 5, 5, 0, 0, 0},
    {-20, -10, -10, -5,  -5,  -10, -10, -20, -10, 0,  0, 0,   0,   0,   0,   -10, -10, 0,   5,   5,  5, 5,
     0,   -10, -5,  0,   5,   5,   5,   5,   0,   -5, 0, 0,   5,   5,   5,   5,   0,   -5,  -10, 5,  5, 5,
     5,   5,   0,   -10, -10, 0,   5,   0,   0,   0,  0, -10, -20, -10, -10, -5,  -5,  -10, -10, -20},
    {-30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -30, -40, -40, -50, -50, -40,
     -40, -30, -30, -40, -40, -50, -50, -40, -40, -30, -20, -30, -30, -40, -40, -30, -30, -20, -10, -20, -20, -20,
     -20, -20, -20, -10, 20,  20,  0,   0,   0,   0,   20,  20,  20,  30,  10,  0,   0,   10,  30,  20},
};
const int8_t KING_END[64] = {-50, -40, -30, -20, -20, -30, -40, -50, -30, -20, -10, 0,   0,   -10, -20, -30,
                             -30, -10, 20,  30,  30,  20,  -10, -30, -30, -10, 30,  40,  40,  30,  -10, -30,
                             -30, -10, 30,  40,  40,  30,  -10, -30, -30, -10, 20,  30,  30,  20,  -10, -30,
                             -30, -30, 0,   0,   0,   0,   -30, -30, -50, -30, -30, -30, -30, -30, -30, -50};

inline int tableIndex(const int s, const bool white) {
  const int f = s % 8, r = s / 8;
  return white ? (7 - r) * 8 + f : r * 8 + f;
}

int centerDistance(const int s) {
  const int f = s % 8, r = s / 8;
  const int a = 3 - f > f - 4 ? 3 - f : f - 4;
  const int b = 3 - r > r - 4 ? 3 - r : r - 4;
  return a + b;
}

}  // namespace

void Position::start(Position& p) {
  p = Position{};
  memset(p.b, 0, sizeof p.b);
  const int8_t back[8] = {R, N, B, Q, KING, B, N, R};
  for (int f = 0; f < 8; ++f) {
    p.b[f] = back[f];
    p.b[8 + f] = P;
    p.b[48 + f] = -P;
    p.b[56 + f] = -back[f];
  }
}

int Position::kingSquare(const int8_t s) const {
  for (int i = 0; i < 64; ++i) {
    if (b[i] == KING * s) return i;
  }
  return 0;
}

bool Position::attacked(const int target, const int8_t s) const {
  const int f = target % 8, r = target / 8;
  const int pr = r - s;
  for (int df = -1; df <= 1; df += 2) {
    const int q = sqIndex(f + df, pr);
    if (q >= 0 && b[q] == P * s) return true;
  }
  for (int k = 0; k < 8; ++k) {
    int q = sqIndex(f + KNIGHT_D[k][0], r + KNIGHT_D[k][1]);
    if (q >= 0 && b[q] == N * s) return true;
    q = sqIndex(f + KING_D[k][0], r + KING_D[k][1]);
    if (q >= 0 && b[q] == KING * s) return true;
  }
  for (int k = 0; k < 4; ++k) {
    int x = f + DIAG_D[k][0], y = r + DIAG_D[k][1];
    while (true) {
      const int q = sqIndex(x, y);
      if (q < 0) break;
      const int8_t p = b[q];
      if (p != 0) {
        if (p == B * s || p == Q * s) return true;
        break;
      }
      x += DIAG_D[k][0];
      y += DIAG_D[k][1];
    }
    x = f + ORTHO_D[k][0];
    y = r + ORTHO_D[k][1];
    while (true) {
      const int q = sqIndex(x, y);
      if (q < 0) break;
      const int8_t p = b[q];
      if (p != 0) {
        if (p == R * s || p == Q * s) return true;
        break;
      }
      x += ORTHO_D[k][0];
      y += ORTHO_D[k][1];
    }
  }
  return false;
}

int Position::pseudoMoves(Move* out, const int cap, const bool capturesOnly) const {
  int n = 0;
  const int8_t s = side;
  auto add = [&](const int from, const int to, const int8_t promo, const uint8_t flag) {
    if (n < cap) out[n++] = Move{static_cast<uint8_t>(from), static_cast<uint8_t>(to), promo, flag};
  };
  for (int from = 0; from < 64; ++from) {
    const int8_t p = b[from];
    if (p == 0 || (p > 0) != (s > 0)) continue;
    const int kind = absi(p);
    const int f = from % 8, r = from / 8;
    if (kind == P) {
      const int dir = s;
      const int lastRank = s > 0 ? 7 : 0, startRank = s > 0 ? 1 : 6;
      auto addPawn = [&](const int to, const uint8_t flag) {
        if (to / 8 == lastRank) {
          add(from, to, Q, flag);
          add(from, to, N, flag);
          add(from, to, R, flag);
          add(from, to, B, flag);
        } else {
          add(from, to, 0, flag);
        }
      };
      if (!capturesOnly) {
        const int one = sqIndex(f, r + dir);
        if (one >= 0 && b[one] == 0) {
          addPawn(one, 0);
          const int two = sqIndex(f, r + 2 * dir);
          if (r == startRank && two >= 0 && b[two] == 0) add(from, two, 0, 1);
        }
      }
      for (int df = -1; df <= 1; df += 2) {
        const int q = sqIndex(f + df, r + dir);
        if (q < 0) continue;
        if (b[q] != 0 && (b[q] > 0) != (s > 0)) {
          addPawn(q, 0);
        } else if (q == ep) {
          add(from, q, 0, 2);
        }
      }
    } else if (kind == N || kind == KING) {
      for (int k = 0; k < 8; ++k) {
        const int8_t* d = kind == N ? KNIGHT_D[k] : KING_D[k];
        const int q = sqIndex(f + d[0], r + d[1]);
        if (q < 0) continue;
        const int8_t t = b[q];
        if (t == 0) {
          if (!capturesOnly) add(from, q, 0, 0);
        } else if ((t > 0) != (s > 0)) {
          add(from, q, 0, 0);
        }
      }
      if (kind == KING && !capturesOnly) {
        const int home = s > 0 ? 4 : 60;
        if (from == home && !attacked(home, -s)) {
          const uint8_t kBit = s > 0 ? 1 : 4, qBit = s > 0 ? 2 : 8;
          if ((castle & kBit) && b[home + 3] == R * s && b[home + 1] == 0 && b[home + 2] == 0 &&
              !attacked(home + 1, -s) && !attacked(home + 2, -s)) {
            add(home, home + 2, 0, 3);
          }
          if ((castle & qBit) && b[home - 4] == R * s && b[home - 1] == 0 && b[home - 2] == 0 && b[home - 3] == 0 &&
              !attacked(home - 1, -s) && !attacked(home - 2, -s)) {
            add(home, home - 2, 0, 4);
          }
        }
      }
    } else {
      const int dirs = kind == Q ? 8 : 4;
      for (int k = 0; k < dirs; ++k) {
        const int8_t* d = kind == B ? DIAG_D[k] : (kind == R ? ORTHO_D[k] : (k < 4 ? DIAG_D[k] : ORTHO_D[k - 4]));
        int x = f + d[0], y = r + d[1];
        while (true) {
          const int q = sqIndex(x, y);
          if (q < 0) break;
          const int8_t t = b[q];
          if (t == 0) {
            if (!capturesOnly) add(from, q, 0, 0);
          } else {
            if ((t > 0) != (s > 0)) add(from, q, 0, 0);
            break;
          }
          x += d[0];
          y += d[1];
        }
      }
    }
  }
  return n;
}

void Position::make(const Move& m) {
  const int8_t p = b[m.from];
  const int8_t captured = b[m.to];
  b[m.to] = m.promo != 0 ? static_cast<int8_t>(m.promo * side) : p;
  b[m.from] = 0;
  switch (m.flag) {
    case 2:
      b[m.to - 8 * side] = 0;
      break;
    case 3:
      b[m.from + 1] = b[m.from + 3];
      b[m.from + 3] = 0;
      break;
    case 4:
      b[m.from - 1] = b[m.from - 4];
      b[m.from - 4] = 0;
      break;
    default:
      break;
  }
  if (absi(p) == KING) castle &= side > 0 ? ~static_cast<uint8_t>(3) : ~static_cast<uint8_t>(12);
  const int squares[2] = {m.from, m.to};
  for (const int s : squares) {
    if (s == 0) castle &= ~static_cast<uint8_t>(2);
    if (s == 7) castle &= ~static_cast<uint8_t>(1);
    if (s == 56) castle &= ~static_cast<uint8_t>(8);
    if (s == 63) castle &= ~static_cast<uint8_t>(4);
  }
  ep = m.flag == 1 ? static_cast<int8_t>(m.from + 8 * side) : -1;
  halfmove = (absi(p) == P || captured != 0 || m.flag == 2) ? 0 : halfmove + 1;
  if (side < 0) ++fullmove;
  side = -side;
}

int Position::legalMoves(Move* out, const int cap) const {
  Move pseudo[128];
  const int n = pseudoMoves(pseudo, 128);
  int k = 0;
  for (int i = 0; i < n; ++i) {
    Position next = *this;
    next.make(pseudo[i]);
    if (!next.attacked(next.kingSquare(side), next.side) && k < cap) out[k++] = pseudo[i];
  }
  return k;
}

bool Position::insufficientMaterial() const {
  int minors = 0;
  for (int i = 0; i < 64; ++i) {
    const int k = absi(b[i]);
    if (k == 0 || k == KING) continue;
    if (k == N || k == B) {
      ++minors;
    } else {
      return false;
    }
  }
  return minors <= 1;
}

uint32_t Position::hash() const {
  uint32_t h = 2166136261u;
  for (int i = 0; i < 64; ++i) h = (h ^ static_cast<uint8_t>(b[i])) * 16777619u;
  h = (h ^ static_cast<uint8_t>(side)) * 16777619u;
  h = (h ^ castle) * 16777619u;
  h = (h ^ static_cast<uint8_t>(ep)) * 16777619u;
  return h;
}

void Position::notation(const Move& m, char* out, const int cap) const {
  if (m.flag == 3) {
    snprintf(out, cap, "O-O");
    return;
  }
  if (m.flag == 4) {
    snprintf(out, cap, "O-O-O");
    return;
  }
  static const char* const LETTER[7] = {"", "", "N", "B", "R", "Q", "K"};
  const int kind = absi(b[m.from]);
  const bool capture = b[m.to] != 0 || m.flag == 2;
  char promo[4] = "";
  if (m.promo) snprintf(promo, sizeof promo, "=%s", LETTER[absi(m.promo)]);
  Position next = *this;
  next.make(m);
  const char* check = "";
  if (next.inCheck()) {
    Move tmp[128];
    check = next.legalMoves(tmp, 128) == 0 ? "#" : "+";
  }
  snprintf(out, cap, "%s%c%d%c%c%d%s%s", LETTER[kind], 'a' + m.from % 8, m.from / 8 + 1, capture ? 'x' : '-',
           'a' + m.to % 8, m.to / 8 + 1, promo, check);
}

// ---- Search ----

namespace {

int evaluate(const Position& p, const bool endgameKnowledge) {
  int score = 0, nonPawn = 0, queens = 0, wk = 0, bk = 0;
  for (int s = 0; s < 64; ++s) {
    const int8_t pc = p.b[s];
    if (pc == 0) continue;
    const int k = absi(pc);
    if (k != P && k != KING) nonPawn += VALUE[k];
    if (k == Q) ++queens;
    if (k == KING) {
      if (pc > 0) {
        wk = s;
      } else {
        bk = s;
      }
    }
  }
  const bool endgame = endgameKnowledge && (queens == 0 || nonPawn <= 2 * 900 + 2 * 330);
  int material = 0;
  for (int s = 0; s < 64; ++s) {
    const int8_t pc = p.b[s];
    if (pc == 0) continue;
    const int k = absi(pc);
    const bool white = pc > 0;
    const int idx = tableIndex(s, white);
    int v = VALUE[k] + ((k == KING && endgame) ? KING_END[idx] : PST[k][idx]);
    score += white ? v : -v;
    material += white ? VALUE[k] : -VALUE[k];
  }
  if (endgame) {
    const int dist = absi(wk % 8 - bk % 8) + absi(wk / 8 - bk / 8);
    if (material > 200) {
      score += (14 - dist) * 6 + centerDistance(bk) * 10;
    } else if (material < -200) {
      score -= (14 - dist) * 6 + centerDistance(wk) * 10;
    }
  }
  return p.side > 0 ? score : -score;
}

int orderScore(const Position& p, const Move& m) {
  int s = 0;
  const int8_t victim = p.b[m.to];
  if (victim != 0) s += 10 * VALUE[absi(victim)] - VALUE[absi(p.b[m.from])] / 10 + 1000;
  if (m.flag == 2) s += 1000;
  if (m.promo) s += 8000 + VALUE[absi(m.promo)];
  return s;
}

void sortMoves(const Position& p, Move* moves, const int n) {
  int scores[128];
  for (int i = 0; i < n; ++i) scores[i] = orderScore(p, moves[i]);
  for (int i = 1; i < n; ++i) {
    const Move m = moves[i];
    const int sc = scores[i];
    int j = i - 1;
    while (j >= 0 && scores[j] < sc) {
      moves[j + 1] = moves[j];
      scores[j + 1] = scores[j];
      --j;
    }
    moves[j + 1] = m;
    scores[j + 1] = sc;
  }
}

struct Search {
  unsigned long deadline;
  int nodes = 0;
  bool aborted = false;
  bool ordering, quiesce, endgame;
};

int quiescence(const Position& p, int alpha, const int beta, const int qdepth, Search& st) {
  ++st.nodes;
  const int stand = evaluate(p, st.endgame);
  if (stand >= beta || qdepth >= 4) return stand;
  if (stand > alpha) alpha = stand;
  Move* moves = new Move[64];
  if (!moves) return stand;
  const int n = p.pseudoMoves(moves, 64, true);
  sortMoves(p, moves, n);
  for (int i = 0; i < n; ++i) {
    Position next = p;
    next.make(moves[i]);
    if (next.attacked(next.kingSquare(p.side), next.side)) continue;
    const int score = -quiescence(next, -beta, -alpha, qdepth + 1, st);
    if (score >= beta) {
      delete[] moves;
      return score;
    }
    if (score > alpha) alpha = score;
  }
  delete[] moves;
  return alpha;
}

int negamax(const Position& p, const int depth, int alpha, const int beta, const int ply, Search& st) {
  ++st.nodes;
  if ((st.nodes & 255) == 0 && millis() > st.deadline) st.aborted = true;
  if (st.aborted) return 0;
  if (depth <= 0) return st.quiesce ? quiescence(p, alpha, beta, 0, st) : evaluate(p, st.endgame);
  if (p.halfmove >= 100) return 0;
  Move* moves = new Move[128];
  if (!moves) return evaluate(p, st.endgame);
  const int n = p.pseudoMoves(moves, 128);
  if (st.ordering) sortMoves(p, moves, n);
  int legal = 0;
  for (int i = 0; i < n; ++i) {
    Position next = p;
    next.make(moves[i]);
    if (next.attacked(next.kingSquare(p.side), next.side)) continue;
    ++legal;
    const int score = -negamax(next, depth - 1, -beta, -alpha, ply + 1, st);
    if (st.aborted) {
      delete[] moves;
      return 0;
    }
    if (score >= beta) {
      delete[] moves;
      return score;
    }
    if (score > alpha) alpha = score;
  }
  delete[] moves;
  if (legal == 0) return p.inCheck() ? -MATE + ply : 0;
  return alpha;
}

int rootSearch(const Position& p, Move* moves, const int n, const int depth, Search& st, int& bestIndex) {
  int alpha = -MATE - 1;
  bestIndex = -1;
  for (int i = 0; i < n; ++i) {
    Position next = p;
    next.make(moves[i]);
    const int score = -negamax(next, depth - 1, -MATE - 1, -alpha, 1, st);
    if (st.aborted) break;
    if (score > alpha || bestIndex < 0) {
      alpha = score;
      bestIndex = i;
    }
  }
  return alpha;
}

}  // namespace

bool bestMove(const Position& p, const Difficulty d, const uint32_t seed, const unsigned long timeLimitMs, Move& out) {
  Move* legal = new Move[128];
  if (!legal) return false;
  const int n = p.legalMoves(legal, 128);
  if (n == 0) {
    delete[] legal;
    return false;
  }
  axiom::Rng rng(seed);
  // Shuffle for variety.
  for (int i = n - 1; i > 0; --i) {
    const int j = rng.below(i + 1);
    const Move t = legal[i];
    legal[i] = legal[j];
    legal[j] = t;
  }
  if (d == Easy) {
    if (rng.below(4) == 0) {
      out = legal[rng.below(n)];
      delete[] legal;
      return true;
    }
    int best = 0;
    float bestScore = -1e9f;
    for (int i = 0; i < n; ++i) {
      float s = rng.unit() * 60;
      if (p.b[legal[i].to] != 0) s += VALUE[absi(p.b[legal[i].to])];
      if (legal[i].promo == Q) s += 400;
      const int f = legal[i].to % 8, r = legal[i].to / 8;
      s += (7 - (absi(2 * f - 7) + absi(2 * r - 7)) / 2) * 6;
      if (s > bestScore) {
        bestScore = s;
        best = i;
      }
    }
    out = legal[best];
    delete[] legal;
    return true;
  }
  Search st;
  st.deadline = millis() + timeLimitMs;
  if (d == Medium) {
    st.ordering = false;
    st.quiesce = false;
    st.endgame = false;
    int bi;
    rootSearch(p, legal, n, 2, st, bi);
    out = legal[bi >= 0 ? bi : 0];
    lastDepth = 2;
    lastNodes = st.nodes;
    delete[] legal;
    return true;
  }
  st.ordering = true;
  st.quiesce = true;
  st.endgame = true;
  sortMoves(p, legal, n);
  int best = 0;
  for (int depth = 1; depth <= 4; ++depth) {
    int bi;
    const int score = rootSearch(p, legal, n, depth, st, bi);
    if (st.aborted) break;
    best = bi >= 0 ? bi : best;
    lastDepth = depth;
    lastNodes = st.nodes;
    if (best > 0) {
      const Move m = legal[best];
      for (int i = best; i > 0; --i) legal[i] = legal[i - 1];
      legal[0] = m;
      best = 0;
    }
    if (score > MATE - 100) break;
  }
  out = legal[best];
  delete[] legal;
  return true;
}

}  // namespace chess
