#include "TriviaActivity.h"

#include <esp_random.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "BibleActivity.h"
#include "BibleData.h"
#include "TextPage.h"
#include "TriviaBank.h"
#include "X3AppsStore.h"
#include "activities/ActivityManager.h"
#include "fontIds.h"

using K = AppInput;

namespace trivia {
const char* sectionName(const int s) {
  static const char* const N[] = {"Law", "History", "Poetry & Wisdom", "Prophets", "Gospels", "Acts & Letters"};
  return s >= 0 && s < 6 ? N[s] : "All sections";
}
const char* sectionShort(const int s) {
  static const char* const N[] = {"Law", "History", "Wisdom", "Prophets", "Gospels", "Acts-Rev"};
  return s >= 0 && s < 6 ? N[s] : "All";
}
}  // namespace trivia

namespace {
const char* const HOME_ITEMS[] = {"Play 10",       "Choose section", "Difficulty",
                                  "Review missed", "Progress",       "Exit to home"};
const char* const MENU_ITEMS[] = {"Resume", "Quit this round", "Exit to home"};
const char* const DIFF_ITEMS[] = {"Mixed", "Easy", "Medium", "Hard"};
const char* const SECTION_ITEMS[] = {"All sections", "Law",     "History",       "Poetry & Wisdom",
                                     "Prophets",     "Gospels", "Acts & Letters"};
}  // namespace

void TriviaActivity::onEnter() {
  X3AppActivity::onEnter();
  loadProgress();
  if (screen != Screen::Feedback) screen = Screen::Home;
}

void TriviaActivity::onExit() {
  saveProgress();
  delete[] seen;
  seen = nullptr;
  X3AppActivity::onExit();
}

void TriviaActivity::setSeen(const int q, const bool v) {
  if (!seen) return;
  if (v) {
    seen[q >> 3] |= 1 << (q & 7);
  } else {
    seen[q >> 3] &= ~(1 << (q & 7));
  }
}

void TriviaActivity::loadProgress() {
  seenBytes = (trivia::BANK_COUNT + 7) / 8;
  if (!seen) seen = new uint8_t[seenBytes];
  memset(seen, 0, seenBytes);
  const X3AppsStore& st = X3APPS;
  const std::string& hex = st.triviaSeen;
  for (int i = 0; i < seenBytes && 2 * i + 1 < static_cast<int>(hex.size()); ++i) {
    char b[3] = {hex[2 * i], hex[2 * i + 1], 0};
    seen[i] = strtol(b, nullptr, 16);
  }
  difficulty = st.triviaDifficulty < 4 ? st.triviaDifficulty : 0;
}

void TriviaActivity::saveProgress() {
  if (!seen) return;
  X3AppsStore& st = X3APPS;
  std::string hex;
  char b[3];
  for (int i = 0; i < seenBytes; ++i) {
    snprintf(b, sizeof b, "%02x", seen[i]);
    hex += b;
  }
  st.triviaSeen = hex;
  st.triviaDifficulty = difficulty;
  st.saveToFile();
}

const char* TriviaActivity::subtitle() const {
  if (screen == Screen::Question || screen == Screen::Feedback || screen == Screen::Menu) {
    snprintf(subtitleBuf, sizeof subtitleBuf, "Question %d of %d  |  score %d", index + 1, count, score);
    return subtitleBuf;
  }
  snprintf(subtitleBuf, sizeof subtitleBuf, "%d questions  |  %s  |  %s", trivia::BANK_COUNT,
           trivia::sectionShort(section), DIFF_ITEMS[difficulty]);
  return subtitleBuf;
}

