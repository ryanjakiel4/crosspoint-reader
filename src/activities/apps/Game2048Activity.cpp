#include "Game2048Activity.h"

#include <Arduino.h>
#include <esp_random.h>

#include "X3AppsStore.h"
#include "fontIds.h"

void Game2048Activity::onEnter() {
  X3AppActivity::onEnter();
  newGame();
}

void Game2048Activity::newGame() {
  memset(grid, 0, sizeof grid);
  score = 0;
  over = won = keepPlaying = false;
  spawn();
  spawn();
  refreshWhole();
}

void Game2048Activity::spawn() {
  int empty[16], n = 0;
  for (int i = 0; i < 16; ++i) {
    if (grid[i] == 0) empty[n++] = i;
  }
  if (n == 0) return;
  const int i = empty[esp_random() % n];
  grid[i] = esp_random() % 10 == 0 ? 4 : 2;
  lastSpawn = i;
}

bool Game2048Activity::move(const int dx, const int dy) {
  if (over || (won && !keepPlaying)) return false;
  bool moved = false;
  for (int line = 0; line < 4; ++line) {
    int idx[4];
    for (int k = 0; k < 4; ++k) idx[k] = dx != 0 ? line * 4 + k : k * 4 + line;
    if (dx > 0 || dy > 0) {
      for (int k = 0; k < 2; ++k) {
        const int t = idx[k];
        idx[k] = idx[3 - k];
        idx[3 - k] = t;
      }
    }
    uint16_t values[4], merged[4] = {0, 0, 0, 0};
    int nv = 0;
    for (int k = 0; k < 4; ++k) {
      if (grid[idx[k]] != 0) values[nv++] = grid[idx[k]];
    }
    int nm = 0;
    for (int i = 0; i < nv;) {
      if (i + 1 < nv && values[i] == values[i + 1]) {
        const uint16_t v = values[i] * 2;
        merged[nm++] = v;
        score += v;
        if (v == 2048) won = true;
        i += 2;
      } else {
        merged[nm++] = values[i++];
      }
    }
    for (int k = 0; k < 4; ++k) {
      if (grid[idx[k]] != merged[k]) {
        grid[idx[k]] = merged[k];
        moved = true;
      }
    }
  }
  if (!moved) return false;
  spawn();
  X3AppsStore& s = X3APPS;
  if (score > s.best2048) {
    s.best2048 = score;
    s.saveToFile();
  }
  over = !canMove();
  return true;
}

bool Game2048Activity::canMove() const {
  for (int i = 0; i < 16; ++i) {
    if (grid[i] == 0) return true;
  }
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) {
      const uint16_t v = grid[r * 4 + c];
      if (c < 3 && grid[r * 4 + c + 1] == v) return true;
      if (r < 3 && grid[(r + 1) * 4 + c] == v) return true;
    }
  }
  return false;
}

X3AppActivity::SoftKeys Game2048Activity::softKeys() const {
  const char* s1 = over ? "New game" : (won && !keepPlaying) ? "Keep going" : "New game";
  return {"Left", "Right", "Up", "Down", s1, "Exit"};
}

const char* Game2048Activity::subtitle() const {
  snprintf(subtitleBuf, sizeof subtitleBuf, "Score %lu   Best %lu", static_cast<unsigned long>(score),
           static_cast<unsigned long>(X3APPS.best2048));
  return subtitleBuf;
}

void Game2048Activity::handleInput() {
  using K = AppInput;
  bool moved = false;
  if (keys.pressed(K::B1)) moved = move(-1, 0);
  if (keys.pressed(K::B2)) moved = move(1, 0);
  if (keys.pressed(K::B3)) moved = move(0, -1);
  if (keys.pressed(K::B4)) moved = move(0, 1);
  if (keys.released(K::S1)) {
    if (won && !keepPlaying && !over)
      keepPlaying = true;
    else
      newGame();
    return;
  }
  if (keys.released(K::S2)) {
    finish();
    return;
  }
  if (moved) refreshWhole();
}

void Game2048Activity::draw() {
  const Rect c = content();
  const int tile = 108, gap = 8;
  const int size = 4 * tile + 5 * gap;
  const int ox = c.x + (c.width - size) / 2, oy = c.y + 20;
  renderer.fillRect(ox, oy, size, size, true);
  for (int r = 0; r < 4; ++r) {
    for (int col = 0; col < 4; ++col) {
      const uint16_t v = grid[r * 4 + col];
      const Rect t{ox + gap + col * (tile + gap), oy + gap + r * (tile + gap), tile, tile};
      if (v == 0) {
        renderer.fillRectDither(t.x, t.y, t.width, t.height, Color::DarkGray);
        continue;
      }
      // Shade climbs with the value: 2-4 white, 8-32 light, 64-512 dark with white digits, 1024+ black.
      const bool darkTile = v >= 64 && v < 1024, blackTile = v >= 1024;
      if (blackTile) {
        renderer.fillRect(t.x, t.y, t.width, t.height, false);
        renderer.drawRect(t.x, t.y, t.width, t.height, 6, true);
      } else if (darkTile) {
        renderer.fillRect(t.x, t.y, t.width, t.height, false);
        renderer.drawRect(t.x, t.y, t.width, t.height, 3, true);
      } else if (v >= 8) {
        renderer.fillRectDither(t.x, t.y, t.width, t.height, Color::LightGray);
      } else {
        renderer.fillRect(t.x, t.y, t.width, t.height, false);
      }
      char s[8];
      snprintf(s, sizeof s, "%u", v);
      const int n = static_cast<int>(strlen(s));
      const int scale = n <= 2 ? 512 : n == 3 ? 400 : 320;
      // Draw each digit as a scaled glyph so big numbers stay crisp.
      int widths[6] = {}, total = 0;
      for (int k = 0; k < n; ++k) {
        int32_t adv = 0;
        int top = 0;
        renderer.getCodepointMetrics(NOTOSANS_18_FONT_ID, s[k], EpdFontFamily::BOLD, adv, top);
        widths[k] = ((adv >> 4) * scale) >> 8;
        total += widths[k];
      }
      const int ascent = (renderer.getFontAscenderSize(NOTOSANS_18_FONT_ID) * scale) >> 8;
      int x = t.x + (t.width - total) / 2;
      const int baseline = t.y + (t.height + ascent) / 2;
      for (int k = 0; k < n; ++k) {
        renderer.drawScaledCodepoint(NOTOSANS_18_FONT_ID, s[k], EpdFontFamily::BOLD, x, baseline, scale);
        x += widths[k];
      }
      if (static_cast<int>(r * 4 + col) == lastSpawn)
        renderer.drawRect(t.x + 4, t.y + 4, t.width - 8, t.height - 8, 1, true);
    }
  }
  textCentered(UI_10_FONT_ID, Rect{c.x, oy + size + 16, c.width, 24}, "Join the numbers to reach 2048.");
  if (over || (won && !keepPlaying)) {
    const Rect in = panel(320, 120, over ? "No moves left" : "You made 2048!");
    char msg[48];
    snprintf(msg, sizeof msg, "Score %lu", static_cast<unsigned long>(score));
    textCentered(UI_12_FONT_ID, Rect{in.x, in.y, in.width, in.height / 2}, msg, true, true);
    textCentered(UI_10_FONT_ID, Rect{in.x, in.y + in.height / 2, in.width, in.height / 2},
                 over ? "Select: new game" : "Select keeps going · Back exits");
  }
}
