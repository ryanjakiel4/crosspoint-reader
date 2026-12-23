#include "LearnActivity.h"

#include <esp_random.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "X3AppsStore.h"
#include "fontIds.h"

using K = AppInput;

namespace {
const char* const ACTIVITIES[3] = {"Count & Match", "Shapes & Patterns", "Story Order"};
const char* const THINGS[15] = {"cats",    "dogs",     "fish",    "birds",   "stars", "hearts", "leaves", "ladybugs",
                                "carrots", "balloons", "rabbits", "turtles", "suns",  "cars",   "balls"};
const char* const SHAPES[8] = {"circle", "square", "triangle", "star", "heart", "rectangle", "diamond", "oval"};
struct Story {
  const char* title;
  const char* steps[4];
  uint8_t count;
  bool easy;
};
const Story STORIES[] = {
    {"Growing a flower", {"Plant a seed", "It sprouts", "A flower!", ""}, 3, true},
    {"Egg to hen", {"An egg", "A chick hatches", "Now a big hen", ""}, 3, true},
    {"Butterfly", {"Caterpillar", "Cocoon", "Butterfly!", ""}, 3, false},
    {"Toast", {"Bread", "Toast it", "Add butter", ""}, 3, false},
    {"Rainy day", {"Rain falls", "A puddle", "Splash!", ""}, 3, true},
    {"Snowman", {"A snowball", "A snowman", "It melts", ""}, 3, false},
    {"Morning", {"Wake up", "Brush teeth", "Breakfast", ""}, 3, false},
    {"Balloon", {"Small balloon", "Big balloon", "Pop!", ""}, 3, true},
    {"One day", {"Morning", "Daytime", "Night", ""}, 3, true},
    {"Feed the cat", {"Hungry cat", "Food in the bowl", "Sleepy cat", ""}, 3, true},
    {"Car wash", {"Muddy car", "Wash it", "Shiny car!", ""}, 3, false},
    {"A present", {"A present", "Open it", "A teddy!", ""}, 3, true},
    {"Bedtime", {"Bath time", "Pajamas on", "Sleep tight", ""}, 3, true},
    {"Carrots", {"Plant a seed", "Leaves grow", "Pull a carrot!", ""}, 3, false},
    {"Painting", {"Blank paper", "Paint it", "Hang it up", ""}, 3, false},
    {"Butterfly life", {"Egg on a leaf", "Caterpillar", "Cocoon", "Butterfly!"}, 4, false},
    {"Flower grows", {"Plant a seed", "It sprouts", "A bud", "A flower!"}, 4, false},
    {"Snow day", {"Small snowball", "Big snowball", "A snowman", "It melts"}, 4, false},
    {"School day", {"Wake up", "Get dressed", "Breakfast", "Off to school"}, 4, false},
    {"Snack time", {"Bread", "Toast it", "Add butter", "Yum!"}, 4, false},
    {"Rainbow", {"Clouds", "Rain falls", "Puddles", "A rainbow!"}, 4, false},
    {"Block tower", {"Pile of blocks", "Start a tower", "Tall tower", "Crash!"}, 4, false},
    {"Sun and moon", {"Morning", "Daytime", "Evening", "Night"}, 4, false},
    {"Hatching", {"An egg", "It cracks", "A chick", "A hen"}, 4, false},
};
constexpr int STORY_COUNT = sizeof(STORIES) / sizeof(STORIES[0]);
int rnd(const int lo, const int hi) {
  return hi <= lo ? lo : lo + static_cast<int>(esp_random() % static_cast<uint32_t>(hi - lo + 1));
}
}  // namespace

void LearnActivity::onEnter() {
  X3AppActivity::onEnter();
  screen = Screen::Home;
}

const char* LearnActivity::subtitle() const {
  static char buf[48];
  if (screen == Screen::Home) return "Count, shapes and stories";
  snprintf(buf, sizeof buf, "%s  |  level %d  |  %d of %d", ACTIVITIES[activity], level, asked, 10);
  return buf;
}