X3AppActivity::SoftKeys TriviaActivity::softKeys() const {
  switch (screen) {
    case Screen::Home:
    case Screen::Sections:
    case Screen::Difficulty:
      return {"", "", "Up", "Down", "Select", screen == Screen::Home ? "Exit" : "Back"};
    case Screen::Question:
      return {"Pick 1", "Pick 2", "Pick 3", "Pick 4", "", "Menu"};
    case Screen::Feedback:
      return {"", "", "Read it", "", index + 1 < count ? "Next" : "Finish", "Menu"};
    case Screen::Menu:
      return {"", "", "Up", "Down", "Choose", "Resume"};
    case Screen::End:
      return {"", "", "", "", "Play again", "Home"};
    default:
      return {"", "", "", "", "", "Back"};
  }
}

bool TriviaActivity::matches(const int q) const {
  const trivia::Question& b = trivia::BANK[q];
  return (section < 0 || b.section == section) && (difficulty == 0 || b.level == difficulty);
}

int TriviaActivity::bankCountIn(const int sec) const {
  int n = 0;
  for (int q = 0; q < trivia::BANK_COUNT; ++q) n += sec < 0 || trivia::BANK[q].section == sec;
  return n;
}

void TriviaActivity::startRound() {
  review = false;
  count = 0;
  // Unseen matching questions first; when they run out, start a new cycle for this pool.
  int pool = 0, unseen = 0;
  for (int q = 0; q < trivia::BANK_COUNT; ++q) {
    if (!matches(q)) continue;
    ++pool;
    unseen += !isSeen(q);
  }
  if (pool == 0) {
    snprintf(notice, sizeof notice, "No questions match that filter");
    screen = Screen::Home;
    refreshWhole();
    return;
  }
  if (unseen < ROUND && unseen < pool) {
    for (int q = 0; q < trivia::BANK_COUNT; ++q) {
      if (matches(q)) setSeen(q, false);
    }
  }
  // Reservoir-sample up to ROUND unseen questions.
  int seenCount = 0;
  for (int q = 0; q < trivia::BANK_COUNT; ++q) {
    if (!matches(q) || isSeen(q)) continue;
    if (count < ROUND) {
      items[count++] = q;
    } else {
      const int r = esp_random() % (seenCount + 1);
      if (r < ROUND) items[r] = q;
    }
    ++seenCount;
  }
  for (int i = 0; i < count; ++i) setSeen(items[i], true);
  // Shuffle order and choices.
  for (int i = count - 1; i > 0; --i) {
    const int j = esp_random() % (i + 1);
    const uint16_t t = items[i];
    items[i] = items[j];
    items[j] = t;
  }
  for (int i = 0; i < count; ++i) {
    for (int k = 0; k < 4; ++k) choiceOrder[i][k] = k;
    for (int k = 3; k > 0; --k) {
      const int j = esp_random() % (k + 1);
      const uint8_t t = choiceOrder[i][k];
      choiceOrder[i][k] = choiceOrder[i][j];
      choiceOrder[i][j] = t;
    }
  }
  index = 0;
  picked = -1;
  score = 0;
  missedCount = 0;
  screen = Screen::Question;
  refreshWhole();
}

void TriviaActivity::startReview() {
  const std::string& m = X3APPS.triviaMissed;
  count = 0;
  size_t pos = 0;
  while (pos < m.size() && count < ROUND) {
    const int q = atoi(m.c_str() + pos);
    if (q >= 0 && q < trivia::BANK_COUNT) items[count++] = q;
    const size_t comma = m.find(',', pos);
    if (comma == std::string::npos) break;
    pos = comma + 1;
  }
  if (count == 0) {
    snprintf(notice, sizeof notice, "Nothing to review: no missed questions");
    screen = Screen::Home;
    refreshWhole();
    return;
  }
  review = true;
  for (int i = 0; i < count; ++i) {
    for (int k = 0; k < 4; ++k) choiceOrder[i][k] = k;
    for (int k = 3; k > 0; --k) {
      const int j = esp_random() % (k + 1);
      const uint8_t t = choiceOrder[i][k];
      choiceOrder[i][k] = choiceOrder[i][j];
      choiceOrder[i][j] = t;
    }
  }
  index = 0;
  picked = -1;
  score = 0;
  missedCount = 0;
  screen = Screen::Question;
  refreshWhole();
}

