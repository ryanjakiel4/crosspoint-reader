#include "KlondikeActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "Cards.h"
#include "SolitaireDeals.h"
#include "X3AppsStore.h"
#include "fontIds.h"

using K = AppInput;
using klondike::Foundation;
using klondike::Stock;
using klondike::Tableau;
using klondike::Waste;

namespace {
const char* const MENU_ITEMS[] = {"Resume", "Undo", "New game", "Draw mode", "Exit to home"};
constexpr int MENU_COUNT = 5;
constexpr int UNDO_DEPTH = 48;

cards::Card toCard(const int c) { return cards::lowCard(klondike::lowOf(c), klondike::suitOf(c)); }
}  // namespace

void KlondikeActivity::onEnter() {
  X3AppActivity::onEnter();
  session.reset(new klondike::Session(UNDO_DEPTH));
  X3AppsStore& st = X3APPS;
  drawSetting = st.klondikeDraw == 3 ? 3 : 1;
  winningOnly = st.klondikeWinning;
  klondike::Game saved;
  if (!st.klondikeSave.empty() && klondike::Game::parse(st.klondikeSave.c_str(), saved) && !saved.isWon()) {
    session->reset(saved);
    drawSetting = saved.drawCount;
    phase = Phase::Playing;
    settleCursor();
    snprintf(message, sizeof message, "Welcome back");
  } else {
    phase = Phase::Setup;
    setupRow = 2;
  }
}

void KlondikeActivity::onExit() {
  if (phase == Phase::Playing || phase == Phase::Menu) save();
  X3AppActivity::onExit();
}

void KlondikeActivity::save() {
  if (!session) return;
  X3AppsStore& st = X3APPS;
  char buf[200];
  if (game().isWon() || game().moves == 0) {
    st.klondikeSave.clear();
  } else {
    game().serialize(buf, sizeof buf);
    st.klondikeSave = buf;
  }
  st.klondikeDraw = drawSetting;
  st.klondikeWinning = winningOnly;
  st.saveToFile();
}

const char* KlondikeActivity::subtitle() const {
  if (phase == Phase::Setup || !session) return "Draw 1 or 3, build the foundations";
  snprintf(subtitleBuf, sizeof subtitleBuf, "Draw %d  |  %d moves  |  deal %lu", game().drawCount, game().moves,
           static_cast<unsigned long>(dealSeed));
  return subtitleBuf;
}

X3AppActivity::SoftKeys KlondikeActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Change", "Change >", "Prev", "Next", "Deal", inProgress() ? "Back" : "Exit"};
    case Phase::Menu:
      return {"< Change", "Change >", "Prev", "Next", "Choose", "Resume"};
    case Phase::Over:
      return {"", "", "", "", "New game", "Exit"};
    default:
      if (autoPlaying) return {"", "", "", "", "", ""};
      if (picking) return {"< Prev", "Next >", "Found.", "", "Place", "Cancel"};
      return {"< Prev", "Next >", "Found.", "Draw", cursor.kind == Stock ? "Draw" : "Pick up", "Menu"};
  }
}

// ---- Derived ----

int KlondikeActivity::targetCount(Target* out) const { return picking ? game().targets(source, out, 8) : 0; }

bool KlondikeActivity::currentTarget(Target& out) const {
  Target t[8];
  const int n = targetCount(t);
  if (n == 0) return false;
  out = t[((targetIndex % n) + n) % n];
  return true;
}

// ---- Input ----

void KlondikeActivity::handleInput() {
  switch (phase) {
    case Phase::Setup:
      pressSetup();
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
    case Phase::Playing:
      if (autoPlaying) {
        tickAuto();
      } else {
        pressPlaying();
      }
      break;
  }
}

void KlondikeActivity::pressSetup() {
  if (keys.repeat(K::B3)) {
    setupRow = (setupRow + 2) % 3;
  } else if (keys.repeat(K::B4)) {
    setupRow = (setupRow + 1) % 3;
  } else if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
    if (setupRow == 0) {
      drawSetting = drawSetting == 1 ? 3 : 1;
    } else if (setupRow == 1) {
      winningOnly = !winningOnly;
    } else {
      newGame();
      return;
    }
  } else if (keys.pressed(K::S1)) {
    if (setupRow == 2) {
      newGame();
      return;
    }
    if (setupRow == 0) drawSetting = drawSetting == 1 ? 3 : 1;
    if (setupRow == 1) winningOnly = !winningOnly;
  } else if (keys.released(K::S2)) {
    if (inProgress()) {
      phase = Phase::Playing;
    } else {
      save();
      finish();
      return;
    }
  } else {
    return;
  }
  refreshWhole();
}

