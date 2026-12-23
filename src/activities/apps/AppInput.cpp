#include "AppInput.h"

#include "MappedInputManager.h"

void AppInput::update(const MappedInputManager& in, const unsigned long nowMs) {
  now = nowMs;
  pressedBits = releasedBits = heldBits = repeatBits = longBits = suppressedBits = 0;
  for (uint8_t k = 0; k < COUNT; ++k) {
    bool down, up, held;
    if (k < S1) {
      down = in.wasFrontPressed(k);
      up = in.wasFrontReleased(k);
      held = in.isFrontPressed(k);
    } else {
      const auto b = k == S1 ? MappedInputManager::Button::Up : MappedInputManager::Button::Down;
      down = in.wasPressed(b);
      up = in.wasReleased(b);
      held = in.isPressed(b);
    }
    const uint8_t bit = 1u << k;
    if (down) {
      pressedBits |= bit;
      downAt[k] = now;
      nextRepeat[k] = now + REPEAT_DELAY_MS;
      longFired &= ~bit;
    }
    if (held) {
      heldBits |= bit;
      if (now >= nextRepeat[k]) {
        repeatBits |= bit;
        nextRepeat[k] += REPEAT_INTERVAL_MS;
        if (nextRepeat[k] < now) nextRepeat[k] = now + REPEAT_INTERVAL_MS;
      }
      if (!(longFired & bit) && now - downAt[k] >= LONG_MS) {
        longFired |= bit;
        longBits |= bit;
      }
    }
    if (up) {
      if (longFired & bit) {
        suppressedBits |= bit;
        longFired &= ~bit;
      } else {
        releasedBits |= bit;
      }
    }
  }
}
