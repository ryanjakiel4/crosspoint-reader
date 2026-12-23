#pragma once
#include <GfxRenderer.h>

#include "AppInput.h"
#include "activities/Activity.h"
#include "components/UITheme.h"
#include "fontIds.h"

// Base for the X3 Sim app ports. Input follows the two-rocker convention (see AppInput); a held
// S2 always returns to the home screen. Rendering: subclasses paint the whole content area in
// draw(); the base adds the header and the hint strips and refreshes either the full panel or
// the rectangle the subclass marked dirty.
class X3AppActivity : public Activity {
 public:
  X3AppActivity(const char* name, GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 protected:
  // Hint labels by logical key (see AppInput): b1/b2 the side keys, b3/b4 the second rocker,
  // s1 Select, s2 Back.
  struct SoftKeys {
    const char* b1;
    const char* b2;
    const char* b3;
    const char* b4;
    const char* s1;
    const char* s2;
  };

  AppInput keys;

  virtual void handleInput() = 0;
  virtual void draw() = 0;
  virtual SoftKeys softKeys() const = 0;
  virtual const char* title() const = 0;
  // Status text drawn in the header's subtitle slot (nullptr for none).
  virtual const char* subtitle() const { return nullptr; }

  // Content area between the header and the front-button hint strip, in screen coordinates.
  Rect content() const;
  // Schedule a refresh of a rectangle only (keeps e-ink flicker down); requestUpdate() still needed.
  void markDirty(int x, int y, int w, int h);
  void refreshAll() { dirtyAll = true; }
  void refreshRect(int x, int y, int w, int h) {
    markDirty(x, y, w, h);
    requestUpdate();
  }
  void refreshWhole() {
    dirtyAll = true;
    requestUpdate();
  }

  // Text helpers (y is the top of the line box).
  int lineHeight(int fontId) const { return renderer.getLineHeight(fontId); }
  int fontH() const { return renderer.getLineHeight(UI_12_FONT_ID); }
  int textWidth(int fontId, const char* s, bool bold = false) const;
  void text(int fontId, int x, int y, const char* s, bool black = true, bool bold = false) const;
  void textCentered(int fontId, const Rect& r, const char* s, bool black = true, bool bold = false) const;
  void textRight(int fontId, int right, int y, const char* s, bool black = true, bool bold = false) const;
  // One glyph scaled by scale256/256, centred in r (big digits, symbols).
  void glyphCentered(int fontId, uint32_t cp, const Rect& r, int scale256, bool bold = false) const;
  // A framed row like the X3 Sim's EInkRow: inverted when selected.
  void drawMenuRow(const Rect& r, const char* label, const char* value, bool selected) const;
  // Bordered overlay panel with a title; returns the inner rect for the caller's content.
  Rect panel(int width, int height, const char* heading) const;

 private:
  bool dirtyAll = true;
  int dx = 0, dy = 0, dw = 0, dh = 0;
};