X3AppActivity::SoftKeys LearnActivity::softKeys() const {
  switch (screen) {
    case Screen::Home:
      return {"< Level", "Level >", "Up", "Down", "Start", "Exit"};
    case Screen::Count:
    case Screen::Pattern:
      if (revealed) return {"", "", "", "", "Next", "Back"};
      return {"Pick 1", "Pick 2", countKind == 2 && screen == Screen::Count ? "" : "Pick 3", "", "", "Back"};
    case Screen::Story:
      if (revealed) return {"", "", "", "", "Next", "Back"};
      return {"Pick 1", "Pick 2", "Pick 3", storyCount == 4 ? "Pick 4" : "", "", "Back"};
    default:
      return {"", "", "", "", "Again", "Back"};
  }
}

// ---- Rounds ----

void LearnActivity::startRound() {
  asked = firstTry = 0;
  nextItem();
}

void LearnActivity::nextItem() {
  picked = -1;
  revealed = false;
  firstAttempt = true;
  notice[0] = 0;
  switch (activity) {
    case 0:
      makeCount();
      screen = Screen::Count;
      break;
    case 1:
      makePattern();
      screen = Screen::Pattern;
      break;
    default:
      makeStory();
      screen = Screen::Story;
      break;
  }
  refreshWhole();
}

void LearnActivity::makeCount() {
  thing = rnd(0, 14);
  auto choicesFor = [&](const int answer, const int lo, const int hi) {
    int near[6] = {answer - 1, answer + 1, answer - 2, answer + 2, answer + 3, answer - 3};
    for (int i = 5; i > 0; --i) {
      const int j = esp_random() % (i + 1);
      const int t = near[i];
      near[i] = near[j];
      near[j] = t;
    }
    int out[3] = {answer, -1, -1};
    int n = 1;
    for (int i = 0; i < 6 && n < 3; ++i) {
      const int v = near[i];
      if (v < lo || v > hi || v == answer || v == out[1]) continue;
      out[n++] = v;
    }
    for (int k = lo; n < 3 && k <= hi; ++k) {
      if (k != out[0] && k != out[1]) out[n++] = k;
    }
    // Sort ascending.
    for (int i = 0; i < 3; ++i) {
      for (int j = i + 1; j < 3; ++j) {
        if (out[j] < out[i]) {
          const int t = out[i];
          out[i] = out[j];
          out[j] = t;
        }
      }
    }
    for (int i = 0; i < 3; ++i) {
      countChoices[i] = out[i];
      if (out[i] == answer) countAnswer = i;
    }
  };
  if (level <= 2) {
    const int hi = level == 1 ? 5 : 10;
    countA = rnd(1, hi);
    countKind = rnd(0, 3) == 0 ? 3 : 0;  // 3: find the group of n, 0: how many
    choicesFor(countA, 1, hi);
  } else if (rnd(0, 1)) {
    countA = rnd(1, 5);
    countB = rnd(1, 10 - countA < 5 ? 10 - countA : 5);
    countKind = 1;
    choicesFor(countA + countB, 2, 10);
  } else {
    countA = rnd(1, 9);
    do {
      countB = rnd(1, 9);
    } while (countB == countA || (countA > countB ? countA - countB : countB - countA) > 4);
    countKind = 2;
    countChoices[0] = countA;
    countChoices[1] = countB;
    countAnswer = countA > countB ? 0 : 1;
  }
}

