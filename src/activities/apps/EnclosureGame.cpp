#include "EnclosureGame.h"

#include <cmath>
#include <cstring>
#include <memory>

namespace {
constexpr float EPS = 1e-7f;
constexpr float BOARD_H = 0.9f;

float cross(const axiom::Pt& o, const axiom::Pt& a, const axiom::Pt& b) {
  return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

bool segmentsCross(const axiom::Pt& a, const axiom::Pt& b, const axiom::Pt& c, const axiom::Pt& d) {
  const float d1 = cross(c, d, a), d2 = cross(c, d, b), d3 = cross(a, b, c), d4 = cross(a, b, d);
  return ((d1 > EPS && d2 < -EPS) || (d1 < -EPS && d2 > EPS)) && ((d3 > EPS && d4 < -EPS) || (d3 < -EPS && d4 > EPS));
}

float distanceToSegment(const axiom::Pt& p, const axiom::Pt& a, const axiom::Pt& b) {
  const float dx = b.x - a.x, dy = b.y - a.y;
  const float len2 = dx * dx + dy * dy;
  float t = len2 == 0 ? 0 : ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2;
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  const axiom::Pt q{a.x + t * dx, a.y + t * dy};
  return p.distance(q);
}
}  // namespace

float EnclosureGame::polygonArea(const axiom::Pt* pts, const uint8_t* walk, const int len) {
  float sum = 0;
  for (int i = 0; i < len; ++i) {
    const axiom::Pt& a = pts[walk[i]];
    const axiom::Pt& b = pts[walk[(i + 1) % len]];
    sum += a.x * b.y - b.x * a.y;
  }
  return sum / 2;
}

bool EnclosureGame::pointInPolygon(const axiom::Pt& p, const axiom::Pt* pts, const uint8_t* walk, const int len) {
  bool inside = false;
  for (int i = 0, j = len - 1; i < len; j = i++) {
    const axiom::Pt& a = pts[walk[i]];
    const axiom::Pt& b = pts[walk[j]];
    if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) inside = !inside;
  }
  return inside;
}

void EnclosureGame::setup(const int n, const bool bonus, const bool triangles, const uint32_t seed) {
  axiom::Rng rng(seed);
  count = n > MAX_P ? MAX_P : n;
  bonusTurn = bonus;
  trianglesOnly = triangles;
  edgeCount = faceCount = moveCount = 0;
  scores[0] = scores[1] = 0;
  current = 0;
  over = false;
  winner = -1;
  const float minGap = 0.075f, margin = 0.05f;
  for (int attempt = 0; attempt < 200; ++attempt) {
    const float lineGap = attempt < 40 ? 0.012f : attempt < 100 ? 0.007f : attempt < 160 ? 0.004f : 0;
    int placed = 0, tries = 0;
    while (placed < count && tries < 600) {
      ++tries;
      const axiom::Pt p{margin + rng.unit() * (1 - 2 * margin), margin + rng.unit() * (BOARD_H - 2 * margin)};
      bool ok = true;
      for (int i = 0; i < placed && ok; ++i) ok = points[i].distance(p) >= minGap;
      for (int i = 0; i < placed && ok; ++i) {
        for (int j = i + 1; j < placed && ok; ++j) {
          ok = !(distanceToSegment(p, points[i], points[j]) < lineGap ||
                 distanceToSegment(points[i], p, points[j]) < lineGap ||
                 distanceToSegment(points[j], p, points[i]) < lineGap);
        }
      }
      if (ok) points[placed++] = p;
    }
    if (placed == count) break;
  }
  // Convex hull area (monotone chain on a sorted copy of indices).
  uint8_t idx[MAX_P];
  for (int i = 0; i < count; ++i) idx[i] = i;
  for (int i = 1; i < count; ++i) {  // insertion sort by x then y
    const uint8_t k = idx[i];
    int j = i - 1;
    while (j >= 0 &&
           (points[idx[j]].x > points[k].x || (points[idx[j]].x == points[k].x && points[idx[j]].y > points[k].y))) {
      idx[j + 1] = idx[j];
      --j;
    }
    idx[j + 1] = k;
  }
  uint8_t hull[2 * MAX_P];
  int h = 0;
  for (int i = 0; i < count; ++i) {
    while (h >= 2 && cross(points[hull[h - 2]], points[hull[h - 1]], points[idx[i]]) <= 0) --h;
    hull[h++] = idx[i];
  }
  const int lower = h + 1;
  for (int i = count - 2; i >= 0; --i) {
    while (h >= lower && cross(points[hull[h - 2]], points[hull[h - 1]], points[idx[i]]) <= 0) --h;
    hull[h++] = idx[i];
  }
  --h;
  hullArea = std::fabs(polygonArea(points, hull, h));
}

