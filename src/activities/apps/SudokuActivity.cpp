#include "SudokuActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include "X3AppsStore.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr int CELL = 52;  // 9 cells = 468 px of the 528 px panel
}

void SudokuActivity::onEnter() {
  X3AppActivity::onEnter();
  X3AppsStore& s = X3APPS;
  if (s.sudokuSaved) {
    memcpy(game.puzzle, s.sudokuPuzzle, 81);
    memcpy(game.solution, s.sudokuSolution, 81);
    memcpy(game.cells, s.sudokuCells, 81);
    memcpy(game.pencil, s.sudokuPencil, sizeof game.pencil);
    difficulty = s.sudokuDifficulty;
    phase = Phase::Playing;
  }
}

void SudokuActivity::onExit() {
  if (phase == Phase::Playing || phase == Phase::Pad || phase == Phase::Menu) save();
  X3AppActivity::onExit();
}

void SudokuActivity::save() const {
  X3AppsStore& s = X3APPS;
  s.sudokuSaved = true;
  s.sudokuDifficulty = difficulty;
  memcpy(s.sudokuPuzzle, game.puzzle, 81);
  memcpy(s.sudokuSolution, game.solution, 81);
  memcpy(s.sudokuCells, game.cells, 81);
  memcpy(s.sudokuPencil, game.pencil, sizeof game.pencil);
  s.saveToFile();
}

X3AppActivity::SoftKeys SudokuActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Level", "Level >", "", "", "Start", "Exit"};
    case Phase::Playing:
      return {"Left", "Right", "Up", "Down", pencilMode ? "Pencil pad" : "Cycle 1-9", "Menu"};
    case Phase::Pad:
      return {"Left", "Right", "Up", "Down", "Toggle mark", "Done"};
    case Phase::Menu:
      return {"", "", "Prev", "Next", "Choose", "Resume"};
    case Phase::Won:
      return {"", "", "", "", "New puzzle", "Exit"};
  }
  return {"", "", "", "", "", ""};
}

const char* SudokuActivity::subtitle() const {
  if (phase == Phase::Setup) return "Generated puzzles, unique solution";
  snprintf(subtitleBuf, sizeof subtitleBuf, "%s  %d/81  %s", SudokuGame::difficultyLabel(difficulty),
           game.filledCount(), pencilMode ? "PENCIL" : "PEN");
  return subtitleBuf;
}

void SudokuActivity::newPuzzle() {
  generating = true;
  refreshWhole();
  requestUpdateAndWait();
  game.generate(difficulty, static_cast<uint32_t>(millis()) ^ static_cast<uint32_t>(esp_random()));
  generating = false;
  cursor = 40;
  pencilMode = false;
  phase = Phase::Playing;
  save();
  refreshWhole();
}

void SudokuActivity::moveCursor(const int dc, const int dr) {
  const int r = cursor / 9, c = cursor % 9;
  const int old = cursor;
  cursor = ((r + dr + 9) % 9) * 9 + (c + dc + 9) % 9;
  const Rect a = cellRect(old), b = cellRect(cursor);
  markDirty(a.x - 2, a.y - 2, a.width + 4, a.height + 4);
  markDirty(b.x - 2, b.y - 2, b.width + 4, b.height + 4);
  requestUpdate();
}