int TriviaActivity::correctSlot() const {
  for (int k = 0; k < 4; ++k) {
    if (choiceOrder[index][k] == 0) return k;
  }
  return 0;
}

void TriviaActivity::recordMissed(const int q, const bool missed) {
  X3AppsStore& st = X3APPS;
  // Remove q from the list, then append when missed.
  std::string out;
  size_t pos = 0;
  const std::string& m = st.triviaMissed;
  while (pos < m.size()) {
    const int v = atoi(m.c_str() + pos);
    const size_t comma = m.find(',', pos);
    if (v != q) {
      if (!out.empty()) out += ",";
      out += std::to_string(v);
    }
    if (comma == std::string::npos) break;
    pos = comma + 1;
  }
  if (missed) {
    if (!out.empty()) out += ",";
    out += std::to_string(q);
  }
  st.triviaMissed = out;
}

void TriviaActivity::answer(const int slot) {
  if (picked >= 0) return;
  picked = slot;
  const int q = items[index];
  const bool correct = slot == correctSlot();
  X3AppsStore& st = X3APPS;
  const int sec = trivia::BANK[q].section;
  ++st.triviaAttempts[sec];
  if (correct) {
    ++st.triviaRight[sec];
    ++score;
  } else if (missedCount < ROUND) {
    missedThisRound[missedCount++] = q;
  }
  recordMissed(q, !correct);
  screen = Screen::Feedback;
  refreshWhole();
}

void TriviaActivity::next() {
  if (index + 1 < count) {
    ++index;
    picked = -1;
    screen = Screen::Question;
  } else {
    X3AppsStore& st = X3APPS;
    if (score > st.triviaBest) st.triviaBest = score;
    saveProgress();
    screen = Screen::End;
  }
  refreshWhole();
}

// ---- Input ----

