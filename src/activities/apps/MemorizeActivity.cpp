#include "MemorizeActivity.h"

#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "TextPage.h"
#include "VerseService.h"
#include "X3AppsStore.h"
#include "fontIds.h"

using K = AppInput;

namespace {
// Shorter, well-known verses from the built-in list (indices into votd::VERSES).
const uint8_t LIBRARY[] = {1, 2, 3, 0, 16, 33, 22, 11, 8, 10, 7, 5, 14, 15, 17, 20, 24, 26, 27, 29, 31, 35, 36, 19};
constexpr int LIBRARY_COUNT = sizeof(LIBRARY) / sizeof(LIBRARY[0]);
}  // namespace

void MemorizeActivity::onEnter() {
  X3AppActivity::onEnter();
  phase = Phase::Pick;
}

const char* MemorizeActivity::subtitle() const {
  if (phase == Phase::Pick) return "Rebuild a verse word by word";
  snprintf(subtitleBuf, sizeof subtitleBuf, "%s  |  score %d", votd::VERSES[verse].ref, score());
  return subtitleBuf;
}

X3AppActivity::SoftKeys MemorizeActivity::softKeys() const {
  switch (phase) {
    case Phase::Pick:
      return {"Random", "", "Up", "Down", "Start", "Exit"};
    case Phase::Play:
      return {"< Prev", "Next >", "Undo", "Hint", "Place", "Verses"};
    default:
      return {"", "", "Retry", "Random", "Next verse", "Verses"};
  }
}

void MemorizeActivity::chunkText(const int k, char* out, const int cap) const {
  const char* t = votd::VERSES[verse].text;
  const int len = chunkEnd[k] - chunkStart[k];
  const int n = len < cap - 1 ? len : cap - 1;
  memcpy(out, t + chunkStart[k], n);
  out[n] = 0;
}

bool MemorizeActivity::sameText(const int a, const int b) const {
  char x[64], y[64];
  chunkText(a, x, sizeof x);
  chunkText(b, y, sizeof y);
  return strcmp(x, y) == 0;
}

void MemorizeActivity::start(const int v) {
  verse = v;
  const char* t = votd::VERSES[v].text;
  // Word boundaries.
  uint16_t wordStart[80], wordEnd[80];
  int words = 0;
  const int n = strlen(t);
  for (int i = 0; i < n && words < 80;) {
    while (i < n && t[i] == ' ') ++i;
    if (i >= n) break;
    wordStart[words] = i;
    while (i < n && t[i] != ' ') ++i;
    wordEnd[words++] = i;
  }
  const int size = (words + 11) / 12 > 0 ? (words + 11) / 12 : 1;
  chunkCount = 0;
  for (int w = 0; w < words && chunkCount < MAX_CHUNKS; w += size) {
    const int last = w + size - 1 < words - 1 ? w + size - 1 : words - 1;
    chunkStart[chunkCount] = wordStart[w];
    chunkEnd[chunkCount] = wordEnd[last];
    ++chunkCount;
  }
  // Shuffle until the order differs from the original.
  bool same = true;
  for (int tries = 0; tries < 20 && same; ++tries) {
    for (int i = 0; i < chunkCount; ++i) bank[i] = i;
    for (int i = chunkCount - 1; i > 0; --i) {
      const int j = esp_random() % (i + 1);
      const uint8_t tmp = bank[i];
      bank[i] = bank[j];
      bank[j] = tmp;
    }
    same = chunkCount > 1;
    for (int i = 0; i < chunkCount && same; ++i) same = bank[i] == i;
  }
  bankCount = chunkCount;
  placedCount = 0;
  wrongPending = false;
  bankCursor = 0;
  mistakes = hints = 0;
  hintChunk = -1;
  snprintf(message, sizeof message, "Build the verse from the start.");
  phase = Phase::Play;
  refreshWhole();
}

void MemorizeActivity::place() {
  if (bankCount == 0) return;
  if (wrongPending) {
    snprintf(message, sizeof message, "Press Left to undo the wrong piece first.");
    return;
  }
  const int idx = bank[bankCursor];
  for (int i = bankCursor; i + 1 < bankCount; ++i) bank[i] = bank[i + 1];
  --bankCount;
  placed[placedCount++] = idx;
  hintChunk = -1;
  if (sameText(idx, placedCount - 1)) {
    static const char* const OK[] = {"Yes!", "Correct.", "Well done.", "Keep going."};
    snprintf(message, sizeof message, "%s", OK[esp_random() % 4]);
    if (placedCount == chunkCount) {
      X3AppsStore& st = X3APPS;
      ++st.wins[X3AppsStore::MEMORIZE];
      st.saveToFile();
      phase = Phase::Done;
    }
  } else {
    wrongPending = true;
    ++mistakes;
    snprintf(message, sizeof message, "Not quite. Left undoes (-10)");
  }
  if (bankCursor >= bankCount) bankCursor = bankCount ? bankCount - 1 : 0;
}

