// The speaker volume (5 steps) and the steps the pager's own menu offers for screen brightness. Plain C++, tested in test/host/test_levels.cpp.
#pragma once
#include <stdint.h>

static const int VOLUME_MOST = 5, VOLUME_DEFAULT = 4;
// The sound chip's volume register for a step: 0xBF is 0 dB and each count is 0.5 dB. Steps are 6 dB apart; 4 is 0 dB.
inline uint8_t volumeRegister(int step) { if (step < 1) step = 1; if (step > VOLUME_MOST) step = VOLUME_MOST; return (uint8_t)(0xBF + (step - VOLUME_DEFAULT) * 12); }
// A battery warning is never played quieter than step 3, however low the volume is set.
inline int warningVolume(int step) { return step < 3 ? 3 : step; }

static const int BRIGHT_STEPS = 5;
static const int BRIGHT_LEVEL[BRIGHT_STEPS] = {25, 60, 110, 160, 255};     // of 255; 160 is the default
// Which step is nearest to a brightness (the phone page can set any value).
inline int brightStep(int level) { int best = 0; for (int i = 1; i < BRIGHT_STEPS; i++) if ((level > BRIGHT_LEVEL[i] ? level - BRIGHT_LEVEL[i] : BRIGHT_LEVEL[i] - level) < (level > BRIGHT_LEVEL[best] ? level - BRIGHT_LEVEL[best] : BRIGHT_LEVEL[best] - level)) best = i; return best; }
