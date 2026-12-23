#include "PhotoFrameActivity.h"

#include <Arduino.h>
#include <CoverToBmpConverter.h>
#include <HalStorage.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>

#include "GfxRenderer.h"
#include "X3AppsStore.h"
#include "components/UITheme.h"
#include "fontIds.h"

using K = AppInput;

namespace {
constexpr const char* PHOTO_DIR = "/Photos";
constexpr const char* CACHE_DIR = "/.crosspoint/x3frame";
const int INTERVALS[6] = {0, 60, 300, 900, 1800, 3600};
const char* const INTERVAL_LABELS[6] = {"Off", "1 minute", "5 minutes", "15 minutes", "30 minutes", "1 hour"};
const char* const ROWS[6] = {"Change every", "Order", "Fit", "Show file name", "Rescan folder", "Back to the photos"};

bool hasImageExtension(const char* name) {
  const char* dot = strrchr(name, '.');
  if (!dot) return false;
  return !strcasecmp(dot, ".bmp") || !strcasecmp(dot, ".jpg") || !strcasecmp(dot, ".jpeg") || !strcasecmp(dot, ".png");
}
}  // namespace

void PhotoFrameActivity::onEnter() {
  X3AppActivity::onEnter();
  const X3AppsStore& st = X3APPS;
  intervalIndex = 4;
  for (int i = 0; i < 6; ++i) {
    if (INTERVALS[i] == st.frameInterval) intervalIndex = i;
  }
  shuffle = st.frameOrder == 1;
  fitWhole = st.frameFit == 1;
  scan();
  if (count == 0) {
    phase = Phase::Empty;
    return;
  }
  current = 0;
  for (int i = 0; i < count; ++i) {
    if (names[i] == st.framePhoto) current = i;
  }
  phase = Phase::Showing;
  lastChange = millis();
  hintUntil = millis() + 4000;
}

void PhotoFrameActivity::onExit() {
  save();
  X3AppActivity::onExit();
}

void PhotoFrameActivity::save() {
  X3AppsStore& st = X3APPS;
  st.frameInterval = INTERVALS[intervalIndex];
  st.frameOrder = shuffle ? 1 : 0;
  st.frameFit = fitWhole ? 1 : 0;
  if (count) st.framePhoto = names[current];
  st.saveToFile();
}

int PhotoFrameActivity::intervalSeconds() const { return INTERVALS[intervalIndex]; }

const char* PhotoFrameActivity::subtitle() const {
  static char buf[48];
  snprintf(buf, sizeof buf, "%d photo%s in /Photos", count, count == 1 ? "" : "s");
  return buf;
}

X3AppActivity::SoftKeys PhotoFrameActivity::softKeys() const {
  switch (phase) {
    case Phase::Settings:
      return {"< Change", "Change >", "Up", "Down", "Choose", "Back"};
    case Phase::Empty:
      return {"", "", "", "", "Rescan", "Exit"};
    default:
      return {"< Prev", "Next >", "", "", "Settings", "Exit"};
  }
}

void PhotoFrameActivity::scan() {
  count = 0;
  HalFile dir = Storage.open(PHOTO_DIR);
  if (!dir || !dir.isDirectory()) {
    snprintf(notice, sizeof notice, "Put BMP, JPEG or PNG files in /Photos on the SD card");
    return;
  }
  char name[128];
  for (HalFile f = dir.openNextFile(); f && count < MAX_PHOTOS; f = dir.openNextFile()) {
    if (f.isDirectory()) {
      f.close();
      continue;
    }
    f.getName(name, sizeof name);
    f.close();
    if (name[0] == '.' || !hasImageExtension(name)) continue;
    names[count++] = name;
  }
  dir.close();
  // Sort by name so "in order" is stable.
  for (int i = 1; i < count; ++i) {
    const std::string v = names[i];
    int j = i - 1;
    while (j >= 0 && names[j] > v) {
      names[j + 1] = names[j];
      --j;
    }
    names[j + 1] = v;
  }
  if (count == 0) snprintf(notice, sizeof notice, "No photos found in /Photos");
}

