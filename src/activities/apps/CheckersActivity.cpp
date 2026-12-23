#include "CheckersActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "BoardDraw.h"
#include "X3AppsStore.h"
#include "fontIds.h"

using K = AppInput;

namespace {
const char* const MENU_ITEMS[] = {"Resume", "Undo move", "New game", "Exit to home"};
const char* const DIFF[3] = {"Easy", "Medium", "Hard"};
}  // namespace

void CheckersActivity::onEnter() {
  X3AppActivity::onEnter();
  if (phase != Phase::Playing) phase = Phase::Setup;
}

const char* CheckersActivity::subtitle() const {
  if (phase == Phase::Setup) return "Dark pieces are yours";
  int hm, hk, am, ak;
  pos.count(1, hm, hk);
  pos.count(-1, am, ak);
  snprintf(subtitleBuf, sizeof subtitleBuf, "%s  |  you %d (%d K)  |  engine %d (%d K)", DIFF[difficulty], hm + hk, hk,
           am + ak, ak);
  return subtitleBuf;
}

X3AppActivity::SoftKeys CheckersActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Change", "Change >", "Prev", "Next", "Start", "Exit"};
    case Phase::Playing:
      return {"Left",
              "Right",
              "Up",
              "Down",
              partialCount == 0 ? "Select" : "Jump/Move",
              partialCount == 0 ? "Menu" : "Cancel"};
    case Phase::Menu:
      return {"", "", "Prev", "Next", "Choose", "Resume"};
    default:
      return {"", "", "", "", "New game", "Exit"};
  }
}

int CheckersActivity::matching(checkers::Move* out, const int cap) const {
  if (partialCount == 0) return 0;
  checkers::Move* all = new checkers::Move[40];
  if (!all) return 0;
  const int n = pos.moves(all, 40);
  int k = 0;
  for (int i = 0; i < n && k < cap; ++i) {
    if (all[i].pathLen < partialCount) continue;
    bool same = true;
    for (int j = 0; j < partialCount && same; ++j) same = all[i].path[j] == partial[j];
    if (same) out[k++] = all[i];
  }
  delete[] all;
  return k;
}

bool CheckersActivity::movable(const int square) const {
  if (pos.side != 1) return false;
  checkers::Move* all = new checkers::Move[40];
  if (!all) return false;
  const int n = pos.moves(all, 40);
  bool any = false;
  for (int i = 0; i < n; ++i) any |= all[i].from() == square;
  delete[] all;
  return any;
}

// ---- Input ----

void CheckersActivity::handleInput() {
  switch (phase) {
    case Phase::Setup:
      pressSetup();
      break;
    case Phase::Playing:
      if (thinking) {
        if (static_cast<long>(millis() - thinkAt) >= 0) aiMove();
      } else {
        pressPlaying();
      }
      break;
    case Phase::Menu:
      pressMenu();
      break;
    case Phase::Over:
      if (keys.pressed(K::S1)) {
        phase = Phase::Setup;
        refreshWhole();
      } else if (keys.released(K::S2)) {
        finish();
      }
      break;
  }
}

void CheckersActivity::pressSetup() {
  if (keys.repeat(K::B3) || keys.repeat(K::B4)) {
    setupRow = 1 - setupRow;
  } else if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
    if (setupRow == 0) {
      difficulty = static_cast<checkers::Difficulty>((difficulty + (keys.pressed(K::B2) ? 1 : 2)) % 3);
    } else {
      newGame();
      return;
    }
  } else if (keys.pressed(K::S1)) {
    if (setupRow == 0) {
      difficulty = static_cast<checkers::Difficulty>((difficulty + 1) % 3);
    } else {
      newGame();
      return;
    }
  } else if (keys.released(K::S2)) {
    finish();
    return;
  } else {
    return;
  }
  refreshWhole();
}

void CheckersActivity::newGame() {
  checkers::Position::start(pos);
  historyCount = 0;
  partialCount = 0;
  hasLastMove = false;
  thinking = false;
  cursor = 18;
  snprintf(message, sizeof message, "Your move (dark pieces)");
  phase = Phase::Playing;
  refreshWhole();
}

void CheckersActivity::pressPlaying() {
  const int f = cursor % 8, r = cursor / 8;
  auto clamp = [](const int v) { return v < 0 ? 0 : (v > 7 ? 7 : v); };
  if (keys.repeat(K::B1)) {
    cursor = r * 8 + clamp(f - 1);
  } else if (keys.repeat(K::B2)) {
    cursor = r * 8 + clamp(f + 1);
  } else if (keys.repeat(K::B3)) {
    cursor = clamp(r + 1) * 8 + f;
  } else if (keys.repeat(K::B4)) {
    cursor = clamp(r - 1) * 8 + f;
  } else if (keys.pressed(K::S1)) {
    select();
  } else if (keys.released(K::S2)) {
    if (partialCount) {
      partialCount = 0;
      snprintf(message, sizeof message, "Your move");
    } else {
      menuRow = 0;
      phase = Phase::Menu;
    }
  } else {
    return;
  }
  refreshWhole();
}