void KlondikeActivity::pressMenu() {
  if (keys.repeat(K::B4)) {
    menuRow = (menuRow + 1) % MENU_COUNT;
  } else if (keys.repeat(K::B3)) {
    menuRow = (menuRow + MENU_COUNT - 1) % MENU_COUNT;
  } else if (keys.pressed(K::B1) || keys.pressed(K::B2)) {
    if (menuRow == 3) {
      session->game.drawCount = game().drawCount == 3 ? 1 : 3;
      drawSetting = game().drawCount;
    }
  } else if (keys.released(K::S2)) {
    phase = Phase::Playing;
  } else if (keys.pressed(K::S1)) {
    switch (menuRow) {
      case 0:
        phase = Phase::Playing;
        break;
      case 1:
        phase = Phase::Playing;
        undo();
        break;
      case 2:
        setupRow = 2;
        phase = Phase::Setup;
        break;
      case 3:
        session->game.drawCount = game().drawCount == 3 ? 1 : 3;
        drawSetting = game().drawCount;
        break;
      default:
        save();
        finish();
        return;
    }
  } else {
    return;
  }
  refreshWhole();
}

void KlondikeActivity::pressPlaying() {
  if (keys.longPressed(K::S1)) {
    undo();
    return;
  }
  if (keys.released(K::S1) && !keys.suppressedRelease(K::S1)) {
    pickOrPlace();
    return;
  }
  if (keys.repeat(K::B1) || keys.repeat(K::B2)) {
    const int step = keys.repeat(K::B2) ? 1 : -1;
    if (picking) {
      Target t[8];
      const int n = targetCount(t);
      if (n) targetIndex = (targetIndex + step + n) % n;
    } else {
      Spot s[60];
      const int n = game().stops(s, 60);
      int at = -1;
      for (int i = 0; i < n; ++i) {
        if (s[i] == cursor) at = i;
      }
      if (at >= 0) {
        cursor = s[(at + step + n) % n];
      } else if (n) {
        settleCursor();
      }
    }
    refreshWhole();
    return;
  }
  if (keys.pressed(K::B3)) {
    sendToFoundation();
    return;
  }
  if (keys.pressed(K::B4)) {
    if (!picking) drawCard();
    return;
  }
  if (keys.released(K::S2)) {
    if (picking) {
      picking = false;
      message[0] = 0;
    } else {
      menuRow = 0;
      phase = Phase::Menu;
    }
    refreshWhole();
  }
}

void KlondikeActivity::pickOrPlace() {
  Target t;
  if (picking && currentTarget(t)) {
    commit(Move{source, t});
  } else if (!picking) {
    if (cursor.kind == Stock) {
      drawCard();
      return;
    }
    Target tt[8];
    if (game().targets(cursor, tt, 8)) {
      picking = true;
      source = cursor;
      targetIndex = 0;
      snprintf(message, sizeof message, "Choose where it goes");
    }
  }
  refreshWhole();
}

void KlondikeActivity::sendToFoundation() {
  Spot spot = cursor;
  if (picking) {
    spot = source;
  } else if (cursor.kind == Tableau) {
    if (game().tabN[cursor.col] == 0) return;
    spot = Spot{Tableau, cursor.col, static_cast<uint8_t>(game().tabN[cursor.col] - 1)};
  } else if (cursor.kind == Foundation || cursor.kind == Stock) {
    spot = Spot{Waste, 0, 0};
  }
  const Move m{spot, Target{true, 0}};
  if (game().isLegal(m)) {
    commit(m);
  } else {
    snprintf(message, sizeof message, "Can't go up yet");
  }
  refreshWhole();
}

void KlondikeActivity::drawCard() {
  if (game().stockN == 0 && game().wasteN == 0) {
    snprintf(message, sizeof message, "Stock is empty");
    refreshWhole();
    return;
  }
  const bool redeal = game().stockN == 0;
  session->draw();
  if (redeal) {
    snprintf(message, sizeof message, "Redeal %d", game().redeals);
  } else {
    message[0] = 0;
  }
  afterChange();
}

