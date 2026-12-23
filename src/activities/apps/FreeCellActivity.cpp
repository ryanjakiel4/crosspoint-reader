#include "FreeCellActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "Cards.h"
#include "X3AppsStore.h"
#include "fontIds.h"

using K = AppInput;
using freecell::Cell;
using freecell::Foundation;
using freecell::Tableau;
using freecell::ToCell;
using freecell::ToFoundation;
using freecell::ToTableau;

namespace {
constexpr int UNDO_DEPTH = 40;
const char* const MENU_PLAY[] = {"Resume", "Undo", "New deal", "Restart deal", "Exit to home"};
const char* const MENU_STUCK[] = {"Undo", "Restart deal", "New deal"};
cards::Card toCard(const int c) { return cards::lowCard(freecell::lowOf(c), freecell::suitOf(c)); }
}  // namespace

bool FreeCellActivity::unwinnable(const uint32_t n) {
  static const uint32_t BAD[] = {11982, 146692, 186216, 455889, 495505, 512118, 517776, 781948};
  for (const uint32_t b : BAD) {
    if (b == n) return true;
  }
  return false;
}

const char* FreeCellActivity::menuItem(const int i) const {
  return phase == Phase::Stuck ? MENU_STUCK[i] : MENU_PLAY[i];
}

void FreeCellActivity::onEnter() {
  X3AppActivity::onEnter();
  session.reset(new freecell::Session(UNDO_DEPTH));
  freecell::Game saved;
  const X3AppsStore& st = X3APPS;
  if (!st.freecellSave.empty() && freecell::Game::parse(st.freecellSave.c_str(), saved) && !saved.isWon()) {
    session->game = saved;
    if (session->opening) *session->opening = saved;
    session->movesMade = saved.moves;
    dealSetting = saved.dealNumber;
    phase = Phase::Playing;
    settleCursor();
    snprintf(message, sizeof message, "Welcome back");
  } else {
    dealSetting = esp_random() % 1000000 + 1;
    phase = Phase::Setup;
    setupRow = 1;
  }
}

void FreeCellActivity::onExit() {
  if (phase == Phase::Playing || phase == Phase::Menu || phase == Phase::Stuck) save();
  X3AppActivity::onExit();
}

void FreeCellActivity::save() {
  if (!session) return;
  X3AppsStore& st = X3APPS;
  if (game().isWon() || session->movesMade == 0) {
    st.freecellSave.clear();
  } else {
    char buf[160];
    game().serialize(buf, sizeof buf);
    st.freecellSave = buf;
  }
  st.saveToFile();
}

const char* FreeCellActivity::subtitle() const {
  if (phase == Phase::Setup || !session) return "Four free cells, eight columns";
  snprintf(subtitleBuf, sizeof subtitleBuf, "Deal #%lu  |  %d moves", static_cast<unsigned long>(game().dealNumber),
           game().moves);
  return subtitleBuf;
}

X3AppActivity::SoftKeys FreeCellActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {setupRow == 0 ? "< -1" : "",   setupRow == 0 ? "+1 >" : "", "Prev", "Next", "Deal",
              inProgress() ? "Back" : "Exit"};
    case Phase::Menu:
    case Phase::Stuck:
      return {"", "", "Prev", "Next", "Choose", phase == Phase::Stuck ? "Look" : "Resume"};
    case Phase::Over:
      return {"", "", "", "", "New game", "Exit"};
    default:
      if (autoPlaying) return {"", "", "", "", "", ""};
      if (picking) return {"< Prev", "Next >", "Found.", "", "Place", "Cancel"};
      return {"< Prev", "Next >", "Found.", "To cell", "Pick up", "Menu"};
  }
}

int FreeCellActivity::targetCount(Target* out) const { return picking ? game().targets(source, out, 12) : 0; }

bool FreeCellActivity::currentTarget(Target& out) const {
  Target t[12];
  const int n = targetCount(t);
  if (n == 0) return false;
  out = t[((targetIndex % n) + n) % n];
  return true;
}

// ---- Input ----