void CheckersActivity::select() {
  if (thinking || pos.side != 1) return;
  if (partialCount == 1 && partial[0] == cursor) {
    partialCount = 0;
    snprintf(message, sizeof message, "Your move");
    return;
  }
  if (partialCount == 0 || (partialCount == 1 && movable(cursor))) {
    if (movable(cursor)) {
      partial[0] = cursor;
      partialCount = 1;
      checkers::Move m[8];
      const int n = matching(m, 8);
      snprintf(message, sizeof message, "%s", n > 0 && m[0].captureCount > 0 ? "Jump is forced" : "Choose a square");
    } else if (pos.b[cursor] > 0) {
      checkers::Move* all = new checkers::Move[40];
      bool mustJump = false;
      if (all) {
        const int n = pos.moves(all, 40);
        mustJump = n > 0 && all[0].captureCount > 0;
        delete[] all;
      }
      snprintf(message, sizeof message, "%s", mustJump ? "You must take a jump" : "That piece can't move");
    }
    return;
  }
  checkers::Move m[8];
  const int n = matching(m, 8);
  bool ok = false;
  for (int i = 0; i < n; ++i) {
    if (m[i].pathLen > partialCount && m[i].path[partialCount] == cursor) ok = true;
  }
  if (!ok) {
    snprintf(message, sizeof message, "Not a legal square");
    return;
  }
  partial[partialCount++] = cursor;
  for (int i = 0; i < n; ++i) {
    if (m[i].pathLen == partialCount) {
      bool same = true;
      for (int j = 0; j < partialCount && same; ++j) same = m[i].path[j] == partial[j];
      if (same) {
        commit(m[i]);
        return;
      }
    }
  }
  snprintf(message, sizeof message, "Keep jumping!");
}

void CheckersActivity::commit(const checkers::Move& m) {
  if (historyCount < HISTORY) {
    history[historyCount++] = pos;
  } else {
    for (int i = 1; i < HISTORY; ++i) history[i - 1] = history[i];
    history[HISTORY - 1] = pos;
  }
  pos.make(m);
  lastMove = m;
  hasLastMove = true;
  partialCount = 0;
  if (checkOver()) return;
  if (pos.side == -1) {
    thinking = true;
    thinkAt = millis() + 350;
    snprintf(message, sizeof message, "Thinking (%s)...", DIFF[difficulty]);
  } else {
    snprintf(message, sizeof message, "%s", m.captureCount ? "Engine jumped! Your move" : "Your move");
    if (m.captureCount > 1) snprintf(message, sizeof message, "Engine jumped %d! Your move", m.captureCount);
  }
  refreshWhole();
}

void CheckersActivity::aiMove() {
  thinking = false;
  checkers::Move m;
  requestUpdateAndWait();
  if (checkers::bestMove(pos, difficulty, esp_random(), 4000, m)) {
    commit(m);
  } else {
    checkOver();
  }
}

bool CheckersActivity::checkOver() {
  checkers::Move* all = new checkers::Move[40];
  if (!all) return false;
  const int n = pos.moves(all, 40);
  delete[] all;
  const char* result = nullptr;
  int outcome = 0;
  if (n == 0) {
    outcome = pos.side == 1 ? -1 : 1;
    result = outcome > 0 ? "You win!" : "The engine wins";
  } else if (pos.quietPlies >= 80) {
    result = "Draw: 40 moves without progress";
  }
  if (!result) return false;
  X3AppsStore& st = X3APPS;
  if (outcome > 0) ++st.wins[X3AppsStore::CHECKERS];
  if (outcome < 0) ++st.losses[X3AppsStore::CHECKERS];
  st.saveToFile();
  thinking = false;
  snprintf(message, sizeof message, "%s", result);
  phase = Phase::Over;
  refreshWhole();
  return true;
}

void CheckersActivity::undo() {
  thinking = false;
  while (historyCount > 0) {
    pos = history[--historyCount];
    if (pos.side == 1) break;
  }
  partialCount = 0;
  hasLastMove = false;
  snprintf(message, sizeof message, "Your move");
}

