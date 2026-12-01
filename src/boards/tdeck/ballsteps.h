// Turns the trackball's line changes ("counts") into steps. The ball has no clicks to feel, so how many counts make a step was set by hand:
// 2, half as sensitive as one step per count (tried on the device, 2026-11-30). Counts left over are kept for the next call.
// Plain C++, tested in test/host/test_ballsteps.cpp.
#pragma once
#include <stdint.h>

static const uint32_t BALL_COUNTS_PER_STEP = 2;

struct BallSteps {
  uint32_t seen = 0;          // counts already turned into steps
  // total: all counts so far on one line. Returns the whole new steps. The counter may wrap around.
  uint32_t take(uint32_t total, uint32_t perStep = BALL_COUNTS_PER_STEP) {
    uint32_t n = (total - seen) / perStep;
    seen += n * perStep;
    return n;
  }
  void skip(uint32_t total) { seen = total; }     // forget what is waiting (after changing screens)
};
