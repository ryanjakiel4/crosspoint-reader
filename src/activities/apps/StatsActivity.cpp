#include "StatsActivity.h"

#include <cstdio>

#include "X3AppsStore.h"
#include "fontIds.h"

using K = AppInput;

void StatsActivity::onEnter() {
  X3AppActivity::onEnter();
  page = 0;
  confirmReset = false;
}

X3AppActivity::SoftKeys StatsActivity::softKeys() const {
  if (confirmReset) return {"", "", "", "", "Reset", "Cancel"};
  return {"< Page", "Page >", "", "Reset all", "", "Exit"};
}

void StatsActivity::handleInput() {
  if (confirmReset) {
    if (keys.pressed(K::S1)) {
      resetAll();
      confirmReset = false;
      refreshWhole();
    } else if (keys.released(K::S2)) {
      confirmReset = false;
      refreshWhole();
    }
    return;
  }
  if (keys.pressed(K::B1)) {
    page = (page + 2) % 3;
  } else if (keys.pressed(K::B2)) {
    page = (page + 1) % 3;
  } else if (keys.pressed(K::B4)) {
    confirmReset = true;
  } else if (keys.released(K::S2)) {
    finish();
    return;
  } else {
    return;
  }
  refreshWhole();
}

void StatsActivity::resetAll() {
  X3AppsStore& st = X3APPS;
  for (int i = 0; i < X3AppsStore::GAME_COUNT; ++i) st.wins[i] = st.losses[i] = 0;
  st.klondikeWins = st.spiderWins = 0;
  st.best2048 = 0;
  st.minesBest[0] = st.minesBest[1] = st.minesBest[2] = 0;
  st.fourRowWins = st.fourRowLosses = 0;
  st.memoryBestTurns = 0;
  for (int i = 0; i < 12; ++i) st.mathBest[i] = 0;
  st.learnStickers = 0;
  st.triviaBest = 0;
  for (int i = 0; i < 6; ++i) st.triviaRight[i] = st.triviaAttempts[i] = 0;
  st.saveToFile();
}

int StatsActivity::rowAt(int& y, const char* name, const char* value, const bool strong) {
  text(UI_12_FONT_ID, 28, y, name, true, strong);
  textRight(UI_12_FONT_ID, content().width - 28, y, value, true, strong);
  y += 30;
  return y;
}

void StatsActivity::draw() {
  const Rect c = content();
  const X3AppsStore& st = X3APPS;
  int y = c.y + 12;
  char v[48];
  auto wl = [&](const char* name, const X3AppsStore::GameId id) {
    const int w = st.wins[id], l = st.losses[id];
    snprintf(v, sizeof v, "%d - %d%s", w, l, w + l ? "" : "   (not played)");
    rowAt(y, name, v);
  };
  if (page == 0) {
    text(UI_10_FONT_ID, 28, y, "WINS - LOSSES", true, true);
    y += 28;
    wl("Chess", X3AppsStore::CHESS);
    wl("Checkers", X3AppsStore::CHECKERS);
    snprintf(v, sizeof v, "%d - %d", st.fourRowWins, st.fourRowLosses);
    rowAt(y, "Four Row", v);
    wl("Hearts", X3AppsStore::HEARTS);
    wl("Spades", X3AppsStore::SPADES);
    wl("Wizard", X3AppsStore::WIZARD);
    wl("Bridge", X3AppsStore::BRIDGE);
    wl("Shortest Route", X3AppsStore::ROUTE);
    wl("Outbid", X3AppsStore::OUTBID);
    wl("Enclosure", X3AppsStore::ENCLOSURE);
    wl("The Odds", X3AppsStore::ODDS);
  } else if (page == 1) {
    text(UI_10_FONT_ID, 28, y, "SOLVED AND BESTS", true, true);
    y += 28;
    snprintf(v, sizeof v, "%d solved", st.klondikeWins);
    rowAt(y, "Klondike", v);
    snprintf(v, sizeof v, "%d solved", st.spiderWins);
    rowAt(y, "Spider", v);
    snprintf(v, sizeof v, "%d solved", st.wins[X3AppsStore::FREECELL]);
    rowAt(y, "FreeCell", v);
    snprintf(v, sizeof v, "%lu", static_cast<unsigned long>(st.best2048));
    rowAt(y, "2048 best", v);
    for (int d = 0; d < 3; ++d) {
      static const char* const N[3] = {"Mines easy best", "Mines medium best", "Mines hard best"};
      if (st.minesBest[d]) {
        snprintf(v, sizeof v, "%d:%02d", st.minesBest[d] / 60, st.minesBest[d] % 60);
      } else {
        snprintf(v, sizeof v, "-");
      }
      rowAt(y, N[d], v);
    }
    snprintf(v, sizeof v, st.memoryBestTurns ? "%d turns (4 x 4)" : "-", st.memoryBestTurns);
    rowAt(y, "Memory best", v);
    snprintf(v, sizeof v, "%d verses", st.wins[X3AppsStore::MEMORIZE]);
    rowAt(y, "Memorize completed", v);
  } else {
    text(UI_10_FONT_ID, 28, y, "LEARNING", true, true);
    y += 28;
    int right = 0, attempts = 0;
    for (int s = 0; s < 6; ++s) {
      right += st.triviaRight[s];
      attempts += st.triviaAttempts[s];
    }
    snprintf(v, sizeof v, "%d of %d (%d%%)", right, attempts, attempts ? right * 100 / attempts : 0);
    rowAt(y, "Bible Trivia answers", v);
    snprintf(v, sizeof v, "%d of 10", st.triviaBest);
    rowAt(y, "Trivia best round", v);
    static const char* const MODES[12] = {"Adding",       "Taking away",       "Times",           "Sharing",
                                          "Mixed",        "Missing number",    "Number bonds",    "Doubles & halves",
                                          "Times tables", "Bigger or smaller", "What comes next", "All sorts"};
    for (int m = 0; m < 12; ++m) {
      if (!st.mathBest[m]) continue;
      snprintf(v, sizeof v, "%d of 10", st.mathBest[m]);
      rowAt(y, MODES[m], v);
    }
    snprintf(v, sizeof v, "%d", st.learnStickers);
    rowAt(y, "Learn stickers", v);
    int misses = 0;
    for (int i = 0; i < 26; ++i) misses += st.letterMisses[i] > 0;
    snprintf(v, sizeof v, "%d", misses);
    rowAt(y, "Letters still tricky", v);
    int learned = 0;
    for (int i = 0; i < 46; ++i) learned += st.wordBox[i] >= 3;
    snprintf(v, sizeof v, "%d of 46", learned);
    rowAt(y, "Words learned", v);
  }
  char buf[24];
  snprintf(buf, sizeof buf, "Page %d of 3", page + 1);
  textCentered(UI_10_FONT_ID, Rect{0, c.y + c.height - 28, c.width, 20}, buf);
  if (confirmReset) {
    const Rect in = panel(380, 120, "Reset every stat?");
    textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 10, in.width, 20}, "Select resets, Back keeps them.");
  }
}
