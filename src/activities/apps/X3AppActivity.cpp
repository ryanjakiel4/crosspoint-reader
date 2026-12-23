#include "X3AppActivity.h"

#include <Arduino.h>

#include <algorithm>

#include "components/UITheme.h"
#include "fontIds.h"

X3AppActivity::X3AppActivity(const char* name, GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity(name, renderer, mappedInput) {}

void X3AppActivity::onEnter() {
  Activity::onEnter();
  dirtyAll = true;
  requestUpdate();
}

void X3AppActivity::loop() {
  keys.update(mappedInput, millis());
  if (keys.longPressed(AppInput::S2)) {
    activityManager.goHome();
    return;
  }
  handleInput();
}

Rect X3AppActivity::content() const {
  const auto& m = UITheme::getInstance().getMetrics();
  const int top = m.topPadding + m.headerHeight;
  return Rect{0, top, renderer.getScreenWidth(), renderer.getScreenHeight() - top - m.buttonHintsHeight};
}

void X3AppActivity::markDirty(const int x, const int y, const int w, const int h) {
  if (dirtyAll) return;
  if (dw == 0) {
    dx = x, dy = y, dw = w, dh = h;
    return;
  }
  const int x1 = std::max(dx + dw, x + w), y1 = std::max(dy + dh, y + h);
  dx = std::min(dx, x);
  dy = std::min(dy, y);
  dw = x1 - dx;
  dh = y1 - dy;
}

void X3AppActivity::render(RenderLock&&) {
  const auto& m = UITheme::getInstance().getMetrics();
  const SoftKeys k = softKeys();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, m.topPadding, renderer.getScreenWidth(), m.headerHeight}, title(), subtitle(),
                 false);
  draw();
  // Front strip in the user's configured order (Back, Select, Left, Right); side strip top/bottom.
  const auto front = mappedInput.mapFrontLabels(k.s2, k.s1, k.b3, k.b4);
  GUI.drawButtonHints(renderer, front.btn1, front.btn2, front.btn3, front.btn4);
  GUI.drawSideButtonHints(renderer, k.b1, k.b2);
  if (dirtyAll || dw == 0) {
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  } else {
    renderer.displayWindow(dx, dy, dw, dh);
  }
  dirtyAll = false;
  dw = dh = 0;
}

int X3AppActivity::textWidth(const int fontId, const char* s, const bool bold) const {
  return renderer.getTextWidth(fontId, s, bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
}

void X3AppActivity::text(const int fontId, const int x, const int y, const char* s, const bool black,
                         const bool bold) const {
  renderer.drawText(fontId, x, y, s, black, bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
}

void X3AppActivity::textCentered(const int fontId, const Rect& r, const char* s, const bool black,
                                 const bool bold) const {
  const int w = textWidth(fontId, s, bold);
  const int h = lineHeight(fontId);
  text(fontId, r.x + (r.width - w) / 2, r.y + (r.height - h) / 2, s, black, bold);
}

void X3AppActivity::textRight(const int fontId, const int right, const int y, const char* s, const bool black,
                              const bool bold) const {
  text(fontId, right - textWidth(fontId, s, bold), y, s, black, bold);
}

void X3AppActivity::glyphCentered(const int fontId, const uint32_t cp, const Rect& r, const int scale256,
                                  const bool bold) const {
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  int32_t advanceFP = 0;
  int top = 0;
  if (!renderer.getCodepointMetrics(fontId, cp, style, advanceFP, top)) return;
  const int advance = ((advanceFP >> 4) * scale256) >> 8;
  const int ascent = (renderer.getFontAscenderSize(fontId) * scale256) >> 8;
  const int x = r.x + (r.width - advance) / 2;
  const int baseline = r.y + (r.height + ascent) / 2;
  renderer.drawScaledCodepoint(fontId, cp, style, x, baseline, scale256);
}

void X3AppActivity::drawMenuRow(const Rect& r, const char* label, const char* value, const bool selected) const {
  if (selected) {
    renderer.fillRect(r.x, r.y, r.width, r.height, true);
  } else {
    renderer.drawRect(r.x, r.y, r.width, r.height, 2, true);
  }
  const int h = lineHeight(UI_12_FONT_ID);
  const int y = r.y + (r.height - h) / 2;
  text(UI_12_FONT_ID, r.x + 14, y, label, !selected, true);
  if (value && value[0]) {
    char buf[48];
    if (selected) {
      snprintf(buf, sizeof buf, "< %s >", value);  // ◀ value ▶
    } else {
      snprintf(buf, sizeof buf, "%s", value);
    }
    textRight(UI_12_FONT_ID, r.x + r.width - 14, y, buf, !selected, false);
  }
}

Rect X3AppActivity::panel(const int width, const int height, const char* heading) const {
  const Rect c = content();
  const int x = c.x + (c.width - width) / 2, y = c.y + (c.height - height) / 2;
  renderer.fillRect(x + 6, y + 6, width, height, true);  // drop shadow
  renderer.fillRect(x, y, width, height, false);
  renderer.drawRect(x, y, width, height, 3, true);
  const int hh = lineHeight(UI_12_FONT_ID) + 12;
  textCentered(UI_12_FONT_ID, Rect{x, y + 4, width, hh}, heading, true, true);
  return Rect{x + 12, y + hh + 6, width - 24, height - hh - 18};
}
