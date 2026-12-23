#include "BibleActivity.h"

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

void BibleActivity::onEnter() {
  X3AppActivity::onEnter();
  X3AppsStore& st = X3APPS;
  book = st.bibleBook < 66 ? st.bibleBook : 42;
  chapter = st.bibleChapter >= 1 ? st.bibleChapter : 1;
  if (chapter > bible::chapters(book)) chapter = 1;
  if (jumpBook >= 0) {
    book = jumpBook;
    chapter = jumpChapter;
    jumpBook = -1;
    openReader();
    return;
  }
  if (fetchPending) {
    fetchPending = false;
    fetchNow();
  } else {
    screen = Screen::Nav;
  }
}

void BibleActivity::onExit() {
  save();
  X3AppActivity::onExit();
}

void BibleActivity::save() {
  X3AppsStore& st = X3APPS;
  st.bibleBook = book;
  st.bibleChapter = chapter;
  st.saveToFile();
}

int BibleActivity::fontId() const {
  switch (X3APPS.textSize) {
    case 0:
      return NOTOSANS_12_FONT_ID;
    case 2:
      return NOTOSANS_18_FONT_ID;
    default:
      return NOTOSANS_14_FONT_ID;
  }
}

const char* BibleActivity::subtitle() const {
  char ref[40];
  bible::reference(book, chapter, ref, sizeof ref);
  snprintf(subtitleBuf, sizeof subtitleBuf, "%s  |  %s", ref,
           scripture::sourceLabel(static_cast<scripture::Source>(X3APPS.bibleSource)));
  return subtitleBuf;
}

X3AppActivity::SoftKeys BibleActivity::softKeys() const {
  switch (screen) {
    case Screen::Nav:
      return {"< Chapter", "Chapter >", "Books", "Chapters", "Read", "Menu"};
    case Screen::Books:
      return {"< -5", "+5 >", "Prev", "Next", "Choose", "Back"};
    case Screen::Chapters:
      return {"< -10", "+10 >", "Prev", "Next", "Read", "Back"};
    case Screen::Reader:
      if (load == Load::Failed) return {"", "", "< Chapter", "Chapter >", "Retry", "Back"};
      return {"< Page", "Page >", "< Chapter", "Chapter >", "", "Back"};
    default:
      return {"", "", "Prev", "Next", "Choose", "Back"};
  }
}

const char* BibleActivity::menuItem(const int i, char* buf, const int cap) const {
  const X3AppsStore& st = X3APPS;
  switch (i) {
    case 0:
      return "Back";
    case 1:
      return "Recent passages";
    case 2:
      snprintf(buf, cap, "Translation: %s (switch)",
               scripture::sourceMenuLabel(static_cast<scripture::Source>(st.bibleSource)));
      return buf;
    case 3:
      snprintf(buf, cap, "Text size: %s", st.textSize == 0 ? "small" : (st.textSize == 2 ? "large" : "medium"));
      return buf;
    case 4:
      snprintf(buf, cap, "%s key: %s", st.bibleSource == 0 ? "ESV API" : "YouVersion app",
               (st.bibleSource == 0 ? st.esvKey : st.yvpKey).empty() ? "enter" : "change");
      return buf;
    default:
      return "Exit to home";
  }
}

// ---- Input ----

void BibleActivity::handleInput() {
  switch (screen) {
    case Screen::Nav:
      pressNav();
      break;
    case Screen::Books:
      if (keys.repeat(K::B4)) {
        bookPick = (bookPick + 1) % 66;
      } else if (keys.repeat(K::B3)) {
        bookPick = (bookPick + 65) % 66;
      } else if (keys.repeat(K::B1)) {
        bookPick = bookPick >= 5 ? bookPick - 5 : 0;
      } else if (keys.repeat(K::B2)) {
        bookPick = bookPick + 5 < 66 ? bookPick + 5 : 65;
      } else if (keys.pressed(K::S1)) {
        if (bible::chapters(bookPick) == 1) {
          book = bookPick;
          chapter = 1;
          openReader();
          return;
        }
        chapterPick = bookPick == book ? chapter : 1;
        chaptersFromBooks = true;
        screen = Screen::Chapters;
      } else if (keys.released(K::S2)) {
        screen = Screen::Nav;
      } else {
        return;
      }
      refreshWhole();
      break;
    case Screen::Chapters: {
      const int n = bible::chapters(bookPick);
      if (keys.repeat(K::B4)) {
        chapterPick = chapterPick % n + 1;
      } else if (keys.repeat(K::B3)) {
        chapterPick = chapterPick > 1 ? chapterPick - 1 : n;
      } else if (keys.repeat(K::B1)) {
        chapterPick = chapterPick > 10 ? chapterPick - 10 : 1;
      } else if (keys.repeat(K::B2)) {
        chapterPick = chapterPick + 10 <= n ? chapterPick + 10 : n;
      } else if (keys.pressed(K::S1)) {
        book = bookPick;
        chapter = chapterPick;
        openReader();
        return;
      } else if (keys.released(K::S2)) {
        screen = chaptersFromBooks ? Screen::Books : Screen::Nav;
      } else {
        return;
      }
      refreshWhole();
      break;
    }
    case Screen::Reader:
      pressReader();
      break;
    case Screen::Menu:
      pressMenu();
      break;
    case Screen::Recents: {
      const int n = X3APPS.recentCount;
      if (keys.repeat(K::B4) && n) {
        recentRow = (recentRow + 1) % n;
      } else if (keys.repeat(K::B3) && n) {
        recentRow = (recentRow + n - 1) % n;
      } else if (keys.pressed(K::S1) && n) {
        book = X3APPS.recentBook[recentRow];
        chapter = X3APPS.recentChapter[recentRow];
        openReader();
        return;
      } else if (keys.released(K::S2)) {
        screen = Screen::Menu;
      } else {
        return;
      }
      refreshWhole();
      break;
    }
    default:
      break;
  }
}

