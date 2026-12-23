#include "FourRowActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include "X3AppsStore.h"
#include "fontIds.h"

namespace {
constexpr int CELL = 68;
const char* LEVELS[3] = {"Easy", "Medium", "Hard"};
}  // namespace

X3AppActivity::SoftKeys FourRowActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Change", "Change >", "Prev", "Next", "Start", "Exit"};
    case Phase::Playing:
      return {"Left", "Right", "Undo", "", "Drop", "Menu"};
    case Phase::Menu:
      return {"", "", "Prev", "Next", "Choose", "Resume"};
    case Phase::Over:
      return {"", "", "", "", "New game", "Menu"};
  }
  return {"", "", "", "", "", ""};
}

const char* FourRowActivity::subtitle() const {
  if (phase == Phase::Setup) {
    snprintf(subtitleBuf, sizeof subtitleBuf, "Won %u · Lost %u", X3APPS.fourRowWins, X3APPS.fourRowLosses);
  } else {
    snprintf(subtitleBuf, sizeof subtitleBuf, "%s AI · move %d/42", LEVELS[difficulty], board.moves);
  }
  return subtitleBuf;
}

void FourRowActivity::newGame() {
  board = fourrow::Board();
  board.toMove = aiFirst ? 1 : 0;
  historyCount = 0;
  lastCol = lastRow = -1;
  winMask = 0;
  cursor = 3;
  thinking = false;
  phase = Phase::Playing;
  snprintf(message, sizeof message, "%s", aiFirst ? "AI moves first" : "Your move");
  refreshWhole();
  if (aiFirst) aiMove();
}

void FourRowActivity::drop() {
  if (board.toMove != 0 || board.isOver()) return;
  if (!board.canPlay(cursor)) {
    snprintf(message, sizeof message, "Column %d is full", cursor + 1);
    refreshWhole();
    return;
  }
  commit(cursor);
  if (phase == Phase::Playing) aiMove();
}

void FourRowActivity::commit(const int c) {
  history[historyCount++] = board;
  lastRow = board.play(c);
  lastCol = c;
  if (board.isOver()) finishGame();
}

void FourRowActivity::finishGame() {
  X3AppsStore& s = X3APPS;
  const int w = board.winner();
  if (w == 0) {
    winMask = board.winningLine(0);
    snprintf(message, sizeof message, "You win!");
    s.fourRowWins++;
  } else if (w == 1) {
    winMask = board.winningLine(1);
    snprintf(message, sizeof message, "AI wins");
    s.fourRowLosses++;
  } else {
    snprintf(message, sizeof message, "Draw: the board is full");
  }
  s.saveToFile();
  thinking = false;
  phase = Phase::Over;
  refreshWhole();
}

void FourRowActivity::aiMove() {
  thinking = true;
  snprintf(message, sizeof message, "AI thinking (%s)…", LEVELS[difficulty]);
  refreshWhole();
  requestUpdateAndWait();
  const auto d = static_cast<fourrow::Difficulty>(difficulty);
  const auto r = fourrow::bestMove(board, d, static_cast<uint32_t>(esp_random()), 1500);
  thinking = false;
  commit(r.column);
  if (phase == Phase::Playing) {
    snprintf(message, sizeof message, "AI played column %d · your move", r.column + 1);
    refreshWhole();
  }
}

void FourRowActivity::undo() {
  // Back to the position before your last move (skipping the AI's reply).
  int target = historyCount - 1;
  while (target >= 0 && history[target].toMove != 0) --target;
  if (target < 0) {
    snprintf(message, sizeof message, "Nothing to undo");
    return;
  }
  board = history[target];
  historyCount = target;
  winMask = 0;
  lastCol = lastRow = -1;
  snprintf(message, sizeof message, "Move taken back · your move");
}

void FourRowActivity::handleInput() {
  using K = AppInput;
  switch (phase) {
    case Phase::Setup:
      if (keys.pressed(K::B3)) {
        setupRow = (setupRow + 2) % 3;
        refreshWhole();
      }
      if (keys.pressed(K::B4)) {
        setupRow = (setupRow + 1) % 3;
        refreshWhole();
      }
      if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
        const int d = keys.pressed(K::B2) ? 1 : -1;
        if (setupRow == 0)
          difficulty = (difficulty + d + 3) % 3;
        else if (setupRow == 1)
          aiFirst = !aiFirst;
        else {
          newGame();
          return;
        }
        refreshWhole();
      }
      if (keys.released(K::S1)) newGame();
      if (keys.released(K::S2)) finish();
      break;
    case Phase::Playing:
      if (thinking) return;
      if (keys.repeat(K::B1) && cursor > 0) {
        --cursor;
        refreshWhole();
      }
      if (keys.repeat(K::B2) && cursor < 6) {
        ++cursor;
        refreshWhole();
      }
      if (keys.released(K::B3)) {
        undo();
        refreshWhole();
      }
      if (keys.released(K::S1)) drop();
      if (keys.released(K::S2)) {
        menuRow = 0;
        phase = Phase::Menu;
        refreshWhole();
      }
      break;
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
        phase = board.isOver() ? Phase::Over : Phase::Playing;
        refreshWhole();
      }
      if (keys.released(K::S1)) {
        switch (menuRow) {
          case 0:
            phase = board.isOver() ? Phase::Over : Phase::Playing;
            break;
          case 1:
            undo();
            phase = Phase::Playing;
            break;
          case 2:
            phase = Phase::Setup;
            break;
          default:
            finish();
            return;
        }
        refreshWhole();
      }
      break;
    case Phase::Over:
      if (keys.released(K::S1)) {
        phase = Phase::Setup;
        refreshWhole();
      }
      if (keys.released(K::S2)) {
        menuRow = 0;
        phase = Phase::Menu;
        refreshWhole();
      }
      break;
  }
}