void KlondikeActivity::commit(const Move& m) {
  if (!session->perform(m)) {
    snprintf(message, sizeof message, "Can't go there");
    refreshWhole();
    return;
  }
  picking = false;
  message[0] = 0;
  afterChange();
}

void KlondikeActivity::undo() {
  if (autoPlaying) return;
  picking = false;
  if (session->undo()) {
    snprintf(message, sizeof message, "Undone (%d left)", session->undoCount());
    settleCursor();
  } else {
    snprintf(message, sizeof message, "Nothing to undo");
  }
  refreshWhole();
}

void KlondikeActivity::newGame() {
  autoPlaying = false;
  if (winningOnly) {
    const uint32_t* list = drawSetting == 3 ? KLONDIKE_DRAW3 : KLONDIKE_DRAW1;
    const int n = drawSetting == 3 ? KLONDIKE_DRAW3_COUNT : KLONDIKE_DRAW1_COUNT;
    dealSeed = n > 0 ? list[esp_random() % n] : (esp_random() % 1000000 + 1);
  } else {
    dealSeed = esp_random() % 1000000 + 1;
  }
  session->reset(klondike::Game::deal(dealSeed, drawSetting));
  picking = false;
  cursor = Spot{Stock, 0, 0};
  settleCursor();
  snprintf(message, sizeof message, "Draw %d  |  %s", drawSetting, winningOnly ? "winnable deal" : "good luck");
  phase = Phase::Playing;
  save();
  refreshWhole();
}

void KlondikeActivity::afterChange() {
  settleCursor();
  if (game().isWon()) {
    finishGame();
    return;
  }
  if (game().canAutoComplete()) {
    autoPlaying = true;
    autoAt = millis() + 140;
    snprintf(message, sizeof message, "Finishing...");
  } else {
    Spot s[60];
    if (game().stops(s, 60) <= 1 && game().stockN == 0 && game().wasteN == 0) {
      snprintf(message, sizeof message, "No moves left: Back for menu");
    }
  }
  refreshWhole();
}

void KlondikeActivity::tickAuto() {
  if (static_cast<long>(millis() - autoAt) < 0) return;
  Move m;
  if (game().nextAutoMove(m)) {
    session->game.apply(m);  // forced: not pushed on the undo stack
    cursor = Spot{Stock, 0, 0};
    autoAt = millis() + 140;
    refreshWhole();
    return;
  }
  autoPlaying = false;
  if (game().isWon()) {
    finishGame();
  } else {
    refreshWhole();
  }
}

void KlondikeActivity::finishGame() {
  autoPlaying = false;
  picking = false;
  phase = Phase::Over;
  ++X3APPS.klondikeWins;
  save();
  refreshWhole();
}

void KlondikeActivity::settleCursor() {
  Spot s[60];
  const int n = game().stops(s, 60);
  if (n == 0) {
    cursor = Spot{Stock, 0, 0};
    return;
  }
  for (int i = 0; i < n; ++i) {
    if (s[i] == cursor) return;
  }
  if (cursor.kind == Tableau) {
    for (int i = 0; i < n; ++i) {
      if (s[i].kind == Tableau && s[i].col == cursor.col) {
        cursor = s[i];
        return;
      }
    }
  }
  for (int i = 0; i < n; ++i) {
    if (s[i].kind != Foundation && s[i].order() >= cursor.order()) {
      cursor = s[i];
      return;
    }
  }
  cursor = s[0];
}

// ---- Layout ----

void KlondikeActivity::steps(const int hidden, const int count, int& down, int& up) const {
  const int avail = tabBottom() - tabY() - cardH();
  const int ups = count - hidden - 1 > 0 ? count - hidden - 1 : 0;
  down = 12;
  up = 36;
  if (hidden * down + ups * up > avail && ups > 0) {
    up = (avail - hidden * down) / ups;
    if (up < 20) up = 20;
  }
  if (hidden * down + ups * up > avail && hidden > 0) {
    down = (avail - ups * up) / hidden;
    if (down < 5) down = 5;
  }
}

int KlondikeActivity::cardY(const int i, const int hidden, const int count) const {
  int down, up;
  steps(hidden, count, down, up);
  const int downs = i < hidden ? i : hidden, ups = i - hidden > 0 ? i - hidden : 0;
  return tabY() + downs * down + ups * up;
}