void MemorizeActivity::undo() {
  if (placedCount == 0) return;
  const int last = placed[--placedCount];
  const int at = bankCursor < bankCount ? bankCursor : bankCount;
  for (int i = bankCount; i > at; --i) bank[i] = bank[i - 1];
  bank[at] = last;
  ++bankCount;
  wrongPending = false;
  snprintf(message, sizeof message, "Undone.");
}

void MemorizeActivity::hint() {
  if (wrongPending || placedCount >= chunkCount) return;
  for (int i = 0; i < bankCount; ++i) {
    if (sameText(bank[i], placedCount)) {
      bankCursor = i;
      hintChunk = bank[i];
      ++hints;
      snprintf(message, sizeof message, "Hint: the next piece is highlighted (-5)");
      return;
    }
  }
}

void MemorizeActivity::handleInput() {
  switch (phase) {
    case Phase::Pick:
      if (keys.repeat(K::B4)) {
        listRow = (listRow + 1) % LIBRARY_COUNT;
      } else if (keys.repeat(K::B3)) {
        listRow = (listRow + LIBRARY_COUNT - 1) % LIBRARY_COUNT;
      } else if (keys.pressed(K::B1)) {
        listRow = esp_random() % LIBRARY_COUNT;
        start(LIBRARY[listRow]);
        return;
      } else if (keys.pressed(K::S1)) {
        start(LIBRARY[listRow]);
        return;
      } else if (keys.released(K::S2)) {
        finish();
        return;
      } else {
        return;
      }
      refreshWhole();
      break;
    case Phase::Play:
      if (keys.repeat(K::B1)) {
        if (bankCount) bankCursor = (bankCursor + bankCount - 1) % bankCount;
      } else if (keys.repeat(K::B2)) {
        if (bankCount) bankCursor = (bankCursor + 1) % bankCount;
      } else if (keys.pressed(K::B3)) {
        undo();
      } else if (keys.pressed(K::B4)) {
        hint();
      } else if (keys.pressed(K::S1)) {
        place();
      } else if (keys.released(K::S2)) {
        phase = Phase::Pick;
      } else {
        return;
      }
      refreshWhole();
      break;
    default:
      if (keys.pressed(K::B3)) {
        start(verse);
      } else if (keys.pressed(K::B4)) {
        listRow = esp_random() % LIBRARY_COUNT;
        start(LIBRARY[listRow]);
      } else if (keys.pressed(K::S1)) {
        listRow = (listRow + 1) % LIBRARY_COUNT;
        start(LIBRARY[listRow]);
      } else if (keys.released(K::S2)) {
        phase = Phase::Pick;
        refreshWhole();
      }
      break;
  }
}

// ---- Drawing ----

void MemorizeActivity::draw() {
  switch (phase) {
    case Phase::Pick:
      drawPick();
      break;
    case Phase::Play:
      drawPlay();
      break;
    default:
      drawDone();
      break;
  }
}

void MemorizeActivity::drawPick() {
  const Rect c = content();
  int y = c.y + 10;
  renderer.drawText(NOTOSANS_18_FONT_ID, 28, y, "Memorize", true, EpdFontFamily::BOLD);
  y += lineHeight(NOTOSANS_18_FONT_ID) + 4;
  text(UI_10_FONT_ID, 28, y, "Rebuild each verse word by word. The top side key picks one at random.");
  y += 30;
  const int rowH = 44, visible = 11;
  int start = listRow - 5;
  if (start > LIBRARY_COUNT - visible) start = LIBRARY_COUNT - visible;
  if (start < 0) start = 0;
  for (int k = 0; k < visible && start + k < LIBRARY_COUNT; ++k) {
    const int i = start + k;
    const bool sel = i == listRow;
    renderer.fillRect(28, y, c.width - 56, rowH, sel);
    renderer.drawRect(28, y, c.width - 56, rowH, 2, true);
    text(UI_12_FONT_ID, 42, y + (rowH - fontH()) / 2, votd::VERSES[LIBRARY[i]].ref, !sel, sel);
    y += rowH + 4;
  }
}

