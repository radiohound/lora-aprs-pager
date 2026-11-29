// Host tests for src/levels.h.  Run:  c++ -std=c++17 -I src test/host/test_levels.cpp -o /tmp/test_levels && /tmp/test_levels
#include <cstdio>
#include "levels.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
int main() {
  expect(volumeRegister(4) == 0xBF, "the default step is 0 dB, as the sounds were tried");
  expect(volumeRegister(1) == 0x9B && volumeRegister(5) == 0xCB, "-18 dB to +6 dB");
  for (int v = 2; v <= 5; v++) expect(volumeRegister(v) - volumeRegister(v - 1) == 12, "6 dB a step");
  expect(volumeRegister(0) == volumeRegister(1) && volumeRegister(9) == volumeRegister(5), "kept within the steps");
  expect(warningVolume(1) == 3 && warningVolume(3) == 3 && warningVolume(5) == 5, "a battery warning is never quieter than 3");
  for (int i = 0; i < BRIGHT_STEPS; i++) expect(brightStep(BRIGHT_LEVEL[i]) == i && BRIGHT_LEVEL[i] >= 10 && BRIGHT_LEVEL[i] <= 255, "each step finds itself, and is a brightness the settings allow");
  expect(brightStep(10) == 0 && brightStep(255) == 4 && brightStep(150) == 3, "the nearest step");
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
