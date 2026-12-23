#include "MinesActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include "X3AppsStore.h"
#include "fontIds.h"

namespace {
const char* LEVELS[3] = {"Easy", "Medium", "Hard"};
constexpr int COLS[3] = {9, 12, 16}, ROWS[3] = {9, 16, 22}, MINES[3] = {10, 30, 70};
}  // namespace

void MinesActivity::onEnter() {
  X3AppActivity::onEnter();
  if (!cell) {
    cell.reset(new (std::nothrow) uint8_t[MAX_CELLS]);
    newGame();
  }
}

void MinesActivity::onExit() { X3AppActivity::onExit(); }

void MinesActivity::newGame() {
  cols = COLS[difficulty];
  rows = ROWS[difficulty];
  mineCount = MINES[difficulty];
  if (cell) memset(cell.get(), 0, MAX_CELLS);
  status = Status::Ready;
  cursor = (rows / 2) * cols + cols / 2;
  revealed = 0;
  exploded = -1;
  elapsedMs = 0;
  message[0] = 0;
  phase = Phase::Playing;
  refreshWhole();
}

int MinesActivity::neighbours(const int i, int* out) const {
  const int c = i % cols, r = i / cols;
  int n = 0;
  for (int dr = -1; dr <= 1; ++dr) {
    const int rr = r + dr;
    if (rr < 0 || rr >= rows) continue;
    for (int dc = -1; dc <= 1; ++dc) {
      if (!dr && !dc) continue;
      const int cc = c + dc;
      if (cc < 0 || cc >= cols) continue;
      out[n++] = rr * cols + cc;
    }
  }
  return n;
}

// Random layout keeping the first cell and (when there is room) its ring clear.
void MinesActivity::placeMines(const int safe) {
  int ring[8];
  const int rn = neighbours(safe, ring);
  const int total = count();
  const bool keepRing = total - 1 - rn >= mineCount;
  int placed = 0;
  while (placed < mineCount) {
    const int i = esp_random() % total;
    if (i == safe || (cell[i] & 4)) continue;
    bool inRing = false;
    if (keepRing) {
      for (int k = 0; k < rn; ++k) inRing |= ring[k] == i;
    }
    if (inRing) continue;
    cell[i] |= 4;
    ++placed;
  }
  int nb[8];
  for (int i = 0; i < total; ++i) {
    const int n = neighbours(i, nb);
    int m = 0;
    for (int k = 0; k < n; ++k) m += (cell[nb[k]] & 4) ? 1 : 0;
    cell[i] = (cell[i] & 0x0F) | (m << 4);
  }
}

void MinesActivity::open(const int start) {
  if (state(start) != HIDDEN) return;
  if (isMine(start)) {
    setState(start, REVEALED);
    if (exploded < 0) exploded = start;
    finishMove(true);
    return;
  }
  // Flood fill with an explicit stack in the board itself: visited cells are marked REVEALED as
  // they are pushed, so the stack never exceeds the cell count.
  std::unique_ptr<int16_t[]> stack(new (std::nothrow) int16_t[count()]);
  if (!stack) return;
  int sp = 0;
  stack[sp++] = start;
  setState(start, REVEALED);
  ++revealed;
  int nb[8];
  while (sp > 0) {
    const int i = stack[--sp];
    if (number(i) != 0) continue;
    const int n = neighbours(i, nb);
    for (int k = 0; k < n; ++k) {
      const int j = nb[k];
      if (state(j) != HIDDEN || isMine(j)) continue;
      setState(j, REVEALED);
      ++revealed;
      if (number(j) == 0) stack[sp++] = j;
    }
  }
  finishMove(false);
}

void MinesActivity::reveal(const int i) {
  if (status == Status::Won || status == Status::Lost || state(i) != HIDDEN) return;
  if (status == Status::Ready) {
    placeMines(i);
    status = Status::Playing;
    startMs = millis();
  }
  open(i);
}

bool MinesActivity::canChord(const int i) const {
  if (state(i) != REVEALED || number(i) == 0) return false;
  int nb[8];
  const int n = neighbours(i, nb);
  int flags = 0, hidden = 0;
  for (int k = 0; k < n; ++k) {
    flags += state(nb[k]) == FLAGGED;
    hidden += state(nb[k]) == HIDDEN;
  }
  return flags == number(i) && hidden > 0;
}

