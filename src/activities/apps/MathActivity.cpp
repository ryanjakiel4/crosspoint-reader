#include "MathActivity.h"

#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "X3AppsStore.h"
#include "fontIds.h"

using K = AppInput;

namespace {
const char* const MODE_LABELS[12] = {"Adding",        "Taking away",       "Times",           "Sharing (/)",
                                     "Mixed + - x /", "Missing number",    "Number bonds",    "Doubles & halves",
                                     "Times tables",  "Bigger or smaller", "What comes next", "All sorts"};
int rnd(const int lo, const int hi) {
  return hi <= lo ? lo : lo + static_cast<int>(esp_random() % static_cast<uint32_t>(hi - lo + 1));
}
int maxFor(const int level) { return level == 0 ? 10 : (level == 1 ? 20 : 100); }
int tableMax(const int level) { return level == 0 ? 5 : (level == 1 ? 10 : 12); }
const char OPS[4] = {'+', '-', 'x', '/'};
}  // namespace

const char* MathActivity::modeLabel(const int m) { return MODE_LABELS[m % 12]; }

const char* MathActivity::levelLabel(const int m, const int level, char* buf, const int cap) {
  switch (m) {
    case 8:
      if (level < 11) {
        snprintf(buf, cap, "%dx table", level + 2);
      } else {
        snprintf(buf, cap, "All tables");
      }
      return buf;
    case 6:
      return level == 0 ? "Make 10" : (level == 1 ? "Make 20" : "Make 100");
    case 9:
      return level == 0 ? "Numbers to 10" : (level == 1 ? "Sums to 20" : "Sums to 100");
    case 10:
      return level == 0 ? "Count by 1s, 2s" : (level == 1 ? "2s, 5s, 10s" : "Up & down to 100");
    case 7:
      return level == 0 ? "Up to 5" : (level == 1 ? "Up to 10" : "Up to 50");
    default:
      return level == 0 ? "Starter (to 10)" : (level == 1 ? "Middle (to 20)" : "Stretch (to 100)");
  }
}

void MathActivity::onEnter() {
  X3AppActivity::onEnter();
  phase = Phase::Setup;
}

const char* MathActivity::subtitle() const {
  static char buf[48];
  if (phase == Phase::Setup) return "Rounds of ten; answer with the side keys and the right rocker";
  snprintf(buf, sizeof buf, "%s  |  %d of %d right", modeLabel(mode), right, asked);
  return buf;
}

X3AppActivity::SoftKeys MathActivity::softKeys() const {
  switch (phase) {
    case Phase::Setup:
      return {"< Change", "Change >", "Up", "Down", "Start", "Exit"};
    case Phase::Question:
      return {"Pick 1", "Pick 2", compare ? "Pick 3" : "Pick 3", compare ? "" : "Pick 4", "", "Quit"};
    case Phase::Feedback:
      return {"", "", "", "", asked < ROUND ? "Next" : "Finish", "Quit"};
    default:
      return {"", "", "", "", "Again", "Menu"};
  }
}

void MathActivity::makeChoices(const int answer, const int* near, const int nearCount) {
  int opts[4] = {answer, -1, -1, -1};
  int n = 1;
  // Shuffle the near list and take distinct non-negative values.
  int pool[12];
  int pn = 0;
  for (int i = 0; i < nearCount && pn < 12; ++i) pool[pn++] = near[i];
  const int extra[4] = {answer + 1, answer - 1, answer + 2, answer - 2};
  for (int i = 0; i < 4 && pn < 12; ++i) pool[pn++] = extra[i];
  for (int i = pn - 1; i > 0; --i) {
    const int j = esp_random() % (i + 1);
    const int t = pool[i];
    pool[i] = pool[j];
    pool[j] = t;
  }
  for (int i = 0; i < pn && n < 4; ++i) {
    const int s = pool[i];
    bool dup = s < 0;
    for (int k = 0; k < n; ++k) dup |= opts[k] == s;
    if (!dup) opts[n++] = s;
  }
  int bump = 3;
  while (n < 4) {
    bool dup = false;
    for (int k = 0; k < n; ++k) dup |= opts[k] == answer + bump;
    if (!dup) opts[n++] = answer + bump;
    ++bump;
  }
  for (int i = 3; i > 0; --i) {
    const int j = esp_random() % (i + 1);
    const int t = opts[i];
    opts[i] = opts[j];
    opts[j] = t;
  }
  for (int i = 0; i < 4; ++i) {
    choices[i] = opts[i];
    if (opts[i] == answer) answerIndex = i;
  }
  answerValue = answer;
  compare = false;
}

