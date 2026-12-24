// Click and hold detection for one button. Plain C++, tested in test/host.
#pragma once
#include <stdint.h>

enum BtnEvent { BTN_NONE, BTN_CLICK, BTN_HOLD, BTN_REPEAT, BTN_LONG };
static const uint32_t BTN_DEBOUNCE_MS = 25, BTN_HOLD_MS = 500, BTN_REPEAT_MS = 250, BTN_LONG_MS = 1500;

struct Button {
  bool raw = false, down = false, held = false, longSent = false;
  uint32_t changedAt = 0, downAt = 0, repeatAt = 0;
  // pressed: the pin is low now. A click is reported on release, so a hold is never also a click.
  BtnEvent update(bool pressed, uint32_t now) {
    if (pressed != raw) { raw = pressed; changedAt = now; }
    if (raw != down && now - changedAt >= BTN_DEBOUNCE_MS) {
      down = raw;
      if (down) { downAt = now; held = longSent = false; }
      else if (!held) return BTN_CLICK;
    }
    if (!down) return BTN_NONE;
    if (!held && now - downAt >= BTN_HOLD_MS) { held = true; repeatAt = now; return BTN_HOLD; }
    if (held && !longSent && now - downAt >= BTN_LONG_MS) { longSent = true; return BTN_LONG; }
    if (held && now - repeatAt >= BTN_REPEAT_MS) { repeatAt = now; return BTN_REPEAT; }
    return BTN_NONE;
  }
};
