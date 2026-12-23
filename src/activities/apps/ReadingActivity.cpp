#include "ReadingActivity.h"

#include <HalStorage.h>

#include <cstdio>
#include <cstring>

#include "AppNet.h"
#include "BibleData.h"
#include "ScriptureClient.h"
#include "X3AppsStore.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "fontIds.h"

using K = AppInput;

namespace {
const char* const TRACK_NAMES[4] = {"Old Testament", "New Testament", "Psalms", "Proverbs"};
constexpr const char* CACHE_DIR = "/.crosspoint/x3reading";
}  // namespace

const char* ReadingActivity::trackName(const int t) { return TRACK_NAMES[t & 3]; }

void ReadingActivity::onEnter() {
  X3AppActivity::onEnter();
  if (fetchPending) {
    fetchPending = false;
    fetchNow();
    return;
  }
  if (aheadPending) {
    aheadPending = false;
    fetchAhead();
    return;
  }
  screen = Screen::Today;
  if (!autoChecked) {
    // First open this visit: top up the offline window without being asked.
    autoChecked = true;
    int books[WINDOW], chapters[WINDOW];
    bool missing[WINDOW];
    if (haveKey() && missingInWindow(books, chapters, missing) > 0) withWifi(true);
  }
}

void ReadingActivity::onExit() {
  X3APPS.saveToFile();
  X3AppActivity::onExit();
}

int ReadingActivity::fontId() const {
  switch (X3APPS.textSize) {
    case 0:
      return NOTOSANS_12_FONT_ID;
    case 2:
      return NOTOSANS_18_FONT_ID;
    default:
      return NOTOSANS_14_FONT_ID;
  }
}

const char* ReadingActivity::subtitle() const {
  int done = 0;
  for (int t = 0; t < 4; ++t) done += readToday(t);
  snprintf(subtitleBuf, sizeof subtitleBuf, "%d of 4 read today  |  %s", done,
           scripture::sourceLabel(static_cast<scripture::Source>(X3APPS.bibleSource)));
  return subtitleBuf;
}

X3AppActivity::SoftKeys ReadingActivity::softKeys() const {
  switch (screen) {
    case Screen::Today:
      return {"< Chapter", "Chapter >", "Up", "Down", "Read", "Menu"};
    case Screen::Reader:
      if (load == Load::Failed) return {"", "", "", "", "Retry", "Back"};
      return {"< Page", "Page >", "< Track", "Track >", readToday(track) ? "Done" : "Mark read", "Back"};
    default:
      return {"", "", "Up", "Down", "Choose", "Back"};
  }
}

// ---- Plan logic ----

bool ReadingActivity::readToday(const int t) const {
  return X3APPS.trackDone[t] == static_cast<uint32_t>(bible::todayNumber());
}

void ReadingActivity::stepForward(const int t, int& book, int& chapter) {
  if (chapter < bible::chapters(book)) {
    ++chapter;
  } else {
    chapter = 1;
    if (t == 2 || t == 3) {
      // Psalms and Proverbs loop.
    } else if (t == 0) {
      do {
        book = (book + 1) % 39;
      } while (book == bible::PSALMS || book == bible::PROVERBS);
    } else {
      book = book + 1 > 65 ? 39 : book + 1;
    }
  }
}

void ReadingActivity::stepBack(const int t, int& book, int& chapter) {
  if (chapter > 1) {
    --chapter;
  } else {
    if (t == 0) {
      do {
        book = (book + 38) % 39;
      } while (book == bible::PSALMS || book == bible::PROVERBS);
    } else if (t == 1) {
      book = book - 1 < 39 ? 65 : book - 1;
    }
    chapter = bible::chapters(book);
  }
}

void ReadingActivity::advance(const int t) const {
  X3AppsStore& st = X3APPS;
  int book = st.trackBook[t], chapter = st.trackChapter[t];
  stepForward(t, book, chapter);
  st.trackBook[t] = book;
  st.trackChapter[t] = chapter;
}

void ReadingActivity::retreat(const int t) const {
  X3AppsStore& st = X3APPS;
  int book = st.trackBook[t], chapter = st.trackChapter[t];
  stepBack(t, book, chapter);
  st.trackBook[t] = book;
  st.trackChapter[t] = chapter;
}