void MathActivity::nextQuestion() {
  int m = mode;
  const int lvl = level < levelCount(m) - 1 ? level : levelCount(m) - 1;
  if (m == 11) {
    static const int PICK[9] = {0, 1, 5, 6, 7, 9, 10, 2, 3};
    m = PICK[rnd(0, lvl > 0 ? 8 : 6)];
  }
  if (m == 4) m = rnd(0, 3);
  caption[0] = 0;
  const int mx = maxFor(lvl), tm = tableMax(lvl);
  auto operands = [&](const int op, int& a, int& b, int& c) {
    switch (op) {
      case 0:
        c = rnd(lvl == 0 ? 0 : 2, mx);
        a = rnd(0, c);
        b = c - a;
        break;
      case 1:
        a = rnd(0, mx);
        b = rnd(0, a);
        c = a - b;
        break;
      case 2:
        a = rnd(1, tm);
        b = rnd(1, tm);
        c = a * b;
        break;
      default:
        b = rnd(1, tm);
        c = rnd(1, tm);
        a = b * c;
        break;
    }
  };
  int a, b, c;
  switch (m) {
    case 0:
    case 1:
    case 2:
    case 3: {
      operands(m, a, b, c);
      snprintf(prompt, sizeof prompt, "%d %c %d = ?", a, OPS[m], b);
      const int near[7] = {a + b, a > b ? a - b : b - a, a * b, c + b, c - b, c + 10, c - 10};
      makeChoices(c, near, 7);
      break;
    }
    case 5: {
      const int op = lvl == 0 ? rnd(0, 1) : rnd(0, 2);
      operands(op, a, b, c);
      const bool hideFirst = rnd(0, 1) == 1 && !(op == 2 && b == 0);
      snprintf(caption, sizeof caption, "Find the missing number");
      if (hideFirst) {
        snprintf(prompt, sizeof prompt, "? %c %d = %d", OPS[op], b, c);
      } else {
        snprintf(prompt, sizeof prompt, "%d %c ? = %d", a, OPS[op], c);
      }
      const int ans = hideFirst ? a : b;
      const int near[4] = {c, a + b, c > a ? c - a : a - c, c + a};
      makeChoices(ans, near, 4);
      break;
    }
    case 6: {
      const int target = lvl == 0 ? 10 : (lvl == 1 ? 20 : 100);
      a = lvl == 2 ? rnd(1, 19) * 5 : rnd(0, target);
      b = target - a;
      snprintf(caption, sizeof caption, "Make %d", target);
      snprintf(prompt, sizeof prompt, "%d + ? = %d", a, target);
      const int near[7] = {b + 1, b - 1, a, b + 10, b - 10, b + 5, b - 5};
      makeChoices(b, near, 7);
      break;
    }
    case 7: {
      const int top = lvl == 0 ? 5 : (lvl == 1 ? 10 : 50);
      const int n = rnd(1, top);
      if (rnd(0, 1)) {
        snprintf(caption, sizeof caption, "Double %d", n);
        snprintf(prompt, sizeof prompt, "%d + %d = ?", n, n);
        const int near[6] = {2 * n + 1, 2 * n - 1, 2 * n + 2, n, n + 2, 2 * n - 2};
        makeChoices(2 * n, near, 6);
      } else {
        snprintf(caption, sizeof caption, "Split it into two equal parts");
        snprintf(prompt, sizeof prompt, "Half of %d = ?", 2 * n);
        const int near[5] = {n + 1, n - 1, 2 * n, n + 2, n - 2};
        makeChoices(n, near, 5);
      }
      break;
    }
    case 8: {
      const int t = lvl < 11 ? lvl + 2 : rnd(2, 12);
      a = rnd(1, 12);
      c = a * t;
      snprintf(caption, sizeof caption, "%dx table", t);
      snprintf(prompt, sizeof prompt, "%d x %d = ?", a, t);
      const int near[6] = {c + t, c - t, c + 1, c - 1, (a + 1) * t, a + t};
      makeChoices(c, near, 6);
      break;
    }
    case 9: {
      const int rel = rnd(-1, 1);
      int l = rnd(0, mx), r;
      if (rel == 0) {
        r = l;
      } else if (rel < 0) {
        if (l == mx) --l;
        r = rnd(l + 1, mx);
      } else {
        if (l == 0) l = 1;
        r = rnd(0, l - 1);
      }
      char lt[16], rt[16];
      if (lvl == 0) {
        snprintf(lt, sizeof lt, "%d", l);
        snprintf(rt, sizeof rt, "%d", r);
      } else {
        const int la = rnd(0, l);
        snprintf(lt, sizeof lt, "%d+%d", la, l - la);
        if (rnd(0, 1)) {
          snprintf(rt, sizeof rt, "%d", r);
        } else {
          const int ra = rnd(0, r);
          snprintf(rt, sizeof rt, "%d+%d", ra, r - ra);
        }
      }
      snprintf(caption, sizeof caption, "Which sign fits?");
      snprintf(prompt, sizeof prompt, "%s  ?  %s", lt, rt);
      choices[0] = -1;
      choices[1] = 0;
      choices[2] = 1;
      choices[3] = 0;
      const int sign = l < r ? -1 : (l == r ? 0 : 1);
      answerIndex = sign + 1;
      answerValue = sign;
      compare = true;
      break;
    }
    default: {
      static const int STEPS[3][6] = {{1, 2, 0, 0, 0, 0}, {2, 5, 10, 0, 0, 0}, {-10, -5, -2, 3, 4, 25}};
      static const int NSTEPS[3] = {2, 3, 6};
      const int step = STEPS[lvl][rnd(0, NSTEPS[lvl] - 1)];
      int start;
      if (step > 0) {
        const int room = mx - step * 4 > 0 ? mx - step * 4 : 0;
        start = rnd(0, room);
        if (lvl > 0) start -= start % step;
      } else {
        const int lo = -step * 4;
        start = rnd(lo, lo > 100 ? lo : 100);
        start -= start % -step;
      }
      int terms[4];
      for (int i = 0; i < 4; ++i) terms[i] = start + i * step;
      const int ans = terms[3] + step;
      snprintf(caption, sizeof caption, "What comes next?");
      snprintf(prompt, sizeof prompt, "%d, %d, %d, %d, ?", terms[0], terms[1], terms[2], terms[3]);
      const int near[7] = {ans + 1, ans - 1, terms[3], ans + step, ans + 10, ans - 10, terms[3] - step};
      makeChoices(ans, near, 7);
      break;
    }
  }
  picked = -1;
  phase = Phase::Question;
  refreshWhole();
}

