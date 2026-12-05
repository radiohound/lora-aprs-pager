// When you ask the pager for something it cannot do, it says so: a box that tells why and what to do, and (when the message sound is "Text to Speech (read aloud)") a spoken
// a few words spoken on the pager (PicoTTS, src/app/tts.cpp). Only for things asked for by hand, never for what
// the pager does by itself. Plain C++, tested in test/host/test_refusal.cpp.
#pragma once
#include <stdint.h>
#include <string>

enum Refusal : uint8_t { REF_NONE = 0, REF_POWER_USB, REF_NO_FIX, REF_NO_CALL, REF_COUNT };
struct RefusalText { const char *title, *why, *todo, *say; };      // say: the few words spoken (message sound "Text to Speech (read aloud)")
inline RefusalText refusalText(int r) {
  static const RefusalText T[REF_COUNT] = {
    {"", "", "", ""},
    {"CAN'T POWER OFF", "USB is plugged in.", "Unplug it, then choose Power off.", "USB is plugged in."},
    {"NO BEACON SENT", "There is no GPS fix yet.", "Wait for one under open sky.", "No GPS fix."},
    {"NOTHING SENT", "No call sign is saved.", "Press Enter and set yours.", "No call sign."}};
  return T[(r > 0 && r < REF_COUNT) ? r : 0];
}
// What is said: only the few words, as the box on the screen has the rest.
inline std::string refusalSpeech(int r) { return refusalText(r).say; }
static const uint32_t REFUSAL_BOX_MS = 8000;          // the box goes by itself; a key closes it sooner
