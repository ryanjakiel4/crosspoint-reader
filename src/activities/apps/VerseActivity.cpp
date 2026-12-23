#include "VerseActivity.h"

#include <cstdio>
#include <cstring>

#include "AppNet.h"
#include "BibleData.h"
#include "ScriptureClient.h"
#include "TextPage.h"
#include "VerseService.h"
#include "X3AppsStore.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "fontIds.h"

using K = AppInput;

void VerseActivity::onEnter() {
  X3AppActivity::onEnter();
  if (yvArtPending || yvTextPending) {
    const bool art = yvArtPending;
    yvArtPending = yvTextPending = false;
    fetchYouVersion(art);
    return;
  }
  index = votd::todayIndex();
  screen = Screen::Verse;
}

const char* VerseActivity::subtitle() const {
  if (screen == Screen::YouVersion) return "YouVersion verse of the day";
  snprintf(subtitleBuf, sizeof subtitleBuf, "%s  |  %d favourites",
           index == votd::todayIndex() ? "Today's verse" : "Browsing", favCount());
  return subtitleBuf;
}

X3AppActivity::SoftKeys VerseActivity::softKeys() const {
  switch (screen) {
    case Screen::Favorites:
      return {"Remove", "", "Up", "Down", "Open", "Back"};
    case Screen::Menu:
      return {"", "", "Up", "Down", "Choose", "Back"};
    case Screen::YouVersion:
      return {"", "", "", "Set screen", "Retry", "Back"};
    default:
      return {"< Prev", "Next >", "Today", "Set screen", isFav(index) ? "Unstar" : "Star", "Menu"};
  }
}

bool VerseActivity::isFav(const int i) const { return (X3APPS.verseFavs >> i) & 1; }
int VerseActivity::favCount() const { return __builtin_popcountll(X3APPS.verseFavs); }
int VerseActivity::favAt(const int n) const {
  int k = 0;
  for (int i = 0; i < votd::VERSE_COUNT; ++i) {
    if (isFav(i) && k++ == n) return i;
  }
  return 0;
}

const char* VerseActivity::menuItem(const int i, char* buf, const int cap) const {
  const X3AppsStore& st = X3APPS;
  switch (i) {
    case 0:
      return "Back";
    case 1:
      return "Favourites";
    case 2:
      return "YouVersion verse of the day";
    case 3:
      return "YouVersion art on the sleep screen";
    case 4:
      snprintf(buf, cap, "Refresh sleep screen daily: %s", st.votdAuto ? "on" : "off");
      return buf;
    case 5:
      snprintf(buf, cap, "YouVersion app key: %s", st.yvpKey.empty() ? "enter" : "change");
      return buf;
    default:
      return "Exit to home";
  }
}

// ---- Input ----

void VerseActivity::handleInput() {
  X3AppsStore& st = X3APPS;
  switch (screen) {
    case Screen::Verse:
      if (keys.repeat(K::B1)) {
        index = (index + votd::VERSE_COUNT - 1) % votd::VERSE_COUNT;
      } else if (keys.repeat(K::B2)) {
        index = (index + 1) % votd::VERSE_COUNT;
      } else if (keys.pressed(K::B3)) {
        index = votd::todayIndex();
      } else if (keys.pressed(K::B4)) {
        setTextSleep();
      } else if (keys.pressed(K::S1)) {
        st.verseFavs ^= 1ULL << index;
        st.saveToFile();
      } else if (keys.released(K::S2)) {
        menuRow = 0;
        screen = Screen::Menu;
      } else {
        return;
      }
      refreshWhole();
      break;
    case Screen::Favorites: {
      const int n = favCount();
      if (keys.repeat(K::B4) && n) {
        favRow = (favRow + 1) % n;
      } else if (keys.repeat(K::B3) && n) {
        favRow = (favRow + n - 1) % n;
      } else if (keys.pressed(K::B1) && n) {
        st.verseFavs &= ~(1ULL << favAt(favRow));
        st.saveToFile();
        if (favRow >= favCount()) favRow = favCount() ? favCount() - 1 : 0;
      } else if (keys.pressed(K::S1) && n) {
        index = favAt(favRow);
        screen = Screen::Verse;
      } else if (keys.released(K::S2)) {
        screen = Screen::Verse;
      } else {
        return;
      }
      refreshWhole();
      break;
    }
    case Screen::Menu:
      if (keys.repeat(K::B4)) {
        menuRow = (menuRow + 1) % MENU_COUNT;
      } else if (keys.repeat(K::B3)) {
        menuRow = (menuRow + MENU_COUNT - 1) % MENU_COUNT;
      } else if (keys.released(K::S2)) {
        screen = Screen::Verse;
      } else if (keys.pressed(K::S1)) {
        switch (menuRow) {
          case 0:
            screen = Screen::Verse;
            break;
          case 1:
            favRow = 0;
            screen = Screen::Favorites;
            break;
          case 2:
            withWifi(false);
            return;
          case 3:
            withWifi(true);
            return;
          case 4:
            st.votdAuto = !st.votdAuto;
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
      break;
    case Screen::YouVersion:
      if (keys.pressed(K::B4)) {
        withWifi(true);
      } else if (keys.pressed(K::S1)) {
        withWifi(false);
      } else if (keys.released(K::S2)) {
        screen = Screen::Verse;
        refreshWhole();
      }
      break;
  }
}

void VerseActivity::setTextSleep() {
  const votd::BuiltIn& v = votd::VERSES[index];
  const bool ok = votd::writeTextSleepScreen(renderer, v.ref, v.text, "World English Bible");
  snprintf(notice, sizeof notice, "%s", ok ? "Sleep screen set (mode: Custom)" : "Could not write /sleep.bmp");
}

void VerseActivity::withWifi(const bool art) {
  if (X3APPS.yvpKey.empty()) {
    yvError = "Add a YouVersion app key first (free at platform.youversion.com).";
    screen = Screen::YouVersion;
    refreshWhole();
    return;
  }
  if (appnet::wifiConnected()) {
    fetchYouVersion(art);
    return;
  }
  (art ? yvArtPending : yvTextPending) = true;
  auto wifi = std::make_unique<WifiSelectionActivity>(renderer, mappedInput);
  startActivityForResult(std::move(wifi), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      yvArtPending = yvTextPending = false;
      yvError = "No connection.";
      screen = Screen::YouVersion;
      refreshWhole();
    }
  });
}