bool EnclosureGame::hasEdge(const int u, const int v) const {
  for (int i = 0; i < edgeCount; ++i) {
    if ((edgeU[i] == u && edgeV[i] == v) || (edgeU[i] == v && edgeV[i] == u)) return true;
  }
  return false;
}

int EnclosureGame::neighbourCount(const int u) const {
  int n = 0;
  for (int i = 0; i < edgeCount; ++i) n += edgeU[i] == u || edgeV[i] == u;
  return n;
}

const char* EnclosureGame::illegalReason(const int u, const int v) const {
  if (u == v) return "Pick two different points.";
  if (hasEdge(u, v)) return "That line is already drawn.";
  const axiom::Pt& a = points[u];
  const axiom::Pt& b = points[v];
  for (int i = 0; i < edgeCount; ++i) {
    if (edgeU[i] == u || edgeU[i] == v || edgeV[i] == u || edgeV[i] == v) continue;
    if (segmentsCross(a, b, points[edgeU[i]], points[edgeV[i]])) return "Lines can't cross.";
  }
  for (int i = 0; i < count; ++i) {
    if (i != u && i != v && distanceToSegment(points[i], a, b) < 0.01f) return "Lines can't pass through a point.";
  }
  const axiom::Pt mid{(a.x + b.x) / 2, (a.y + b.y) / 2};
  for (int f = 0; f < faceCount; ++f) {
    if (pointInPolygon(mid, points, faces[f].walk, faces[f].len)) return "That area is already claimed.";
  }
  return nullptr;
}

bool EnclosureGame::isDead(const int id) const {
  for (int f = 0; f < faceCount; ++f) {
    bool onWalk = false;
    for (int k = 0; k < faces[f].len; ++k) onWalk |= faces[f].walk[k] == id;
    if (!onWalk && pointInPolygon(points[id], points, faces[f].walk, faces[f].len)) return true;
  }
  return false;
}

int EnclosureGame::legalTargets(const int u, int* out) const {
  int n = 0;
  for (int v = 0; v < count; ++v) {
    if (v != u && !isDead(v) && illegalReason(u, v) == nullptr) out[n++] = v;
  }
  return n;
}

int EnclosureGame::legalMoves(uint8_t* outU, uint8_t* outV, const int cap) const {
  bool dead[MAX_P];
  for (int i = 0; i < count; ++i) dead[i] = isDead(i);
  int n = 0;
  for (int u = 0; u < count && n < cap; ++u) {
    if (dead[u]) continue;
    for (int v = u + 1; v < count && n < cap; ++v) {
      if (dead[v] || illegalReason(u, v) != nullptr) continue;
      outU[n] = u;
      outV[n] = v;
      ++n;
    }
  }
  return n;
}

int EnclosureGame::nextHalfEdge(const int a, const int b) const {
  const axiom::Pt& pb = points[b];
  const float base = std::atan2(points[a].y - pb.y, points[a].x - pb.x);
  int best = a;
  float bestTurn = 1e9f;
  for (int i = 0; i < edgeCount; ++i) {
    int c;
    if (edgeU[i] == b)
      c = edgeV[i];
    else if (edgeV[i] == b)
      c = edgeU[i];
    else
      continue;
    if (c == a) continue;
    float turn = base - std::atan2(points[c].y - pb.y, points[c].x - pb.x);
    while (turn <= 0) turn += 6.2831853f;
    while (turn > 6.2831853f) turn -= 6.2831853f;
    if (turn < bestTurn) {
      bestTurn = turn;
      best = c;
    }
  }
  return best;
}

int EnclosureGame::walkFace(const int u, const int v, uint8_t* walk) const {
  int len = 0;
  walk[len++] = u;
  int a = u, b = v;
  for (int steps = 0; steps < 4 * edgeCount + 4 && len < MAX_P; ++steps) {
    const int c = nextHalfEdge(a, b);
    a = b;
    b = c;
    if (a == u && b == v) return len;
    walk[len++] = a;
  }
  return len;
}

