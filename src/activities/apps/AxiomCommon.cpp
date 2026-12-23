#include "AxiomCommon.h"

namespace axiom {

int navNext(const Pt& from, const NavDir dir, const Pt* pts, const int* candidates, const int count) {
  if (count <= 0) return -1;
  const bool horizontal = dir == NavDir::Left || dir == NavDir::Right;
  const bool forward = dir == NavDir::Right || dir == NavDir::Down;
  auto key = [&](const Pt& p, float& a, float& b) {
    a = horizontal ? p.x : p.y;
    b = horizontal ? p.y : p.x;
  };
  float ka, kb;
  key(from, ka, kb);
  auto less = [](float a1, float b1, float a2, float b2) { return a1 != a2 ? a1 < a2 : b1 < b2; };
  int best = -1, wrap = -1;
  float ba = 0, bb = 0, wa = 0, wb = 0;
  for (int i = 0; i < count; ++i) {
    float a, b;
    key(pts[candidates[i]], a, b);
    const bool ahead = forward ? less(ka, kb, a, b) : less(a, b, ka, kb);
    if (ahead) {
      // nearest ahead: smallest key when moving forward, largest when moving back
      if (best < 0 || (forward ? less(a, b, ba, bb) : less(ba, bb, a, b))) {
        best = candidates[i];
        ba = a;
        bb = b;
      }
    }
    // wrap target: the first (forward) or last (backward) in order
    if (wrap < 0 || (forward ? less(a, b, wa, wb) : less(wa, wb, a, b))) {
      wrap = candidates[i];
      wa = a;
      wb = b;
    }
  }
  return best >= 0 ? best : wrap;
}

void playerLine(const GfxRenderer& r, const int x1, const int y1, const int x2, const int y2, const int width,
                const int player) {
  if (player == 0) {
    r.drawLine(x1, y1, x2, y2, width, true);
    return;
  }
  const float dx = x2 - x1, dy = y2 - y1;
  const float len = std::sqrt(dx * dx + dy * dy);
  if (len < 1) return;
  // dash/gap lengths per style (px)
  const float on = player == 1 ? 10 : player == 2 ? 3 : 14;
  const float off = player == 1 ? 7 : player == 2 ? 6 : 6;
  const float on2 = player == 3 ? 3 : 0;  // second dash of dash-dot
  float t = 0;
  bool second = false;
  while (t < len) {
    const float seg = second ? on2 : on;
    const float e = t + seg > len ? len : t + seg;
    r.drawLine(x1 + static_cast<int>(dx * t / len), y1 + static_cast<int>(dy * t / len),
               x1 + static_cast<int>(dx * e / len), y1 + static_cast<int>(dy * e / len), width, true);
    t = e + off;
    if (player == 3) second = !second;
  }
}

void playerDot(const GfxRenderer& r, const int cx, const int cy, const int radius, const int player) {
  const int d = 2 * radius;
  switch (player) {
    case 0:
      r.fillRoundedRect(cx - radius, cy - radius, d, d, radius, Color::Black);
      break;
    case 1:
      r.fillRoundedRect(cx - radius, cy - radius, d, d, radius, Color::White);
      r.drawRoundedRect(cx - radius, cy - radius, d, d, 4, radius, true);
      break;
    case 2:
      r.fillRoundedRect(cx - radius, cy - radius, d, d, radius, Color::DarkGray);
      r.drawRoundedRect(cx - radius, cy - radius, d, d, 2, radius, true);
      break;
    default:
      r.fillRoundedRect(cx - radius, cy - radius, d, d, radius, Color::LightGray);
      r.drawRoundedRect(cx - radius, cy - radius, d, d, 2, radius, true);
      break;
  }
}

void brackets(const GfxRenderer& r, const int cx, const int cy, const int radius) {
  const int arm = radius / 2 > 6 ? radius / 2 : 6;
  const int sx[4] = {-1, 1, 1, -1}, sy[4] = {-1, -1, 1, 1};
  for (int k = 0; k < 4; ++k) {
    const int x = cx + sx[k] * radius, y = cy + sy[k] * radius;
    r.drawLine(x - sx[k] * arm, y, x, y, 3, true);
    r.drawLine(x, y - sy[k] * arm, x, y, 3, true);
  }
}

}  // namespace axiom
