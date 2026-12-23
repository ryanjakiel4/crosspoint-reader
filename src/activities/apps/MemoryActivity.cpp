#include "MemoryActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "Cards.h"
#include "X3AppsStore.h"
#include "fontIds.h"

using K = AppInput;

namespace {
const char* const SIZES[4] = {"4 x 3 (6 pairs)", "4 x 4 (8 pairs)", "4 x 5 (10 pairs)", "4 x 6 (12 pairs)"};
const int ROWS[4] = {3, 4, 5, 6};
const char* const MENU_ITEMS[] = {"Resume", "New game", "Exit to home"};
}  // namespace

void MemoryActivity::onEnter() {
  X3AppActivity::onEnter();
  if (phase != Phase::Playing) phase = Phase::Setup;
}

int MemoryActivity::cardH() const {
  const int avail = content().height - 80;
  const int h = avail / rows - 8;
  return h > 110 ? 110 : (h < 60 ? 60 : h);
}

const char* MemoryActivity::subtitle() const {
  if (phase == Phase::Setup) return "Find the pairs";
  if (twoPlayer) {
    snprintf(subtitleBuf, sizeof subtitleBuf, "Player 1: %d  |  Player 2: %d  |  %d left", scores[0], scores[1],
             count / 2 - pairsFound);
  } else {
    snprintf(subtitleBuf, sizeof subtitleBuf, "Turns %d  |  pairs %d of %d", turns, pairsFound, count / 2);
  }
  return subtitleBuf;
}

X3AppActivity::SoftKeys MemoryActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Change", "Change >", "Prev", "Next", "Start", "Exit"};
    case Phase::Playing:
      return {"Left", "Right", "Up", "Down", awaitingHide ? "Next" : "Flip", "Menu"};
    case Phase::Menu:
      return {"", "", "Prev", "Next", "Choose", "Resume"};
    default:
      return {"", "", "", "", "New game", "Exit"};
  }
}

bool MemoryActivity::isPair(const int a, const int b) const {
  const cards::Card x = cards::fromIndex(cards[a]), y = cards::fromIndex(cards[b]);
  return x.rank == y.rank && cards::isRed(x.suit) == cards::isRed(y.suit);
}

void MemoryActivity::newGame() {
  cols = 4;
  rows = ROWS[sizeIndex];
  count = cols * rows;
  // Pairs: a rank with its two same-colour suits.
  uint8_t ranks[13];
  for (int i = 0; i < 13; ++i) ranks[i] = i;
  for (int i = 12; i > 0; --i) {
    const int j = esp_random() % (i + 1);
    const uint8_t t = ranks[i];
    ranks[i] = ranks[j];
    ranks[j] = t;
  }
  int k = 0;
  for (int p = 0; p < count / 2; ++p) {
    const int rank = ranks[p % 13];
    const bool red = (p / 13 + p) % 2 == 0;
    const int s1 = red ? cards::Diamonds : cards::Clubs, s2 = red ? cards::Hearts : cards::Spades;
    cards[k++] = s1 * 13 + rank;
    cards[k++] = s2 * 13 + rank;
  }
  for (int i = count - 1; i > 0; --i) {
    const int j = esp_random() % (i + 1);
    const uint8_t t = cards[i];
    cards[i] = cards[j];
    cards[j] = t;
  }
  memset(matched, 0, sizeof matched);
  cursor = 0;
  faceUpCount = 0;
  awaitingHide = false;
  turns = pairsFound = 0;
  player = 0;
  scores[0] = scores[1] = 0;
  snprintf(message, sizeof message, "%s", twoPlayer ? "Player 1 starts" : "Find the pairs");
  phase = Phase::Playing;
  refreshWhole();
}

void MemoryActivity::flip() {
  if (awaitingHide) {
    hideMismatch();
    return;
  }
  if (matched[cursor]) return;
  for (int i = 0; i < faceUpCount; ++i) {
    if (faceUp[i] == cursor) return;
  }
  faceUp[faceUpCount++] = cursor;
  if (faceUpCount < 2) {
    snprintf(message, sizeof message, "Now the second card");
    return;
  }
  ++turns;
  if (isPair(faceUp[0], faceUp[1])) {
    matched[faceUp[0]] = matched[faceUp[1]] = true;
    faceUpCount = 0;
    ++pairsFound;
    if (twoPlayer) ++scores[player];
    snprintf(message, sizeof message, "%s", twoPlayer ? "A pair! Go again" : "A pair!");
    if (pairsFound == count / 2) {
      X3AppsStore& st = X3APPS;
      if (!twoPlayer && (st.memoryBestTurns == 0 || turns < st.memoryBestTurns) && sizeIndex == 1)
        st.memoryBestTurns = turns;
      st.saveToFile();
      phase = Phase::Over;
    }
  } else {
    awaitingHide = true;
    hideAt = millis() + 1500;
    snprintf(message, sizeof message, "No match");
  }
}

void MemoryActivity::hideMismatch() {
  if (!awaitingHide) return;
  awaitingHide = false;
  faceUpCount = 0;
  if (twoPlayer) {
    player = 1 - player;
    snprintf(message, sizeof message, "Player %d's turn", player + 1);
  } else {
    message[0] = 0;
  }
  refreshWhole();
}

// ---- Input ----

