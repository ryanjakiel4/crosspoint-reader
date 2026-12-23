#include "LettersActivity.h"

#include <Arduino.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "X3AppsStore.h"
#include "fontIds.h"

using K = AppInput;

namespace {
struct Entry {
  const char* word;
  const char* sound;
  const char* hint;
  bool endsWith;
};
const Entry ALPHA[26] = {
    {"ant", "a as in ant", "short a", false},
    {"bike", "b as in bike", "buh", false},
    {"cat", "c as in cat", "kuh", false},
    {"dog", "d as in dog", "duh", false},
    {"envelope", "e as in envelope", "short e", false},
    {"fish", "f as in fish", "fff", false},
    {"gift", "g as in gift", "guh", false},
    {"house", "h as in house", "huh", false},
    {"insect", "i as in insect", "short i", false},
    {"jet", "j as in jet", "juh", false},
    {"key", "k as in key", "kuh", false},
    {"leaf", "l as in leaf", "lll", false},
    {"moon", "m as in moon", "mmm", false},
    {"nose", "n as in nose", "nnn", false},
    {"octagon", "o as in octagon", "short o", false},
    {"pencil", "p as in pencil", "puh", false},
    {"queen", "q as in queen", "kw", false},
    {"rabbit", "r as in rabbit", "rrr", false},
    {"star", "s as in star", "sss", false},
    {"tree", "t as in tree", "tuh", false},
    {"umbrella", "u as in umbrella", "short u", false},
    {"volleyball", "v as in volleyball", "vvv", false},
    {"waves", "w as in waves", "wuh", false},
    {"box", "x at the end of box", "ks", true},
    {"yes", "y as in yes", "yuh", false},
    {"zero", "z as in zero", "zzz", false},
};
const char* const SETS[5] = {"A - F", "A - L", "M - Z", "All letters", "Tricky ones"};
const char* const HOME_ITEMS[4] = {"Browse the alphabet", "Letter quiz", "Memory match", "Exit to home"};
const char* const KINDS[3] = {"Which letter starts this word?", "Which letter makes this sound?",
                              "Which is the small letter?"};
}  // namespace

void LettersActivity::onEnter() {
  X3AppActivity::onEnter();
  screen = Screen::Home;
  letter = letterOfTheDay();
}

int LettersActivity::letterOfTheDay() const {
  const time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  return (t.tm_yday + 1 + (t.tm_year + 1900) * 7) % 26;
}

const char* LettersActivity::subtitle() const {
  static char buf[48];
  switch (screen) {
    case Screen::Browse:
      snprintf(buf, sizeof buf, "%c %c  |  %s", 'A' + letter, 'a' + letter,
               letter == letterOfTheDay() ? "letter of the day" : "browse");
      return buf;
    case Screen::Quiz:
    case Screen::QuizFeedback:
      snprintf(buf, sizeof buf, "Quiz: %s  |  %d of %d first try", SETS[letterSet], firstTryRight, asked);
      return buf;
    case Screen::Memory:
    case Screen::MemoryDone:
      snprintf(buf, sizeof buf, "Memory: %d turns", memTurns);
      return buf;
    default:
      return "Sounds, words and a quiz";
  }
}

X3AppActivity::SoftKeys LettersActivity::softKeys() const {
  switch (screen) {
    case Screen::Home:
      return {"< Set", "Set >", "Up", "Down", "Choose", "Exit"};
    case Screen::Browse:
      return {"< Prev", "Next >", "Today", "", "Quiz this", "Back"};
    case Screen::Quiz:
      return {"Pick 1", "Pick 2", "Pick 3", "", "", "Back"};
    case Screen::QuizFeedback:
      return {"", "", "", "", "Next", "Back"};
    case Screen::Memory:
      return {"Left", "Right", "Up", "Down", memAwaiting ? "Next" : "Flip", "Back"};
    default:
      return {"", "", "", "", "Again", "Back"};
  }
}

int LettersActivity::poolCount() const {
  switch (letterSet) {
    case 0:
      return 6;
    case 1:
      return 12;
    case 2:
      return 14;
    case 3:
      return 26;
    default: {
      int n = 0;
      for (int i = 0; i < 26; ++i) n += X3APPS.letterMisses[i] > 0;
      return n < 3 ? 3 : n;
    }
  }
}