void TriviaActivity::handleInput() {
  switch (screen) {
    case Screen::Home:
      if (keys.repeat(K::B3)) {
        homeRow = (homeRow + 5) % 6;
      } else if (keys.repeat(K::B4)) {
        homeRow = (homeRow + 1) % 6;
      } else if (keys.pressed(K::S1)) {
        notice[0] = 0;
        switch (homeRow) {
          case 0:
            startRound();
            return;
          case 1:
            sectionRow = section + 1;
            screen = Screen::Sections;
            break;
          case 2:
            difficultyRow = difficulty;
            screen = Screen::Difficulty;
            break;
          case 3:
            startReview();
            return;
          case 4:
            screen = Screen::Progress;
            break;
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
    case Screen::Sections:
      if (keys.repeat(K::B3)) {
        sectionRow = (sectionRow + 6) % 7;
      } else if (keys.repeat(K::B4)) {
        sectionRow = (sectionRow + 1) % 7;
      } else if (keys.pressed(K::S1)) {
        section = sectionRow - 1;
        startRound();
        return;
      } else if (keys.released(K::S2)) {
        screen = Screen::Home;
      } else {
        return;
      }
      refreshWhole();
      break;
    case Screen::Difficulty:
      if (keys.repeat(K::B3)) {
        difficultyRow = (difficultyRow + 3) % 4;
      } else if (keys.repeat(K::B4)) {
        difficultyRow = (difficultyRow + 1) % 4;
      } else if (keys.pressed(K::S1)) {
        difficulty = difficultyRow;
        screen = Screen::Home;
      } else if (keys.released(K::S2)) {
        screen = Screen::Home;
      } else {
        return;
      }
      refreshWhole();
      break;
    case Screen::Question:
      if (keys.pressed(K::B1)) {
        answer(0);
      } else if (keys.pressed(K::B2)) {
        answer(1);
      } else if (keys.pressed(K::B3)) {
        answer(2);
      } else if (keys.pressed(K::B4)) {
        answer(3);
      } else if (keys.released(K::S2)) {
        menuRow = 0;
        screen = Screen::Menu;
        refreshWhole();
      }
      break;
    case Screen::Feedback:
      if (keys.pressed(K::S1)) {
        next();
      } else if (keys.pressed(K::B3)) {
        // Open the Bible at the reference's chapter.
        const trivia::Question& q = trivia::BANK[items[index]];
        char name[32];
        int chapter = 1;
        const char* sp = strrchr(q.ref, ' ');
        if (sp) {
          const int n = sp - q.ref < 31 ? sp - q.ref : 31;
          memcpy(name, q.ref, n);
          name[n] = 0;
          chapter = atoi(sp + 1);
          int book = -1;
          for (int b = 0; b < 66; ++b) {
            if (!strcmp(name, bible::bookName(b)) || (b == 18 && !strcmp(name, "Psalm")) ||
                (b == 21 && !strcmp(name, "Song of Songs")))
              book = b;
          }
          if (book >= 0) {
            saveProgress();
            activityManager.pushActivity(
                std::make_unique<BibleActivity>(renderer, mappedInput, book, chapter > 0 ? chapter : 1));
          }
        }
      } else if (keys.released(K::S2)) {
        menuRow = 0;
        screen = Screen::Menu;
        refreshWhole();
      }
      break;
    case Screen::Menu:
      if (keys.repeat(K::B3)) {
        menuRow = (menuRow + 2) % 3;
      } else if (keys.repeat(K::B4)) {
        menuRow = (menuRow + 1) % 3;
      } else if (keys.released(K::S2)) {
        screen = picked >= 0 ? Screen::Feedback : Screen::Question;
      } else if (keys.pressed(K::S1)) {
        if (menuRow == 0) {
          screen = picked >= 0 ? Screen::Feedback : Screen::Question;
        } else if (menuRow == 1) {
          saveProgress();
          screen = Screen::Home;
        } else {
          finish();
          return;
        }
      } else {
        return;
      }
      refreshWhole();
      break;
    case Screen::End:
      if (keys.pressed(K::S1)) {
        if (review) {
          startReview();
        } else {
          startRound();
        }
      } else if (keys.released(K::S2)) {
        screen = Screen::Home;
        refreshWhole();
      }
      break;
    case Screen::Progress:
      if (keys.released(K::S2) || keys.pressed(K::S1)) {
        screen = Screen::Home;
        refreshWhole();
      }
      break;
  }
}

// ---- Drawing ----

void TriviaActivity::draw() {
  switch (screen) {
    case Screen::Home:
      drawHome();
      break;
    case Screen::Sections:
      drawHome();
      drawList("Section", SECTION_ITEMS, 7, sectionRow);
      break;
    case Screen::Difficulty:
      drawHome();
      drawList("Difficulty", DIFF_ITEMS, 4, difficultyRow);
      break;
    case Screen::Question:
    case Screen::Feedback:
      drawQuestion();
      break;
    case Screen::Menu:
      drawQuestion();
      drawMenu();
      break;
    case Screen::End:
      drawEnd();
      break;
    default:
      drawProgress();
      break;
  }
}

void TriviaActivity::drawHome() {
  const Rect c = content();
  int y = c.y + 10;
  renderer.drawText(NOTOSANS_18_FONT_ID, 28, y, "Bible Trivia", true, EpdFontFamily::BOLD);
  y += lineHeight(NOTOSANS_18_FONT_ID) + 4;
  char buf[64];
  snprintf(buf, sizeof buf, "%d questions in six sections. Rounds of 10.", trivia::BANK_COUNT);
  text(UI_10_FONT_ID, 28, y, buf);
  y += 32;
  for (int i = 0; i < 6; ++i) {
    const char* value = i == 1 ? trivia::sectionShort(section) : (i == 2 ? DIFF_ITEMS[difficulty] : nullptr);
    drawMenuRow(Rect{28, y, c.width - 56, 44}, HOME_ITEMS[i], value, i == homeRow);
    y += 52;
  }
  y += 10;
  const X3AppsStore& st = X3APPS;
  int right = 0, attempts = 0;
  for (int s = 0; s < 6; ++s) {
    right += st.triviaRight[s];
    attempts += st.triviaAttempts[s];
  }
  snprintf(buf, sizeof buf, "All time: %d of %d right (%d%%)  |  best round %d", right, attempts,
           attempts ? right * 100 / attempts : 0, st.triviaBest);
  text(UI_10_FONT_ID, 28, y, buf);
  text(UI_10_FONT_ID, 28, y + 24, notice, true, true);
}

void TriviaActivity::drawList(const char* heading, const char* const* rows, const int n, const int selected) {
  const int rowH = 40;
  const Rect in = panel(380, 70 + n * (rowH + 8), heading);
  for (int i = 0; i < n; ++i)
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, rows[i], nullptr, i == selected);
}

void TriviaActivity::drawQuestion() {
  const Rect c = content();
  const trivia::Question& q = trivia::BANK[items[index]];
  int y = c.y + 8;
  char buf[48];
  snprintf(buf, sizeof buf, "%s  |  %s", trivia::sectionShort(q.section), DIFF_ITEMS[q.level]);
  text(UI_10_FONT_ID, 24, y, buf, true, true);
  y += 24;
  TextPage tp(renderer, NOTOSANS_16_FONT_ID, c.width - 48, 130, 6);
  std::string question(q.question);
  tp.draw(question, 0, 24, y);
  y += 136;
  const int boxH = 56;
  for (int k = 0; k < 4; ++k) {
    const int which = choiceOrder[index][k];
    const char* label = which == 0 ? q.answer : q.wrong[which - 1];
    const bool isCorrect = which == 0;
    const bool showResult = picked >= 0;
    const bool highlight = showResult ? isCorrect : false;
    const bool wrongPick = showResult && picked == k && !isCorrect;
    renderer.fillRect(24, y, c.width - 48, boxH, highlight);
    renderer.drawRect(24, y, c.width - 48, boxH, wrongPick ? 4 : 2, true);
    snprintf(buf, sizeof buf, "%d", k + 1);
    text(UI_12_FONT_ID, 36, y + (boxH - fontH()) / 2, buf, !highlight, true);
    // Wrap long answers to two lines.
    TextPage ap(renderer, UI_12_FONT_ID, c.width - 110, boxH - 6, 2);
    std::string a(label);
    std::vector<uint32_t> p;
    ap.paginate(a, p);
    if (highlight) {
      // White text on black: draw via the inverted-colour helper.
      const int lw = textWidth(UI_12_FONT_ID, label, true);
      if (lw <= c.width - 110) {
        text(UI_12_FONT_ID, 64, y + (boxH - fontH()) / 2, label, false, true);
      } else {
        text(UI_12_FONT_ID, 64, y + 4, label, false, true);
      }
    } else {
      ap.draw(a, 0, 64, y + (p.size() > 1 ? 4 : (boxH - fontH()) / 2), false);
    }
    if (wrongPick) textRight(UI_10_FONT_ID, c.width - 32, y + 4, "your pick", true, true);
    y += boxH + 8;
  }
  y += 4;
  if (picked >= 0) {
    const bool correct = picked == correctSlot();
    text(UI_12_FONT_ID, 24, y, correct ? "Correct!" : "Not quite.", true, true);
    snprintf(buf, sizeof buf, "%s", q.ref);
    textRight(UI_12_FONT_ID, c.width - 24, y, buf, true, true);
    y += 28;
    TextPage fp(renderer, UI_10_FONT_ID, c.width - 48, c.y + c.height - y - 4, 3);
    std::string fact(q.fact);
    fp.draw(fact, 0, 24, y);
  } else {
    text(UI_10_FONT_ID, 24, y, "Answer with the top side key, bottom side key, Left or Right.");
  }
}

void TriviaActivity::drawEnd() {
  const Rect c = content();
  int y = c.y + 24;
  char buf[64];
  const int tenths = count ? score * 10 / count : 0;
  const int stars = tenths >= 8 ? 3 : (tenths >= 6 ? 2 : (tenths >= 4 ? 1 : 0));
  snprintf(buf, sizeof buf, "%s %s %s", stars >= 1 ? "*" : "-", stars >= 2 ? "*" : "-", stars >= 3 ? "*" : "-");
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, buf, true, true);
  y += 50;
  snprintf(buf, sizeof buf, "%d of %d", score, count);
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, buf, true, true);
  y += 50;
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24},
               review ? "Review round" : (section < 0 ? "All sections" : trivia::sectionName(section)));
  y += 40;
  if (missedCount) {
    text(UI_12_FONT_ID, 24, y, "Missed this round:", true, true);
    y += 28;
    for (int i = 0; i < missedCount && y < c.y + c.height - 60; ++i) {
      const trivia::Question& q = trivia::BANK[missedThisRound[i]];
      snprintf(buf, sizeof buf, "%s  (%s)", q.answer, q.ref);
      text(UI_10_FONT_ID, 36, y, buf);
      y += 22;
    }
  } else {
    textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, "Nothing missed. Well done!");
  }
  textCentered(UI_10_FONT_ID, Rect{0, c.y + c.height - 30, c.width, 20}, "Select: play again  |  Back: home");
}