void LearnActivity::makePattern() {
  int kinds[8];
  for (int i = 0; i < 8; ++i) kinds[i] = i;
  for (int i = 7; i > 0; --i) {
    const int j = esp_random() % (i + 1);
    const int t = kinds[i];
    kinds[i] = kinds[j];
    kinds[j] = t;
  }
  // Keep look-alikes apart: circle/oval, square/rectangle.
  int picked4[4], np = 0;
  for (int i = 0; i < 8 && np < 4; ++i) {
    const int k = kinds[i];
    bool clash = false;
    for (int a = 0; a < np; ++a) {
      const int o = picked4[a];
      clash |= (o == 0 && k == 7) || (o == 7 && k == 0) || (o == 1 && k == 5) || (o == 5 && k == 1);
    }
    if (!clash) picked4[np++] = k;
  }
  auto finish = [&](const int rule, const Item* unit, const int len, const Item extra) {
    patternRule = rule;
    sequenceLen = 2 * len + rnd(0, len - 1);
    if (sequenceLen > 6) sequenceLen = 6;
    for (int i = 0; i < sequenceLen; ++i) sequence[i] = unit[i % len];
    patternAnswer = unit[sequenceLen % len];
    Item pool[5];
    int pn = 0;
    pool[pn++] = patternAnswer;
    for (int i = 0; i < len && pn < 5; ++i) {
      bool dup = false;
      for (int k = 0; k < pn; ++k) dup |= pool[k] == unit[i];
      if (!dup) pool[pn++] = unit[i];
    }
    if (pn < 5) pool[pn++] = extra;
    int n = 0;
    patternChoices[n++] = patternAnswer;
    for (int i = 1; i < pn && n < 3; ++i) patternChoices[n++] = pool[i];
    while (n < 3) patternChoices[n++] = extra;
    for (int i = 2; i > 0; --i) {
      const int j = esp_random() % (i + 1);
      const Item t = patternChoices[i];
      patternChoices[i] = patternChoices[j];
      patternChoices[j] = t;
    }
  };
  if (level == 1) {
    patternRule = 0;
    const uint8_t style = rnd(0, 1);
    for (int i = 0; i < 3; ++i) patternChoices[i] = Item{static_cast<uint8_t>(picked4[i]), style, true, 0};
    const int a = rnd(0, 2);
    patternTarget = picked4[a];
    patternAnswer = patternChoices[a];
    sequenceLen = 0;
  } else if (level == 2) {
    const uint8_t style = rnd(0, 2) == 2 ? 1 : 0;
    const Item a{static_cast<uint8_t>(picked4[0]), style, true, 0},
        b{static_cast<uint8_t>(picked4[1]), static_cast<uint8_t>(style == 0 ? 1 : 0), true, 0};
    const int rule = rnd(1, 3);  // 1 AB, 2 AAB, 3 ABB
    Item unit[3];
    int len;
    if (rule == 1) {
      unit[0] = a, unit[1] = b, len = 2;
    } else if (rule == 2) {
      unit[0] = a, unit[1] = a, unit[2] = b, len = 3;
    } else {
      unit[0] = a, unit[1] = b, unit[2] = b, len = 3;
    }
    finish(rule, unit, len, Item{static_cast<uint8_t>(picked4[2]), 2, true, 0});
  } else {
    switch (rnd(0, 2)) {
      case 0: {
        Item unit[3];
        for (int i = 0; i < 3; ++i) unit[i] = Item{static_cast<uint8_t>(picked4[i]), static_cast<uint8_t>(i), true, 0};
        finish(4, unit, 3, Item{static_cast<uint8_t>(picked4[3]), 0, true, 0});
        break;
      }
      case 1: {
        const uint8_t style = rnd(0, 1) ? 0 : 2;
        const Item big{static_cast<uint8_t>(picked4[0]), style, true, 0},
            small{static_cast<uint8_t>(picked4[0]), style, false, 0};
        Item unit[3];
        int len;
        switch (rnd(0, 2)) {
          case 0:
            unit[0] = big, unit[1] = small, len = 2;
            break;
          case 1:
            unit[0] = big, unit[1] = small, unit[2] = small, len = 3;
            break;
          default:
            unit[0] = big, unit[1] = big, unit[2] = small, len = 3;
            break;
        }
        finish(5, unit, len, Item{static_cast<uint8_t>(picked4[1]), style, true, 0});
        break;
      }
      default: {
        patternRule = 6;
        const int start = rnd(1, 2);
        sequenceLen = 3;
        for (int i = 0; i < 3; ++i) sequence[i] = Item{0, 0, true, static_cast<uint8_t>(start + i)};
        const int ans = start + 3;
        patternAnswer = Item{0, 0, true, static_cast<uint8_t>(ans)};
        patternChoices[0] = patternAnswer;
        patternChoices[1] = Item{0, 0, true, static_cast<uint8_t>(ans + 1)};
        patternChoices[2] = Item{0, 0, true, static_cast<uint8_t>(ans - 2)};
        for (int i = 2; i > 0; --i) {
          const int j = esp_random() % (i + 1);
          const Item t = patternChoices[i];
          patternChoices[i] = patternChoices[j];
          patternChoices[j] = t;
        }
        break;
      }
    }
  }
}

