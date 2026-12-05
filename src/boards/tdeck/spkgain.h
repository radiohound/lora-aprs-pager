// The T-Deck's amplifier has no volume setting, so the volume is applied to the samples. `reg` is the application's volume as the pager's sound
// chip takes it (levels.h): 0xBF = 0 dB and each count 0.5 dB. Plain C++, tested in test/host/test_spkgain.cpp.
#pragma once
#include <stdint.h>
#include <math.h>

inline int32_t spkGain256(uint8_t reg) { return (int32_t)lround(256.0 * pow(10.0, ((int)reg - 0xBF) * 0.5 / 20.0)); }   // 256 = unchanged
inline int16_t spkScaled(int16_t v, int32_t gain256) {
  int32_t x = (int32_t)v * gain256 / 256;
  return x > 32767 ? 32767 : x < -32768 ? -32768 : (int16_t)x;
}
