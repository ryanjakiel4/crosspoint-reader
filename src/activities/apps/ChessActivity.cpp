#include "ChessActivity.h"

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
const int8_t PROMO[4] = {chess::Q, chess::R, chess::B, chess::N};
const char* const PROMO_NAMES[4] = {"Queen", "Rook", "Bishop", "Knight"};
}  // namespace

void ChessActivity::onEnter() {
  X3AppActivity::onEnter();
  if (phase != Phase::Playing) phase = Phase::Setup;
}

const char* ChessActivity::subtitle() const {
  if (phase == Phase::Setup) return "You vs the engine";
  snprintf(subtitleBuf, sizeof subtitleBuf, "%s  |  move %d  |  %s", DIFF[difficulty], pos.fullmove,
           lastNotation[0] ? lastNotation : (humanIsWhite ? "you are White" : "you are Black"));
  return subtitleBuf;
}

X3AppActivity::SoftKeys ChessActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Change", "Change >", "Prev", "Next", "Start", "Exit"};
    case Phase::Playing:
      return {"Left", "Right", "Up", "Down", selected < 0 ? "Select" : "Move", selected < 0 ? "Menu" : "Cancel"};
    case Phase::Promotion:
      return {"< Prev", "Next >", "", "", "Promote", "Cancel"};
    case Phase::Menu:
      return {"", "", "Prev", "Next", "Choose", "Resume"};
    default:
      return {"", "", "", "", "New game", "Exit"};
  }
}

// ---- Input ----

void ChessActivity::handleInput() {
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
    case Phase::Promotion:
      if (keys.pressed(K::B1)) {
        promoIndex = (promoIndex + 3) % 4;
      } else if (keys.pressed(K::B2)) {
        promoIndex = (promoIndex + 1) % 4;
      } else if (keys.pressed(K::S1)) {
        chess::Move m = pendingPromo;
        m.promo = PROMO[promoIndex];
        phase = Phase::Playing;
        commit(m);
        return;
      } else if (keys.released(K::S2)) {
        phase = Phase::Playing;
      } else {
        return;
      }
      refreshWhole();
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

void ChessActivity::pressSetup() {
  if (keys.repeat(K::B4)) {
    setupRow = (setupRow + 1) % 3;
  } else if (keys.repeat(K::B3)) {
    setupRow = (setupRow + 2) % 3;
  } else if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
    const int d = keys.pressed(K::B2) ? 1 : 2;
    if (setupRow == 0) difficulty = static_cast<chess::Difficulty>((difficulty + d) % 3);
    if (setupRow == 1) humanIsWhite = !humanIsWhite;
    if (setupRow == 2) {
      newGame();
      return;
    }
  } else if (keys.pressed(K::S1)) {
    if (setupRow == 2 || setupRow == 0 || setupRow == 1) {
      if (setupRow == 2) {
        newGame();
        return;
      }
      if (setupRow == 0) difficulty = static_cast<chess::Difficulty>((difficulty + 1) % 3);
      if (setupRow == 1) humanIsWhite = !humanIsWhite;
    }
  } else if (keys.released(K::S2)) {
    finish();
    return;
  } else {
    return;
  }
  refreshWhole();
}

void ChessActivity::newGame() {
  chess::Position::start(pos);
  historyCount = 0;
  hashCount = 0;
  hashes[hashCount++] = pos.hash();
  hasLastMove = false;
  selected = -1;
  thinking = false;
  lastNotation[0] = 0;
  cursor = humanIsWhite ? 12 : 52;
  snprintf(message, sizeof message, "%s", humanIsWhite ? "Your move" : "Thinking...");
  phase = Phase::Playing;
  refreshWhole();
  if (!humanIsWhite) {
    thinking = true;
    thinkAt = millis() + 300;
  }
}

void ChessActivity::pressPlaying() {
  const int flip = humanIsWhite ? 1 : -1;
  const int f = cursor % 8, r = cursor / 8;
  auto clamp = [](const int v) { return v < 0 ? 0 : (v > 7 ? 7 : v); };
  if (keys.repeat(K::B1)) {
    cursor = r * 8 + clamp(f - flip);
  } else if (keys.repeat(K::B2)) {
    cursor = r * 8 + clamp(f + flip);
  } else if (keys.repeat(K::B3)) {
    cursor = clamp(r + flip) * 8 + f;
  } else if (keys.repeat(K::B4)) {
    cursor = clamp(r - flip) * 8 + f;
  } else if (keys.pressed(K::S1)) {
    select();
  } else if (keys.released(K::S2)) {
    if (selected >= 0) {
      selected = -1;
    } else {
      menuRow = 0;
      phase = Phase::Menu;
    }
  } else {
    return;
  }
  refreshWhole();
}