void LearnActivity::makeStory() {
  int pool[STORY_COUNT], n = 0;
  for (int i = 0; i < STORY_COUNT; ++i) {
    const Story& s = STORIES[i];
    const bool ok = level == 1 ? (s.count == 3 && s.easy) : (level == 2 ? s.count == 3 : s.count == 4);
    if (ok) pool[n++] = i;
  }
  story = pool[rnd(0, n - 1)];
  storyCount = STORIES[story].count;
  bool same = true;
  while (same) {
    for (int i = 0; i < storyCount; ++i) storyOrder[i] = i;
    for (int i = storyCount - 1; i > 0; --i) {
      const int j = esp_random() % (i + 1);
      const int t = storyOrder[i];
      storyOrder[i] = storyOrder[j];
      storyOrder[j] = t;
    }
    same = true;
    for (int i = 0; i < storyCount; ++i) same &= storyOrder[i] == i;
  }
  storyPlaced = 0;
}

void LearnActivity::record(const bool ok) {
  if (asked >= 10) return;
  ++asked;
  if (ok) ++firstTry;
}

void LearnActivity::answer(const int slot) {
  if (revealed) return;
  bool correct;
  switch (screen) {
    case Screen::Count:
      if (countKind == 2 && slot > 1) return;
      correct = slot == countAnswer;
      break;
    case Screen::Pattern:
      correct = patternChoices[slot] == patternAnswer;
      break;
    default: {
      if (slot >= storyCount) return;
      // The slot must hold the next step.
      bool already = false;
      for (int i = 0; i < storyPlaced; ++i) already |= storyOrder[slot] < storyPlaced;
      (void)already;
      correct = storyOrder[slot] == storyPlaced;
      if (correct) {
        ++storyPlaced;
        if (storyPlaced < storyCount) {
          snprintf(notice, sizeof notice, "%s",
                   storyPlaced == storyCount - 1 ? "What happens last?" : "What happens next?");
          refreshWhole();
          return;
        }
      }
      break;
    }
  }
  picked = slot;
  if (correct) {
    record(firstAttempt);
    revealed = true;
    static const char* const PRAISE[4] = {"Yes!", "Well done!", "That's it!", "Great!"};
    snprintf(notice, sizeof notice, "%s", PRAISE[asked % 4]);
  } else {
    firstAttempt = false;
    snprintf(notice, sizeof notice, "Try again");
  }
  refreshWhole();
}

void LearnActivity::finishRound() {
  X3AppsStore& st = X3APPS;
  ++st.learnStickers;
  st.saveToFile();
  screen = Screen::Done;
  refreshWhole();
}

// ---- Input ----

void LearnActivity::handleInput() {
  switch (screen) {
    case Screen::Home:
      if (keys.repeat(K::B3)) {
        homeRow = (homeRow + 2) % 3;
      } else if (keys.repeat(K::B4)) {
        homeRow = (homeRow + 1) % 3;
      } else if (keys.pressed(K::B1)) {
        level = level > 1 ? level - 1 : 3;
      } else if (keys.pressed(K::B2)) {
        level = level < 3 ? level + 1 : 1;
      } else if (keys.pressed(K::S1)) {
        activity = homeRow;
        startRound();
        return;
      } else if (keys.released(K::S2)) {
        finish();
        return;
      } else {
        return;
      }
      refreshWhole();
      break;
    case Screen::Count:
    case Screen::Pattern:
    case Screen::Story:
      if (revealed) {
        if (keys.pressed(K::S1)) {
          if (asked >= 10) {
            finishRound();
          } else {
            nextItem();
          }
        } else if (keys.released(K::S2)) {
          screen = Screen::Home;
          refreshWhole();
        }
        return;
      }
      if (keys.pressed(K::B1)) {
        answer(0);
      } else if (keys.pressed(K::B2)) {
        answer(1);
      } else if (keys.pressed(K::B3)) {
        answer(2);
      } else if (keys.pressed(K::B4)) {
        answer(3);
      } else if (keys.released(K::S2)) {
        screen = Screen::Home;
        refreshWhole();
      }
      break;
    default:
      if (keys.pressed(K::S1)) {
        startRound();
      } else if (keys.released(K::S2)) {
        screen = Screen::Home;
        refreshWhole();
      }
      break;
  }
}