void SudokuActivity::handleInput() {
  using K = AppInput;
  switch (phase) {
    case Phase::Setup:
      if (keys.pressed(K::B1)) {
        difficulty = (difficulty + 2) % 3;
        refreshWhole();
      }
      if (keys.pressed(K::B2)) {
        difficulty = (difficulty + 1) % 3;
        refreshWhole();
      }
      if (keys.released(K::S1)) newPuzzle();
      if (keys.released(K::S2)) finish();
      break;
    case Phase::Playing:
      if (keys.repeat(K::B1)) moveCursor(-1, 0);
      if (keys.repeat(K::B2)) moveCursor(1, 0);
      if (keys.repeat(K::B3)) moveCursor(0, -1);
      if (keys.repeat(K::B4)) moveCursor(0, 1);
      if (keys.longPressed(K::S1)) {
        pencilMode = !pencilMode;
        refreshWhole();
      } else if (keys.released(K::S1) && !game.isGiven(cursor)) {
        if (pencilMode) {
          if (game.cells[cursor] == 0) {
            padDigit = 5;
            phase = Phase::Pad;
            refreshWhole();
          }
        } else {
          game.cells[cursor] = (game.cells[cursor] + 1) % 10;
          if (game.cells[cursor] != 0) game.pencil[cursor] = 0;
          save();
          checkWin();
          if (phase == Phase::Playing) refreshWhole();  // conflicts and the digit strip change
        }
      }
      if (keys.released(K::S2)) {
        menuRow = 0;
        phase = Phase::Menu;
        refreshWhole();
      }
      break;
    case Phase::Pad: {
      const int d = padDigit - 1;
      bool moved = false;
      if (keys.pressed(K::B1)) {
        padDigit = (d / 3) * 3 + (d % 3 + 2) % 3 + 1;
        moved = true;
      }
      if (keys.pressed(K::B2)) {
        padDigit = (d / 3) * 3 + (d % 3 + 1) % 3 + 1;
        moved = true;
      }
      if (keys.pressed(K::B3)) {
        padDigit = ((d / 3 + 2) % 3) * 3 + d % 3 + 1;
        moved = true;
      }
      if (keys.pressed(K::B4)) {
        padDigit = ((d / 3 + 1) % 3) * 3 + d % 3 + 1;
        moved = true;
      }
      if (keys.released(K::S1)) {
        game.pencil[cursor] ^= 1u << padDigit;
        save();
        moved = true;
      }
      if (keys.released(K::S2)) {
        phase = Phase::Playing;
        refreshWhole();
      } else if (moved) {
        refreshWhole();
      }
      break;
    }
    case Phase::Menu:
      if (keys.repeat(K::B3)) {
        menuRow = (menuRow + MENU_COUNT - 1) % MENU_COUNT;
        refreshWhole();
      }
      if (keys.repeat(K::B4)) {
        menuRow = (menuRow + 1) % MENU_COUNT;
        refreshWhole();
      }
      if (keys.released(K::S2)) {
        phase = Phase::Playing;
        refreshWhole();
      }
      if (keys.released(K::S1)) {
        if (menuRow == 0) {
          phase = Phase::Playing;
          refreshWhole();
        } else if (menuRow == 1) {
          phase = Phase::Setup;
          refreshWhole();
        } else
          finish();
      }
      break;
    case Phase::Won:
      if (keys.released(K::S1)) {
        phase = Phase::Setup;
        refreshWhole();
      }
      if (keys.released(K::S2)) finish();
      break;
  }
}

void SudokuActivity::checkWin() {
  if (!game.isComplete()) return;
  X3APPS.sudokuSaved = false;
  X3APPS.saveToFile();
  phase = Phase::Won;
  refreshWhole();
}

Rect SudokuActivity::boardRect() const {
  const Rect c = content();
  return Rect{c.x + (c.width - 9 * CELL) / 2, c.y + 8, 9 * CELL, 9 * CELL};
}

Rect SudokuActivity::cellRect(const int i) const {
  const Rect b = boardRect();
  return Rect{b.x + (i % 9) * CELL, b.y + (i / 9) * CELL, CELL, CELL};
}

void SudokuActivity::draw() {
  if (phase == Phase::Setup) {
    drawSetup();
    return;
  }
  drawBoard();
  if (phase == Phase::Pad) drawPad();
  if (phase == Phase::Menu) drawMenu();
  if (phase == Phase::Won) {
    const Rect in = panel(360, 150, "Solved!");
    textCentered(UI_12_FONT_ID, Rect{in.x, in.y, in.width, in.height / 2}, "Every row, column and box checks out.");
    textCentered(UI_10_FONT_ID, Rect{in.x, in.y + in.height / 2, in.width, in.height / 2}, "Select: new puzzle · Back: exit");
  }
}

void SudokuActivity::drawSetup() {
  const Rect c = content();
  int y = c.y + 60;
  textCentered(NOTOSANS_18_FONT_ID, Rect{c.x, y, c.width, 40}, "Sudoku", true, true);
  y += 60;
  textCentered(UI_12_FONT_ID, Rect{c.x, y, c.width, 30}, "Fill every row, column and 3x3 box with 1-9.");
  y += 70;
  drawMenuRow(Rect{c.x + 40, y, c.width - 80, 54}, "Level", SudokuGame::difficultyLabel(difficulty), true);
  y += 80;
  const char* hint = difficulty == 0   ? "Easy: 40 clues."
                     : difficulty == 1 ? "Medium: 32 clues."
                                       : "Hard: 25 clues. Generating can take a few seconds.";
  textCentered(UI_10_FONT_ID, Rect{c.x, y, c.width, 30}, hint);
  if (X3APPS.sudokuSaved) {
    textCentered(UI_10_FONT_ID, Rect{c.x, y + 40, c.width, 30}, "A new puzzle replaces the saved one.");
  }
  if (generating) {
    const Rect in = panel(300, 90, "Generating…");
    textCentered(UI_10_FONT_ID, in, "Digging a unique puzzle");
  }
}