void ReadingActivity::chapterOn(const int t, const int days, int& book, int& chapter) const {
  todayChapter(t, book, chapter);
  for (int d = 0; d < days; ++d) stepForward(t, book, chapter);
}

bool ReadingActivity::haveKey() const {
  const X3AppsStore& st = X3APPS;
  return !(st.bibleSource == 0 ? st.esvKey : st.yvpKey).empty();
}

int ReadingActivity::missingInWindow(int* books, int* chapters, bool* missing) const {
  const bool keep = scripture::storable(static_cast<scripture::Source>(X3APPS.bibleSource));
  int n = 0;
  for (int d = 0; d <= AHEAD_DAYS; ++d) {
    for (int t = 0; t < 4; ++t) {
      const int i = d * 4 + t;
      chapterOn(t, d, books[i], chapters[i]);
      char path[64];
      cachePath(books[i], chapters[i], path, sizeof path);
      missing[i] = keep && !Storage.exists(path);
      n += missing[i];
    }
  }
  // Drop cached chapters outside the window so the card never holds more than the window.
  HalFile dir = Storage.open(CACHE_DIR);
  if (dir && dir.isDirectory()) {
    char name[64], keep[64];
    std::vector<std::string> stale;
    for (HalFile f = dir.openNextFile(); f; f = dir.openNextFile()) {
      f.getName(name, sizeof name);
      f.close();
      bool wanted = false;
      for (int i = 0; i < WINDOW && !wanted; ++i) {
        snprintf(keep, sizeof keep, "h%d_%d_%d.txt", X3APPS.bibleSource, books[i], chapters[i]);
        wanted = strcmp(name, keep) == 0;
      }
      if (!wanted) stale.push_back(std::string(CACHE_DIR) + "/" + name);
    }
    dir.close();
    for (const auto& p : stale) Storage.remove(p.c_str());
  }
  return n;
}

void ReadingActivity::todayChapter(const int t, int& book, int& chapter) const {
  const X3AppsStore& st = X3APPS;
  book = st.trackBook[t];
  chapter = st.trackChapter[t];
  // The bookmark already moved on when read today: today's chapter is the one before it.
  if (readToday(t)) stepBack(t, book, chapter);
}

void ReadingActivity::markDone(const int t) {
  if (readToday(t)) return;
  X3AppsStore& st = X3APPS;
  st.trackDone[t] = bible::todayNumber();
  advance(t);
  st.saveToFile();
}

// ---- Cache ----

bool ReadingActivity::cachePath(const int book, const int chapter, char* out, const int cap) const {
  snprintf(out, cap, "%s/h%d_%d_%d.txt", CACHE_DIR, X3APPS.bibleSource, book, chapter);
  return true;
}

bool ReadingActivity::loadCached(const int book, const int chapter) {
  char path[64];
  cachePath(book, chapter, path, sizeof path);
  HalFile f;
  if (!Storage.openFileForRead("X3R", path, f)) return false;
  chapterText.clear();
  char buf[256];
  while (true) {
    const int n = f.read(reinterpret_cast<uint8_t*>(buf), sizeof buf);
    if (n <= 0) break;
    chapterText.append(buf, n);
    if (chapterText.size() > 60000) break;
  }
  f.close();
  return !chapterText.empty();
}

void ReadingActivity::storeCached(const int book, const int chapter) const {
  if (chapterText.empty()) return;
  Storage.mkdir(CACHE_DIR);
  char path[64];
  cachePath(book, chapter, path, sizeof path);
  HalFile f;
  if (!Storage.openFileForWrite("X3R", path, f)) return;
  f.write(reinterpret_cast<const uint8_t*>(chapterText.data()), chapterText.size());
  f.close();
}

// ---- Input ----

void ReadingActivity::handleInput() {
  switch (screen) {
    case Screen::Today:
      pressToday();
      break;
    case Screen::Reader:
      pressReader();
      break;
    default:
      pressMenu();
      break;
  }
}

