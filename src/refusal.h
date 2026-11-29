// When you ask the pager for something it cannot do, it says so: a box that tells why and what to do, and (a setting) a spoken
// "I'm afraid I can't do that" (src/voice_refuse.pcm, a synthetic voice from espeak-ng). Only for things asked for by hand, never for what
// the pager does by itself. Plain C++, tested in test/host/test_refusal.cpp.
#pragma once
#include <stdint.h>

enum Refusal : uint8_t { REF_NONE = 0, REF_POWER_USB, REF_NO_FIX, REF_NO_CALL, REF_COUNT };
struct RefusalText { const char *title, *why, *todo; };
inline RefusalText refusalText(int r) {
  static const RefusalText T[REF_COUNT] = {
    {"", "", ""},
    {"CAN'T POWER OFF", "USB is plugged in.", "Unplug it, then choose Power off."},
    {"NO BEACON SENT", "There is no GPS fix yet.", "Wait for one under open sky."},
    {"NOTHING SENT", "No call sign is saved.", "Press Enter and set yours."}};
  return T[(r > 0 && r < REF_COUNT) ? r : 0];
}
static const uint32_t REFUSAL_BOX_MS = 8000;          // the box goes by itself; a key closes it sooner
