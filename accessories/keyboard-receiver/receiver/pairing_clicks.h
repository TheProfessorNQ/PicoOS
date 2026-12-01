#pragma once
#include <stdint.h>

class PairingClicks {
public:
  explicit PairingClicks(bool initiallyDown)
      : rawDown(initiallyDown), stableDown(initiallyDown) {}

  bool update(bool down, uint32_t now) {
    // Keep the most recent presses, so a slow first click cannot spoil a
    // subsequent rapid triple. Unsigned elapsed time handles millis() wrap.
    while (count && now - starts[first] > 2000u) {
      first = (first + 1) % 3;
      --count;
    }
    if (down != rawDown) {
      rawDown = down;
      changedAt = now;
    }
    if (down == stableDown || now - changedAt < 25u) return false;
    stableDown = down;
    if (down) {
      starts[(first + count) % 3] = now;
      ++count;
    } else if (count == 3) {
      count = 0;
      return true;
    }
    return false;
  }

private:
  bool rawDown, stableDown;
  uint32_t changedAt = 0, starts[3] = {};
  unsigned first = 0, count = 0;
};