void CheckersActivity::pressMenu() {
  if (keys.repeat(K::B4)) {
    menuRow = (menuRow + 1) % 4;
  } else if (keys.repeat(K::B3)) {
    menuRow = (menuRow + 3) % 4;
  } else if (keys.released(K::S2)) {
    phase = Phase::Playing;
  } else if (keys.pressed(K::S1)) {
    switch (menuRow) {
      case 0:
        phase = Phase::Playing;
        break;
      case 1:
        undo();
        phase = Phase::Playing;
        break;
      case 2:
        thinking = false;
        phase = Phase::Setup;
        break;
      default:
        finish();
        return;
    }
  } else {
    return;
  }
  refreshWhole();
}

// ---- Drawing ----

void CheckersActivity::draw() {
  switch (phase) {
    case Phase::Setup:
      drawSetup();
      break;
    case Phase::Menu:
      drawGame();
      drawMenu();
      break;
    case Phase::Over:
      drawGame();
      drawOver();
      break;
    default:
      drawGame();
      break;
  }
}

void CheckersActivity::drawSetup() {
  const Rect c = content();
  int y = c.y + 20;
  const int small = 24, bx = (c.width - 8 * small) / 2;
  board::drawBoard(renderer, bx, y, small, false);
  checkers::Position p;
  checkers::Position::start(p);
  for (int s = 0; s < 64; ++s) {
    if (p.b[s] == 0) continue;
    int x, yy;
    board::squareRect(s, bx, y, small, false, x, yy);
    board::drawChecker(renderer, x, yy, small, false, p.b[s] > 0);
  }
  y += 8 * small + 24;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, "Checkers", true, true);
  y += 50;
  drawMenuRow(Rect{30, y, c.width - 60, 44}, "Difficulty", DIFF[difficulty], setupRow == 0);
  drawMenuRow(Rect{30, y + 56, c.width - 60, 44}, "Start game", nullptr, setupRow == 1);
  y += 124;
  textCentered(UI_10_FONT_ID, Rect{0, y, c.width, 20}, "American rules: jumps are forced, kings move both ways.");
  textCentered(UI_10_FONT_ID, Rect{0, y + 20, c.width, 20}, "You are the dark pieces and move first.");
  char buf[48];
  const X3AppsStore& st = X3APPS;
  snprintf(buf, sizeof buf, "Record: %d wins, %d losses", st.wins[X3AppsStore::CHECKERS],
           st.losses[X3AppsStore::CHECKERS]);
  textCentered(UI_10_FONT_ID, Rect{0, y + 48, c.width, 20}, buf);
}

void CheckersActivity::drawGame() {
  const Rect c = content();
  const int cs = cell(), bx = boardX(), by = boardY();
  board::drawBoard(renderer, bx, by, cs, false);
  int x, y;
  if (hasLastMove) {
    for (int i = 0; i < lastMove.pathLen; ++i) {
      board::squareRect(lastMove.path[i], bx, by, cs, false, x, y);
      renderer.drawRect(x + 1, y + 1, cs - 2, cs - 2, 2, true);
    }
  }
  for (int s = 0; s < 64; ++s) {
    const int8_t p = pos.b[s];
    if (p == 0) continue;
    board::squareRect(s, bx, by, cs, false, x, y);
    board::drawChecker(renderer, x, y, cs, p == 2 || p == -2, p > 0);
  }
  if (partialCount) {
    board::squareRect(partial[0], bx, by, cs, false, x, y);
    board::drawSelection(renderer, x, y, cs);
    checkers::Move m[8];
    const int n = matching(m, 8);
    for (int i = 0; i < n; ++i) {
      if (m[i].pathLen > partialCount) {
        board::squareRect(m[i].path[partialCount], bx, by, cs, false, x, y);
        board::drawDot(renderer, x, y, cs);
      }
    }
  } else if (phase == Phase::Playing && !thinking && pos.side == 1) {
    for (int s = 0; s < 64; ++s) {
      if (pos.b[s] > 0 && movable(s)) {
        board::squareRect(s, bx, by, cs, false, x, y);
        renderer.drawRect(x + 2, y + 2, cs - 4, cs - 4, 1, true);
      }
    }
  }
  if (phase == Phase::Playing && !thinking) {
    board::squareRect(cursor, bx, by, cs, false, x, y);
    board::drawCursor(renderer, x, y, cs);
  }
  const int sy = by + 8 * cs + 24;
  text(UI_12_FONT_ID, 24, sy, message, true, true);
  (void)c;
}

void CheckersActivity::drawMenu() {
  const int rowH = 40;
  const Rect in = panel(360, 70 + 4 * (rowH + 8), "Paused");
  for (int i = 0; i < 4; ++i)
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, MENU_ITEMS[i], nullptr, i == menuRow);
}

void CheckersActivity::drawOver() {
  const Rect in = panel(380, 130, "Game over");
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 6, in.width, fontH()}, message, true, true);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 50, in.width, 20}, "Select: new game  |  Back: exit");
}