// ---- Drawing ----

void KlondikeActivity::draw() {
  if (phase == Phase::Setup) {
    drawSetup();
    return;
  }
  drawTable();
  if (phase == Phase::Menu) drawMenuOverlay();
  if (phase == Phase::Over) drawOver();
}

void KlondikeActivity::drawSetup() {
  const Rect c = content();
  const int y0 = c.y + 16;
  for (int i = 0; i < 4; ++i) {
    cards::drawCard(renderer, cards::lowCard(13 - i, i % 2 ? cards::Hearts : cards::Spades), 146 + i * 44, y0 + i * 8,
                    68, 96);
  }
  int y = y0 + 130;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, 480, 40}, "Klondike", true, true);
  y += 48;
  textCentered(UI_12_FONT_ID, Rect{0, y, 480, lineHeight(UI_12_FONT_ID)}, "Build the four suits from Ace to King.");
  y += lineHeight(UI_12_FONT_ID) + 2;
  textCentered(UI_12_FONT_ID, Rect{0, y, 480, lineHeight(UI_12_FONT_ID)}, "Columns go down in alternating colours.");
  y += lineHeight(UI_12_FONT_ID) + 20;
  drawMenuRow(Rect{30, y, 420, 44}, "Draw", drawSetting == 3 ? "3 cards" : "1 card", setupRow == 0);
  drawMenuRow(Rect{30, y + 56, 420, 44}, "Winning deals only", winningOnly ? "On" : "Off", setupRow == 1);
  drawMenuRow(Rect{30, y + 112, 420, 44}, "Deal new game", nullptr, setupRow == 2);
  y += 180;
  if (winningOnly) {
    char buf[64];
    snprintf(buf, sizeof buf, "Every deal can be won (%d solved deals for draw %d).",
             drawSetting == 3 ? KLONDIKE_DRAW3_COUNT : KLONDIKE_DRAW1_COUNT, drawSetting);
    textCentered(UI_10_FONT_ID, Rect{0, y, 480, 20}, buf);
  } else {
    textCentered(UI_10_FONT_ID, Rect{0, y, 480, 20}, "Random deals: some cannot be won.");
  }
  textCentered(UI_10_FONT_ID, Rect{0, y + 26, 480, 20},
               "Side keys move between places that can move, Select picks up and places,");
  textCentered(UI_10_FONT_ID, Rect{0, y + 46, 480, 20}, "Left sends a card up, Right draws, hold Select to undo.");
}

