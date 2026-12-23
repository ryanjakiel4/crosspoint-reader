#include "SpiderActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "Cards.h"
#include "SolitaireDeals.h"
#include "X3AppsStore.h"
#include "fontIds.h"

using K = AppInput;

namespace {
constexpr int UNDO_DEPTH = 24;
const char* const MENU_PLAY[] = {"Resume", "Undo", "New deal", "Restart deal", "Rules", "Exit to home"};
const char* const MENU_STUCK[] = {"Undo", "Restart deal", "New deal", "Keep playing"};

cards::Card toCard(const int c) { return cards::lowCard(spider::lowOf(c), spider::suitOf(c)); }
}  // namespace

const char* SpiderActivity::suitLabel(const int n) { return n == 1 ? "1 suit" : (n == 2 ? "2 suits" : "4 suits"); }

const char* SpiderActivity::menuItem(const int i) const { return phase == Phase::Stuck ? MENU_STUCK[i] : MENU_PLAY[i]; }

void SpiderActivity::onEnter() {
  X3AppActivity::onEnter();
  session.reset(new spider::Session(UNDO_DEPTH));
  X3AppsStore& st = X3APPS;
  suitSetting = st.spiderSuits == 4 ? 4 : (st.spiderSuits == 2 ? 2 : 1);
  winningOnly = st.spiderWinning;
  spider::Game* saved = new (std::nothrow) spider::Game;
  if (saved && !st.spiderSave.empty() && spider::Game::parse(st.spiderSave.c_str(), *saved) && !saved->isWon()) {
    session->reset(*saved);
    session->movesMade = saved->moves;
    suitSetting = saved->suitCount;
    phase = Phase::Playing;
    settleCursor();
    snprintf(message, sizeof message, "Welcome back");
  } else {
    phase = Phase::Setup;
    setupRow = 2;
  }
  delete saved;
}

void SpiderActivity::onExit() {
  if (phase == Phase::Playing || phase == Phase::Menu || phase == Phase::Stuck) save();
  X3AppActivity::onExit();
}

void SpiderActivity::save() {
  if (!session) return;
  X3AppsStore& st = X3APPS;
  if (game().isWon() || session->movesMade == 0) {
    st.spiderSave.clear();
  } else {
    char* buf = new (std::nothrow) char[320];
    if (buf) {
      game().serialize(buf, 320);
      st.spiderSave = buf;
      delete[] buf;
    }
  }
  st.spiderSuits = suitSetting;
  st.spiderWinning = winningOnly;
  st.saveToFile();
}

const char* SpiderActivity::subtitle() const {
  if (phase == Phase::Setup || !session) return "Two decks, ten columns";
  snprintf(subtitleBuf, sizeof subtitleBuf, "Deal %lu  |  %s  |  %d left  |  score %d",
           static_cast<unsigned long>(game().dealNumber), suitLabel(game().suitCount), game().dealsLeft(),
           game().score);
  return subtitleBuf;
}

X3AppActivity::SoftKeys SpiderActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Change", "Change >", "Prev", "Next", "Deal", inProgress() ? "Back" : "Exit"};
    case Phase::Menu:
    case Phase::Stuck:
      return {"", "", "Prev", "Next", "Choose", phase == Phase::Stuck ? "Play on" : "Resume"};
    case Phase::Over:
      return {"", "", "", "", "New game", "Exit"};
    default:
      if (picking) return {"< Prev", "Next >", "Hint", "", "Place", "Cancel"};
      return {"< Prev", "Next >", "Hint", "Deal", cursor.stock ? "Deal" : "Pick up", "Menu"};
  }
}

// ---- Derived ----

int SpiderActivity::stops(Spot* out, const int cap) const {
  const spider::Game& g = game();
  int n = 0;
  if (g.stockN && n < cap) out[n++] = Spot{true, 0, 0};
  uint8_t t[spider::COLS];
  for (int c = 0; c < spider::COLS; ++c) {
    if (g.tabN[c] == 0) continue;
    for (int i = g.runStart(c); i < g.tabN[c] && n < cap; ++i) {
      if (g.targets(c, i, t, spider::COLS)) out[n++] = Spot{false, static_cast<uint8_t>(c), static_cast<uint8_t>(i)};
    }
  }
  return n;
}

int SpiderActivity::targets(uint8_t* out) const {
  if (!picking) return 0;
  return game().targets(source.col, source.index, out, spider::COLS);
}