void MathActivity::answer(const int slot) {
  if (compare && slot > 2) return;
  picked = slot;
  ++asked;
  if (slot == answerIndex) {
    ++right;
    ++streak;
    if (streak > bestStreak) bestStreak = streak;
  } else {
    streak = 0;
  }
  phase = Phase::Feedback;
  refreshWhole();
}

int MathActivity::stars() const {
  if (asked == 0) return 0;
  const int pct = right * 100 / asked;
  return pct >= 90 ? 3 : (pct >= 70 ? 2 : (pct >= 40 ? 1 : 0));
}

void MathActivity::handleInput() {
  switch (phase) {
    case Phase::Setup:
      if (keys.repeat(K::B3) || keys.repeat(K::B4)) {
        setupRow = (setupRow + (keys.repeat(K::B4) ? 1 : 2)) % 3;
      } else if (keys.repeat(K::B1) || keys.repeat(K::B2)) {
        const int d = keys.repeat(K::B2) ? 1 : -1;
        if (setupRow == 0) {
          mode = (mode + d + MODES) % MODES;
          if (level >= levelCount(mode)) level = 0;
        } else if (setupRow == 1) {
          level = (level + d + levelCount(mode)) % levelCount(mode);
        } else {
          asked = right = streak = bestStreak = 0;
          nextQuestion();
          return;
        }
      } else if (keys.pressed(K::S1)) {
        asked = right = streak = bestStreak = 0;
        nextQuestion();
        return;
      } else if (keys.released(K::S2)) {
        finish();
        return;
      } else {
        return;
      }
      refreshWhole();
      break;
    case Phase::Question:
      if (keys.pressed(K::B1)) {
        answer(0);
      } else if (keys.pressed(K::B2)) {
        answer(1);
      } else if (keys.pressed(K::B3)) {
        answer(2);
      } else if (keys.pressed(K::B4)) {
        answer(3);
      } else if (keys.released(K::S2)) {
        phase = Phase::Setup;
        refreshWhole();
      }
      break;
    case Phase::Feedback:
      if (keys.pressed(K::S1)) {
        if (asked < ROUND) {
          nextQuestion();
        } else {
          X3AppsStore& st = X3APPS;
          if (right > st.mathBest[mode]) {
            st.mathBest[mode] = right;
            st.saveToFile();
          }
          phase = Phase::Done;
          refreshWhole();
        }
      } else if (keys.released(K::S2)) {
        phase = Phase::Setup;
        refreshWhole();
      }
      break;
    default:
      if (keys.pressed(K::S1)) {
        asked = right = streak = bestStreak = 0;
        nextQuestion();
      } else if (keys.released(K::S2)) {
        phase = Phase::Setup;
        refreshWhole();
      }
      break;
  }
}

// ---- Drawing ----

void MathActivity::draw() {
  switch (phase) {
    case Phase::Setup:
      drawSetup();
      break;
    case Phase::Done:
      drawDone();
      break;
    default:
      drawQuestion();
      break;
  }
}

