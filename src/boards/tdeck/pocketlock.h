// The T-Deck's pocket lock. It engages whenever the screen goes off, or from the menu. While locked, the trackball, its press and every key
// are ignored except any key that types something (a letter, a number, a symbol, Space, Enter, Backspace), which unlocks and does nothing else; Shift and Alt pressed alone send nothing and do not count. A message may still light the screen; the lock stays.
// A refused key or trackball press is answered by sound only, so the screen stays as it is: "DUH duh", and the third time the way out is spoken.
// Plain C++, tested in test/host/test_pocketlock.cpp.
#pragma once
#include <stdint.h>
#include <vector>
#include "../../keymap.h"
#include "../../msgsounds.h"

static const uint32_t POCKET_LIT_MS = 30000;         // locked and lit (a message arrived): off again after this
static const uint32_t POCKET_SOUND_GAP_MS = 500, POCKET_FORGET_MS = 30000;
static const int POCKET_SPEAK_AT = 3;
static const char *const POCKET_HOW = "Press any key to unlock.";
enum PocketSound { POCKET_QUIET, POCKET_DUH, POCKET_SPEAK };
// Is this event one press of a key that the lock refuses? A capital or a symbol also sends Shift and Alt: those are not counted.
inline bool pocketCounts(uint8_t e) { uint8_t raw = e & 0x7F; return (e & 0x80) && raw != KEY_SHIFT && raw != KEY_ALT; }
// "DUH duh": a higher, louder note and a lower, softer one. The third harmonic is mixed in, as the small speaker gives little of the low notes.
inline void pocketDuh(std::vector<int16_t> &out, int16_t peak) {
  auto note = [&](float hz, int ms, float level) {
    size_t from = out.size(); soundGlide(out, hz, hz, ms, level * 0.6f);
    std::vector<int16_t> up; soundGlide(up, hz * 3, hz * 3, ms, level * 0.4f);
    for (size_t i = 0; i < up.size(); i++) out[from + i] = (int16_t)(out[from + i] + up[i]);
  };
  note(330, 150, peak); soundGlide(out, 0, 0, 60, 0); note(247, 190, peak * 0.6f);
}
struct PocketLock {
  bool on = false;
  int swallow = -1;                                   // the unlocking key, whose release is dropped too
  int tries = 0; uint32_t triedAt = 0;
  void engage() { on = true; swallow = -1; tries = 0; }
  // A refused press at this time: what to answer with. Presses close on one another get one answer; after a quiet while the count starts again.
  PocketSound refused(uint32_t now) {
    if (tries && now - triedAt < POCKET_SOUND_GAP_MS) return POCKET_QUIET;
    if (tries && now - triedAt >= POCKET_FORGET_MS) tries = 0;
    triedAt = now;
    if (++tries < POCKET_SPEAK_AT) return POCKET_DUH;
    tries = 0; return POCKET_SPEAK;
  }
  // One key event (bit 7 = pressed). True = the application must not see it. unlocked: this event ended the lock.
  bool key(uint8_t e, bool &unlocked) {
    unlocked = false;
    uint8_t raw = e & 0x7F; bool down = e & 0x80;
    if (!on) { if (!down && raw == swallow) { swallow = -1; return true; } return false; }
    if (down && raw != KEY_SHIFT && raw != KEY_ALT) { on = false; swallow = raw; unlocked = true; }
    return true;
  }
};