void MemoryActivity::handleInput() {
  switch (phase) {
    case Phase::Setup:
      pressSetup();
      break;
    case Phase::Playing:
      if (awaitingHide && static_cast<long>(millis() - hideAt) >= 0) {
        hideMismatch();
        return;
      }
      pressPlaying();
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

void MemoryActivity::pressSetup() {
  if (keys.repeat(K::B3)) {
    setupRow = (setupRow + 2) % 3;
  } else if (keys.repeat(K::B4)) {
    setupRow = (setupRow + 1) % 3;
  } else if (keys.pressed(K::B1) || keys.pressed(K::B2) || keys.pressed(K::S1)) {
    if (setupRow == 2) {
      newGame();
      return;
    }
    if (setupRow == 0) sizeIndex = (sizeIndex + (keys.pressed(K::B1) ? 3 : 1)) % 4;
    if (setupRow == 1) twoPlayer = !twoPlayer;
  } else if (keys.released(K::S2)) {
    finish();
    return;
  } else {
    return;
  }
  refreshWhole();
}

void MemoryActivity::pressPlaying() {
  const int c = cursor % cols, r = cursor / cols;
  if (keys.repeat(K::B1)) {
    cursor = r * cols + (c + cols - 1) % cols;
  } else if (keys.repeat(K::B2)) {
    cursor = r * cols + (c + 1) % cols;
  } else if (keys.repeat(K::B3)) {
    cursor = ((r + rows - 1) % rows) * cols + c;
  } else if (keys.repeat(K::B4)) {
    cursor = ((r + 1) % rows) * cols + c;
  } else if (keys.pressed(K::S1)) {
    flip();
  } else if (keys.released(K::S2)) {
    menuRow = 0;
    phase = Phase::Menu;
  } else {
    return;
  }
  refreshWhole();
}

void MemoryActivity::pressMenu() {
  if (keys.repeat(K::B4)) {
    menuRow = (menuRow + 1) % 3;
  } else if (keys.repeat(K::B3)) {
    menuRow = (menuRow + 2) % 3;
  } else if (keys.released(K::S2)) {
    phase = Phase::Playing;
  } else if (keys.pressed(K::S1)) {
    if (menuRow == 0) {
      phase = Phase::Playing;
    } else if (menuRow == 1) {
      phase = Phase::Setup;
    } else {
      finish();
      return;
    }
  } else {
    return;
  }
  refreshWhole();
}

// ---- Drawing ----

void MemoryActivity::draw() {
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

void MemoryActivity::drawSetup() {
  const Rect c = content();
  const int y0 = c.y + 16;
  cards::drawCardBack(renderer, 130, y0, 68, 96);
  cards::drawCard(renderer, cards::Card{12, cards::Hearts}, 206, y0 - 8, 68, 96);
  cards::drawCard(renderer, cards::Card{12, cards::Diamonds}, 282, y0, 68, 96);
  int y = y0 + 120;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, "Memory", true, true);
  y += 48;
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, fontH()}, "Turn two cards. Same rank and colour is a pair.");
  y += fontH() + 20;
  drawMenuRow(Rect{30, y, c.width - 60, 44}, "Board", SIZES[sizeIndex], setupRow == 0);
  drawMenuRow(Rect{30, y + 56, c.width - 60, 44}, "Players", twoPlayer ? "Two (pass and play)" : "One", setupRow == 1);
  drawMenuRow(Rect{30, y + 112, c.width - 60, 44}, "Start game", nullptr, setupRow == 2);
  y += 180;
  char buf[48];
  const X3AppsStore& st = X3APPS;
  if (st.memoryBestTurns) {
    snprintf(buf, sizeof buf, "Best 4 x 4 game: %d turns", st.memoryBestTurns);
    textCentered(UI_10_FONT_ID, Rect{0, y, c.width, 20}, buf);
  }
  textCentered(UI_10_FONT_ID, Rect{0, y + 24, c.width, 20},
               "Side keys and Left/Right move, Select flips. A mismatch turns back after a moment.");
}

void MemoryActivity::drawGame() {
  const int w = cardW(), h = cardH();
  const int x0 = gridX(), y0 = gridY();
  for (int i = 0; i < count; ++i) {
    const int x = x0 + (i % cols) * (w + 8), y = y0 + (i / cols) * (h + 8);
    bool up = matched[i];
    for (int k = 0; k < faceUpCount; ++k) up |= faceUp[k] == i;
    if (matched[i]) {
      cards::Style st;
      st.dimmed = true;
      st.pip = true;
      cards::drawCard(renderer, cards::fromIndex(cards[i]), x, y, w, h, st);
    } else if (up) {
      cards::Style st;
      st.highlighted = true;
      cards::drawCard(renderer, cards::fromIndex(cards[i]), x, y, w, h, st);
    } else {
      cards::drawCardBack(renderer, x, y, w, h);
    }
    if (i == cursor && phase == Phase::Playing) cards::drawCursorRing(renderer, x, y, w, h);
  }
  text(UI_12_FONT_ID, 24, content().y + 8, message, true, true);
}

void MemoryActivity::drawMenu() {
  const int rowH = 40;
  const Rect in = panel(360, 70 + 3 * (rowH + 8), "Paused");
  for (int i = 0; i < 3; ++i)
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, MENU_ITEMS[i], nullptr, i == menuRow);
}

void MemoryActivity::drawOver() {
  const Rect in = panel(360, 150, "All pairs found!");
  char buf[48];
  if (twoPlayer) {
    snprintf(buf, sizeof buf, scores[0] == scores[1] ? "A tie, %d each" : "Player %d wins, %d to %d",
             scores[0] > scores[1] ? 1 : 2, scores[0] > scores[1] ? scores[0] : scores[1],
             scores[0] > scores[1] ? scores[1] : scores[0]);
  } else {
    snprintf(buf, sizeof buf, "%d turns for %d pairs", turns, count / 2);
  }
  textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 10, in.width, fontH()}, buf, true, true);
  textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 70, in.width, 20}, "Select: new game  |  Back: exit");
}