int LettersActivity::poolAt(const int i) const {
  switch (letterSet) {
    case 0:
    case 1:
    case 3:
      return i;
    case 2:
      return 12 + i;
    default: {
      // Most-missed first, then A onwards to make at least three.
      int order[26], n = 0;
      for (int k = 0; k < 26; ++k) {
        if (X3APPS.letterMisses[k] > 0) order[n++] = k;
      }
      for (int a = 1; a < n; ++a) {
        const int v = order[a];
        int j = a - 1;
        while (j >= 0 && X3APPS.letterMisses[order[j]] < X3APPS.letterMisses[v]) {
          order[j + 1] = order[j];
          --j;
        }
        order[j + 1] = v;
      }
      for (int k = 0; n < 3 && k < 26; ++k) {
        bool present = false;
        for (int a = 0; a < n; ++a) present |= order[a] == k;
        if (!present) order[n++] = k;
      }
      return i < n ? order[i] : 0;
    }
  }
}

void LettersActivity::newQuestion() {
  const X3AppsStore& st = X3APPS;
  const int n = poolCount();
  // Weighted pick: missed letters come up more.
  int total = 0;
  for (int i = 0; i < n; ++i) {
    const int l = poolAt(i);
    if (l == lastTarget && n > 1) continue;
    total += 1 + 3 * (st.letterMisses[l] < 5 ? st.letterMisses[l] : 5);
  }
  int r = esp_random() % (total > 0 ? total : 1);
  target = poolAt(0);
  for (int i = 0; i < n; ++i) {
    const int l = poolAt(i);
    if (l == lastTarget && n > 1) continue;
    r -= 1 + 3 * (st.letterMisses[l] < 5 ? st.letterMisses[l] : 5);
    if (r < 0) {
      target = l;
      break;
    }
  }
  lastTarget = target;
  quizKind = ALPHA[target].endsWith ? 1 + esp_random() % 2 : esp_random() % 3;
  // Distractors: from the pool first, never the same sound as the target in a sound question.
  choices[0] = target;
  int count = 1;
  for (int tries = 0; tries < 200 && count < 3; ++tries) {
    const int cand = tries < 100 ? poolAt(esp_random() % n) : esp_random() % 26;
    bool dup = cand == target;
    for (int k = 0; k < count; ++k) dup |= choices[k] == cand;
    if (dup) continue;
    if (quizKind != 2 && !strcmp(ALPHA[cand].hint, ALPHA[target].hint)) continue;
    choices[count++] = cand;
  }
  for (int i = 2; i > 0; --i) {
    const int j = esp_random() % (i + 1);
    const int t = choices[i];
    choices[i] = choices[j];
    choices[j] = t;
  }
  picked = -1;
  firstTry = true;
  screen = Screen::Quiz;
  refreshWhole();
}

void LettersActivity::answerQuiz(const int slot) {
  X3AppsStore& st = X3APPS;
  picked = slot;
  if (choices[slot] == target) {
    ++asked;
    if (firstTry) {
      ++firstTryRight;
      if (st.letterMisses[target] > 0) --st.letterMisses[target];
    }
    st.saveToFile();
    snprintf(notice, sizeof notice, "Yes! %c is for %s.", 'A' + target, ALPHA[target].word);
    screen = Screen::QuizFeedback;
  } else {
    firstTry = false;
    if (st.letterMisses[target] < 9) ++st.letterMisses[target];
    snprintf(notice, sizeof notice, "Not that one. Try again.");
  }
  refreshWhole();
}