void ReadingActivity::pressToday() {
  if (keys.repeat(K::B3)) {
    row = (row + 3) % 4;
  } else if (keys.repeat(K::B4)) {
    row = (row + 1) % 4;
  } else if (keys.repeat(K::B1) || keys.repeat(K::B2)) {
    X3AppsStore& st = X3APPS;
    st.trackDone[row] = 0;  // moving the bookmark by hand clears today's tick
    if (keys.repeat(K::B2)) {
      advance(row);
    } else {
      retreat(row);
    }
    notice[0] = 0;
  } else if (keys.pressed(K::S1)) {
    openReader(row);
    return;
  } else if (keys.released(K::S2)) {
    menuRow = 1;  // S2 then S1 fetches the offline window
    screen = Screen::Menu;
  } else {
    return;
  }
  refreshWhole();
}

void ReadingActivity::pressReader() {
  if (load == Load::Failed) {
    if (keys.pressed(K::S1)) {
      openReader(track);
    } else if (keys.released(K::S2)) {
      screen = Screen::Today;
      refreshWhole();
    }
    return;
  }
  if (keys.repeat(K::B1)) {
    if (page > 0) --page;
  } else if (keys.repeat(K::B2)) {
    if (page + 1 < static_cast<int>(pages.size())) ++page;
  } else if (keys.pressed(K::B3)) {
    openReader((track + 3) % 4);
    return;
  } else if (keys.pressed(K::B4)) {
    openReader((track + 1) % 4);
    return;
  } else if (keys.pressed(K::S1)) {
    if (!readToday(track)) {
      markDone(track);
      snprintf(notice, sizeof notice, "%s marked read", trackName(track));
    }
    screen = Screen::Today;
    row = track;
  } else if (keys.released(K::S2)) {
    screen = Screen::Today;
  } else {
    return;
  }
  refreshWhole();
}

const char* ReadingActivity::menuItem(const int i, char* buf, const int cap) const {
  const X3AppsStore& st = X3APPS;
  switch (i) {
    case 0:
      return "Back";
    case 1:
      return "Fetch today + next 5 days";
    case 2:
      return "Mark all four read today";
    case 3:
      snprintf(buf, cap, "Translation: %s", scripture::sourceMenuLabel(static_cast<scripture::Source>(st.bibleSource)));
      return buf;
    case 4:
      snprintf(buf, cap, "Text size: %s", st.textSize == 0 ? "small" : (st.textSize == 2 ? "large" : "medium"));
      return buf;
    case 5:
      snprintf(buf, cap, "%s key: %s", st.bibleSource == 0 ? "ESV API" : "YouVersion app",
               (st.bibleSource == 0 ? st.esvKey : st.yvpKey).empty() ? "enter" : "change");
      return buf;
    default:
      return "Exit to home";
  }
}

void ReadingActivity::pressMenu() {
  if (keys.repeat(K::B4)) {
    menuRow = (menuRow + 1) % MENU_COUNT;
  } else if (keys.repeat(K::B3)) {
    menuRow = (menuRow + MENU_COUNT - 1) % MENU_COUNT;
  } else if (keys.released(K::S2)) {
    screen = Screen::Today;
  } else if (keys.pressed(K::S1)) {
    X3AppsStore& st = X3APPS;
    switch (menuRow) {
      case 0:
        screen = Screen::Today;
        break;
      case 1:
        screen = Screen::Today;
        withWifi(true);
        return;
      case 2:
        for (int t = 0; t < 4; ++t) markDone(t);
        snprintf(notice, sizeof notice, "All four marked read");
        screen = Screen::Today;
        break;
      case 3:
        st.bibleSource = (st.bibleSource + 1) % scripture::SOURCE_COUNT;
        st.saveToFile();
        break;
      case 4:
        st.textSize = (st.textSize + 1) % 3;
        st.saveToFile();
        break;
      case 5:
        enterKey();
        return;
      default:
        finish();
        return;
    }
  } else {
    return;
  }
  refreshWhole();
}

void ReadingActivity::enterKey() {
  X3AppsStore& st = X3APPS;
  const bool esv = st.bibleSource == 0;
  auto kb = std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, esv ? "ESV API token" : "YouVersion app key",
                                                    esv ? st.esvKey : st.yvpKey, 128);
  startActivityForResult(std::move(kb), [this, esv](const ActivityResult& result) {
    if (!result.isCancelled) {
      if (const auto* r = std::get_if<KeyboardResult>(&result.data)) {
        X3AppsStore& s = X3APPS;
        (esv ? s.esvKey : s.yvpKey) = r->text;
        s.saveToFile();
      }
    }
    screen = Screen::Menu;
    refreshWhole();
  });
}

