#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include "loraparams.h"
static int n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
static bool near(double a, double b, double e) { return fabs(a - b) <= e; }
int main() {
  for (double f : {433.775, 434.855, 439.9125, 420.0, 450.0, 433.9, 432.5, 438.2125}) expect(loraFreqOk(f), "allowed frequencies");
  for (double f : {419.9975, 450.0025, 433.7751, 433.776, 868.1, 0.0, -433.775, 433.7753}) expect(!loraFreqOk(f), "refused frequencies");
  expect(near(loraFreqSnap(433.7749), 433.775, 1e-9) && near(loraFreqSnap(100), 420.0, 1e-9) && near(loraFreqSnap(500), 450.0, 1e-9), "snapping and limits");
  expect(near(loraFreqMove(433.775, 1, 12.5), 433.7875, 1e-9) && near(loraFreqMove(433.775, -2, 100), 433.575, 1e-9) && near(loraFreqMove(449.99, 5, 1000), 450.0, 1e-9) && near(loraFreqMove(420.0, -1, 12.5), 420.0, 1e-9), "moving by steps stays in range");
  { double f = 433.775; for (int i = 0; i < 4000; i++) f = loraFreqMove(f, 1, 2.5); expect(near(f, 443.775, 1e-6) || near(f, 450.0, 1e-6), "no drift over many small steps"); expect(loraFreqOk(f), "and still allowed"); }
  expect(loraBwIndex(125) == 2 && loraBwIndex(31.25) == 0 && loraBwIndex(500) == 4 && loraBwIndex(7.8) == -1 && loraBwIndex(100) == -1, "bandwidths");
  expect(loraPreamble(5) == 12 && loraPreamble(6) == 12 && loraPreamble(7) == 8 && loraPreamble(12) == 8, "preamble");
  // the figures from the airtime table given in the README (70 bytes, 125 kHz); SF12 and SF7 are checked against the usual calculators
  expect(near(loraAirtimeMs(12, 125, 70) / 1000, 2.96, 0.02) && near(loraAirtimeMs(7, 125, 70) / 1000, 0.13, 0.01) && near(loraAirtimeMs(10, 125, 70) / 1000, 0.78, 0.02), "airtime SF12, SF10, SF7");
  expect(loraAirtimeMs(5, 125, 70) < loraAirtimeMs(6, 125, 70) && loraAirtimeMs(6, 125, 70) < loraAirtimeMs(7, 125, 70), "SF5 faster than SF6 faster than SF7");
  expect(near(loraAirtimeMs(7, 250, 70) * 2, loraAirtimeMs(7, 125, 70), 6.0) && loraAirtimeMs(12, 62.5, 70) > loraAirtimeMs(12, 125, 70) * 1.9, "double the bandwidth, half the time");
  expect(loraAirtimeMs(12, 31.25, 70) / 1000 > 11 && loraAirtimeMs(12, 31.25, 70) / 1000 < 14, "the slowest choice is about 12 s");
  expect(loraPresetIndex(12, 125, 433.775) == 0 && loraPresetIndex(7, 125, 433.775) == 1 && loraPresetIndex(7, 250, 433.775) == -1 && loraPresetIndex(7, 125, 434.855) == -1 && loraPresetIndex(9, 125, 433.775) == -1, "presets");
  printf("all %d lora parameter tests passed\n", n); return 0;
}
