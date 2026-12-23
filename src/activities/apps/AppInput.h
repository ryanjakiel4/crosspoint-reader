#pragma once
#include <cstdint>

class MappedInputManager;

// Per-frame view of the X3's six game keys, named by the role CrossPoint itself gives them so the
// apps feel like the stock UI: S2 is the front Back button and S1 the front Select button (the
// first rocker), B3|B4 are the second rocker (Left|Right, which stock lists use as up/down), and
// B1|B2 are the two side keys (top|bottom), which each app uses for its own pair of actions. The
// names come from the X3 Sim, where the keys were laid out differently; the aliases say what they
// are now. Adds auto-repeat and a one-shot long press on top of MappedInputManager's edges.
class AppInput {
 public:
  enum Key : uint8_t { B1, B2, B3, B4, S1, S2, COUNT };
  static constexpr Key SIDE_TOP = B1, SIDE_BOTTOM = B2, LEFT = B3, RIGHT = B4, SELECT = S1, BACK = S2;
  static constexpr unsigned long LONG_MS = 500;
  static constexpr unsigned long REPEAT_DELAY_MS = 300;
  static constexpr unsigned long REPEAT_INTERVAL_MS = 110;

  void update(const MappedInputManager& in, unsigned long nowMs);

  bool pressed(Key k) const { return (pressedBits >> k) & 1; }
  bool released(Key k) const { return (releasedBits >> k) & 1; }
  bool held(Key k) const { return (heldBits >> k) & 1; }
  // Press edge or an auto-repeat tick while held.
  bool repeat(Key k) const { return pressed(k) || ((repeatBits >> k) & 1); }
  // Fires once when the key has been held LONG_MS; the following release is reported as suppressed.
  bool longPressed(Key k) const { return (longBits >> k) & 1; }
  // A release that ends a long press (so callers can ignore it).
  bool suppressedRelease(Key k) const { return (suppressedBits >> k) & 1; }
  unsigned long heldMs(Key k) const { return held(k) ? now - downAt[k] : 0; }

 private:
  unsigned long now = 0;
  unsigned long downAt[COUNT] = {};
  unsigned long nextRepeat[COUNT] = {};
  uint8_t pressedBits = 0, releasedBits = 0, heldBits = 0, repeatBits = 0, longBits = 0, suppressedBits = 0;
  uint8_t longFired = 0;
};