void LettersActivity::newMemory() {
  memCount = 12;
  const int n = poolCount();
  int picks[6], pc = 0;
  for (int tries = 0; tries < 200 && pc < 6; ++tries) {
    const int cand = tries < 100 ? poolAt(esp_random() % n) : esp_random() % 26;
    bool dup = false;
    for (int k = 0; k < pc; ++k) dup |= picks[k] == cand;
    if (!dup) picks[pc++] = cand;
  }
  for (int i = 0; i < 6; ++i) {
    memCards[2 * i] = picks[i] * 2;
    memCards[2 * i + 1] = picks[i] * 2 + 1;
  }
  for (int i = memCount - 1; i > 0; --i) {
    const int j = esp_random() % (i + 1);
    const uint8_t t = memCards[i];
    memCards[i] = memCards[j];
    memCards[j] = t;
  }
  memset(memMatched, 0, sizeof memMatched);
  memCursor = 0;
  memUpCount = 0;
  memAwaiting = false;
  memTurns = 0;
  snprintf(notice, sizeof notice, "Match each capital with its small letter");
  screen = Screen::Memory;
  refreshWhole();
}

void LettersActivity::memoryFlip() {
  if (memAwaiting) {
    memoryHide();
    return;
  }
  if (memMatched[memCursor]) return;
  for (int i = 0; i < memUpCount; ++i) {
    if (memUp[i] == memCursor) return;
  }
  memUp[memUpCount++] = memCursor;
  if (memUpCount < 2) return;
  ++memTurns;
  if (memCards[memUp[0]] / 2 == memCards[memUp[1]] / 2) {
    memMatched[memUp[0]] = memMatched[memUp[1]] = true;
    memUpCount = 0;
    snprintf(notice, sizeof notice, "A pair!");
    bool all = true;
    for (int i = 0; i < memCount; ++i) all &= memMatched[i];
    if (all) {
      X3AppsStore& st = X3APPS;
      if (st.memoryBestTurns == 0 || memTurns < st.memoryBestTurns) {
        // Letters memory keeps its own best only when it beats the card game's; both are 6-8 pairs.
      }
      st.saveToFile();
      screen = Screen::MemoryDone;
    }
  } else {
    memAwaiting = true;
    memHideAt = millis() + 1500;
    snprintf(notice, sizeof notice, "Not a pair");
  }
}

void LettersActivity::memoryHide() {
  memAwaiting = false;
  memUpCount = 0;
  notice[0] = 0;
  refreshWhole();
}

// ---- Input ----

void LettersActivity::handleInput() {
  switch (screen) {
    case Screen::Home:
      if (keys.repeat(K::B3)) {
        homeRow = (homeRow + 3) % 4;
      } else if (keys.repeat(K::B4)) {
        homeRow = (homeRow + 1) % 4;
      } else if (keys.pressed(K::B1)) {
        letterSet = (letterSet + 4) % 5;
      } else if (keys.pressed(K::B2)) {
        letterSet = (letterSet + 1) % 5;
      } else if (keys.pressed(K::S1)) {
        switch (homeRow) {
          case 0:
            screen = Screen::Browse;
            break;
          case 1:
            asked = firstTryRight = 0;
            newQuestion();
            return;
          case 2:
            newMemory();
            return;
          default:
            finish();
            return;
        }
      } else if (keys.released(K::S2)) {
        finish();
        return;
      } else {
        return;
      }
      refreshWhole();
      break;
    case Screen::Browse:
      if (keys.repeat(K::B1)) {
        letter = (letter + 25) % 26;
      } else if (keys.repeat(K::B2)) {
        letter = (letter + 1) % 26;
      } else if (keys.pressed(K::B3)) {
        letter = letterOfTheDay();
      } else if (keys.pressed(K::S1)) {
        letterSet = 3;
        asked = firstTryRight = 0;
        lastTarget = -1;
        newQuestion();
        return;
      } else if (keys.released(K::S2)) {
        screen = Screen::Home;
      } else {
        return;
      }
      refreshWhole();
      break;
    case Screen::Quiz:
      if (keys.pressed(K::B1)) {
        answerQuiz(0);
      } else if (keys.pressed(K::B2)) {
        answerQuiz(1);
      } else if (keys.pressed(K::B3)) {
        answerQuiz(2);
      } else if (keys.released(K::S2)) {
        screen = Screen::Home;
        refreshWhole();
      }
      break;
    case Screen::QuizFeedback:
      if (keys.pressed(K::S1)) {
        newQuestion();
      } else if (keys.released(K::S2)) {
        screen = Screen::Home;
        refreshWhole();
      }
      break;
    case Screen::Memory: {
      if (memAwaiting && static_cast<long>(millis() - memHideAt) >= 0) {
        memoryHide();
        return;
      }
      const int cols = 4, rows = 3;
      const int c = memCursor % cols, r = memCursor / cols;
      if (keys.repeat(K::B1)) {
        memCursor = r * cols + (c + cols - 1) % cols;
      } else if (keys.repeat(K::B2)) {
        memCursor = r * cols + (c + 1) % cols;
      } else if (keys.repeat(K::B3)) {
        memCursor = ((r + rows - 1) % rows) * cols + c;
      } else if (keys.repeat(K::B4)) {
        memCursor = ((r + 1) % rows) * cols + c;
      } else if (keys.pressed(K::S1)) {
        memoryFlip();
      } else if (keys.released(K::S2)) {
        screen = Screen::Home;
      } else {
        return;
      }
      refreshWhole();
      break;
    }
    default:
      if (keys.pressed(K::S1)) {
        newMemory();
      } else if (keys.released(K::S2)) {
        screen = Screen::Home;
        refreshWhole();
      }
      break;
  }
}