void BibleActivity::pressNav() {
  if (keys.longPressed(K::B1) || keys.longPressed(K::B2)) {
    stepBook(keys.longPressed(K::B2));
  } else if (keys.released(K::B1) && !keys.suppressedRelease(K::B1)) {
    stepChapter(-1);
  } else if (keys.released(K::B2) && !keys.suppressedRelease(K::B2)) {
    stepChapter(1);
  } else if (keys.pressed(K::B3)) {
    bookPick = book;
    screen = Screen::Books;
  } else if (keys.pressed(K::B4)) {
    bookPick = book;
    chapterPick = chapter;
    chaptersFromBooks = false;
    screen = Screen::Chapters;
  } else if (keys.pressed(K::S1)) {
    openReader();
    return;
  } else if (keys.released(K::S2)) {
    menuRow = 0;
    screen = Screen::Menu;
  } else {
    return;
  }
  refreshWhole();
}

void BibleActivity::pressReader() {
  if (load == Load::Failed) {
    if (keys.pressed(K::S1)) {
      openReader();
    } else if (keys.pressed(K::B3)) {
      stepChapter(-1);
      openReader();
    } else if (keys.pressed(K::B4)) {
      stepChapter(1);
      openReader();
    } else if (keys.released(K::S2)) {
      screen = Screen::Nav;
      refreshWhole();
    }
    return;
  }
  if (keys.repeat(K::B1)) {
    if (page > 0) --page;
  } else if (keys.repeat(K::B2)) {
    if (page + 1 < static_cast<int>(pages.size())) {
      ++page;
    } else {
      stepChapter(1);
      openReader();
      return;
    }
  } else if (keys.pressed(K::B3)) {
    stepChapter(-1);
    openReader();
    return;
  } else if (keys.pressed(K::B4)) {
    stepChapter(1);
    openReader();
    return;
  } else if (keys.released(K::S2)) {
    screen = Screen::Nav;
  } else {
    return;
  }
  refreshWhole();
}

void BibleActivity::pressMenu() {
  if (keys.repeat(K::B4)) {
    menuRow = (menuRow + 1) % MENU_COUNT;
  } else if (keys.repeat(K::B3)) {
    menuRow = (menuRow + MENU_COUNT - 1) % MENU_COUNT;
  } else if (keys.released(K::S2)) {
    screen = Screen::Nav;
  } else if (keys.pressed(K::S1)) {
    X3AppsStore& st = X3APPS;
    switch (menuRow) {
      case 0:
        screen = Screen::Nav;
        break;
      case 1:
        recentRow = 0;
        screen = Screen::Recents;
        break;
      case 2:
        st.bibleSource = (st.bibleSource + 1) % scripture::SOURCE_COUNT;
        st.saveToFile();
        break;
      case 3:
        st.textSize = (st.textSize + 1) % 3;
        st.saveToFile();
        if (!chapterText.empty()) {
          pager.reset(new TextPage(renderer, fontId(), 432, content().height - 96, 6, UI_10_FONT_ID));
          pager->paginate(chapterText, pages);
          page = 0;
        }
        break;
      case 4:
        enterKey();
        return;
      default:
        save();
        finish();
        return;
    }
  } else {
    return;
  }
  refreshWhole();
}

