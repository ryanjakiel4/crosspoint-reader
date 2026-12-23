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
  if (prefetchPending) {
    prefetchPending = false;
    prefetchTomorrow();
    return;
  }
  screen = Screen::Today;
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

void ReadingActivity::advance(const int t) const {
  X3AppsStore& st = X3APPS;
  int book = st.trackBook[t], chapter = st.trackChapter[t];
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
  st.trackBook[t] = book;
  st.trackChapter[t] = chapter;
}

void ReadingActivity::retreat(const int t) const {
  X3AppsStore& st = X3APPS;
  int book = st.trackBook[t], chapter = st.trackChapter[t];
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
  st.trackBook[t] = book;
  st.trackChapter[t] = chapter;
}

void ReadingActivity::todayChapter(const int t, int& book, int& chapter) const {
  const X3AppsStore& st = X3APPS;
  book = st.trackBook[t];
  chapter = st.trackChapter[t];
  if (readToday(t)) {
    // The bookmark already moved on: today's chapter is the one before it.
    X3AppsStore& m = X3APPS;
    const int b = m.trackBook[t], c = m.trackChapter[t];
    retreat(t);
    book = m.trackBook[t];
    chapter = m.trackChapter[t];
    m.trackBook[t] = b;
    m.trackChapter[t] = c;
  }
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
  snprintf(out, cap, "%s/%d_%d_%d.txt", CACHE_DIR, X3APPS.bibleSource, book, chapter);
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
    menuRow = 0;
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
      return "Prefetch tomorrow (offline)";
    case 2:
      return "Mark all four read today";
    case 3:
      snprintf(buf, cap, "Source: %s", st.bibleSource == 0 ? "ESV" : "BSB via YouVersion");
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
        st.bibleSource = st.bibleSource == 0 ? 1 : 0;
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

void ReadingActivity::withWifi(const bool prefetch) {
  if (appnet::wifiConnected()) {
    if (prefetch) {
      prefetchTomorrow();
    } else {
      fetchNow();
    }
    return;
  }
  (prefetch ? prefetchPending : fetchPending) = true;
  auto wifi = std::make_unique<WifiSelectionActivity>(renderer, mappedInput);
  startActivityForResult(std::move(wifi), [this, prefetch](const ActivityResult& result) {
    if (result.isCancelled) {
      fetchPending = prefetchPending = false;
      if (!prefetch) {
        load = Load::Failed;
        error = "No connection. Join Wi-Fi and press S1 to retry.";
      } else {
        snprintf(notice, sizeof notice, "No connection");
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
    pager.reset(new TextPage(renderer, fontId(), 432, content().height - 96, 6));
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
    storeCached(book, chapter);
    pager.reset(new TextPage(renderer, fontId(), 432, content().height - 96, 6));
    pager->paginate(chapterText, pages);
    page = 0;
    load = Load::Loaded;
  } else {
    load = Load::Failed;
  }
  refreshWhole();
}

void ReadingActivity::prefetchTomorrow() {
  screen = Screen::Today;
  snprintf(notice, sizeof notice, "Fetching tomorrow's chapters...");
  requestUpdateAndWait();
  const X3AppsStore& st = X3APPS;
  const auto source = static_cast<scripture::Source>(st.bibleSource);
  int ok = 0;
  for (int t = 0; t < 4; ++t) {
    // Tomorrow's chapter: the bookmark if read today, else the one after it.
    X3AppsStore& m = X3APPS;
    const int b0 = m.trackBook[t], c0 = m.trackChapter[t];
    if (!readToday(t)) advance(t);
    const int book = m.trackBook[t], chapter = m.trackChapter[t];
    m.trackBook[t] = b0;
    m.trackChapter[t] = c0;
    char path[64];
    cachePath(book, chapter, path, sizeof path);
    if (Storage.exists(path)) {
      ++ok;
      continue;
    }
    std::string err;
    if (scripture::fetchChapter(source, book, chapter, source == scripture::ESV ? st.esvKey : st.yvpKey, chapterText,
                                err)) {
      storeCached(book, chapter);
      ++ok;
    } else {
      snprintf(notice, sizeof notice, "%s", err.c_str());
      chapterText.clear();
      refreshWhole();
      return;
    }
  }
  chapterText.clear();
  snprintf(notice, sizeof notice, "Tomorrow is ready offline (%d of 4)", ok);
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
  text(UI_10_FONT_ID, 28, y, "A chapter from each track every day. B1/B2 move a bookmark, S1 reads.");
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
    snprintf(buf, sizeof buf, "%s", Storage.exists(path) ? "stored offline" : "fetch on open");
    text(UI_10_FONT_ID, 44, y + 64, buf, !sel);
    y += h + 8;
  }
  text(UI_10_FONT_ID, 28, y + 6, notice, true, true);
  text(UI_10_FONT_ID, 28, c.y + c.height - 26,
       X3APPS.bibleSource == 0 ? "ESV (c) 2001 Crossway, used by permission" : "Berean Standard Bible via YouVersion");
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
    text(UI_10_FONT_ID, 24, sy + 6, readToday(track) ? "Read today" : "S1 when finished");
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
