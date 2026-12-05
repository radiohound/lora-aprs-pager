// The T-Deck's pocket lock. It engages whenever the screen goes off, or from the menu. While locked, the trackball, its press and every key
// are ignored except Space and Backspace, which unlock and do nothing else. A message may still light the screen; the lock stays.
// Plain C++, tested in test/host/test_pocketlock.cpp.
#pragma once
#include <stdint.h>
#include "../../keymap.h"

static const uint32_t POCKET_LIT_MS = 30000;         // locked and lit (a message arrived): off again after this
struct PocketLock {
  bool on = false;
  int swallow = -1;                                   // the unlocking key, whose release is dropped too
  void engage() { on = true; swallow = -1; }
  // One key event (bit 7 = pressed). True = the application must not see it. unlocked: this event ended the lock.
  bool key(uint8_t e, bool &unlocked) {
    unlocked = false;
    uint8_t raw = e & 0x7F; bool down = e & 0x80;
    if (!on) { if (!down && raw == swallow) { swallow = -1; return true; } return false; }
    if (down && (raw == KEY_SPACE || raw == KEY_BACKSPACE)) { on = false; swallow = raw; unlocked = true; }
    return true;
  }
};