void MathActivity::drawSetup() {
  const Rect c = content();
  int y = c.y + 14;
  renderer.drawText(NOTOSANS_18_FONT_ID, 28, y, "Math cards", true, EpdFontFamily::BOLD);
  y += lineHeight(NOTOSANS_18_FONT_ID) + 6;
  text(UI_10_FONT_ID, 28, y, "Pick a kind of sum and a level. Ten questions a round.");
  y += 36;
  char lb[24];
  drawMenuRow(Rect{28, y, c.width - 56, 44}, "Kind", modeLabel(mode), setupRow == 0);
  drawMenuRow(Rect{28, y + 56, c.width - 56, 44}, "Level", levelLabel(mode, level, lb, sizeof lb), setupRow == 1);
  drawMenuRow(Rect{28, y + 112, c.width - 56, 44}, "Start", nullptr, setupRow == 2);
  y += 180;
  const X3AppsStore& st = X3APPS;
  char buf[48];
  if (st.mathBest[mode]) {
    snprintf(buf, sizeof buf, "Best round in %s: %d of 10", modeLabel(mode), st.mathBest[mode]);
    text(UI_10_FONT_ID, 28, y, buf);
  }
}

void MathActivity::drawQuestion() {
  const Rect c = content();
  char buf[48];
  int y = c.y + 10;
  snprintf(buf, sizeof buf, "Question %d of %d", asked + (phase == Phase::Question ? 1 : 0), ROUND);
  text(UI_10_FONT_ID, 24, y, buf, true, true);
  snprintf(buf, sizeof buf, "Streak %d", streak);
  textRight(UI_10_FONT_ID, c.width - 24, y, buf);
  y += 40;
  if (caption[0]) textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, caption);
  y += 40;
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 60}, prompt, true, true);
  y += 110;
  const int n = compare ? 3 : 4;
  const int bw = compare ? 110 : (c.width - 48 - 3 * 12) / 2;
  const int bh = 84;
  for (int i = 0; i < n; ++i) {
    int x, yy;
    if (compare) {
      x = (c.width - 3 * bw - 2 * 16) / 2 + i * (bw + 16);
      yy = y;
    } else {
      x = 24 + (i % 2) * (bw + 12);
      yy = y + (i / 2) * (bh + 12);
    }
    const bool correct = i == answerIndex;
    const bool reveal = phase == Phase::Feedback;
    const bool fill = reveal && correct;
    renderer.fillRect(x, yy, bw, bh, fill);
    renderer.drawRect(x, yy, bw, bh, reveal && picked == i && !correct ? 5 : 2, true);
    if (compare) {
      snprintf(buf, sizeof buf, "%s", choices[i] < 0 ? "<" : (choices[i] == 0 ? "=" : ">"));
    } else {
      snprintf(buf, sizeof buf, "%d", choices[i]);
    }
    textCentered(NOTOSANS_18_FONT_ID, Rect{x, yy, bw, bh}, buf, !fill, true);
    snprintf(buf, sizeof buf, "B%d", i + 1);
    text(SMALL_FONT_ID, x + 6, yy + 4, buf, !fill);
  }
  y += compare ? bh + 30 : 2 * bh + 42;
  if (phase == Phase::Feedback) {
    const bool ok = picked == answerIndex;
    if (ok) {
      static const char* const PRAISE[4] = {"Yes!", "Correct!", "Great!", "Nice one!"};
      textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, PRAISE[asked % 4], true, true);
    } else {
      snprintf(buf, sizeof buf, "The answer is %s",
               compare ? (answerValue < 0 ? "<" : (answerValue == 0 ? "=" : ">")) : "shown in black");
      textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, buf, true, true);
    }
  }
}

void MathActivity::drawDone() {
  const Rect c = content();
  int y = c.y + 30;
  char buf[48];
  const int s = stars();
  snprintf(buf, sizeof buf, "%s %s %s", s >= 1 ? "*" : "-", s >= 2 ? "*" : "-", s >= 3 ? "*" : "-");
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, buf, true, true);
  y += 56;
  snprintf(buf, sizeof buf, "%d of %d", right, ROUND);
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, buf, true, true);
  y += 56;
  snprintf(buf, sizeof buf, "Best streak %d", bestStreak);
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, buf);
  y += 40;
  char lb[24];
  snprintf(buf, sizeof buf, "%s, %s", modeLabel(mode), levelLabel(mode, level, lb, sizeof lb));
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, buf);
  const X3AppsStore& st = X3APPS;
  if (st.mathBest[mode] == right && right > 0)
    textCentered(UI_12_FONT_ID, Rect{0, y + 30, c.width, 24}, "New best!", true, true);
  textCentered(UI_10_FONT_ID, Rect{0, c.y + c.height - 30, c.width, 20}, "Select again  |  Back: menu");
}