bool SpiderActivity::currentTarget(int& out) const {
  uint8_t t[spider::COLS];
  const int n = targets(t);
  if (n == 0) return false;
  out = t[((targetIndex % n) + n) % n];
  return true;
}

// ---- Input ----

void SpiderActivity::handleInput() {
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
        setupRow = 2;
        phase = Phase::Setup;
        refreshWhole();
      } else if (keys.released(K::S2)) {
        finish();
      }
      break;
    case Phase::Playing:
      pressPlaying();
      break;
  }
}

void SpiderActivity::pressSetup() {
  if (keys.repeat(K::B3)) {
    setupRow = (setupRow + 2) % 3;
  } else if (keys.repeat(K::B4)) {
    setupRow = (setupRow + 1) % 3;
  } else if (keys.pressed(K::B1) || keys.pressed(K::B2) || keys.pressed(K::S1)) {
    if (setupRow == 2) {
      newGame();
      return;
    }
    if (setupRow == 0) {
      const bool fwd = keys.pressed(K::B2) || keys.pressed(K::S1);
      suitSetting = fwd ? (suitSetting == 1 ? 2 : (suitSetting == 2 ? 4 : 1))
                        : (suitSetting == 1 ? 4 : (suitSetting == 4 ? 2 : 1));
    } else {
      winningOnly = !winningOnly;
    }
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

void SpiderActivity::pressMenu() {
  const bool stuck = phase == Phase::Stuck;
  const int n = menuCount();
  if (keys.repeat(K::B4)) {
    menuRow = (menuRow + 1) % n;
  } else if (keys.repeat(K::B3)) {
    menuRow = (menuRow + n - 1) % n;
  } else if (keys.released(K::S2)) {
    phase = Phase::Playing;
  } else if (keys.pressed(K::S1)) {
    const char* item = menuItem(menuRow);
    if (!strcmp(item, "Resume") || !strcmp(item, "Keep playing")) {
      phase = Phase::Playing;
    } else if (!strcmp(item, "Undo")) {
      phase = Phase::Playing;
      undo();
      if (stuck) snprintf(message, sizeof message, "Undone: try another way");
      return;
    } else if (!strcmp(item, "New deal")) {
      setupRow = 2;
      phase = Phase::Setup;
    } else if (!strcmp(item, "Restart deal")) {
      session->restart();
      clearPick();
      phase = Phase::Playing;
      cursor = Spot{true, 0, 0};
      settleCursor();
      snprintf(message, sizeof message, "Deal restarted");
      save();
    } else if (!strcmp(item, "Rules")) {
      snprintf(message, sizeof message, "Build K to A in one suit; it leaves the table");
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

void SpiderActivity::pressPlaying() {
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
    hasHint = false;
    if (picking) {
      uint8_t t[spider::COLS];
      const int n = targets(t);
      if (n) targetIndex = (targetIndex + step + n) % n;
    } else {
      Spot s[48];
      const int n = stops(s, 48);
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
    showHint();
    return;
  }
  if (keys.pressed(K::B4)) {
    if (!picking) dealRow();
    return;
  }
  if (keys.released(K::S2)) {
    if (picking) {
      clearPick();
      message[0] = 0;
    } else {
      hasHint = false;
      menuRow = 0;
      phase = Phase::Menu;
    }
    refreshWhole();
  }
}

void SpiderActivity::pickOrPlace() {
  int t;
  if (picking && currentTarget(t)) {
    commit(spider::Move{source.col, source.index, static_cast<uint8_t>(t)});
    return;
  }
  if (!picking) {
    if (cursor.stock) {
      dealRow();
      return;
    }
    uint8_t ts[spider::COLS];
    const int n = game().targets(cursor.col, cursor.index, ts, spider::COLS);
    if (n) {
      picking = true;
      source = cursor;
      targetIndex = 0;
      if (hasHint && hintMove.col == cursor.col && hintMove.index == cursor.index) {
        for (int i = 0; i < n; ++i) {
          if (ts[i] == hintMove.to) targetIndex = i;
        }
      }
      hasHint = false;
      snprintf(message, sizeof message, "Choose where it goes");
    }
  }
  refreshWhole();
}

void SpiderActivity::dealRow() {
  hasHint = false;
  if (game().stockN == 0) {
    snprintf(message, sizeof message, "The stock is empty");
  } else if (game().hasEmptyColumn()) {
    snprintf(message, sizeof message, "Fill every column first");
  } else {
    session->deal();
    const int left = game().dealsLeft();
    if (left == 0) {
      snprintf(message, sizeof message, "Last row dealt");
    } else {
      snprintf(message, sizeof message, "%d deal%s left", left, left == 1 ? "" : "s");
    }
    afterChange();
    return;
  }
  refreshWhole();
}

void SpiderActivity::commit(const spider::Move& m) {
  const int runs = game().completedN;
  if (!session->perform(m)) {
    snprintf(message, sizeof message, "Can't go there");
    refreshWhole();
    return;
  }
  clearPick();
  if (game().completedN > runs) {
    snprintf(message, sizeof message, "Run complete!");
  } else {
    message[0] = 0;
  }
  afterChange();
}

void SpiderActivity::clearPick() {
  picking = false;
  hasHint = false;
  targetIndex = 0;
}

void SpiderActivity::showHint() {
  picking = false;
  spider::Move m;
  const int kind = game().hint(m);
  if (kind == 1 && session->seenAfter(m)) {
    snprintf(message, sizeof message, "Hint: that move was already tried");
    hasHint = false;
  } else if (kind == 1) {
    cursor = Spot{false, m.col, m.index};
    hintMove = m;
    hasHint = true;
    char a[4], b[4];
    cards::shortName(toCard(game().tab[m.col][m.index]), a);
    if (game().tabN[m.to]) {
      cards::shortName(toCard(game().tab[m.to][game().tabN[m.to] - 1]), b);
      snprintf(message, sizeof message, "Hint: %s onto %s", a, b);
    } else {
      snprintf(message, sizeof message, "Hint: %s to the empty column", a);
    }
  } else if (kind == 2) {
    cursor = Spot{true, 0, 0};
    hasHint = false;
    snprintf(message, sizeof message, "Hint: deal a new row");
  } else {
    hasHint = false;
    snprintf(message, sizeof message, game().stockN ? "Fill every column, then deal" : "No useful moves: try Undo");
  }
  refreshWhole();
}

void SpiderActivity::undo() {
  clearPick();
  if (session->undo()) {
    snprintf(message, sizeof message, "Undone (%d left)", session->undoCount());
    settleCursor();
  } else {
    snprintf(message, sizeof message, "Nothing to undo");
  }
  refreshWhole();
}

void SpiderActivity::newGame() {
  uint32_t number;
  if (winningOnly) {
    const uint32_t* list = suitSetting == 4 ? SPIDER_4SUIT : (suitSetting == 2 ? SPIDER_2SUIT : SPIDER_1SUIT);
    const int n = suitSetting == 4 ? SPIDER_4SUIT_COUNT : (suitSetting == 2 ? SPIDER_2SUIT_COUNT : SPIDER_1SUIT_COUNT);
    number = n > 0 ? list[esp_random() % n] : (esp_random() % 999999 + 1);
  } else {
    number = esp_random() % 999999 + 1;
  }
  spider::Game* g = new (std::nothrow) spider::Game;
  if (!g) return;
  spider::Game::deal(number, suitSetting, *g);
  session->reset(*g);
  delete g;
  clearPick();
  cursor = Spot{true, 0, 0};
  settleCursor();
  snprintf(message, sizeof message, "%s  |  %s", suitLabel(suitSetting), winningOnly ? "winnable deal" : "good luck");
  phase = Phase::Playing;
  save();
  refreshWhole();
}

void SpiderActivity::afterChange() {
  settleCursor();
  if (game().isWon()) {
    finishGame();
    return;
  }
  if (game().stockN == 0) {
    spider::Move m;
    if (game().hint(m) == 0) {
      menuRow = 0;
      phase = Phase::Stuck;
    }
  }
  refreshWhole();
}

void SpiderActivity::finishGame() {
  clearPick();
  phase = Phase::Over;
  ++X3APPS.spiderWins;
  save();
  refreshWhole();
}

void SpiderActivity::settleCursor() {
  Spot s[48];
  const int n = stops(s, 48);
  if (n == 0) {
    cursor = Spot{true, 0, 0};
    return;
  }
  for (int i = 0; i < n; ++i) {
    if (s[i] == cursor) return;
  }
  if (!cursor.stock) {
    for (int i = 0; i < n; ++i) {
      if (!s[i].stock && s[i].col == cursor.col) {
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

// ---- Layout ----

void SpiderActivity::steps(const int hidden, const int count, int& down, int& up) const {
  const int avail = tabBottom() - tabY() - cardH();
  const int ups = count - hidden - 1 > 0 ? count - hidden - 1 : 0;
  const int downs = hidden < count - 1 ? hidden : (count - 1 > 0 ? count - 1 : 0);
  down = 10;
  up = 26;
  if (downs * down + ups * up > avail && downs > 0) {
    down = (avail - ups * up) / downs;
    if (down < 4) down = 4;
  }
  if (downs * down + ups * up > avail && ups > 0) {
    up = (avail - downs * down) / ups;
    if (up < 6) up = 6;
  }
}

int SpiderActivity::cardY(const int i, const int hidden, const int count) const {
  int down, up;
  steps(hidden, count, down, up);
  const int downs = i < hidden ? i : hidden, ups = i - hidden > 0 ? i - hidden : 0;
  return tabY() + downs * down + ups * up;
}

// ---- Drawing ----

void SpiderActivity::draw() {
  if (phase == Phase::Setup) {
    drawSetup();
    return;
  }
  drawTable();
  if (phase == Phase::Menu || phase == Phase::Stuck) drawMenuOverlay();
  if (phase == Phase::Over) drawOver();
}

void SpiderActivity::drawSetup() {
  const Rect c = content();
  const int y0 = c.y + 16;
  for (int i = 0; i < 4; ++i) {
    cards::drawCard(renderer, cards::lowCard(13 - i, i < 2 ? cards::Spades : cards::Hearts), 146 + i * 44, y0 + i * 8,
                    68, 96);
  }
  int y = y0 + 130;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, 480, 40}, "Spider", true, true);
  y += 48;
  textCentered(UI_12_FONT_ID, Rect{0, y, 480, lineHeight(UI_12_FONT_ID)}, "Two decks, ten columns. Build King to Ace");
  y += lineHeight(UI_12_FONT_ID) + 2;
  textCentered(UI_12_FONT_ID, Rect{0, y, 480, lineHeight(UI_12_FONT_ID)}, "in one suit and the run leaves the table.");
  y += lineHeight(UI_12_FONT_ID) + 20;
  drawMenuRow(Rect{30, y, 420, 44}, "Suits", suitLabel(suitSetting), setupRow == 0);
  drawMenuRow(Rect{30, y + 56, 420, 44}, "Winning deals only", winningOnly ? "On" : "Off", setupRow == 1);
  drawMenuRow(Rect{30, y + 112, 420, 44}, "Deal new game", nullptr, setupRow == 2);
  y += 180;
  const char* note = suitSetting == 1 ? "1 suit: every card is a spade. Relaxed."
                                      : (suitSetting == 2 ? "2 suits: spades and hearts. A real challenge."
                                                          : "4 suits: the full game. Hard.");
  textCentered(UI_10_FONT_ID, Rect{0, y, 480, 20}, note);
  char buf[64];
  if (winningOnly) {
    const int n = suitSetting == 4 ? SPIDER_4SUIT_COUNT : (suitSetting == 2 ? SPIDER_2SUIT_COUNT : SPIDER_1SUIT_COUNT);
    snprintf(buf, sizeof buf, "Every deal can be won (%d solved deals for %s).", n, suitLabel(suitSetting));
  } else {
    snprintf(buf, sizeof buf, "Random deals: some cannot be won.");
  }
  textCentered(UI_10_FONT_ID, Rect{0, y + 24, 480, 20}, buf);
  textCentered(UI_10_FONT_ID, Rect{0, y + 50, 480, 20},
               "Side keys move between runs that can move, Select picks up and places,");
  textCentered(UI_10_FONT_ID, Rect{0, y + 70, 480, 20}, "Left hints, Right deals a row, hold Select to undo.");
}

void SpiderActivity::drawTable() {
  const spider::Game& g = game();
  const int w = cardW(), h = cardH();
  const bool showCursor = phase == Phase::Playing && !picking;
  uint8_t t[spider::COLS];
  const int nt = targets(t);
  int cur = -1;
  const bool hasCur = currentTarget(cur);
  auto legalCol = [&](const int c) {
    for (int i = 0; i < nt; ++i) {
      if (t[i] == c) return true;
    }
    return hasHint && hintMove.to == c;
  };

  // Stock: one mini back per deal left.
  const int miniW = 32, miniH = 46, ty = topY();
  const int deals = g.dealsLeft();
  if (deals == 0) {
    cards::drawEmptySlot(renderer, 6, ty, miniW, miniH);
  } else {
    for (int i = 0; i < deals; ++i) cards::drawCardBack(renderer, 6 + i * 6, ty, miniW, miniH);
  }
  if (showCursor && cursor.stock)
    cards::drawCursorRing(renderer, 6 + (deals > 0 ? deals - 1 : 0) * 6, ty, miniW, miniH);

  // Info block.
  char buf[40];
  snprintf(buf, sizeof buf, "Moves %d", g.moves);
  text(UI_10_FONT_ID, 80, ty + 2, buf, true, true);
  snprintf(buf, sizeof buf, "%d left", deals);
  text(UI_10_FONT_ID, 80, ty + 24, buf);

  // Completed runs.
  for (int k = 0; k < 8; ++k) {
    const int x = 200 + k * 34;
    if (k < g.completedN) {
      cards::Style st;
      cards::drawCard(renderer, cards::lowCard(13, g.completed[k]), x, ty, miniW, miniH, st);
    } else {
      cards::drawEmptySlot(renderer, x, ty, miniW, miniH);
    }
  }

  // Columns.
  for (int c = 0; c < spider::COLS; ++c) {
    const int x = colX(c), n = g.tabN[c], hidden = g.hidden[c];
    const bool legal = legalCol(c);
    const bool current = hasCur && cur == c;
    if (n == 0) {
      cards::drawEmptySlot(renderer, x, tabY(), w, h);
      if (legal && !current) cards::drawTargetMark(renderer, x, tabY(), w, h);
      if (current) cards::drawCursorRing(renderer, x, tabY(), w, h);
      continue;
    }
    int mark = -1;
    if (showCursor && !cursor.stock && cursor.col == c) mark = cursor.index;
    if (picking && source.col == c) mark = source.index;
    for (int i = 0; i < n; ++i) {
      const int y = cardY(i, hidden, n);
      const bool isTop = i == n - 1;
      if (i < hidden) {
        cards::drawCardBack(renderer, x, y, w, h);
      } else {
        cards::Style st;
        st.inverted = i == mark;
        st.pip = isTop;
        st.border = mark >= 0 && i > mark ? 4 : 2;
        st.lifted = picking && source.col == c && i >= source.index;
        cards::drawCard(renderer, toCard(g.tab[c][i]), x, y, w, h, st);
      }
      if (isTop && legal && !current) cards::drawTargetMark(renderer, x, y, w, h);
      if (isTop && current) cards::drawCursorRing(renderer, x, y, w, h);
    }
  }

  // Status line.
  const int sy = statusY();
  renderer.fillRect(0, sy, 480, 2, true);
  snprintf(buf, sizeof buf, "Score %d", g.score);
  text(UI_10_FONT_ID, 12, sy + 6, buf, true, true);
  textRight(UI_10_FONT_ID, 468, sy + 6, message);
}

void SpiderActivity::drawMenuOverlay() {
  const int rowH = 40, n = menuCount();
  const bool stuck = phase == Phase::Stuck;
  const Rect in = panel(400, (stuck ? 110 : 70) + n * (rowH + 8), stuck ? "No useful moves" : "Paused");
  int y = in.y;
  if (stuck) {
    textCentered(UI_10_FONT_ID, Rect{in.x, y, in.width, 20}, "The stock is empty and nothing left helps.");
    y += 40;
  }
  for (int i = 0; i < n; ++i)
    drawMenuRow(Rect{in.x, y + i * (rowH + 8), in.width, rowH}, menuItem(i), nullptr, i == menuRow);
}

void SpiderActivity::drawOver() {
  const Rect in = panel(380, 190, "Solved!");
  char buf[48];
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 6, in.width, lineHeight(UI_12_FONT_ID)}, "All eight runs built", true,
               true);
  snprintf(buf, sizeof buf, "%d moves  |  score %d  |  %s", game().moves, game().score, suitLabel(game().suitCount));
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 10 + lineHeight(UI_12_FONT_ID), in.width, lineHeight(UI_12_FONT_ID)},
               buf);
  snprintf(buf, sizeof buf, "Wins so far: %d", X3APPS.spiderWins);
  textCentered(UI_12_FONT_ID,
               Rect{in.x, in.y + 14 + 2 * lineHeight(UI_12_FONT_ID), in.width, lineHeight(UI_12_FONT_ID)}, buf);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 100, in.width, 20}, "Select: new game  |  Back: exit");
}