void FreeCellActivity::handleInput() {
  switch (phase) {
    case Phase::Setup:
      pressSetup();
      break;
    case Phase::Menu:
    case Phase::Stuck:
      pressMenu();
      break;
    case Phase::Over:
      if (keys.pressed(K::S1)) {
        dealSetting = esp_random() % 1000000 + 1;
        setupRow = 1;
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

void FreeCellActivity::pressSetup() {
  if (keys.repeat(K::B3) || keys.repeat(K::B4)) {
    setupRow = 1 - setupRow;
  } else if (keys.repeat(K::B1) || keys.repeat(K::B2)) {
    if (setupRow == 0) {
      dealSetting = keys.repeat(K::B2) ? (dealSetting % 1000000) + 1 : (dealSetting + 999998) % 1000000 + 1;
    } else {
      newGame();
      return;
    }
  } else if (keys.pressed(K::S1)) {
    newGame();
    return;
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

void FreeCellActivity::pressMenu() {
  const int n = menuCount();
  if (keys.repeat(K::B4)) {
    menuRow = (menuRow + 1) % n;
  } else if (keys.repeat(K::B3)) {
    menuRow = (menuRow + n - 1) % n;
  } else if (keys.released(K::S2)) {
    phase = Phase::Playing;
  } else if (keys.pressed(K::S1)) {
    const char* item = menuItem(menuRow);
    if (!strcmp(item, "Resume")) {
      phase = Phase::Playing;
    } else if (!strcmp(item, "Undo")) {
      phase = Phase::Playing;
      undo();
      return;
    } else if (!strcmp(item, "New deal")) {
      dealSetting = esp_random() % 1000000 + 1;
      setupRow = 1;
      phase = Phase::Setup;
    } else if (!strcmp(item, "Restart deal")) {
      session->restart();
      picking = false;
      phase = Phase::Playing;
      settleCursor();
      snprintf(message, sizeof message, "Deal restarted");
      save();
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

void FreeCellActivity::pressPlaying() {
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
      Target t[12];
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
    if (!picking) sendToCell();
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

void FreeCellActivity::pickOrPlace() {
  Target t;
  if (picking && currentTarget(t)) {
    commit(Move{source, t});
    return;
  }
  if (!picking) {
    Target tt[12];
    if (game().targets(cursor, tt, 12)) {
      picking = true;
      source = cursor;
      targetIndex = 0;
      snprintf(message, sizeof message, "Choose where it goes");
    }
  }
  refreshWhole();
}

void FreeCellActivity::sendToFoundation() {
  Spot spot = picking ? source : cursor;
  if (!picking && cursor.kind == Tableau && game().tabN[cursor.col]) {
    spot = Spot{Tableau, cursor.col, static_cast<uint8_t>(game().tabN[cursor.col] - 1)};
  }
  const Move m{spot, Target{ToFoundation, 0}};
  if (game().isLegal(m)) {
    commit(m);
  } else {
    snprintf(message, sizeof message, "Can't go up yet");
    refreshWhole();
  }
}

void FreeCellActivity::sendToCell() {
  Spot spot = cursor;
  if (cursor.kind == Tableau && game().tabN[cursor.col]) {
    spot = Spot{Tableau, cursor.col, static_cast<uint8_t>(game().tabN[cursor.col] - 1)};
  }
  const Move m{spot, Target{ToCell, 0}};
  if (game().isLegal(m)) {
    commit(m);
  } else {
    snprintf(message, sizeof message, game().freeCells() ? "Pick a column card first" : "No free cell");
    refreshWhole();
  }
}

void FreeCellActivity::commit(const Move& m) {
  if (!session->perform(m)) {
    snprintf(message, sizeof message, "Can't go there");
    refreshWhole();
    return;
  }
  picking = false;
  message[0] = 0;
  afterChange();
}

void FreeCellActivity::undo() {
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

void FreeCellActivity::newGame() {
  autoPlaying = false;
  while (unwinnable(dealSetting)) dealSetting = dealSetting % 1000000 + 1;
  freecell::Game g;
  freecell::Game::deal(dealSetting, g);
  session->reset(g);
  picking = false;
  cursor = Spot{Cell, 0, 0};
  settleCursor();
  snprintf(message, sizeof message, "Deal #%lu, good luck", static_cast<unsigned long>(dealSetting));
  phase = Phase::Playing;
  save();
  refreshWhole();
}

void FreeCellActivity::afterChange() {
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
    Spot s[4];
    if (game().stops(s, 4) == 0) {
      menuRow = 0;
      phase = Phase::Stuck;
    }
  }
  refreshWhole();
}

void FreeCellActivity::tickAuto() {
  if (static_cast<long>(millis() - autoAt) < 0) return;
  Move m;
  if (game().nextAutoMove(m)) {
    session->game.apply(m);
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

void FreeCellActivity::finishGame() {
  autoPlaying = false;
  picking = false;
  phase = Phase::Over;
  ++X3APPS.wins[X3AppsStore::FREECELL];
  save();
  refreshWhole();
}

void FreeCellActivity::settleCursor() {
  Spot s[60];
  const int n = game().stops(s, 60);
  if (n == 0) {
    cursor = Spot{Cell, 0, 0};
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
    if (s[i].order() >= cursor.order()) {
      cursor = s[i];
      return;
    }
  }
  cursor = s[0];
}

int FreeCellActivity::cardY(const int i, const int count) const {
  const int avail = tabBottom() - tabY() - cardH();
  int step = 30;
  if (count > 1 && (count - 1) * step > avail) step = avail / (count - 1);
  if (step < 12) step = 12;
  return tabY() + i * step;
}

// ---- Drawing ----

void FreeCellActivity::draw() {
  if (phase == Phase::Setup) {
    drawSetup();
    return;
  }
  drawTable();
  if (phase == Phase::Menu || phase == Phase::Stuck) drawMenuOverlay();
  if (phase == Phase::Over) drawOver();
}

void FreeCellActivity::drawSetup() {
  const Rect c = content();
  const int y0 = c.y + 16;
  for (int i = 0; i < 4; ++i) {
    cards::drawCard(renderer, cards::lowCard(13 - i, i % 2 ? cards::Hearts : cards::Clubs), 146 + i * 44, y0 + i * 8,
                    68, 96);
  }
  int y = y0 + 130;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, "FreeCell", true, true);
  y += 48;
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, fontH()}, "Every card is face up. Four free cells");
  y += fontH() + 2;
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, fontH()}, "hold one card each. Build Ace to King.");
  y += fontH() + 20;
  char v[16];
  snprintf(v, sizeof v, "#%lu", static_cast<unsigned long>(dealSetting));
  drawMenuRow(Rect{30, y, c.width - 60, 44}, "Deal number", v, setupRow == 0);
  drawMenuRow(Rect{30, y + 56, c.width - 60, 44}, "Deal this game", nullptr, setupRow == 1);
  y += 124;
  textCentered(UI_10_FONT_ID, Rect{0, y, c.width, 20}, "Deal numbers match the classic game. All but eight of the");
  textCentered(UI_10_FONT_ID, Rect{0, y + 20, c.width, 20}, "first million can be won, and those eight are skipped.");
  textCentered(UI_10_FONT_ID, Rect{0, y + 48, c.width, 20},
               "Side keys move between cards that can move, Select picks up and places,");
  textCentered(UI_10_FONT_ID, Rect{0, y + 68, c.width, 20}, "Left sends a card up, Right to a free cell, hold Select to undo.");
}

void FreeCellActivity::drawTable() {
  const freecell::Game& g = game();
  const int w = cardW(), h = cardH(), ty = topY();
  const bool showCursor = phase == Phase::Playing && !picking && !autoPlaying;
  Target t[12];
  const int nt = targetCount(t);
  Target cur;
  const bool hasCur = currentTarget(cur);
  auto marks = [&](const freecell::TargetKind kind, const int col) {
    for (int i = 0; i < nt; ++i) {
      if (t[i].kind == kind && (kind != ToTableau || t[i].col == col)) return true;
    }
    return false;
  };
  const int sourceSuit = picking ? freecell::suitOf(g.firstCard(source)) : -1;
  // Free cells (left four) and foundations (right four) in the top row.
  for (int i = 0; i < 4; ++i) {
    const int x = colX(i);
    if (g.cells[i] >= 0) {
      cards::Style st;
      st.inverted =
          (showCursor && cursor.kind == Cell && cursor.col == i) || (picking && source.kind == Cell && source.col == i);
      st.pip = false;
      cards::drawCard(renderer, toCard(g.cells[i]), x, ty, w, h, st);
    } else {
      cards::drawEmptySlot(renderer, x, ty, w, h);
      if (marks(ToCell, 0)) {
        // The first empty cell is the destination.
        bool first = true;
        for (int k = 0; k < i; ++k) first &= g.cells[k] >= 0;
        if (first) {
          if (hasCur && cur.kind == ToCell) {
            cards::drawCursorRing(renderer, x, ty, w, h);
          } else {
            cards::drawTargetMark(renderer, x, ty, w, h);
          }
        }
      }
    }
  }
  for (int f = 0; f < 4; ++f) {
    const int x = colX(4 + f);
    if (g.found[f]) {
      cards::Style st;
      st.pip = false;
      cards::drawCard(renderer, cards::lowCard(g.found[f], f), x, ty, w, h, st);
    } else {
      cards::drawEmptySlot(renderer, x, ty, w, h);
      cards::drawSuit(renderer, f, x + w / 2, ty + h / 2, 22, true);
    }
    if (marks(ToFoundation, 0) && f == sourceSuit) {
      if (hasCur && cur.kind == ToFoundation) {
        cards::drawCursorRing(renderer, x, ty, w, h);
      } else {
        cards::drawTargetMark(renderer, x, ty, w, h);
      }
    }
  }
  // Columns.
  for (int c = 0; c < freecell::COLS; ++c) {
    const int x = colX(c), n = g.tabN[c];
    const bool legal = marks(ToTableau, c);
    const bool current = hasCur && cur.kind == ToTableau && cur.col == c;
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
      const int y = cardY(i, n);
      const bool isTop = i == n - 1;
      cards::Style st;
      st.inverted = i == mark;
      st.pip = isTop;
      st.border = mark >= 0 && i > mark ? 4 : 2;
      st.lifted = picking && source.kind == Tableau && source.col == c && i >= source.index;
      cards::drawCard(renderer, toCard(g.tab[c][i]), x, y, w, h, st);
      if (isTop && legal && !current) cards::drawTargetMark(renderer, x, y, w, h);
      if (isTop && current) cards::drawCursorRing(renderer, x, y, w, h);
    }
  }
  const int sy = statusY();
  renderer.fillRect(0, sy, content().width, 2, true);
  char buf[40];
  snprintf(buf, sizeof buf, "Moves %d  |  free %d", g.moves, g.freeCells());
  text(UI_10_FONT_ID, 12, sy + 6, buf, true, true);
  textRight(UI_10_FONT_ID, content().width - 12, sy + 6, message);
}

void FreeCellActivity::drawMenuOverlay() {
  const int rowH = 40, n = menuCount();
  const bool stuck = phase == Phase::Stuck;
  const Rect in = panel(380, (stuck ? 110 : 70) + n * (rowH + 8), stuck ? "No moves left" : "Paused");
  int y = in.y;
  if (stuck) {
    textCentered(UI_10_FONT_ID, Rect{in.x, y, in.width, 20}, "Nothing can move. Undo or start over.");
    y += 40;
  }
  for (int i = 0; i < n; ++i)
    drawMenuRow(Rect{in.x, y + i * (rowH + 8), in.width, rowH}, menuItem(i), nullptr, i == menuRow);
}

void FreeCellActivity::drawOver() {
  const Rect in = panel(360, 170, "Solved!");
  char buf[48];
  snprintf(buf, sizeof buf, "Deal #%lu in %d moves", static_cast<unsigned long>(game().dealNumber), game().moves);
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 10, in.width, fontH()}, buf, true, true);
  snprintf(buf, sizeof buf, "Wins so far: %d", X3APPS.wins[X3AppsStore::FREECELL]);
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 14 + fontH(), in.width, fontH()}, buf);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 80, in.width, 20}, "Select: new game  |  Back: exit");
}