void VerseActivity::fetchYouVersion(const bool art) {
  screen = Screen::YouVersion;
  yvError.clear();
  yvRef.clear();
  yvText.clear();
  snprintf(notice, sizeof notice, "%s", art ? "Downloading today's art..." : "Fetching today's verse...");
  requestUpdateAndWait();
  if (art) {
    if (votd::writeArtSleepScreen(X3APPS.yvpKey, yvRef, yvText, yvError)) {
      snprintf(notice, sizeof notice, "Art set as the sleep screen (mode: Custom)");
    } else {
      snprintf(notice, sizeof notice, "%s", yvError.c_str());
    }
  } else {
    std::string passageId, imageUrl;
    if (!scripture::fetchVerseOfTheDay(X3APPS.yvpKey, passageId, yvRef, yvText, imageUrl, yvError)) {
      snprintf(notice, sizeof notice, "%s", yvError.c_str());
    } else {
      snprintf(notice, sizeof notice, "%s",
               imageUrl.empty() ? "No art today" : "Right puts today's art on the sleep screen");
    }
  }
  refreshWhole();
}

void VerseActivity::enterKey() {
  auto kb = std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, "YouVersion app key", X3APPS.yvpKey, 128);
  startActivityForResult(std::move(kb), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      if (const auto* r = std::get_if<KeyboardResult>(&result.data)) {
        X3APPS.yvpKey = r->text;
        X3APPS.saveToFile();
      }
    }
    screen = Screen::Menu;
    refreshWhole();
  });
}

// ---- Drawing ----

void VerseActivity::draw() {
  switch (screen) {
    case Screen::Favorites:
      drawFavorites();
      break;
    case Screen::YouVersion:
      drawYouVersion();
      break;
    default:
      drawVerse();
      if (screen == Screen::Menu) drawMenu();
      break;
  }
}

void VerseActivity::drawVerse() {
  const Rect c = content();
  const int w = c.width;
  const votd::BuiltIn& v = votd::VERSES[index];
  int y = c.y + 12;
  char buf[48];
  snprintf(buf, sizeof buf, index == votd::todayIndex() ? "VERSE OF THE DAY" : "VERSE %d OF %d", index + 1,
           votd::VERSE_COUNT);
  text(UI_10_FONT_ID, 28, y, buf, true, true);
  if (isFav(index)) textRight(UI_12_FONT_ID, w - 28, y - 2, "*  starred", true, true);
  y += 24;
  const long d = bible::todayNumber();
  snprintf(buf, sizeof buf, "%04ld-%02ld-%02ld", d / 10000, d / 100 % 100, d % 100);
  text(UI_10_FONT_ID, 28, y, buf);
  y += 24;
  renderer.fillRect(28, y, w - 56, 3, true);
  y += 18;
  const int fonts[3] = {NOTOSANS_18_FONT_ID, NOTOSANS_16_FONT_ID, NOTOSANS_14_FONT_ID};
  const int bottom = c.y + c.height - 110;
  std::string body(v.text);
  for (int k = 0; k < 3; ++k) {
    TextPage tp(renderer, fonts[k], w - 64, bottom - y, 8);
    std::vector<uint32_t> pages;
    tp.paginate(body, pages);
    if (pages.size() == 1 || k == 2) {
      tp.draw(body, 0, 32, y);
      break;
    }
  }
  renderer.fillRect(32, c.y + c.height - 84, 40, 3, true);
  renderer.drawText(NOTOSANS_18_FONT_ID, 84, c.y + c.height - 96, v.ref, true, EpdFontFamily::BOLD);
  text(UI_10_FONT_ID, 32, c.y + c.height - 56, "World English Bible");
  text(UI_10_FONT_ID, 32, c.y + c.height - 30, notice, true, true);
}

