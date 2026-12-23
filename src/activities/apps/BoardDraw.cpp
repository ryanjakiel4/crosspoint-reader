#include "BoardDraw.h"

#include <GfxRenderer.h>

#include "fontIds.h"

namespace board {

void squareRect(const int square, const int x0, const int y0, const int cell, const bool flip, int& x, int& y) {
  int f = square % 8, r = square / 8;
  if (flip) {
    f = 7 - f;
    r = 7 - r;
  }
  x = x0 + f * cell;
  y = y0 + (7 - r) * cell;
}

void drawBoard(const GfxRenderer& r, const int x0, const int y0, const int cell, const bool flip) {
  for (int s = 0; s < 64; ++s) {
    int x, y;
    squareRect(s, x0, y0, cell, flip, x, y);
    const bool dark = ((s / 8) + (s % 8)) % 2 == 0;
    if (dark) r.fillRectDither(x, y, cell, cell, Color::LightGray);
  }
  r.drawRect(x0 - 2, y0 - 2, 8 * cell + 4, 8 * cell + 4, 3, true);
}

void drawFileRankLabels(const GfxRenderer& r, const int x0, const int y0, const int cell, const bool flip) {
  char s[2] = {0, 0};
  for (int i = 0; i < 8; ++i) {
    s[0] = 'a' + (flip ? 7 - i : i);
    r.drawText(SMALL_FONT_ID, x0 + i * cell + cell - 10, y0 + 8 * cell + 2, s);
    s[0] = '1' + (flip ? i : 7 - i);
    r.drawText(SMALL_FONT_ID, x0 - 12, y0 + i * cell + 2, s);
  }
}

void drawCursor(const GfxRenderer& r, const int x, const int y, const int cell) {
  r.drawRect(x, y, cell, cell, 4, true);
  r.drawRect(x + 4, y + 4, cell - 8, cell - 8, 1, false);
}

void drawSelection(const GfxRenderer& r, const int x, const int y, const int cell) {
  r.drawRect(x + 2, y + 2, cell - 4, cell - 4, 3, true);
  r.drawRect(x + 6, y + 6, cell - 12, cell - 12, 1, true);
}

void drawDot(const GfxRenderer& r, const int x, const int y, const int cell) {
  const int d = cell / 5;
  r.fillRoundedRect(x + (cell - d) / 2, y + (cell - d) / 2, d, d, d / 2, Color::Black);
}

void drawChessPiece(const GfxRenderer& r, const int x, const int y, const int cell, const int kind, const bool white) {
  static const char* const LETTER[7] = {"", "P", "N", "B", "R", "Q", "K"};
  const int d = cell - 10;
  const int cx = x + cell / 2, cy = y + cell / 2;
  r.fillRoundedRect(cx - d / 2, cy - d / 2, d, d, d / 2, white ? Color::White : Color::Black);
  r.drawRoundedRect(cx - d / 2, cy - d / 2, d, d, 2, d / 2, true);
  const int font = cell >= 50 ? UI_12_FONT_ID : UI_10_FONT_ID;
  const int w = r.getTextWidth(font, LETTER[kind], EpdFontFamily::BOLD);
  const int h = r.getLineHeight(font);
  r.drawText(font, cx - w / 2, cy - h / 2, LETTER[kind], white, EpdFontFamily::BOLD);
  if (kind == 6) r.drawRect(cx - d / 2 - 3, cy - d / 2 - 3, d + 6, d + 6, 1, true);  // the king's ring
}

void drawChecker(const GfxRenderer& r, const int x, const int y, const int cell, const bool king, const bool dark) {
  const int d = cell - 10;
  const int cx = x + cell / 2, cy = y + cell / 2;
  r.fillRoundedRect(cx - d / 2, cy - d / 2, d, d, d / 2, dark ? Color::Black : Color::White);
  r.drawRoundedRect(cx - d / 2, cy - d / 2, d, d, 3, d / 2, true);
  if (!dark) r.drawRoundedRect(cx - d / 2 + 6, cy - d / 2 + 6, d - 12, d - 12, 1, (d - 12) / 2, true);
  if (king) {
    const int font = UI_12_FONT_ID;
    const int w = r.getTextWidth(font, "K", EpdFontFamily::BOLD);
    const int h = r.getLineHeight(font);
    r.drawText(font, cx - w / 2, cy - h / 2, "K", !dark, EpdFontFamily::BOLD);
  }
}

}  // namespace board