// ---- Drawing ----

void LearnActivity::drawShape(const Item& it, const int cx, const int cy, int size) const {
  if (!it.big) size = size * 6 / 10;
  if (it.dots) {
    drawDots(it.dots, cx - size / 2, cy - size / 2, size, size);
    return;
  }
  const bool fill = it.style == 0;
  const Color col = it.style == 2 ? Color::DarkGray : Color::Black;
  const int h = size / 2;
  auto polygon = [&](const int* xs, const int* ys, const int n) {
    if (fill || it.style == 2) {
      if (it.style == 2) {
        // Gray: dithered fill, then outline.
        renderer.fillPolygon(xs, ys, n, true);
        // Overlay a dither by drawing white dots in a checker.
        for (int y = cy - h; y <= cy + h; y += 2) {
          for (int x = cx - h + (y & 2 ? 1 : 0); x <= cx + h; x += 2) renderer.drawPixel(x, y, false);
        }
      } else {
        renderer.fillPolygon(xs, ys, n, true);
      }
    }
    for (int i = 0; i < n; ++i) renderer.drawLine(xs[i], ys[i], xs[(i + 1) % n], ys[(i + 1) % n], 3, true);
  };
  switch (it.kind) {
    case 0:    // circle
    case 7: {  // oval
      const int w = it.kind == 7 ? size : size, hh = it.kind == 7 ? size * 6 / 10 : size;
      renderer.fillRoundedRect(cx - w / 2, cy - hh / 2, w, hh, hh / 2,
                               fill ? Color::Black : (it.style == 2 ? col : Color::White));
      renderer.drawRoundedRect(cx - w / 2, cy - hh / 2, w, hh, 3, hh / 2, true);
      break;
    }
    case 1:    // square
    case 5: {  // rectangle
      const int w = it.kind == 5 ? size : size * 8 / 10, hh = it.kind == 5 ? size * 55 / 100 : size * 8 / 10;
      const int xs[4] = {cx - w / 2, cx + w / 2, cx + w / 2, cx - w / 2};
      const int ys[4] = {cy - hh / 2, cy - hh / 2, cy + hh / 2, cy + hh / 2};
      polygon(xs, ys, 4);
      break;
    }
    case 2: {  // triangle
      const int xs[3] = {cx, cx + h, cx - h};
      const int ys[3] = {cy - h, cy + h * 8 / 10, cy + h * 8 / 10};
      polygon(xs, ys, 3);
      break;
    }
    case 3: {  // star
      int xs[10], ys[10];
      for (int i = 0; i < 10; ++i) {
        const float a = -1.5708f + i * 0.6283f;
        const float r = i % 2 == 0 ? h : h * 0.45f;
        xs[i] = cx + static_cast<int>(cosf(a) * r);
        ys[i] = cy + static_cast<int>(sinf(a) * r);
      }
      polygon(xs, ys, 10);
      break;
    }
    case 4: {  // heart
      const int r = size * 27 / 100;
      const Color fc = fill ? Color::Black : (it.style == 2 ? col : Color::White);
      renderer.fillRoundedRect(cx - 2 * r + 1, cy - h + 1, 2 * r, 2 * r, r, fc);
      renderer.fillRoundedRect(cx - 1, cy - h + 1, 2 * r, 2 * r, r, fc);
      const int xs[3] = {cx - 2 * r + 1, cx + 2 * r - 1, cx};
      const int ys[3] = {cy - h + r + 1, cy - h + r + 1, cy + h};
      renderer.fillPolygon(xs, ys, 3, fc != Color::White);
      renderer.drawLine(cx - 2 * r + 1, cy - h + r + 1, cx, cy + h, 3, true);
      renderer.drawLine(cx + 2 * r - 1, cy - h + r + 1, cx, cy + h, 3, true);
      renderer.drawRoundedRect(cx - 2 * r + 1, cy - h + 1, 2 * r, 2 * r, 3, r, true);
      renderer.drawRoundedRect(cx - 1, cy - h + 1, 2 * r, 2 * r, 3, r, true);
      break;
    }
    default: {  // diamond
      const int xs[4] = {cx, cx + h * 7 / 10, cx, cx - h * 7 / 10};
      const int ys[4] = {cy - h, cy, cy + h, cy};
      polygon(xs, ys, 4);
      break;
    }
  }
}