void VerseActivity::drawFavorites() {
  const Rect c = content();
  const int n = favCount();
  int y = c.y + 10;
  renderer.drawText(NOTOSANS_18_FONT_ID, 28, y, "Favourites", true, EpdFontFamily::BOLD);
  y += lineHeight(NOTOSANS_18_FONT_ID) + 10;
  if (n == 0) {
    textCentered(UI_12_FONT_ID, Rect{0, c.y + c.height / 2 - 30, c.width, 24}, "No favourites yet.");
    textCentered(UI_12_FONT_ID, Rect{0, c.y + c.height / 2, c.width, 24}, "Press Select on a verse to star it.");
    return;
  }
  const int rowH = 96, visible = 5;
  int start = favRow - 2;
  if (start > n - visible) start = n - visible;
  if (start < 0) start = 0;
  for (int k = 0; k < visible && start + k < n; ++k) {
    const int i = favAt(start + k);
    const bool sel = start + k == favRow;
    renderer.fillRect(28, y, c.width - 56, rowH - 6, sel);
    renderer.drawRect(28, y, c.width - 56, rowH - 6, 2, true);
    text(UI_12_FONT_ID, 40, y + 8, votd::VERSES[i].ref, !sel, true);
    TextPage tp(renderer, UI_10_FONT_ID, c.width - 80, 46, 2);
    // Two lines of the text at most.
    std::string body(votd::VERSES[i].text);
    char buf[200];
    uint32_t pos = 0;
    for (int l = 0; l < 2 && pos < body.size(); ++l) {
      // Draw by hand to control colour: reuse TextPage's wrapping via a one-line page.
      TextPage one(renderer, UI_10_FONT_ID, c.width - 80, lineHeight(UI_10_FONT_ID) + 2, 2);
      std::vector<uint32_t> p;
      one.paginate(body.substr(pos), p);
      const uint32_t end = p.size() > 1 ? p[1] : body.size() - pos;
      const int len = end < 199 ? end : 199;
      memcpy(buf, body.c_str() + pos, len);
      buf[len] = 0;
      text(UI_10_FONT_ID, 40, y + 36 + l * (lineHeight(UI_10_FONT_ID) + 2), buf, !sel);
      pos += end;
    }
    (void)tp;
    y += rowH;
  }
}

void VerseActivity::drawMenu() {
  const int rowH = 40;
  const Rect in = panel(430, 70 + MENU_COUNT * (rowH + 8), "Verse of the day");
  char buf[48];
  for (int i = 0; i < MENU_COUNT; ++i) {
    drawMenuRow(Rect{in.x, in.y + i * (rowH + 8), in.width, rowH}, menuItem(i, buf, sizeof buf), nullptr, i == menuRow);
  }
}

void VerseActivity::drawYouVersion() {
  const Rect c = content();
  int y = c.y + 12;
  text(UI_10_FONT_ID, 28, y, "YOUVERSION VERSE OF THE DAY", true, true);
  y += 30;
  renderer.fillRect(28, y, c.width - 56, 3, true);
  y += 18;
  if (!yvText.empty()) {
    const int fonts[3] = {NOTOSANS_18_FONT_ID, NOTOSANS_16_FONT_ID, NOTOSANS_14_FONT_ID};
    const int bottom = c.y + c.height - 110;
    for (int k = 0; k < 3; ++k) {
      TextPage tp(renderer, fonts[k], c.width - 64, bottom - y, 8);
      std::vector<uint32_t> pages;
      tp.paginate(yvText, pages);
      if (pages.size() == 1 || k == 2) {
        tp.draw(yvText, 0, 32, y);
        break;
      }
    }
    renderer.drawText(NOTOSANS_18_FONT_ID, 84, c.y + c.height - 96, yvRef.c_str(), true, EpdFontFamily::BOLD);
    renderer.fillRect(32, c.y + c.height - 84, 40, 3, true);
    text(UI_10_FONT_ID, 32, c.y + c.height - 56, "Berean Standard Bible via YouVersion Platform");
  } else if (!yvError.empty()) {
    TextPage tp(renderer, UI_12_FONT_ID, c.width - 64, 200, 4);
    tp.draw(yvError, 0, 32, y);
  }
  text(UI_10_FONT_ID, 32, c.y + c.height - 30, notice, true, true);
}