bool PhotoFrameActivity::cachedPath(const std::string& name, char* out, const int cap) const {
  uint32_t h = 2166136261u;
  for (const char c : name) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
  snprintf(out, cap, "%s/%08lx_%c.bmp", CACHE_DIR, static_cast<unsigned long>(h), fitWhole ? 'f' : 'c');
  return true;
}

void PhotoFrameActivity::show(const int index) {
  if (count == 0) return;
  current = ((index % count) + count) % count;
  lastChange = millis();
  refreshWhole();
}

void PhotoFrameActivity::next(const int step) {
  if (count == 0) return;
  if (shuffle && count > 1) {
    int n = current;
    while (n == current) n = esp_random() % count;
    show(n);
  } else {
    show(current + step);
  }
}

void PhotoFrameActivity::handleInput() {
  switch (phase) {
    case Phase::Showing: {
      const int interval = intervalSeconds();
      if (interval > 0 && millis() - lastChange >= static_cast<unsigned long>(interval) * 1000UL) {
        next(1);
        return;
      }
      if (hintUntil && static_cast<long>(millis() - hintUntil) >= 0) {
        hintUntil = 0;
        refreshWhole();
      }
      if (keys.pressed(K::B1)) {
        hintUntil = millis() + 3000;
        next(-1);
      } else if (keys.pressed(K::B2)) {
        hintUntil = millis() + 3000;
        next(1);
      } else if (keys.pressed(K::S1)) {
        settingsRow = 0;
        phase = Phase::Settings;
        refreshWhole();
      } else if (keys.released(K::S2)) {
        finish();
      }
      break;
    }
    case Phase::Settings:
      if (keys.repeat(K::B3)) {
        settingsRow = (settingsRow + 5) % 6;
      } else if (keys.repeat(K::B4)) {
        settingsRow = (settingsRow + 1) % 6;
      } else if (keys.pressed(K::B1) || keys.pressed(K::B2) || keys.pressed(K::S1)) {
        const int d = keys.pressed(K::B1) ? -1 : 1;
        switch (settingsRow) {
          case 0:
            intervalIndex = (intervalIndex + d + 6) % 6;
            lastChange = millis();
            break;
          case 1:
            shuffle = !shuffle;
            break;
          case 2:
            fitWhole = !fitWhole;
            break;
          case 3:
            showName = !showName;
            break;
          case 4:
            scan();
            if (current >= count) current = 0;
            snprintf(notice, sizeof notice, "%d photos", count);
            break;
          default:
            save();
            phase = count ? Phase::Showing : Phase::Empty;
            hintUntil = millis() + 3000;
            break;
        }
      } else if (keys.released(K::S2)) {
        save();
        phase = count ? Phase::Showing : Phase::Empty;
        hintUntil = millis() + 3000;
      } else {
        return;
      }
      refreshWhole();
      break;
    default:
      if (keys.pressed(K::S1)) {
        scan();
        if (count) {
          current = 0;
          phase = Phase::Showing;
          lastChange = millis();
          hintUntil = millis() + 4000;
        }
        refreshWhole();
      } else if (keys.released(K::S2)) {
        finish();
      }
      break;
  }
}