int EnclosureGame::newFaces(const int u, const int v, Face* out) const {
  uint8_t left[MAX_P], right[MAX_P];
  const int ll = walkFace(u, v, left);
  // A bridge edge has the same face on both sides: no loop was closed.
  for (int i = 0; i < ll; ++i) {
    if (left[i] == v && left[(i + 1) % ll] == u) return 0;
  }
  const int rl = walkFace(v, u, right);
  Face sides[2];
  int ns = 0;
  const float la = polygonArea(points, left, ll), ra = polygonArea(points, right, rl);
  if (la > EPS) {
    sides[ns].len = ll;
    memcpy(sides[ns].walk, left, ll);
    sides[ns++].area = la;
  }
  if (ra > EPS) {
    sides[ns].len = rl;
    memcpy(sides[ns].walk, right, rl);
    sides[ns++].area = ra;
  }
  if (trianglesOnly) {
    int n = 0;
    for (int s = 0; s < ns; ++s) {
      if (sides[s].len != 3 || sides[s].walk[0] == sides[s].walk[1] || sides[s].walk[1] == sides[s].walk[2] ||
          sides[s].walk[0] == sides[s].walk[2])
        continue;
      bool empty = true;
      for (int p = 0; p < count && empty; ++p) {
        if (p == sides[s].walk[0] || p == sides[s].walk[1] || p == sides[s].walk[2]) continue;
        empty = !pointInPolygon(points[p], points, sides[s].walk, 3);
      }
      if (empty) out[n++] = sides[s];
    }
    return n;
  }
  if (ns == 0) return 0;
  const Face& side = ns == 2 && sides[1].area > sides[0].area ? sides[1] : sides[0];
  float net = side.area;
  for (int f = 0; f < faceCount; ++f) {
    bool shares = false;
    for (int k = 0; k < faces[f].len && !shares; ++k) {
      for (int j = 0; j < side.len; ++j) shares |= faces[f].walk[k] == side.walk[j];
    }
    if (shares) continue;
    if (pointInPolygon(points[faces[f].walk[0]], points, side.walk, side.len)) net -= faces[f].area;
  }
  out[0] = side;
  out[0].area = net > 0 ? net : 0;
  return 1;
}

void EnclosureGame::addEdge(const int u, const int v) {
  if (edgeCount >= MAX_E) return;
  edgeU[edgeCount] = u;
  edgeV[edgeCount] = v;
  ++edgeCount;
}

void EnclosureGame::removeLastEdge() {
  if (edgeCount > 0) --edgeCount;
}

float EnclosureGame::previewGain(const int u, const int v) {
  if (neighbourCount(u) == 0 || neighbourCount(v) == 0) return 0;
  addEdge(u, v);
  Face out[2];
  const int n = newFaces(u, v, out);
  removeLastEdge();
  float g = 0;
  for (int i = 0; i < n; ++i) g += out[i].area;
  return g;
}

float EnclosureGame::play(const int u, const int v) {
  const int player = current;
  const bool closes = neighbourCount(u) > 0 && neighbourCount(v) > 0;
  addEdge(u, v);
  Face out[2];
  int n = 0;
  if (closes) n = newFaces(u, v, out);
  float gained = 0;
  for (int i = 0; i < n && faceCount < MAX_F; ++i) {
    out[i].owner = player;
    faces[faceCount++] = out[i];
    scores[player] += out[i].area;
    gained += out[i].area;
  }
  movePlayer[moveCount] = player;
  moveFaces[moveCount] = n;
  ++moveCount;
  if (!(n > 0 && bonusTurn)) current = 1 - player;
  checkOver();
  return gained;
}

bool EnclosureGame::undo() {
  if (moveCount == 0) return false;
  --moveCount;
  removeLastEdge();
  for (int i = 0; i < moveFaces[moveCount]; ++i) {
    --faceCount;
    scores[faces[faceCount].owner] -= faces[faceCount].area;
  }
  current = movePlayer[moveCount];
  over = false;
  winner = -1;
  return true;
}

void EnclosureGame::checkOver() {
  const float a = scores[0], b = scores[1], left = remainingArea();
  if (a > b + left + EPS) {
    over = true;
    winner = 0;
    return;
  }
  if (b > a + left + EPS) {
    over = true;
    winner = 1;
    return;
  }
  uint8_t mu[1], mv[1];
  if (legalMoves(mu, mv, 1) == 0) {
    over = true;
    winner = std::fabs(a - b) <= EPS ? -1 : a > b ? 0 : 1;
  } else {
    over = false;
    winner = -1;
  }
}

bool EnclosureGame::endedEarly() const {
  uint8_t mu[1], mv[1];
  return over && remainingArea() > EPS && legalMoves(mu, mv, 1) > 0;
}

