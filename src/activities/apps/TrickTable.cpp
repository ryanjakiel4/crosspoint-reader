#include "TrickTable.h"

#include <cstdio>
#include <cstring>

#include "fontIds.h"

using cards::Card;

void TrickTableActivity::trickCentre(const int seat, int& cx, int& cy) const {
  const int t = top();
  switch (seat) {
    case 1:
      cx = 142, cy = t + 196;
      break;
    case 2:
      cx = 240, cy = t + 110;
      break;
    case 3:
      cx = 338, cy = t + 196;
      break;
    default:
      cx = 240, cy = t + 282;
      break;
  }
}

void TrickTableActivity::moveCursor(const int step) {
  if (shownCount == 0) return;
  cursor = (cursor + step + shownCount) % shownCount;
}

void TrickTableActivity::setHand(const cards::Set hand) {
  const Card keep = cursorCard();
  shownCount = cards::sortedHand(hand, byRank, shown);
  const int i = indexOf(keep);
  if (i >= 0) cursor = i;
  clampCursor();
}

int TrickTableActivity::indexOf(const Card c) const {
  for (int i = 0; i < shownCount; ++i) {
    if (shown[i] == c) return i;
  }
  return -1;
}

void TrickTableActivity::drawAnyCard(const Card c, const int x, const int y, const int w, const int h,
                                     const cards::Style& st) const {
  if (c.suit < 4) {
    cards::drawCard(renderer, c, x, y, w, h, st);
  } else if (c.rank <= 5) {
    cards::drawLabelCard(renderer, "W", "Wiz", x, y, w, h, st);
  } else {
    cards::drawLabelCard(renderer, "J", "Jest", x, y, w, h, st);
  }
}

void TrickTableActivity::drawSeatPlate(const int x, const int y, const int w, const char* name, const char* line,
                                       const bool active) const {
  renderer.fillRect(x, y, w, PLATE_H, active);
  renderer.drawRect(x, y, w, PLATE_H, 3, true);
  const int h1 = lineHeight(UI_12_FONT_ID), h2 = lineHeight(UI_10_FONT_ID);
  const int y0 = y + (PLATE_H - h1 - h2 + 4) / 2;
  textCentered(UI_12_FONT_ID, Rect{x, y0, w, h1}, name, !active, true);
  textCentered(UI_10_FONT_ID, Rect{x, y0 + h1 - 3, w, h2}, line, !active, false);
}

void TrickTableActivity::drawPlates(const char* const names[4], const char* const lines[4],
                                    const int activeSeat) const {
  const int t = top();
  drawSeatPlate(150, t + 4, 180, names[2], lines[2], activeSeat == 2);
  drawSeatPlate(6, t + 104, 112, names[1], lines[1], activeSeat == 1);
  drawSeatPlate(W - 6 - 112, t + 104, 112, names[3], lines[3], activeSeat == 3);
}

void TrickTableActivity::drawTrick(const cards::Trick& t, const int winnerSeat) const {
  for (int i = 0; i < t.count; ++i) {
    const int seat = t.seatAt(i);
    int cx, cy;
    trickCentre(seat, cx, cy);
    cards::Style st;
    st.highlighted = seat == winnerSeat;
    drawAnyCard(t.played[i], cx - TRICK_W / 2, cy - TRICK_H / 2, TRICK_W, TRICK_H, st);
  }
}

void TrickTableActivity::drawMessage() const {
  text(UI_12_FONT_ID, 14, messageY() + (30 - fontH()) / 2, message, true, true);
}

void TrickTableActivity::drawYourPlate(const char* line, const bool active, const char* activeText) const {
  const int y = plateY(), h = 36;
  renderer.fillRect(8, y, W - 16, h, active);
  renderer.drawRect(8, y, W - 16, h, 3, true);
  const int ty = y + (h - fontH()) / 2;
  text(UI_12_FONT_ID, 20, ty, "You", !active, true);
  text(UI_12_FONT_ID, 70, ty, line, !active, false);
  if (active && activeText) textRight(UI_12_FONT_ID, W - 20, ty, activeText, false, true);
}

void TrickTableActivity::drawHand(const bool showCursor, const cards::Set picked, const bool usePlayable,
                                  const cards::Set playable, const cards::Set marked, const bool faceDown) const {
  const int n = shownCount;
  if (n == 0) return;
  const int span = W - 24 - HAND_W;
  int step = n > 1 ? span / (n - 1) : 0;
  if (step > HAND_W + 6) step = HAND_W + 6;
  const int total = step * (n - 1) + HAND_W;
  const int x0 = (W - total) / 2;
  const int ht = handTop();
  // Draw the cursor card last so it sits on top.
  for (int pass = 0; pass < 2; ++pass) {
    for (int i = 0; i < n; ++i) {
      const bool isCursor = showCursor && i == cursor;
      if ((pass == 1) != isCursor) continue;
      const Card c = shown[i];
      const bool up = isCursor || picked.contains(c);
      const int x = x0 + i * step, y = ht + (up ? 0 : HAND_RAISE);
      if (faceDown) {
        cards::drawCardBack(renderer, x, y, HAND_W, HAND_H);
        continue;
      }
      cards::Style st;
      st.inverted = isCursor;
      st.highlighted = marked.contains(c) || picked.contains(c);
      st.dimmed = usePlayable && !playable.contains(c);
      drawAnyCard(c, x, y, HAND_W, HAND_H, st);
    }
  }
}

void TrickTableActivity::drawMenuPanel(const char* heading, const char* const* items, const int count,
                                       const int selected) const {
  const int rowH = 40;
  const Rect in = panel(380, 70 + count * (rowH + 8), heading);
  for (int i = 0; i < count; ++i) {
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, items[i], nullptr, i == selected);
  }
}

Rect TrickTableActivity::centrePanel(const int width, const int height, const char* heading) const {
  const int x = (W - width) / 2, y = top() + 150 - height / 2 + 40;
  renderer.fillRect(x + 6, y + 6, width, height, true);
  renderer.fillRect(x, y, width, height, false);
  renderer.drawRect(x, y, width, height, 3, true);
  const int hh = fontH() + 10;
  textCentered(UI_12_FONT_ID, Rect{x, y + 4, width, hh}, heading, true, true);
  return Rect{x + 10, y + hh + 6, width - 20, height - hh - 16};
}