void TriviaActivity::drawProgress() {
  const Rect c = content();
  const X3AppsStore& st = X3APPS;
  int y = c.y + 10;
  renderer.drawText(NOTOSANS_18_FONT_ID, 28, y, "Progress", true, EpdFontFamily::BOLD);
  y += lineHeight(NOTOSANS_18_FONT_ID) + 12;
  text(UI_10_FONT_ID, 28, y, "Section", true, true);
  text(UI_10_FONT_ID, 230, y, "Right / answered", true, true);
  textRight(UI_10_FONT_ID, c.width - 28, y, "Questions", true, true);
  y += 26;
  renderer.fillRect(28, y, c.width - 56, 2, true);
  y += 8;
  char buf[48];
  for (int s = 0; s < 6; ++s) {
    text(UI_12_FONT_ID, 28, y, trivia::sectionName(s));
    const int a = st.triviaAttempts[s];
    snprintf(buf, sizeof buf, "%d / %d  (%d%%)", st.triviaRight[s], a, a ? st.triviaRight[s] * 100 / a : 0);
    text(UI_12_FONT_ID, 230, y, buf);
    snprintf(buf, sizeof buf, "%d", bankCountIn(s));
    textRight(UI_12_FONT_ID, c.width - 28, y, buf);
    y += 30;
  }
  renderer.fillRect(28, y, c.width - 56, 2, true);
  y += 12;
  int missed = 0;
  for (const char ch : st.triviaMissed) missed += ch == ',';
  if (!st.triviaMissed.empty()) ++missed;
  snprintf(buf, sizeof buf, "Missed and not yet corrected: %d", missed);
  text(UI_12_FONT_ID, 28, y, buf);
  y += 28;
  snprintf(buf, sizeof buf, "Best round: %d of 10", st.triviaBest);
  text(UI_12_FONT_ID, 28, y, buf);
  textCentered(UI_10_FONT_ID, Rect{0, c.y + c.height - 30, c.width, 20}, "Back");
}

void TriviaActivity::drawMenu() {
  const int rowH = 40;
  const Rect in = panel(360, 70 + 3 * (rowH + 8), "Paused");
  for (int i = 0; i < 3; ++i)
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, MENU_ITEMS[i], nullptr, i == menuRow);
}