void MinesActivity::chord(const int i) {
  if (!canChord(i)) return;
  int nb[8];
  const int n = neighbours(i, nb);
  for (int k = 0; k < n; ++k) {
    if (state(nb[k]) == HIDDEN) {
      open(nb[k]);
      if (status == Status::Lost) return;
    }
  }
}

void MinesActivity::finishMove(const bool hitMine) {
  if (hitMine) {
    status = Status::Lost;
    elapsedMs = millis() - startMs;
    snprintf(message, sizeof message, "Boom. Select for a new game.");
    return;
  }
  if (revealed == count() - mineCount) {
    status = Status::Won;
    elapsedMs = millis() - startMs;
    for (int i = 0; i < count(); ++i) {
      if (isMine(i)) setState(i, FLAGGED);
    }
    const uint16_t secs = elapsedMs / 1000;
    X3AppsStore& s = X3APPS;
    if (s.minesBest[difficulty] == 0 || secs < s.minesBest[difficulty]) {
      s.minesBest[difficulty] = secs;
      s.saveToFile();
      snprintf(message, sizeof message, "Cleared in %us: new best!", secs);
    } else {
      snprintf(message, sizeof message, "Cleared in %us (best %us)", secs, s.minesBest[difficulty]);
    }
  }
}

X3AppActivity::SoftKeys MinesActivity::softKeys() const {
  if (phase == Phase::Menu) return {"< Change", "Change >", "Prev", "Next", "Choose", "Resume"};
  const bool over = status == Status::Won || status == Status::Lost;
  if (over) return {"Left", "Right", "Up", "Down", "New game", "Menu"};
  const char* s1 = state(cursor) == REVEALED ? (canChord(cursor) ? "Chord" : "-") : "Reveal";
  return {"Left", "Right", "Up", "Down", s1, "Flag"};
}

const char* MinesActivity::subtitle() const {
  int flags = 0;
  for (int i = 0; i < count(); ++i) flags += state(i) == FLAGGED;
  const unsigned long secs = (status == Status::Playing ? millis() - startMs : elapsedMs) / 1000;
  snprintf(subtitleBuf, sizeof subtitleBuf, "%s · mines %d · %lus", LEVELS[difficulty], mineCount - flags, secs);
  return subtitleBuf;
}

void MinesActivity::handleInput() {
  using K = AppInput;
  if (phase == Phase::Menu) {
    if (keys.repeat(K::B3)) {
      menuRow = (menuRow + MENU_COUNT - 1) % MENU_COUNT;
      refreshWhole();
    }
    if (keys.repeat(K::B4)) {
      menuRow = (menuRow + 1) % MENU_COUNT;
      refreshWhole();
    }
    if ((keys.pressed(K::B1) || keys.pressed(K::B2)) && menuRow == 2) {
      difficulty = (difficulty + (keys.pressed(K::B2) ? 1 : 2)) % 3;
      refreshWhole();
    }
    if (keys.released(K::S2)) {
      phase = Phase::Playing;
      refreshWhole();
    }
    if (keys.released(K::S1)) {
      switch (menuRow) {
        case 0:
          phase = Phase::Playing;
          refreshWhole();
          break;
        case 1:
          newGame();
          break;
        case 2:
          newGame();
          break;
        default:
          finish();
          return;
      }
    }
    return;
  }
  const bool over = status == Status::Won || status == Status::Lost;
  const int old = cursor;
  const int c = cursor % cols, r = cursor / cols;
  if (keys.repeat(K::B1) && c > 0) cursor--;
  if (keys.repeat(K::B2) && c < cols - 1) cursor++;
  if (keys.repeat(K::B3) && r > 0) cursor -= cols;
  if (keys.repeat(K::B4) && r < rows - 1) cursor += cols;
  if (cursor != old) {
    const Rect a = cellRect(old), b = cellRect(cursor);
    markDirty(a.x - 2, a.y - 2, a.width + 4, a.height + 4);
    markDirty(b.x - 2, b.y - 2, b.width + 4, b.height + 4);
    requestUpdate();
  }
  if (keys.longPressed(K::S1)) {
    menuRow = 0;
    phase = Phase::Menu;
    refreshWhole();
    return;
  }
  if (keys.released(K::S1)) {
    if (over) {
      newGame();
      return;
    }
    if (state(cursor) == HIDDEN)
      reveal(cursor);
    else if (canChord(cursor))
      chord(cursor);
    refreshWhole();
  }
  if (keys.released(K::S2)) {
    if (over) {
      menuRow = 0;
      phase = Phase::Menu;
      refreshWhole();
      return;
    }
    if (state(cursor) == HIDDEN)
      setState(cursor, FLAGGED);
    else if (state(cursor) == FLAGGED)
      setState(cursor, HIDDEN);
    refreshWhole();
  }
}