// ---- Drawing ----

void LettersActivity::drawBigLetter(const int idx, const int cx, const int cy, const int size, const bool lower,
                                    const bool ink) const {
  const uint32_t cp = (lower ? 'a' : 'A') + idx;
  glyphCentered(NOTOSANS_18_FONT_ID, cp, Rect{cx - size / 2, cy - size / 2, size, size}, size * 256 / 26, true);
  (void)ink;
}

void LettersActivity::draw() {
  switch (screen) {
    case Screen::Home:
      drawHome();
      break;
    case Screen::Browse:
      drawBrowse();
      break;
    case Screen::Quiz:
    case Screen::QuizFeedback:
      drawQuiz();
      break;
    default:
      drawMemory();
      break;
  }
}

void LettersActivity::drawHome() {
  const Rect c = content();
  int y = c.y + 14;
  renderer.drawText(NOTOSANS_18_FONT_ID, 28, y, "Letters", true, EpdFontFamily::BOLD);
  y += lineHeight(NOTOSANS_18_FONT_ID) + 6;
  char buf[48];
  snprintf(buf, sizeof buf, "Letter of the day: %c %c, as in %s", 'A' + letterOfTheDay(), 'a' + letterOfTheDay(),
           ALPHA[letterOfTheDay()].word);
  text(UI_10_FONT_ID, 28, y, buf);
  y += 34;
  for (int i = 0; i < 4; ++i) {
    drawMenuRow(Rect{28, y, c.width - 56, 44}, HOME_ITEMS[i], nullptr, i == homeRow);
    y += 52;
  }
  y += 10;
  snprintf(buf, sizeof buf, "Letters for the quiz and memory: %s", SETS[letterSet]);
  text(UI_12_FONT_ID, 28, y, buf, true, true);
  text(UI_10_FONT_ID, 28, y + 26, "Side keys change the set. Tricky ones are the letters missed before.");
  int tricky = 0;
  for (int i = 0; i < 26; ++i) tricky += X3APPS.letterMisses[i] > 0;
  snprintf(buf, sizeof buf, "Tricky letters right now: %d", tricky);
  text(UI_10_FONT_ID, 28, y + 50, buf);
}

void LettersActivity::drawBrowse() {
  const Rect c = content();
  const Entry& e = ALPHA[letter];
  const int cx = c.width / 2;
  drawBigLetter(letter, cx - 90, c.y + 150, 200, false, true);
  drawBigLetter(letter, cx + 90, c.y + 170, 150, true, true);
  int y = c.y + 300;
  renderer.fillRect(40, y, c.width - 80, 3, true);
  y += 20;
  char buf[64];
  snprintf(buf, sizeof buf, "%c is for %s", 'A' + letter, e.word);
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, buf, true, true);
  y += 56;
  snprintf(buf, sizeof buf, "Say: %s", e.sound);
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, buf);
  y += 40;
  // The word in big letters so the first letter can be pointed at.
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, e.word, true, true);
  y += 70;
  // Alphabet strip.
  const int cell = (c.width - 40) / 13;
  for (int i = 0; i < 26; ++i) {
    const int x = 20 + (i % 13) * cell, yy = y + (i / 13) * 30;
    char s[2] = {static_cast<char>('A' + i), 0};
    if (i == letter) renderer.fillRect(x, yy - 2, cell, 26, true);
    textCentered(UI_12_FONT_ID, Rect{x, yy, cell, 22}, s, i != letter, i == letter);
  }
}