void LearnActivity::drawDots(const int n, const int x, const int y, const int w, const int h) const {
  // Dice faces up to 6, a ten-frame beyond.
  int cols, rows;
  int cells[10][2];
  switch (n) {
    case 1:
      cols = rows = 1;
      cells[0][0] = 0, cells[0][1] = 0;
      break;
    case 2:
      cols = rows = 2;
      cells[0][0] = 0, cells[0][1] = 0, cells[1][0] = 1, cells[1][1] = 1;
      break;
    case 3:
      cols = rows = 3;
      cells[0][0] = 0, cells[0][1] = 0, cells[1][0] = 1, cells[1][1] = 1, cells[2][0] = 2, cells[2][1] = 2;
      break;
    case 4:
      cols = rows = 2;
      cells[0][0] = 0, cells[0][1] = 0, cells[1][0] = 1, cells[1][1] = 0, cells[2][0] = 0, cells[2][1] = 1,
      cells[3][0] = 1, cells[3][1] = 1;
      break;
    case 5:
      cols = rows = 3;
      cells[0][0] = 0, cells[0][1] = 0, cells[1][0] = 2, cells[1][1] = 0, cells[2][0] = 1, cells[2][1] = 1,
      cells[3][0] = 0, cells[3][1] = 2, cells[4][0] = 2, cells[4][1] = 2;
      break;
    case 6:
      cols = 2, rows = 3;
      for (int i = 0; i < 6; ++i) cells[i][0] = i % 2, cells[i][1] = i / 2;
      break;
    default:
      cols = 5, rows = 2;
      for (int i = 0; i < n && i < 10; ++i) cells[i][0] = i % 5, cells[i][1] = i / 5;
      break;
  }
  const int side = (w / cols < h / rows ? w / cols : h / rows);
  const int ox = x + (w - side * cols) / 2, oy = y + (h - side * rows) / 2;
  const int d = side * 7 / 10;
  for (int i = 0; i < n && i < 10; ++i) {
    const int cx = ox + cells[i][0] * side + side / 2, cy = oy + cells[i][1] * side + side / 2;
    renderer.fillRoundedRect(cx - d / 2, cy - d / 2, d, d, d / 2, Color::Black);
  }
}

void LearnActivity::draw() {
  switch (screen) {
    case Screen::Home:
      drawHome();
      break;
    case Screen::Count:
      drawCount();
      break;
    case Screen::Pattern:
      drawPattern();
      break;
    case Screen::Story:
      drawStory();
      break;
    default:
      drawDone();
      break;
  }
}

void LearnActivity::drawHome() {
  const Rect c = content();
  int y = c.y + 14;
  renderer.drawText(NOTOSANS_18_FONT_ID, 28, y, "Learn", true, EpdFontFamily::BOLD);
  y += lineHeight(NOTOSANS_18_FONT_ID) + 6;
  text(UI_10_FONT_ID, 28, y, "Ten questions a round. Every finished round earns a sticker.");
  y += 36;
  for (int i = 0; i < 3; ++i) {
    drawMenuRow(Rect{28, y, c.width - 56, 44}, ACTIVITIES[i], nullptr, i == homeRow);
    y += 52;
  }
  y += 10;
  char buf[48];
  snprintf(buf, sizeof buf, "Level %d of 3  (side keys change)", level);
  text(UI_12_FONT_ID, 28, y, buf, true, true);
  y += 30;
  snprintf(buf, sizeof buf, "Stickers earned: %d", X3APPS.learnStickers);
  text(UI_10_FONT_ID, 28, y, buf);
  y += 40;
  // Sticker shelf.
  const int n = X3APPS.learnStickers < 20 ? X3APPS.learnStickers : 20;
  for (int i = 0; i < n; ++i) {
    Item it{static_cast<uint8_t>((i * 7 + 3) % 8), 0, true, 0};
    drawShape(it, 48 + (i % 10) * 42, y + (i / 10) * 44, 30);
  }
}

