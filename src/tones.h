// The warning sounds: short runs of tones, made as 16 kHz 16 bit samples. Plain C++, tested in test/host/test_batterywarn.cpp.
#pragma once
#include <math.h>
#include <stdint.h>
#include <vector>

struct Tone { uint16_t hz; uint16_t ms; };                  // hz 0 = silence
static const uint32_t TONE_RATE = 16000;
static const int TONE_FADE = 80;                            // samples (5 ms) faded in and out, so a tone does not click

// 1 = battery low (two falling notes), 2 = very low (the same pair three times, higher), 3 = empty (three long falling notes).
inline const Tone *warningTones(int kind, int &n) {
  static const Tone LOW_T[] = {{1319, 160}, {0, 60}, {988, 260}};
  static const Tone VERY_T[] = {{1760, 130}, {1319, 130}, {0, 120}, {1760, 130}, {1319, 130}, {0, 120}, {1760, 130}, {1319, 260}};
  static const Tone EMPTY_T[] = {{1319, 400}, {0, 80}, {988, 400}, {0, 80}, {659, 700}};
  if (kind == 1) { n = 3; return LOW_T; }
  if (kind == 2) { n = 8; return VERY_T; }
  if (kind == 3) { n = 5; return EMPTY_T; }
  n = 0; return nullptr;
}
inline void makeTone(const Tone &t, int16_t peak, std::vector<int16_t> &out) {
  int count = (int)((uint32_t)t.ms * TONE_RATE / 1000);
  for (int i = 0; i < count; i++) {
    if (!t.hz) { out.push_back(0); continue; }
    float fade = 1.0f; if (i < TONE_FADE) fade = (float)i / TONE_FADE; else if (count - 1 - i < TONE_FADE) fade = (float)(count - 1 - i) / TONE_FADE;
    out.push_back((int16_t)lroundf(sinf(6.2831853f * t.hz * i / TONE_RATE) * peak * fade));
  }
}