void ChessActivity::select() {
  if (thinking || pos.side != humanSide()) return;
  const int8_t p = pos.b[cursor];
  chess::Move* legal = new chess::Move[128];
  if (!legal) return;
  const int n = pos.legalMoves(legal, 128);
  if (selected >= 0) {
    if (selected == cursor) {
      selected = -1;
      delete[] legal;
      return;
    }
    for (int i = 0; i < n; ++i) {
      if (legal[i].from == selected && legal[i].to == cursor) {
        if (legal[i].promo != 0) {
          pendingPromo = legal[i];
          promoIndex = 0;
          phase = Phase::Promotion;
          delete[] legal;
          return;
        }
        const chess::Move m = legal[i];
        delete[] legal;
        commit(m);
        return;
      }
    }
  }
  if (p != 0 && (p > 0) == humanIsWhite) {
    bool any = false;
    for (int i = 0; i < n; ++i) any |= legal[i].from == cursor;
    if (any) {
      selected = cursor;
      snprintf(message, sizeof message, "Choose a square");
    } else {
      selected = -1;
      snprintf(message, sizeof message, "That piece can't move");
    }
  }
  delete[] legal;
}

void ChessActivity::commit(const chess::Move& m) {
  if (historyCount < HISTORY) {
    history[historyCount++] = pos;
  } else {
    for (int i = 1; i < HISTORY; ++i) history[i - 1] = history[i];
    history[HISTORY - 1] = pos;
  }
  pos.notation(m, lastNotation, sizeof lastNotation);
  pos.make(m);
  lastMove = m;
  hasLastMove = true;
  selected = -1;
  if (hashCount < HISTORY * 2) {
    hashes[hashCount++] = pos.hash();
  } else {
    for (int i = 1; i < HISTORY * 2; ++i) hashes[i - 1] = hashes[i];
    hashes[HISTORY * 2 - 1] = pos.hash();
  }
  if (checkGameOver()) return;
  if (pos.side != humanSide()) {
    thinking = true;
    thinkAt = millis() + 350;
    snprintf(message, sizeof message, "Thinking (%s)...", DIFF[difficulty]);
  } else {
    snprintf(message, sizeof message, "%s", pos.inCheck() ? "Check! Your move" : "Your move");
  }
  refreshWhole();
}

void ChessActivity::aiMove() {
  thinking = false;
  chess::Move m;
  requestUpdateAndWait();
  if (chess::bestMove(pos, difficulty, esp_random(), difficulty == chess::Hard ? 4000 : 6000, m)) {
    commit(m);
  } else {
    checkGameOver();
  }
}

int ChessActivity::repetitions() const {
  const uint32_t h = pos.hash();
  int n = 0;
  for (int i = 0; i < hashCount; ++i) n += hashes[i] == h;
  return n;
}

bool ChessActivity::checkGameOver() {
  chess::Move* legal = new chess::Move[128];
  if (!legal) return false;
  const int n = pos.legalMoves(legal, 128);
  delete[] legal;
  const char* result = nullptr;
  int outcome = 0;  // 1 win, -1 loss, 0 draw
  if (n == 0) {
    if (pos.inCheck()) {
      const bool winnerWhite = pos.side < 0;
      outcome = winnerWhite == humanIsWhite ? 1 : -1;
      result = outcome > 0 ? "Checkmate: you win!" : "Checkmate: the engine wins";
    } else {
      result = "Stalemate: draw";
    }
  } else if (pos.halfmove >= 100) {
    result = "50-move rule: draw";
  } else if (pos.insufficientMaterial()) {
    result = "Insufficient material: draw";
  } else if (repetitions() >= 3) {
    result = "Threefold repetition: draw";
  }
  if (!result) return false;
  X3AppsStore& st = X3APPS;
  if (outcome > 0) ++st.wins[X3AppsStore::CHESS];
  if (outcome < 0) ++st.losses[X3AppsStore::CHESS];
  st.saveToFile();
  thinking = false;
  snprintf(message, sizeof message, "%s", result);
  phase = Phase::Over;
  refreshWhole();
  return true;
}

void ChessActivity::undo() {
  thinking = false;
  int steps = 0;
  while (historyCount > 0) {
    pos = history[--historyCount];
    if (hashCount > 0) --hashCount;
    ++steps;
    if (pos.side == humanSide()) break;
  }
  hasLastMove = false;
  selected = -1;
  lastNotation[0] = 0;
  snprintf(message, sizeof message, "%s", steps == 0 ? "Nothing to undo" : "Your move");
  if (pos.side != humanSide()) {
    thinking = true;
    thinkAt = millis() + 300;
  }
}