// Full-screen rendering: no header while a photo shows; the hint strip appears briefly after a key.
void PhotoFrameActivity::render(RenderLock&&) {
  renderer.clearScreen();
  if (phase == Phase::Showing) {
    drawPhoto();
    if (hintUntil) {
      const SoftKeys k = softKeys();
      GUI.drawButtonHints(renderer, k.b1, k.b2, k.b3, k.b4);
      GUI.drawSideButtonHints(renderer, k.s1, k.s2);
    }
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }
  const auto& m = UITheme::getInstance().getMetrics();
  const SoftKeys k = softKeys();
  GUI.drawHeader(renderer, Rect{0, m.topPadding, renderer.getScreenWidth(), m.headerHeight}, title(), subtitle(),
                 false);
  draw();
  GUI.drawButtonHints(renderer, k.b1, k.b2, k.b3, k.b4);
  GUI.drawSideButtonHints(renderer, k.s1, k.s2);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void PhotoFrameActivity::drawPhoto() {
  if (count == 0) return;
  const std::string& name = names[current];
  char cache[80];
  cachedPath(name, cache, sizeof cache);
  if (!Storage.exists(cache)) {
    Storage.mkdir(CACHE_DIR);
    const std::string src = std::string(PHOTO_DIR) + "/" + name;
    // Converted at the panel size: cropped to fill, or whole with margins.
    CoverToBmpConverter::coverFileToBmpFile(src, cache, 0, !fitWhole);
  }
  HalFile f;
  bool drawn = false;
  if (Storage.openFileForRead("X3F", cache, f)) {
    Bitmap bitmap(f);
    if (bitmap.parseHeaders() == BmpReaderError::Ok) {
      const int w = renderer.getScreenWidth(), h = renderer.getScreenHeight();
      const int bw = bitmap.getWidth(), bh = bitmap.getHeight();
      const int x = bw < w ? (w - bw) / 2 : 0, y = bh < h ? (h - bh) / 2 : 0;
      drawn = renderer.drawBitmap(bitmap, x, y, w, h);
    }
    f.close();
  }
  if (!drawn) {
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() / 2 - 20, "Could not show this photo", true,
                              EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, renderer.getScreenHeight() / 2 + 10, name.c_str());
  }
  if (showName || hintUntil) {
    char buf[96];
    snprintf(buf, sizeof buf, "%s  (%d of %d)", name.c_str(), current + 1, count);
    const int w = renderer.getTextWidth(UI_10_FONT_ID, buf);
    renderer.fillRect(10, 10, w + 16, 26, false);
    renderer.drawRect(10, 10, w + 16, 26, 1, true);
    renderer.drawText(UI_10_FONT_ID, 18, 14, buf);
  }
}

void PhotoFrameActivity::draw() {
  const Rect c = content();
  if (phase == Phase::Empty) {
    textCentered(UI_12_FONT_ID, Rect{0, c.y + c.height / 2 - 40, c.width, 24}, "No photos yet", true, true);
    textCentered(UI_10_FONT_ID, Rect{0, c.y + c.height / 2 - 6, c.width, 20},
                 "Copy BMP, JPEG or PNG files into /Photos on the SD card,");
    textCentered(UI_10_FONT_ID, Rect{0, c.y + c.height / 2 + 16, c.width, 20}, "then press Select to rescan.");
    textCentered(UI_10_FONT_ID, Rect{0, c.y + c.height / 2 + 50, c.width, 20},
                 "Tip: the sleep screen can also show a random image from /sleep.");
    return;
  }
  drawSettings();
}

void PhotoFrameActivity::drawSettings() {
  const Rect c = content();
  int y = c.y + 14;
  renderer.drawText(NOTOSANS_18_FONT_ID, 28, y, "Photo frame", true, EpdFontFamily::BOLD);
  y += lineHeight(NOTOSANS_18_FONT_ID) + 10;
  char buf[32];
  for (int i = 0; i < 6; ++i) {
    const char* value = nullptr;
    switch (i) {
      case 0:
        value = INTERVAL_LABELS[intervalIndex];
        break;
      case 1:
        value = shuffle ? "Shuffle" : "In order";
        break;
      case 2:
        value = fitWhole ? "Whole photo" : "Fill the screen";
        break;
      case 3:
        value = showName ? "On" : "Off";
        break;
      default:
        break;
    }
    drawMenuRow(Rect{28, y, c.width - 56, 44}, ROWS[i], value, i == settingsRow);
    y += 52;
  }
  y += 10;
  snprintf(buf, sizeof buf, "%d photos found", count);
  text(UI_10_FONT_ID, 28, y, buf);
  text(UI_10_FONT_ID, 28, y + 24, "Photos are converted once and cached in /.crosspoint/x3frame.");
  text(UI_10_FONT_ID, 28, y + 48, "The frame keeps the device awake while it is open.");
  text(UI_10_FONT_ID, 28, y + 80, notice, true, true);
}
