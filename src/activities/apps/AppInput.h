#pragma once
#include <cstdint>

class MappedInputManager;

// Per-frame view of the X3's six game keys: the four front buttons by physical position (two
// rockers, B1|B2 and B3|B4) and the two side keys (S1 upper, S2 lower). Adds auto-repeat and a
// one-shot long press on top of MappedInputManager's edges; timings match the X3 Sim.
class AppInput {
 public:
  enum Key : uint8_t { B1, B2, B3, B4, S1, S2, COUNT };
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
