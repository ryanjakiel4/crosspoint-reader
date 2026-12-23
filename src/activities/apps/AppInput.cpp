#include "AppInput.h"

#include "MappedInputManager.h"

void AppInput::update(const MappedInputManager& in, const unsigned long nowMs) {
  now = nowMs;
  pressedBits = releasedBits = heldBits = repeatBits = longBits = suppressedBits = 0;
  using B = MappedInputManager::Button;
  static constexpr B ROLE[COUNT] = {B::Up, B::Down, B::Left, B::Right, B::Confirm, B::Back};
  for (uint8_t k = 0; k < COUNT; ++k) {
    const B b = ROLE[k];
    const bool down = in.wasPressed(b);
    const bool up = in.wasReleased(b);
    const bool held = in.isPressed(b);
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