void LearnActivity::drawCount() {
  const Rect c = content();
  char buf[64];
  int y = c.y + 10;
  static const char* const PROMPTS[4] = {"How many?", "How many altogether?", "Which has more?", "Find the number"};
  snprintf(buf, sizeof buf, "%s", countKind == 3 ? "" : PROMPTS[countKind]);
  if (countKind == 3) snprintf(buf, sizeof buf, "Find %d", countA);
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, buf, true, true);
  y += 56;
  const int boxW = c.width - 56;
  if (countKind == 0) {
    renderer.drawRect(28, y, boxW, 220, 2, true);
    drawDots(countA, 40, y + 10, boxW - 24, 200);
    snprintf(buf, sizeof buf, "%s", THINGS[thing]);
    textCentered(UI_10_FONT_ID, Rect{0, y + 226, c.width, 20}, buf);
    y += 260;
  } else if (countKind == 1 || countKind == 2) {
    const int half = (boxW - 16) / 2;
    renderer.drawRect(28, y, half, 220, countKind == 2 && picked == 0 ? 5 : 2, true);
    drawDots(countA, 36, y + 10, half - 16, 200);
    renderer.drawRect(28 + half + 16, y, half, 220, countKind == 2 && picked == 1 ? 5 : 2, true);
    drawDots(countB, 36 + half + 16, y + 10, half - 16, 200);
    if (countKind == 2) {
      text(SMALL_FONT_ID, 34, y + 4, "top side key");
      text(SMALL_FONT_ID, 34 + half + 16, y + 4, "bottom side key");
    }
    y += 260;
  } else {
    y += 10;
  }
  if (countKind == 3) {
    // Three groups of dots, pick the one with countA.
    const int w = (c.width - 56 - 32) / 3;
    for (int i = 0; i < 3; ++i) {
      const int x = 28 + i * (w + 16);
      const bool correct = countChoices[i] == countA;
      const bool fill = revealed && correct;
      renderer.fillRect(x, y, w, 200, fill);
      renderer.drawRect(x, y, w, 200, picked == i && !correct ? 5 : 2, true);
      if (!fill) drawDots(countChoices[i], x + 8, y + 8, w - 16, 184);
      snprintf(buf, sizeof buf, "B%d", i + 1);
      text(SMALL_FONT_ID, x + 6, y + 4, buf, !fill);
    }
    y += 230;
  } else if (countKind != 2) {
    const int bw = 110, gap = 30;
    const int x0 = (c.width - 3 * bw - 2 * gap) / 2;
    for (int i = 0; i < 3; ++i) {
      const int x = x0 + i * (bw + gap);
      const bool correct = i == countAnswer;
      const bool fill = revealed && correct;
      renderer.fillRect(x, y, bw, 90, fill);
      renderer.drawRect(x, y, bw, 90, picked == i && !correct ? 5 : 2, true);
      snprintf(buf, sizeof buf, "%d", countChoices[i]);
      textCentered(NOTOSANS_18_FONT_ID, Rect{x, y, bw, 90}, buf, !fill, true);
      snprintf(buf, sizeof buf, "B%d", i + 1);
      text(SMALL_FONT_ID, x + 6, y + 4, buf, !fill);
    }
    y += 110;
  }
  textCentered(UI_12_FONT_ID, Rect{0, y + 10, c.width, 24}, notice, true, true);
}