namespace enclosureai {
namespace {
constexpr int MAX_MOVES = 276;  // 24 choose 2

struct Scored {
  uint8_t u, v;
  float value;
};

// Best immediate claim available to the side to move.
float bestGain(EnclosureGame& g, const uint8_t* mu, const uint8_t* mv, const int n) {
  float best = 0;
  for (int i = 0; i < n; ++i) {
    const float x = g.previewGain(mu[i], mv[i]);
    if (x > best) best = x;
  }
  return best;
}

// Value of u-v for the side to move: its gain minus the best reply, with `depth` more replies
// examined for the strongest few (Hard).
float evaluate(const EnclosureGame& game, const int u, const int v, const int depth, uint8_t* mu, uint8_t* mv) {
  std::unique_ptr<EnclosureGame> g(new (std::nothrow) EnclosureGame(game));
  if (!g) return 0;
  const int me = g->current;
  const float before = g->scores[me];
  g->play(u, v);
  float value = g->scores[me] - before;
  if (g->over || depth <= 0) return value;
  const bool sameTurn = g->current == me;
  const int n = g->legalMoves(mu, mv, MAX_MOVES);
  float replyBest = 0;
  if (depth == 1) {
    replyBest = bestGain(*g, mu, mv, n);
  } else {
    // Only look deeper at the few replies that claim the most.
    Scored top[4];
    int nt = 0;
    for (int i = 0; i < n; ++i) {
      const float gain = g->previewGain(mu[i], mv[i]);
      if (nt < 4) {
        top[nt++] = {mu[i], mv[i], gain};
      } else {
        int worst = 0;
        for (int k = 1; k < 4; ++k)
          if (top[k].value < top[worst].value) worst = k;
        if (gain > top[worst].value) top[worst] = {mu[i], mv[i], gain};
      }
    }
    replyBest = nt ? -1e9f : 0;
    std::unique_ptr<uint8_t[]> scratch(new (std::nothrow) uint8_t[2 * MAX_MOVES]);
    if (!scratch) return value;
    for (int k = 0; k < nt; ++k) {
      const float r = evaluate(*g, top[k].u, top[k].v, depth - 1, scratch.get(), scratch.get() + MAX_MOVES);
      if (r > replyBest) replyBest = r;
    }
  }
  return value + (sameTurn ? replyBest : -replyBest);
}
}  // namespace

bool choose(const EnclosureGame& game, const int difficulty, const uint32_t seed, int& outU, int& outV) {
  std::unique_ptr<uint8_t[]> mem(new (std::nothrow) uint8_t[2 * MAX_MOVES]);
  std::unique_ptr<uint8_t[]> scratch(new (std::nothrow) uint8_t[2 * MAX_MOVES]);
  std::unique_ptr<Scored[]> scored(new (std::nothrow) Scored[MAX_MOVES]);
  if (!mem || !scratch || !scored) return false;
  uint8_t* mu = mem.get();
  uint8_t* mv = mem.get() + MAX_MOVES;
  const int n = game.legalMoves(mu, mv, MAX_MOVES);
  if (n == 0) return false;
  std::unique_ptr<EnclosureGame> work(new (std::nothrow) EnclosureGame(game));
  if (!work) return false;
  for (int i = 0; i < n; ++i) {
    scored[i].u = mu[i];
    scored[i].v = mv[i];
    scored[i].value = difficulty == 0 ? work->previewGain(mu[i], mv[i])
                                      : evaluate(game, mu[i], mv[i], 1, scratch.get(), scratch.get() + MAX_MOVES);
  }
  if (difficulty == 2) {
    // Refine the five most promising moves with one more reply level.
    for (int pass = 0; pass < 5 && pass < n; ++pass) {
      int best = pass;
      for (int i = pass + 1; i < n; ++i)
        if (scored[i].value > scored[best].value) best = i;
      const Scored t = scored[pass];
      scored[pass] = scored[best];
      scored[best] = t;
      scored[pass].value = evaluate(game, scored[pass].u, scored[pass].v, 2, scratch.get(), scratch.get() + MAX_MOVES);
    }
  }
  axiom::Rng rng(seed);
  const float noise = difficulty == 0 ? 0.35f : difficulty == 1 ? 0.002f : 0;
  float best = -1e9f;
  for (int i = 0; i < n; ++i) {
    scored[i].value += (rng.unit() - 0.5f) * noise * game.hullArea;
    if (scored[i].value > best) best = scored[i].value;
  }
  int ties = 0;
  for (int i = 0; i < n; ++i) ties += scored[i].value >= best - 1e-6f;
  int pick = rng.below(ties);
  for (int i = 0; i < n; ++i) {
    if (scored[i].value >= best - 1e-6f && pick-- == 0) {
      outU = scored[i].u;
      outV = scored[i].v;
      return true;
    }
  }
  outU = scored[0].u;
  outV = scored[0].v;
  return true;
}
}  // namespace enclosureai
