#pragma once
#include <GfxRenderer.h>

#include <cmath>
#include <cstdint>

// Shared pieces of the Axiom game ports: board points, a small RNG, reading-order cursor
// navigation and line styles that tell players apart on a 1-bit panel.
namespace axiom {

struct Pt {
  float x = 0, y = 0;
  float distance(const Pt& o) const { return std::sqrt((x - o.x) * (x - o.x) + (y - o.y) * (y - o.y)); }
};

struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed) : s(seed ? seed : 0x9E3779B9u) {}
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  float unit() { return (next() >> 8) * (1.0f / 16777216.0f); }
  int below(int n) { return n <= 1 ? 0 : static_cast<int>(next() % static_cast<uint32_t>(n)); }
};

enum class NavDir : uint8_t { Left, Right, Up, Down };

// ◀ ▶ step through the candidates in left-to-right order (ties top-to-bottom), ▲ ▼ in
// top-to-bottom order (ties left-to-right), wrapping at the ends. Every point is reachable.
// `candidates` holds point ids; returns -1 when there are none.
int navNext(const Pt& from, NavDir dir, const Pt* pts, const int* candidates, int count);

// Draws a line in one of four player styles: 0 solid, 1 dashed, 2 dotted, 3 dash-dot.
void playerLine(const GfxRenderer& r, int x1, int y1, int x2, int y2, int width, int player);
// Filled or hollow dot for a player's claim (0 black, 1 hollow, 2 dark gray, 3 light gray).
void playerDot(const GfxRenderer& r, int cx, int cy, int radius, int player);
// Four corner brackets around a point: the cursor.
void brackets(const GfxRenderer& r, int cx, int cy, int radius);

}  // namespace axiom