void BibleActivity::enterKey() {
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

// ---- Flow ----

void BibleActivity::stepChapter(const int d) {
  if (d > 0) {
    if (chapter < bible::chapters(book)) {
      ++chapter;
    } else {
      book = (book + 1) % 66;
      chapter = 1;
    }
  } else {
    if (chapter > 1) {
      --chapter;
    } else {
      book = (book + 65) % 66;
      chapter = bible::chapters(book);
    }
  }
}

void BibleActivity::stepBook(const bool forward) {
  if (!forward && chapter > 1) {
    chapter = 1;
  } else {
    book = (book + (forward ? 1 : 65)) % 66;
    chapter = 1;
  }
}

void BibleActivity::rememberRecent() {
  X3AppsStore& st = X3APPS;
  int found = -1;
  for (int i = 0; i < st.recentCount; ++i) {
    if (st.recentBook[i] == book && st.recentChapter[i] == chapter) found = i;
  }
  if (found < 0) {
    if (st.recentCount < 8) ++st.recentCount;
    found = st.recentCount - 1;
  }
  for (int i = found; i > 0; --i) {
    st.recentBook[i] = st.recentBook[i - 1];
    st.recentChapter[i] = st.recentChapter[i - 1];
  }
  st.recentBook[0] = book;
  st.recentChapter[0] = chapter;
}

void BibleActivity::openReader() {
  screen = Screen::Reader;
  load = Load::Loading;
  pages.clear();
  page = 0;
  rememberRecent();
  save();
  refreshWhole();
  if (!appnet::wifiConnected()) {
    fetchPending = true;
    auto wifi = std::make_unique<WifiSelectionActivity>(renderer, mappedInput);
    startActivityForResult(std::move(wifi), [this](const ActivityResult& result) {
      if (result.isCancelled) {
        fetchPending = false;
        load = Load::Failed;
        error = "No connection. Join Wi-Fi and press Select to retry.";
        refreshWhole();
      }
      // Otherwise onEnter() runs the pending fetch.
    });
    return;
  }
  fetchNow();
}

void BibleActivity::fetchNow() {
  screen = Screen::Reader;
  load = Load::Loading;
  requestUpdateAndWait();
  const X3AppsStore& st = X3APPS;
  const auto source = static_cast<scripture::Source>(st.bibleSource);
  const std::string& key = source == scripture::ESV ? st.esvKey : st.yvpKey;
  if (scripture::fetchChapter(source, book, chapter, key, chapterText, error)) {
    pager.reset(new TextPage(renderer, fontId(), 432, content().height - 96, 6, UI_10_FONT_ID));
    pager->paginate(chapterText, pages);
    page = 0;
    load = Load::Loaded;
  } else {
    load = Load::Failed;
  }
  refreshWhole();
}

// ---- Drawing ----

void BibleActivity::draw() {
  switch (screen) {
    case Screen::Reader:
      drawReader();
      break;
    case Screen::Books:
      drawNav();
      drawPicker("Choose a book", 66, bookPick, true);
      break;
    case Screen::Chapters:
      drawNav();
      drawPicker(bible::bookName(bookPick), bible::chapters(bookPick), chapterPick - 1, false);
      break;
    case Screen::Menu:
      drawNav();
      drawMenu();
      break;
    case Screen::Recents:
      drawNav();
      drawRecents();
      break;
    default:
      drawNav();
      break;
  }
}

void BibleActivity::drawNav() {
  const Rect c = content();
  int y = c.y + 14;
  text(UI_10_FONT_ID, 28, y, book < 39 ? "OLD TESTAMENT" : "NEW TESTAMENT", true, true);
  y += 26;
  char ref[40];
  bible::reference(book, chapter, ref, sizeof ref);
  renderer.drawText(NOTOSANS_18_FONT_ID, 28, y, ref, true, EpdFontFamily::BOLD);
  y += lineHeight(NOTOSANS_18_FONT_ID) + 4;
  char buf[48];
  snprintf(buf, sizeof buf, "Chapter %d of %d", chapter, bible::chapters(book));
  text(UI_12_FONT_ID, 28, y, buf);
  y += fontH() + 10;
  renderer.fillRect(28, y, 424, 3, true);
  y += 12;
  // Neighbouring books.
  for (int d = -3; d <= 3; ++d) {
    const int i = (book + d + 66) % 66;
    const int h = d == 0 ? 46 : 36;
    renderer.fillRect(28, y, 424, h, d == 0);
    snprintf(buf, sizeof buf, "%d ch", bible::chapters(i));
    text(d == 0 ? UI_12_FONT_ID : UI_10_FONT_ID, 42, y + (h - lineHeight(d == 0 ? UI_12_FONT_ID : UI_10_FONT_ID)) / 2,
         bible::bookName(i), d != 0, d == 0);
    textRight(UI_10_FONT_ID, 440, y + (h - lineHeight(UI_10_FONT_ID)) / 2, buf, d != 0);
    y += h;
  }
  renderer.drawRect(28, y - 36 * 6 - 46, 424, 36 * 6 + 46, 2, true);
  y += 14;
  text(UI_10_FONT_ID, 28, y, "Side keys: tap for chapter, hold for book. Left: books, Right: chapters, Select reads.");
  y += 22;
  text(UI_10_FONT_ID, 28, y, "Holding Back returns home.");
  text(UI_10_FONT_ID, 28, c.y + c.height - 26,
       scripture::sourceFooter(static_cast<scripture::Source>(X3APPS.bibleSource)));
}

void BibleActivity::drawReader() {
  const Rect c = content();
  char ref[40];
  bible::reference(book, chapter, ref, sizeof ref);
  renderer.drawText(NOTOSANS_18_FONT_ID, 24, c.y + 6, ref, true, EpdFontFamily::BOLD);
  textRight(UI_10_FONT_ID, 456, c.y + 12, scripture::sourceLabel(static_cast<scripture::Source>(X3APPS.bibleSource)),
            true, true);
  const int top = c.y + 6 + lineHeight(NOTOSANS_18_FONT_ID) + 6;
  renderer.fillRect(24, top, 432, 2, true);
  const int bodyY = top + 10;
  char buf[64];
  switch (load) {
    case Load::Loading:
      snprintf(buf, sizeof buf, "Fetching %s...", ref);
      textCentered(UI_12_FONT_ID, Rect{0, c.y + c.height / 2 - 20, 480, 40}, buf, true, true);
      break;
    case Load::Failed: {
      // Wrap the error over a few lines.
      TextPage tp(renderer, UI_12_FONT_ID, 400, 200, 4);
      tp.draw(error, 0, 44, c.y + c.height / 2 - 60);
      break;
    }
    case Load::Loaded:
      if (page < static_cast<int>(pages.size())) pager->draw(chapterText, pages[page], 24, bodyY);
      break;
    default:
      break;
  }
  const int sy = c.y + c.height - 30;
  renderer.fillRect(24, sy, 432, 2, true);
  if (load == Load::Loaded) {
    if (page + 1 == static_cast<int>(pages.size())) {
      snprintf(buf, sizeof buf, "End of chapter: Right or the bottom side key for the next");
    } else {
      snprintf(buf, sizeof buf, "Page %d of %d", page + 1, static_cast<int>(pages.size()));
    }
    textRight(UI_10_FONT_ID, 456, sy + 6, buf, true, true);
    snprintf(buf, sizeof buf, "(%s)", scripture::sourceLabel(static_cast<scripture::Source>(X3APPS.bibleSource)));
    text(UI_10_FONT_ID, 24, sy + 6, buf);
  }
}

void BibleActivity::drawPicker(const char* heading, const int count, const int selected, const bool books) {
  const int rowH = 34, visible = 11;
  const Rect in = panel(360, 70 + visible * rowH, heading);
  int start = selected - visible / 2;
  if (start > count - visible) start = count - visible;
  if (start < 0) start = 0;
  char buf[32];
  for (int k = 0; k < visible && start + k < count; ++k) {
    const int i = start + k;
    const int y = in.y + k * rowH;
    const bool sel = i == selected;
    renderer.fillRect(in.x, y, in.width, rowH, sel);
    if (books) {
      text(UI_12_FONT_ID, in.x + 10, y + (rowH - fontH()) / 2, bible::bookName(i), !sel, sel);
      snprintf(buf, sizeof buf, "%d ch", bible::chapters(i));
      textRight(UI_10_FONT_ID, in.x + in.width - 10, y + (rowH - lineHeight(UI_10_FONT_ID)) / 2, buf, !sel);
    } else {
      snprintf(buf, sizeof buf, "Chapter %d", i + 1);
      text(UI_12_FONT_ID, in.x + 10, y + (rowH - fontH()) / 2, buf, !sel, sel);
    }
  }
}

void BibleActivity::drawMenu() {
  const int rowH = 40;
  const Rect in = panel(440, 70 + MENU_COUNT * (rowH + 8), "Bible");
  char buf[48];
  for (int i = 0; i < MENU_COUNT; ++i) {
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, menuItem(i, buf, sizeof buf), nullptr, i == menuRow);
  }
}

void BibleActivity::drawRecents() {
  const X3AppsStore& st = X3APPS;
  const int rowH = 40;
  const int n = st.recentCount;
  const Rect in = panel(380, 70 + (n ? n : 1) * (rowH + 8), "Recent");
  if (n == 0) {
    textCentered(UI_12_FONT_ID, Rect{in.x, in.y, in.width, rowH}, "Nothing yet");
    return;
  }
  char ref[40];
  for (int i = 0; i < n; ++i) {
    bible::reference(st.recentBook[i], st.recentChapter[i], ref, sizeof ref);
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, ref, nullptr, i == recentRow);
  }
}