void LearnActivity::drawPattern() {
  const Rect c = content();
  char buf[48];
  int y = c.y + 10;
  if (patternRule == 0) {
    snprintf(buf, sizeof buf, "Find the %s", SHAPES[patternTarget]);
  } else {
    snprintf(buf, sizeof buf, "What comes next?");
  }
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, buf, true, true);
  y += 60;
  if (sequenceLen) {
    const int cellW = (c.width - 56) / 7;
    const int x0 = 28 + (c.width - 56 - (sequenceLen + 1) * cellW) / 2;
    for (int i = 0; i < sequenceLen; ++i) drawShape(sequence[i], x0 + i * cellW + cellW / 2, y + 50, cellW - 14);
    const int qx = x0 + sequenceLen * cellW;
    renderer.drawRect(qx + 4, y + 10, cellW - 8, 80, 2, true);
    textCentered(NOTOSANS_18_FONT_ID, Rect{qx, y + 10, cellW, 80}, "?", true, true);
    y += 130;
  } else {
    y += 40;
  }
  const int bw = 120, gap = 24;
  const int x0 = (c.width - 3 * bw - 2 * gap) / 2;
  for (int i = 0; i < 3; ++i) {
    const int x = x0 + i * (bw + gap);
    const bool correct = patternChoices[i] == patternAnswer;
    const bool fill = revealed && correct;
    if (fill) {
      renderer.drawRect(x - 4, y - 4, bw + 8, bw + 8, 4, true);
    }
    renderer.drawRect(x, y, bw, bw, picked == i && !correct ? 5 : 2, true);
    drawShape(patternChoices[i], x + bw / 2, y + bw / 2, bw - 30);
    snprintf(buf, sizeof buf, "B%d", i + 1);
    text(SMALL_FONT_ID, x + 6, y + 4, buf);
  }
  y += bw + 30;
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, notice, true, true);
  static const char* const HINTS[7] = {"Ask: which one is it? Draw it in the air!",
                                       "Say the pattern out loud.",
                                       "Say the pattern out loud.",
                                       "Say the pattern out loud.",
                                       "Say the pattern out loud.",
                                       "Say: big, small, big... what's next?",
                                       "Count each group. What number comes next?"};
  textCentered(UI_10_FONT_ID, Rect{0, y + 30, c.width, 20}, HINTS[patternRule < 7 ? patternRule : 0]);
}

void LearnActivity::drawStory() {
  const Rect c = content();
  const Story& s = STORIES[story];
  char buf[64];
  int y = c.y + 10;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, s.title, true, true);
  y += 50;
  const char* prompt =
      revealed ? "The End!"
               : (storyPlaced == 0 ? "What happens first?"
                                   : (storyPlaced == storyCount - 1 ? "What happens last?" : "What happens next?"));
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, prompt, true, true);
  y += 40;
  const int rowH = 70;
  for (int slot = 0; slot < storyCount; ++slot) {
    const int step = storyOrder[slot];
    const bool placed = step < storyPlaced;
    renderer.fillRect(28, y, c.width - 56, rowH, placed);
    renderer.drawRect(28, y, c.width - 56, rowH, picked == slot && !placed && !revealed ? 5 : 2, true);
    snprintf(buf, sizeof buf, "B%d", slot + 1);
    text(UI_10_FONT_ID, 40, y + 8, buf, !placed, true);
    text(UI_12_FONT_ID, 90, y + (rowH - fontH()) / 2, s.steps[step], !placed, placed);
    if (placed) {
      snprintf(buf, sizeof buf, "%d", step + 1);
      textRight(NOTOSANS_18_FONT_ID, c.width - 44, y + 14, buf, false, true);
    }
    y += rowH + 10;
  }
  textCentered(UI_12_FONT_ID, Rect{0, y + 6, c.width, 24}, notice, true, true);
}

void LearnActivity::drawDone() {
  const Rect c = content();
  int y = c.y + 30;
  char buf[48];
  const int s = stars(firstTry);
  snprintf(buf, sizeof buf, "%s %s %s", s >= 1 ? "*" : "-", s >= 2 ? "*" : "-", s >= 3 ? "*" : "-");
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, buf, true, true);
  y += 56;
  snprintf(buf, sizeof buf, "%d of 10 on the first try", firstTry);
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, buf, true, true);
  y += 60;
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, "You earned a sticker!");
  Item it{static_cast<uint8_t>((X3APPS.learnStickers * 7 + 3) % 8), 0, true, 0};
  drawShape(it, c.width / 2, y + 100, 90);
  textCentered(UI_10_FONT_ID, Rect{0, c.y + c.height - 30, c.width, 20}, "Select again  |  Back");
}
