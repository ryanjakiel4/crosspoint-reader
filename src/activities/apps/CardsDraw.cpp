#include <GfxRenderer.h>

#include "Cards.h"
#include "fontIds.h"

namespace cards {

// ---- Drawing ----

namespace {

void disc(const GfxRenderer& r, const int cx, const int cy, const int radius, const bool ink) {
  if (radius <= 0) {
    r.drawPixel(cx, cy, ink);
    return;
  }
  const int d = 2 * radius + 1;
  r.fillRoundedRect(cx - radius, cy - radius, d, d, radius, ink ? Color::Black : Color::White);
}

// One solid suit shape. `s` is the overall height.
void suitShape(const GfxRenderer& r, const int suit, const int cx, const int cy, const int s, const bool ink) {
  const int h2 = s / 2;
  switch (suit) {
    case Diamonds: {
      const int w = s * 38 / 100;
      const int xs[4] = {cx, cx + w, cx, cx - w};
      const int ys[4] = {cy - h2, cy, cy + h2, cy};
      r.fillPolygon(xs, ys, 4, ink);
      break;
    }
    case Hearts: {
      const int rad = s * 27 / 100;
      disc(r, cx - rad + 1, cy - h2 + rad, rad, ink);
      disc(r, cx + rad - 1, cy - h2 + rad, rad, ink);
      const int xs[3] = {cx - 2 * rad + 1, cx + 2 * rad - 1, cx};
      const int ys[3] = {cy - h2 + rad + 1, cy - h2 + rad + 1, cy + h2};
      r.fillPolygon(xs, ys, 3, ink);
      break;
    }
    case Spades: {
      const int rad = s * 25 / 100;
      const int lobeY = cy + s * 8 / 100;
      disc(r, cx - rad + 1, lobeY, rad, ink);
      disc(r, cx + rad - 1, lobeY, rad, ink);
      const int xs[3] = {cx - 2 * rad + 1, cx + 2 * rad - 1, cx};
      const int ys[3] = {lobeY, lobeY, cy - h2};
      r.fillPolygon(xs, ys, 3, ink);
      const int sw = s * 16 / 100 + 1;
      const int sx[3] = {cx, cx + sw, cx - sw};
      const int sy[3] = {lobeY, cy + h2, cy + h2};
      r.fillPolygon(sx, sy, 3, ink);
      break;
    }
    default: {  // clubs
      const int rad = s * 22 / 100;
      disc(r, cx, cy - h2 + rad, rad, ink);
      disc(r, cx - rad - 1, cy + s * 5 / 100, rad, ink);
      disc(r, cx + rad + 1, cy + s * 5 / 100, rad, ink);
      const int sw = s * 14 / 100 + 1;
      const int sx[3] = {cx, cx + sw, cx - sw};
      const int sy[3] = {cy - s * 5 / 100, cy + h2, cy + h2};
      r.fillPolygon(sx, sy, 3, ink);
      break;
    }
  }
}

}  // namespace

void drawSuit(const GfxRenderer& r, const int suit, const int cx, const int cy, const int size, const bool ink) {
  suitShape(r, suit, cx, cy, size, ink);
  if (isRed(suit) && size >= 9) {
    // Hollow: the same shape, smaller, in the paper colour.
    const int inset = size >= 24 ? 4 : (size >= 14 ? 3 : 2);
    const int inner = size - 2 * inset;
    if (inner >= 4) suitShape(r, suit, cx, cy + (suit == Hearts ? 0 : 0), inner, !ink);
  }
}

namespace {

int rankFont(const int w) { return w >= 56 ? UI_12_FONT_ID : (w >= 42 ? UI_10_FONT_ID : SMALL_FONT_ID); }

void cardFrame(const GfxRenderer& r, const int x, const int y, const int w, const int h, const Style& st) {
  const int radius = w * 9 / 100 + 1;
  if (st.lifted) r.fillRoundedRect(x + 4, y + 4, w, h, radius, Color::Black);
  r.fillRoundedRect(x, y, w, h, radius, st.inverted ? Color::Black : Color::White);
  r.drawRoundedRect(x, y, w, h, st.highlighted ? 4 : st.border, radius, true);
}

void dimOverlay(const GfxRenderer& r, const int x, const int y, const int w, const int h, const Style& st) {
  if (!st.dimmed || st.inverted) return;
  // A sparse dot screen over the face: still readable, clearly not playable.
  for (int yy = y + 4; yy < y + h - 4; yy += 4) {
    for (int xx = x + 4 + ((yy / 4) & 1) * 2; xx < x + w - 4; xx += 4) r.drawPixel(xx, yy, true);
  }
}

}  // namespace

void drawCard(const GfxRenderer& r, const Card c, const int x, const int y, const int w, const int h, const Style& st) {
  cardFrame(r, x, y, w, h, st);
  const bool ink = !st.inverted;
  const int font = rankFont(w);
  const char* label = rankLabel(c.rank);
  const int lh = r.getLineHeight(font);
  const int tx = x + (w >= 42 ? 4 : 2);
  const int ty = y + 1;
  r.drawText(font, tx, ty, label, ink, EpdFontFamily::BOLD);
  const int lw = r.getTextWidth(font, label, EpdFontFamily::BOLD);
  const int glyph = w * 29 / 100;
  drawSuit(r, c.suit, tx + lw + glyph / 2 + 2, ty + lh / 2, glyph, ink);
  if (st.pip && h > w * 11 / 10) {
    const int pipSize = w * 50 / 100;
    drawSuit(r, c.suit, x + w / 2, y + lh + 2 + (h - lh - 2) / 2, pipSize, ink);
  }
  dimOverlay(r, x, y, w, h, st);
}

void drawLabelCard(const GfxRenderer& r, const char* label, const char* small, const int x, const int y, const int w,
                   const int h, const Style& st) {
  cardFrame(r, x, y, w, h, st);
  const bool ink = !st.inverted;
  const int font = rankFont(w);
  r.drawText(font, x + (w >= 42 ? 4 : 2), y + 1, label, ink, EpdFontFamily::BOLD);
  if (st.pip && h > w * 11 / 10 && small && small[0]) {
    const int lh = r.getLineHeight(font);
    const int sw = r.getTextWidth(font, small, EpdFontFamily::BOLD);
    r.drawText(font, x + (w - sw) / 2, y + lh + 2 + (h - lh - 2 - lh) / 2, small, ink, EpdFontFamily::BOLD);
  }
  dimOverlay(r, x, y, w, h, st);
}

void drawCardBack(const GfxRenderer& r, const int x, const int y, const int w, const int h, const bool selected) {
  const int radius = w * 9 / 100 + 1;
  r.fillRoundedRect(x, y, w, h, radius, Color::White);
  const int in = w >= 42 ? 5 : 3;
  r.fillRoundedRect(x + in, y + in, w - 2 * in, h - 2 * in, radius > 2 ? radius - 2 : 1, Color::DarkGray);
  r.drawRoundedRect(x, y, w, h, selected ? 5 : 2, radius, true);
}

void drawDashedRect(const GfxRenderer& r, const int x, const int y, const int w, const int h, const int lineWidth,
                    const int dash, const int gap) {
  const int step = dash + gap;
  for (int i = 0; i < w; i += step) {
    const int len = i + dash > w ? w - i : dash;
    r.fillRect(x + i, y, len, lineWidth, true);
    r.fillRect(x + i, y + h - lineWidth, len, lineWidth, true);
  }
  for (int i = 0; i < h; i += step) {
    const int len = i + dash > h ? h - i : dash;
    r.fillRect(x, y + i, lineWidth, len, true);
    r.fillRect(x + w - lineWidth, y + i, lineWidth, len, true);
  }
}

void drawEmptySlot(const GfxRenderer& r, const int x, const int y, const int w, const int h) {
  r.fillRoundedRect(x, y, w, h, w * 9 / 100 + 1, Color::White);
  drawDashedRect(r, x, y, w, h, 2, 5, 4);
}

void drawCursorRing(const GfxRenderer& r, const int x, const int y, const int w, const int h) {
  r.drawRoundedRect(x - 4, y - 4, w + 8, h + 8, 5, 8, true);
  r.drawRoundedRect(x + 1, y + 1, w - 2, h - 2, 2, 6, false);
  r.drawRoundedRect(x + 3, y + 3, w - 6, h - 6, 1, 5, true);
}

void drawTargetMark(const GfxRenderer& r, const int x, const int y, const int w, const int h) {
  drawDashedRect(r, x - 3, y - 3, w + 6, h + 6, 4, 8, 5);
}

}  // namespace cards