Rect FourRowActivity::boardRect() const {
  const Rect c = content();
  return Rect{c.x + (c.width - 7 * CELL) / 2, c.y + 70, 7 * CELL, 6 * CELL};
}

void FourRowActivity::draw() {
  const Rect c = content();
  if (phase == Phase::Setup) {
    int y = c.y + 50;
    textCentered(NOTOSANS_18_FONT_ID, Rect{c.x, y, c.width, 40}, "Four Row", true, true);
    y += 60;
    textCentered(UI_10_FONT_ID, Rect{c.x, y, c.width, 26}, "Drop discs into the 7 columns. Four in a line wins.");
    y += 60;
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 52}, "Difficulty", LEVELS[difficulty], setupRow == 0);
    y += 64;
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 52}, "First move", aiFirst ? "AI" : "You", setupRow == 1);
    y += 64;
    drawMenuRow(Rect{c.x + 40, y, c.width - 80, 52}, "Start game", nullptr, setupRow == 2);
    y += 70;
    const char* blurb = difficulty == 0   ? "Easy: 2 moves ahead, plays loosely."
                        : difficulty == 1 ? "Medium: 4-move search with threat scoring."
                                          : "Hard: searches up to 1.5 s per move.";
    textCentered(UI_10_FONT_ID, Rect{c.x, y, c.width, 26}, blurb);
    return;
  }
  const Rect b = boardRect();
  // Cursor disc above the board.
  if (phase == Phase::Playing && !thinking) {
    const int cx = b.x + cursor * CELL + CELL / 2;
    renderer.fillRect(b.x + cursor * CELL, b.y, CELL, b.height, false);
    renderer.drawRect(b.x + cursor * CELL + 2, b.y + 2, CELL - 4, b.height - 4, 3, true);
    renderer.fillRect(cx - 22, b.y - 58, 44, 44, true);
    renderer.fillRect(cx - 4, b.y - 10, 8, 6, true);
  }
  renderer.fillRectDither(b.x, b.y, b.width, b.height, Color::LightGray, GfxRenderer::DitherMode::PreserveInk);
  if (phase == Phase::Playing && !thinking)
    renderer.fillRect(b.x + cursor * CELL + 4, b.y + 4, CELL - 8, b.height - 8, false);
  for (int col = 0; col < 7; ++col) {
    for (int r = 0; r < 6; ++r) {
      const int cx = b.x + col * CELL + CELL / 2, cy = b.y + (5 - r) * CELL + CELL / 2;
      const int rad = 26;
      const int o = board.owner(col, r);
      const bool isWin = winMask & fourrow::cellBit(col, r);
      // Discs are drawn as filled/hollow rounded squares (the renderer has no circle fill).
      if (o == 0) {
        renderer.fillRoundedRect(cx - rad, cy - rad, 2 * rad, 2 * rad, rad, Color::Black);
        if (isWin) renderer.fillRoundedRect(cx - 8, cy - 8, 16, 16, 8, Color::White);
      } else if (o == 1) {
        renderer.fillRoundedRect(cx - rad, cy - rad, 2 * rad, 2 * rad, rad, Color::White);
        renderer.drawRoundedRect(cx - rad, cy - rad, 2 * rad, 2 * rad, 8, rad, true);
        if (isWin) renderer.fillRoundedRect(cx - 8, cy - 8, 16, 16, 8, Color::Black);
      } else {
        renderer.fillRoundedRect(cx - rad, cy - rad, 2 * rad, 2 * rad, rad, Color::White);
        renderer.drawRoundedRect(cx - rad, cy - rad, 2 * rad, 2 * rad, 2, rad, true);
      }
      if (col == lastCol && r == lastRow && !winMask) renderer.fillRect(cx + 18, cy - 30, 10, 10, true);
    }
  }
  renderer.drawRect(b.x - 2, b.y - 2, b.width + 4, b.height + 4, 4, true);
  textCentered(UI_12_FONT_ID, Rect{c.x, b.y + b.height + 14, c.width, 30}, message, true, true);
  textCentered(UI_10_FONT_ID, Rect{c.x, b.y + b.height + 48, c.width, 24}, "Side keys move · Select drops · Left undoes");
  if (phase == Phase::Menu) {
    const char* items[MENU_COUNT] = {"Resume", "Undo move", "New game", "Exit to apps"};
    const Rect in = panel(340, 60 + MENU_COUNT * 60, "Paused");
    for (int i = 0; i < MENU_COUNT; ++i)
      drawMenuRow(Rect{in.x, in.y + i * 60, in.width, 50}, items[i], nullptr, i == menuRow);
  }
}