int MinesActivity::cellSize() const {
  const Rect c = content();
  const int w = (c.width - 8) / cols, h = (c.height - 60) / rows;
  const int s = w < h ? w : h;
  return s > 52 ? 52 : s;
}

Rect MinesActivity::boardRect() const {
  const Rect c = content();
  const int s = cellSize();
  return Rect{c.x + (c.width - cols * s) / 2, c.y + 8, cols * s, rows * s};
}

Rect MinesActivity::cellRect(const int i) const {
  const Rect b = boardRect();
  const int s = cellSize();
  return Rect{b.x + (i % cols) * s, b.y + (i / cols) * s, s, s};
}

void MinesActivity::draw() {
  const Rect b = boardRect();
  const int s = cellSize();
  const bool lost = status == Status::Lost;
  for (int i = 0; i < count(); ++i) {
    const Rect r = cellRect(i);
    const uint8_t st = state(i);
    const bool showMine = lost && isMine(i) && st != FLAGGED;
    if (st == REVEALED || showMine) {
      renderer.fillRect(r.x, r.y, r.width, r.height, false);
      if (isMine(i)) {
        renderer.fillRect(r.x + s / 4, r.y + s / 4, s / 2, s / 2, true);
        if (i == exploded) renderer.drawRect(r.x + 2, r.y + 2, r.width - 4, r.height - 4, 3, true);
      } else if (number(i) > 0) {
        char d[2] = {static_cast<char>('0' + number(i)), 0};
        textCentered(s >= 40 ? NOTOSANS_18_FONT_ID : UI_12_FONT_ID, r, d, true, true);
      }
    } else {
      renderer.fillRectDither(r.x, r.y, r.width, r.height, Color::LightGray);
      if (st == FLAGGED) {
        // Flag: pole and pennant.
        renderer.fillRect(r.x + s / 2 - 1, r.y + s / 5, 3, s * 3 / 5, true);
        const int xs[3] = {r.x + s / 2 + 1, r.x + s * 4 / 5, r.x + s / 2 + 1};
        const int ys[3] = {r.y + s / 5, r.y + s / 3, r.y + s / 2};
        renderer.fillPolygon(xs, ys, 3, true);
        if (lost && !isMine(i)) renderer.drawLine(r.x + 4, r.y + 4, r.x + s - 4, r.y + s - 4, 3, true);
      }
    }
    renderer.drawRect(r.x, r.y, r.width, r.height, 1, true);
  }
  renderer.drawRect(b.x - 2, b.y - 2, b.width + 4, b.height + 4, 2, true);
  if (phase == Phase::Playing) {
    const Rect r = cellRect(cursor);
    renderer.drawRect(r.x - 2, r.y - 2, r.width + 4, r.height + 4, 4, true);
  }
  const Rect c = content();
  const char* line = message[0]                ? message
                     : status == Status::Ready ? "Select opens a cell: the first is always safe"
                                               : "Select reveals / chords · Back flags · hold Select for menu";
  textCentered(UI_10_FONT_ID, Rect{c.x, b.y + b.height + 10, c.width, 26}, line);
  if (phase == Phase::Menu) {
    const char* items[MENU_COUNT] = {"Resume", "New game", "Difficulty", "Exit to apps"};
    const Rect in = panel(360, 60 + MENU_COUNT * 60, "Mines");
    for (int i = 0; i < MENU_COUNT; ++i) {
      drawMenuRow(Rect{in.x, in.y + i * 60, in.width, 50}, items[i], i == 2 ? LEVELS[difficulty] : nullptr,
                  i == menuRow);
    }
  }
}