// ---- Fetching ----

void ReadingActivity::withWifi(const bool ahead) {
  if (appnet::wifiConnected()) {
    if (ahead) {
      fetchAhead();
    } else {
      fetchNow();
    }
    return;
  }
  (ahead ? aheadPending : fetchPending) = true;
  auto wifi = std::make_unique<WifiSelectionActivity>(renderer, mappedInput);
  startActivityForResult(std::move(wifi), [this, ahead](const ActivityResult& result) {
    if (result.isCancelled) {
      fetchPending = aheadPending = false;
      if (!ahead) {
        load = Load::Failed;
        error = "No connection. Join Wi-Fi and press Select to retry.";
      } else {
        snprintf(notice, sizeof notice, "No Wi-Fi: chapters fetch when opened");
        screen = Screen::Today;
      }
      refreshWhole();
    }
  });
}

void ReadingActivity::openReader(const int t) {
  track = t;
  screen = Screen::Reader;
  pages.clear();
  page = 0;
  int book, chapter;
  todayChapter(t, book, chapter);
  if (loadCached(book, chapter)) {
    pager.reset(new TextPage(renderer, fontId(), 432, content().height - 96, 6, UI_10_FONT_ID));
    pager->paginate(chapterText, pages);
    load = Load::Loaded;
    refreshWhole();
    return;
  }
  load = Load::Loading;
  refreshWhole();
  withWifi(false);
}

void ReadingActivity::fetchNow() {
  screen = Screen::Reader;
  load = Load::Loading;
  requestUpdateAndWait();
  int book, chapter;
  todayChapter(track, book, chapter);
  const X3AppsStore& st = X3APPS;
  const auto source = static_cast<scripture::Source>(st.bibleSource);
  if (scripture::fetchChapter(source, book, chapter, source == scripture::ESV ? st.esvKey : st.yvpKey, chapterText,
                              error)) {
    if (scripture::storable(source)) storeCached(book, chapter);
    pager.reset(new TextPage(renderer, fontId(), 432, content().height - 96, 6, UI_10_FONT_ID));
    pager->paginate(chapterText, pages);
    page = 0;
    load = Load::Loaded;
  } else {
    load = Load::Failed;
  }
  refreshWhole();
}

void ReadingActivity::fetchAhead() {
  screen = Screen::Today;
  if (!haveKey()) {
    snprintf(notice, sizeof notice, "No key yet: see the menu");
    refreshWhole();
    return;
  }
  if (!scripture::storable(static_cast<scripture::Source>(X3APPS.bibleSource))) {
    snprintf(notice, sizeof notice, "The NIV licence doesn't allow storing: chapters load when opened");
    refreshWhole();
    return;
  }
  int books[WINDOW], chapters[WINDOW];
  bool missing[WINDOW];
  const int need = missingInWindow(books, chapters, missing);
  const X3AppsStore& st = X3APPS;
  const auto source = static_cast<scripture::Source>(st.bibleSource);
  const std::string& key = source == scripture::ESV ? st.esvKey : st.yvpKey;
  int done = 0;
  char ref[40];
  for (int i = 0; i < WINDOW && done < need; ++i) {
    if (!missing[i]) continue;
    bible::reference(books[i], chapters[i], ref, sizeof ref);
    snprintf(notice, sizeof notice, "Fetching %s (%d of %d)...", ref, done + 1, need);
    refreshWhole();
    requestUpdateAndWait();
    std::string err;
    if (!scripture::fetchChapter(source, books[i], chapters[i], key, chapterText, err)) {
      snprintf(notice, sizeof notice, "%s", err.c_str());
      chapterText.clear();
      refreshWhole();
      return;
    }
    storeCached(books[i], chapters[i]);
    ++done;
  }
  chapterText.clear();
  if (need == 0) {
    snprintf(notice, sizeof notice, "Today and the next %d days are ready offline", AHEAD_DAYS);
  } else {
    snprintf(notice, sizeof notice, "Fetched %d chapters: ready offline through %d days ahead", done, AHEAD_DAYS);
  }
  refreshWhole();
}

// ---- Drawing ----