void MemorizeActivity::drawPlay() {
  const Rect c = content();
  int y = c.y + 8;
  renderer.drawText(NOTOSANS_18_FONT_ID, 24, y, votd::VERSES[verse].ref, true, EpdFontFamily::BOLD);
  char buf[64];
  snprintf(buf, sizeof buf, "%d/%d", placedCount, chunkCount);
  textRight(UI_12_FONT_ID, c.width - 24, y + 6, buf, true, true);
  y += lineHeight(NOTOSANS_18_FONT_ID) + 8;
  // The verse so far: one string, the wrong piece in brackets.
  std::string built;
  for (int i = 0; i < placedCount; ++i) {
    char piece[64];
    chunkText(placed[i], piece, sizeof piece);
    const bool wrong = wrongPending && i == placedCount - 1;
    if (wrong) built += "[";
    built += piece;
    if (wrong) built += "]";
    built += " ";
  }
  if (placedCount < chunkCount && !wrongPending) built += "______";
  const int boxH = 250;
  renderer.drawRect(24, y, c.width - 48, boxH, 3, true);
  TextPage tp(renderer, NOTOSANS_14_FONT_ID, c.width - 76, boxH - 20, 6);
  tp.draw(built, 0, 38, y + 10);
  y += boxH + 8;
  text(UI_12_FONT_ID, 24, y, message, true, true);
  y += 30;
  text(UI_10_FONT_ID, 24, y, "WORD BANK", true, true);
  snprintf(buf, sizeof buf, "Mistakes %d  |  Hints %d", mistakes, hints);
  textRight(UI_10_FONT_ID, c.width - 24, y, buf);
  y += 24;
  // Chips laid out in rows.
  int x = 24;
  const int chipH = 32, gap = 6;
  for (int i = 0; i < bankCount; ++i) {
    char piece[64];
    chunkText(bank[i], piece, sizeof piece);
    const int w = textWidth(UI_12_FONT_ID, piece, true) + 20;
    if (x + w > c.width - 24 && x > 24) {
      x = 24;
      y += chipH + gap;
    }
    if (y + chipH > c.y + c.height) break;
    const bool sel = i == bankCursor;
    const bool hinted = hintChunk == bank[i];
    renderer.fillRect(x, y, w, chipH, sel);
    if (hinted && !sel) {
    cards_dashed:
      for (int k = 0; k < w; k += 8) renderer.fillRect(x + k, y, 4, 3, true);
      for (int k = 0; k < w; k += 8) renderer.fillRect(x + k, y + chipH - 3, 4, 3, true);
      renderer.fillRect(x, y, 3, chipH, true);
      renderer.fillRect(x + w - 3, y, 3, chipH, true);
    } else {
      renderer.drawRect(x, y, w, chipH, 2, true);
    }
    text(UI_12_FONT_ID, x + 10, y + (chipH - fontH()) / 2, piece, !sel, true);
    x += w + gap;
  }
}

void MemorizeActivity::drawDone() {
  const Rect c = content();
  int y = c.y + 20;
  char buf[32];
  const int s = stars();
  snprintf(buf, sizeof buf, "%s%s%s", s >= 1 ? "* " : "- ", s >= 2 ? "* " : "- ", s >= 3 ? "*" : "-");
  renderer.drawText(NOTOSANS_18_FONT_ID, 0, y, "", true);
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, buf, true, true);
  y += 50;
  snprintf(buf, sizeof buf, "Score %d", score());
  textCentered(NOTOSANS_18_FONT_ID, Rect{0, y, c.width, 40}, buf, true, true);
  y += 48;
  snprintf(buf, sizeof buf, "%d mistake%s, %d hint%s", mistakes, mistakes == 1 ? "" : "s", hints,
           hints == 1 ? "" : "s");
  textCentered(UI_12_FONT_ID, Rect{0, y, c.width, 24}, buf);
  y += 40;
  renderer.drawRect(24, y, c.width - 48, 300, 3, true);
  TextPage tp(renderer, NOTOSANS_14_FONT_ID, c.width - 80, 240, 6);
  std::string body(votd::VERSES[verse].text);
  const uint32_t end = tp.draw(body, 0, 40, y + 12);
  (void)end;
  snprintf(buf, sizeof buf, "- %s (WEB)", votd::VERSES[verse].ref);
  text(UI_12_FONT_ID, 40, y + 262, buf, true, true);
  textCentered(UI_10_FONT_ID, Rect{0, y + 316, c.width, 20}, "Select: next verse  |  Left: retry  |  Right: random");
}