void KlondikeActivity::drawTable() {
  const klondike::Game& g = game();
  const int w = cardW(), h = cardH(), ty = topY();
  Target t[8];
  const int nt = targetCount(t);
  Target cur;
  const bool hasCur = currentTarget(cur);
  const bool showCursor = phase == Phase::Playing && !picking && !autoPlaying;
  auto marksTableau = [&](const int c) {
    for (int i = 0; i < nt; ++i) {
      if (!t[i].foundation && t[i].col == c) return true;
    }
    return false;
  };
  bool marksFoundation = false;
  for (int i = 0; i < nt; ++i) marksFoundation |= t[i].foundation;

  // Stock.
  if (g.stockN) {
    cards::drawCardBack(renderer, colX(0), ty, w, h);
    char n[8];
    snprintf(n, sizeof n, "%d", g.stockN);
    textCentered(UI_10_FONT_ID, Rect{colX(0), ty + h + 2, w, 18}, n);
  } else {
    cards::drawEmptySlot(renderer, colX(0), ty, w, h);
    textCentered(UI_10_FONT_ID, Rect{colX(0), ty + h / 2 - 10, w, 20}, g.wasteN ? "redeal" : "");
  }
  if (showCursor && cursor.kind == Stock) cards::drawCursorRing(renderer, colX(0), ty, w, h);

  // Waste: the last batch fanned sideways.
  if (g.wasteN == 0) {
    cards::drawEmptySlot(renderer, colX(1), ty, w, h);
  } else {
    const int fan = g.wasteFan > 1 ? g.wasteFan : 1;
    const int from = g.wasteN - fan;
    for (int i = 0; i < fan; ++i) {
      const bool topCard = i == fan - 1;
      cards::Style st;
      st.inverted = topCard && ((showCursor && cursor.kind == Waste) || (picking && source.kind == Waste));
      st.pip = topCard;
      st.lifted = topCard && picking && source.kind == Waste;
      cards::drawCard(renderer, toCard(g.waste[from + i]), colX(1) + i * 30, ty, w, h, st);
    }
  }

  // Foundations.
  for (int f = 0; f < 4; ++f) {
    const int x = colX(3 + f);
    if (g.found[f]) {
      cards::Style st;
      st.inverted = (showCursor && cursor.kind == Foundation && cursor.col == f) ||
                    (picking && source.kind == Foundation && source.col == f);
      cards::drawCard(renderer, cards::lowCard(g.found[f], f), x, ty, w, h, st);
    } else {
      cards::drawEmptySlot(renderer, x, ty, w, h);
      cards::drawSuit(renderer, f, x + w / 2, ty + h / 2, 26, true);
    }
    if (marksFoundation) {
      if (hasCur && cur.foundation && (picking && f == klondike::suitOf(g.firstCard(source)))) {
        cards::drawCursorRing(renderer, x, ty, w, h);
      } else if (picking && f == klondike::suitOf(g.firstCard(source))) {
        cards::drawTargetMark(renderer, x, ty, w, h);
      }
    }
  }

  // Tableau.
  for (int c = 0; c < 7; ++c) {
    const int x = colX(c);
    const int n = g.tabN[c];
    const bool legal = marksTableau(c);
    const bool current = hasCur && !cur.foundation && cur.col == c;
    if (n == 0) {
      cards::drawEmptySlot(renderer, x, tabY(), w, h);
      if (legal && !current) cards::drawTargetMark(renderer, x, tabY(), w, h);
      if (current) cards::drawCursorRing(renderer, x, tabY(), w, h);
      continue;
    }
    int mark = -1;
    if (picking && source.kind == Tableau && source.col == c) mark = source.index;
    if (showCursor && cursor.kind == Tableau && cursor.col == c) mark = cursor.index;
    for (int i = 0; i < n; ++i) {
      const int y = cardY(i, g.hidden[c], n);
      const bool isTop = i == n - 1;
      if (i < g.hidden[c]) {
        cards::drawCardBack(renderer, x, y, w, h);
      } else {
        cards::Style st;
        st.inverted = i == mark;
        st.pip = isTop;
        st.border = mark >= 0 && i > mark ? 4 : 2;
        st.lifted = picking && source.kind == Tableau && source.col == c && i >= source.index;
        cards::drawCard(renderer, toCard(g.tab[c][i]), x, y, w, h, st);
      }
      if (isTop && legal && !current) cards::drawTargetMark(renderer, x, y, w, h);
      if (isTop && current) cards::drawCursorRing(renderer, x, y, w, h);
    }
  }

  // Status line.
  const int sy = statusY();
  renderer.fillRect(0, sy, 480, 2, true);
  char buf[40];
  snprintf(buf, sizeof buf, "Moves %d", g.moves);
  text(UI_10_FONT_ID, 12, sy + 6, buf, true, true);
  if (g.redeals) {
    snprintf(buf, sizeof buf, "Redeals %d", g.redeals);
    text(UI_10_FONT_ID, 120, sy + 6, buf);
  }
  textRight(UI_10_FONT_ID, 468, sy + 6, message);
}

void KlondikeActivity::drawMenuOverlay() {
  const int rowH = 40;
  const Rect in = panel(400, 70 + MENU_COUNT * (rowH + 8), "Paused");
  for (int i = 0; i < MENU_COUNT; ++i) {
    const char* value = i == 3 ? (game().drawCount == 3 ? "3 cards" : "1 card") : nullptr;
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, MENU_ITEMS[i], value, i == menuRow);
  }
}

void KlondikeActivity::drawOver() {
  const Rect in = panel(380, 170, "Solved!");
  char buf[48];
  snprintf(buf, sizeof buf, "%d moves  |  draw %d", game().moves, game().drawCount);
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 10, in.width, lineHeight(UI_12_FONT_ID)}, buf, true, true);
  snprintf(buf, sizeof buf, "Wins so far: %d", X3APPS.klondikeWins);
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 14 + lineHeight(UI_12_FONT_ID), in.width, lineHeight(UI_12_FONT_ID)},
               buf);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 80, in.width, 20}, "Select: new game  |  Back: exit");
}