void LettersActivity::drawQuiz() {
  const Rect c = content();
  const Entry& e = ALPHA[target];
  int y = c.y + 14;
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, KINDS[quizKind], true, true);
  y += 44;
  char buf[48];
  if (quizKind == 0) {
    textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 60}, e.word, true, true);
  } else if (quizKind == 1) {
    snprintf(buf, sizeof buf, "\"%s\"", e.hint);
    textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 60}, buf, true, true);
    textCentered(UI_10_FONT_ID, Rect{0, y + 60, c.width, 20}, e.sound);
  } else {
    drawBigLetter(target, c.width / 2, y + 50, 110, false, true);
  }
  y += 150;
  const int bw = 120, gap = 24;
  const int x0 = (c.width - 3 * bw - 2 * gap) / 2;
  for (int i = 0; i < 3; ++i) {
    const int x = x0 + i * (bw + gap);
    const bool correct = choices[i] == target;
    const bool reveal = screen == Screen::QuizFeedback;
    const bool fill = reveal && correct;
    const bool wrongPick = picked == i && !correct;
    renderer.fillRect(x, y, bw, bw, fill);
    renderer.drawRect(x, y, bw, bw, wrongPick ? 5 : 2, true);
    const uint32_t cp = (quizKind == 2 ? 'a' : 'A') + choices[i];
    glyphCentered(NOTOSANS_18_FONT_ID, cp, Rect{x, y, bw, bw}, 800, true);
    snprintf(buf, sizeof buf, "B%d", i + 1);
    text(SMALL_FONT_ID, x + 6, y + 4, buf, !fill);
  }
  y += bw + 30;
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, notice, true, true);
  if (screen == Screen::QuizFeedback) {
    snprintf(buf, sizeof buf, "%c %c: %s", 'A' + target, 'a' + target, e.sound);
    textCentered(UI_10_FONT_ID, Rect{0, y + 30, c.width, 20}, buf);
  }
}

void LettersActivity::drawMemory() {
  const Rect c = content();
  const int cols = 4, rows = 3;
  const int cw = 100, ch = 130;
  const int x0 = (c.width - cols * cw - (cols - 1) * 12) / 2, y0 = c.y + 40;
  for (int i = 0; i < memCount; ++i) {
    const int x = x0 + (i % cols) * (cw + 12), y = y0 + (i / cols) * (ch + 12);
    bool up = memMatched[i];
    for (int k = 0; k < memUpCount; ++k) up |= memUp[k] == i;
    if (up) {
      renderer.fillRect(x, y, cw, ch, false);
      renderer.drawRect(x, y, cw, ch, memMatched[i] ? 1 : 3, true);
      const int idx = memCards[i] / 2;
      const bool lower = memCards[i] % 2 == 1;
      glyphCentered(NOTOSANS_18_FONT_ID, (lower ? 'a' : 'A') + idx, Rect{x, y, cw, ch}, 900, true);
    } else {
      renderer.fillRect(x, y, cw, ch, false);
      renderer.fillRectDither(x + 6, y + 6, cw - 12, ch - 12, Color::DarkGray);
      renderer.drawRect(x, y, cw, ch, 2, true);
    }
    if (i == memCursor && screen == Screen::Memory) renderer.drawRect(x - 4, y - 4, cw + 8, ch + 8, 4, true);
  }
  (void)rows;
  text(UI_12_FONT_ID, 24, c.y + 8, notice, true, true);
  if (screen == Screen::MemoryDone) {
    const Rect in = panel(340, 130, "All matched!");
    char buf[32];
    snprintf(buf, sizeof buf, "%d turns", memTurns);
    textCentered(UI_12_FONT_ID, Rect{in.x, in.y + 10, in.width, fontH()}, buf, true, true);
    textCentered(UI_10_FONT_ID, Rect{in.x, in.y + 50, in.width, 20}, "Select again  |  Back");
  }
}