void ReadingActivity::draw() {
  if (screen == Screen::Reader) {
    drawReader();
    return;
  }
  drawToday();
  if (screen == Screen::Menu) drawMenu();
}

void ReadingActivity::drawToday() {
  const Rect c = content();
  int y = c.y + 10;
  renderer.drawText(NOTOSANS_18_FONT_ID, 28, y, "Today's reading", true, EpdFontFamily::BOLD);
  y += lineHeight(NOTOSANS_18_FONT_ID) + 6;
  text(UI_10_FONT_ID, 28, y, "A chapter from each track every day. Side keys move a bookmark, Select reads.");
  y += 30;
  char ref[40], buf[64];
  for (int t = 0; t < 4; ++t) {
    const int h = 92;
    const bool sel = t == row;
    const bool done = readToday(t);
    renderer.fillRect(28, y, 424, h, sel);
    renderer.drawRect(28, y, 424, h, 2, true);
    text(UI_10_FONT_ID, 44, y + 8, trackName(t), !sel, true);
    int book, chapter;
    todayChapter(t, book, chapter);
    bible::reference(book, chapter, ref, sizeof ref);
    renderer.drawText(NOTOSANS_18_FONT_ID, 44, y + 30, ref, !sel, EpdFontFamily::BOLD);
    if (done) {
      textRight(UI_12_FONT_ID, 440, y + 34, "read", !sel, true);
      renderer.drawRect(396, y + 10, 44, 16, 2, !sel);
    } else {
      textRight(UI_10_FONT_ID, 440, y + 34, "not yet", !sel);
    }
    char path[64];
    cachePath(book, chapter, path, sizeof path);
    const bool keep = scripture::storable(static_cast<scripture::Source>(X3APPS.bibleSource));
    snprintf(buf, sizeof buf, "%s", !keep ? "reads live" : (Storage.exists(path) ? "stored offline" : "fetch on open"));
    text(UI_10_FONT_ID, 44, y + 64, buf, !sel);
    y += h + 8;
  }
  text(UI_10_FONT_ID, 28, y + 6, notice, true, true);
  text(UI_10_FONT_ID, 28, c.y + c.height - 26,
       scripture::sourceFooter(static_cast<scripture::Source>(X3APPS.bibleSource)));
}

void ReadingActivity::drawReader() {
  const Rect c = content();
  int book, chapter;
  todayChapter(track, book, chapter);
  char ref[40];
  bible::reference(book, chapter, ref, sizeof ref);
  renderer.drawText(NOTOSANS_18_FONT_ID, 24, c.y + 6, ref, true, EpdFontFamily::BOLD);
  textRight(UI_10_FONT_ID, 456, c.y + 12, trackName(track), true, true);
  const int top = c.y + 6 + lineHeight(NOTOSANS_18_FONT_ID) + 6;
  renderer.fillRect(24, top, 432, 2, true);
  char buf[64];
  switch (load) {
    case Load::Loading:
      snprintf(buf, sizeof buf, "Fetching %s...", ref);
      textCentered(UI_12_FONT_ID, Rect{0, c.y + c.height / 2 - 20, 480, 40}, buf, true, true);
      break;
    case Load::Failed: {
      TextPage tp(renderer, UI_12_FONT_ID, 400, 200, 4);
      tp.draw(error, 0, 44, c.y + c.height / 2 - 60);
      break;
    }
    case Load::Loaded:
      if (page < static_cast<int>(pages.size())) pager->draw(chapterText, pages[page], 24, top + 10);
      break;
    default:
      break;
  }
  const int sy = c.y + c.height - 30;
  renderer.fillRect(24, sy, 432, 2, true);
  if (load == Load::Loaded) {
    snprintf(buf, sizeof buf, "Page %d of %d", page + 1, static_cast<int>(pages.size()));
    textRight(UI_10_FONT_ID, 456, sy + 6, buf, true, true);
    text(UI_10_FONT_ID, 24, sy + 6, readToday(track) ? "Read today" : "Select when finished");
  }
}

void ReadingActivity::drawMenu() {
  const int rowH = 40;
  const Rect in = panel(440, 70 + MENU_COUNT * (rowH + 8), "Daily reading");
  char buf[48];
  for (int i = 0; i < MENU_COUNT; ++i) {
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, menuItem(i, buf, sizeof buf), nullptr, i == menuRow);
  }
}