void SudokuActivity::drawBoard() {
  const Rect b = boardRect();
  const uint8_t cur = game.cells[cursor];
  for (int i = 0; i < 81; ++i) {
    const Rect r = cellRect(i);
    const bool selected = i == cursor && (phase == Phase::Playing || phase == Phase::Pad);
    const bool same = cur != 0 && game.cells[i] == cur && i != cursor;
    if (selected) {
      renderer.fillRect(r.x, r.y, r.width, r.height, true);
    } else if (same) {
      renderer.fillRectDither(r.x, r.y, r.width, r.height, Color::LightGray);
    }
    const uint8_t v = game.cells[i];
    if (v != 0) {
      const bool black = !selected;
      // Givens bold; a conflicting entry is drawn hollow-ish with a small mark.
      const auto style = game.isGiven(i) ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
      int32_t adv = 0;
      int top = 0;
      if (renderer.getCodepointMetrics(NOTOSANS_18_FONT_ID, '0' + v, style, adv, top)) {
        const int scale = 384;  // 1.5x the 18 pt face
        const int advance = ((adv >> 4) * scale) >> 8;
        const int ascent = (renderer.getFontAscenderSize(NOTOSANS_18_FONT_ID) * scale) >> 8;
        if (!black) renderer.fillRect(r.x, r.y, r.width, r.height, true);
        // Scaled glyphs are drawn in ink; on the inverted cursor cell draw a white box and the
        // digit as a hollow outline instead.
        if (black) {
          renderer.drawScaledCodepoint(NOTOSANS_18_FONT_ID, '0' + v, style, r.x + (r.width - advance) / 2,
                                       r.y + (r.height + ascent) / 2, scale);
        } else {
          renderer.fillRect(r.x + 5, r.y + 5, r.width - 10, r.height - 10, false);
          renderer.drawScaledCodepoint(NOTOSANS_18_FONT_ID, '0' + v, style, r.x + (r.width - advance) / 2,
                                       r.y + (r.height + ascent) / 2, scale);
        }
      }
      if (game.conflicts(i)) renderer.fillRect(r.x + r.width - 10, r.y + 4, 6, 6, black);
    } else if (game.pencil[i] != 0) {
      // Pencil marks: 3x3 mini grid of dots/digits.
      for (int d = 1; d <= 9; ++d) {
        if (!(game.pencil[i] & (1u << d))) continue;
        const int px = r.x + 6 + ((d - 1) % 3) * 14, py = r.y + 6 + ((d - 1) / 3) * 14;
        renderer.fillRect(px, py, 4, 4, !selected);
      }
    }
  }
  // Grid lines: thin between cells, thick around boxes.
  for (int k = 0; k <= 9; ++k) {
    const int w = k % 3 == 0 ? 4 : 1;
    renderer.fillRect(b.x + k * CELL - w / 2, b.y - 2, w, b.height + 4, true);
    renderer.fillRect(b.x - 2, b.y + k * CELL - w / 2, b.width + 4, w, true);
  }
  // Digit strip: which numbers are placed nine times.
  const int sy = b.y + b.height + 14;
  int counts[10] = {};
  for (int i = 0; i < 81; ++i) counts[game.cells[i]]++;
  bool anyConflict = false;
  for (int i = 0; i < 81; ++i) anyConflict |= game.conflicts(i);
  text(UI_10_FONT_ID, b.x, sy, anyConflict ? "Conflicts on the board" : "No conflicts");
  const int bw = 40;
  for (int d = 1; d <= 9; ++d) {
    const int x = b.x + b.width - 9 * (bw + 4) + (d - 1) * (bw + 4);
    const bool done = counts[d] >= 9;
    char s[2] = {static_cast<char>('0' + d), 0};
    if (done) renderer.fillRectDither(x, sy, bw, 30, Color::LightGray);
    renderer.drawRect(x, sy, bw, 30, 1, true);
    textCentered(UI_10_FONT_ID, Rect{x, sy, bw, 30}, s, true, !done);
  }
}

void SudokuActivity::drawPad() {
  const Rect in = panel(220, 250, "Pencil marks");
  const int cell = 60;
  const int ox = in.x + (in.width - 3 * cell) / 2, oy = in.y + 4;
  for (int d = 1; d <= 9; ++d) {
    const int x = ox + ((d - 1) % 3) * cell, y = oy + ((d - 1) / 3) * cell;
    const bool sel = d == padDigit, on = game.pencil[cursor] & (1u << d);
    if (sel)
      renderer.fillRect(x, y, cell, cell, true);
    else
      renderer.drawRect(x, y, cell, cell, 1, true);
    char s[2] = {static_cast<char>('0' + d), 0};
    textCentered(NOTOSANS_18_FONT_ID, Rect{x, y, cell, cell}, s, !sel, on);
    if (on) renderer.fillRect(x + cell - 12, y + 6, 6, 6, !sel);
  }
}

void SudokuActivity::drawMenu() {
  const char* items[MENU_COUNT] = {"Resume", "New puzzle", "Exit to apps"};
  const Rect in = panel(340, 60 + MENU_COUNT * 60, "Sudoku");
  for (int i = 0; i < MENU_COUNT; ++i) {
    drawMenuRow(Rect{in.x, in.y + i * 60, in.width, 50}, items[i], nullptr, i == menuRow);
  }
}