void ChessActivity::pressMenu() {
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

void ChessActivity::draw() {
  switch (phase) {
    case Phase::Setup:
      drawSetup();
      break;
    case Phase::Menu:
      drawGame();
      drawMenu();
      break;
    case Phase::Promotion:
      drawGame();
      drawPromotion();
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

void ChessActivity::drawSetup() {
  const Rect c = content();
  int y = c.y + 20;
  // A little board preview.
  board::drawBoard(renderer, (c.width - 8 * 24) / 2, y, 24, false);
  for (int f = 0; f < 8; ++f) {
    int x, yy;
    board::squareRect(8 + f, (c.width - 8 * 24) / 2, y, 24, false, x, yy);
    board::drawChessPiece(renderer, x, yy, 24, 1, true);
    board::squareRect(48 + f, (c.width - 8 * 24) / 2, y, 24, false, x, yy);
    board::drawChessPiece(renderer, x, yy, 24, 1, false);
  }
  y += 8 * 24 + 24;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, "Chess", true, true);
  y += 50;
  drawMenuRow(Rect{30, y, c.width - 60, 44}, "Difficulty", DIFF[difficulty], setupRow == 0);
  drawMenuRow(Rect{30, y + 56, c.width - 60, 44}, "You play", humanIsWhite ? "White" : "Black", setupRow == 1);
  drawMenuRow(Rect{30, y + 112, c.width - 60, 44}, "Start game", nullptr, setupRow == 2);
  y += 180;
  textCentered(UI_10_FONT_ID, Rect{0, y, c.width, 20},
               "Easy blunders; Medium looks 2 moves ahead; Hard searches 4 plies");
  textCentered(UI_10_FONT_ID, Rect{0, y + 20, c.width, 20}, "with captures resolved (a few seconds a move).");
  char buf[48];
  const X3AppsStore& st = X3APPS;
  snprintf(buf, sizeof buf, "Record: %d wins, %d losses", st.wins[X3AppsStore::CHESS], st.losses[X3AppsStore::CHESS]);
  textCentered(UI_10_FONT_ID, Rect{0, y + 48, c.width, 20}, buf);
}

void ChessActivity::drawGame() {
  const Rect c = content();
  const int cs = cell(), bx = boardX(), by = boardY();
  const bool flip = !humanIsWhite;
  board::drawBoard(renderer, bx, by, cs, flip);
  board::drawFileRankLabels(renderer, bx, by, cs, flip);
  int x, y;
  if (hasLastMove) {
    board::squareRect(lastMove.from, bx, by, cs, flip, x, y);
    renderer.drawRect(x + 1, y + 1, cs - 2, cs - 2, 2, true);
    board::squareRect(lastMove.to, bx, by, cs, flip, x, y);
    renderer.drawRect(x + 1, y + 1, cs - 2, cs - 2, 2, true);
  }
  for (int s = 0; s < 64; ++s) {
    const int8_t p = pos.b[s];
    if (p == 0) continue;
    board::squareRect(s, bx, by, cs, flip, x, y);
    board::drawChessPiece(renderer, x, y, cs, p > 0 ? p : -p, p > 0);
  }
  if (selected >= 0) {
    board::squareRect(selected, bx, by, cs, flip, x, y);
    board::drawSelection(renderer, x, y, cs);
    chess::Move* legal = new chess::Move[128];
    if (legal) {
      const int n = pos.legalMoves(legal, 128);
      for (int i = 0; i < n; ++i) {
        if (legal[i].from != selected) continue;
        board::squareRect(legal[i].to, bx, by, cs, flip, x, y);
        board::drawDot(renderer, x, y, cs);
      }
      delete[] legal;
    }
  }
  if (phase == Phase::Playing && !thinking) {
    board::squareRect(cursor, bx, by, cs, flip, x, y);
    board::drawCursor(renderer, x, y, cs);
  }
  const int sy = by + 8 * cs + 24;
  text(UI_12_FONT_ID, 24, sy, message, true, true);
  if (pos.inCheck() && phase == Phase::Playing) textRight(UI_12_FONT_ID, c.width - 24, sy, "CHECK", true, true);
  char buf[48];
  snprintf(buf, sizeof buf, "%s to move  |  half-move clock %d", pos.side > 0 ? "White" : "Black", pos.halfmove);
  text(UI_10_FONT_ID, 24, sy + 30, buf);
}

void ChessActivity::drawMenu() {
  const int rowH = 40;
  const Rect in = panel(360, 70 + 4 * (rowH + 8), "Paused");
  for (int i = 0; i < 4; ++i)
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, MENU_ITEMS[i], nullptr, i == menuRow);
}

void ChessActivity::drawPromotion() {
  const Rect in = panel(360, 150, "Promote to");
  const int cs = 56;
  const int x0 = in.x + (in.width - 4 * cs - 3 * 12) / 2;
  for (int i = 0; i < 4; ++i) {
    const int x = x0 + i * (cs + 12);
    renderer.fillRect(x, in.y, cs, cs, i == promoIndex);
    renderer.drawRect(x, in.y, cs, cs, 2, true);
    board::drawChessPiece(renderer, x, in.y, cs, PROMO[i], i != promoIndex ? humanIsWhite : !humanIsWhite);
  }
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + cs + 10, in.width, 20}, PROMO_NAMES[promoIndex], true, true);
}

void ChessActivity::drawOver() {
  const Rect in = panel(380, 130, "Game over");
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 6, in.width, fontH()}, message, true, true);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 50, in.width, 20}, "Select: new game  |  Back: exit");
}
