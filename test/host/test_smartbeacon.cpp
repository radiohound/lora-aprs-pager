#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include "beacon.h"
static int n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
int main() {
  const double LA = 37.0, LO = -122.0, M = 1.0 / 111320.0;      // one metre of latitude
  BeaconScheduler b; b.movingMs = 60000;
  for (double v : {-1.0, 0.0, 30.0, 90.0, 200.0}) { b.speedKmh = v; expect(b.movingIntervalMs() == 60000, "off: always the moving interval"); }
  b.smart = true;
  struct { double kmh; uint32_t s; } want[] = {{-1, 60}, {0, 180}, {5, 180}, {29.9, 180}, {30, 180}, {45, 120}, {60, 90}, {75, 72}, {90, 60}, {130, 60}};
  for (auto &w : want) { b.speedKmh = w.kmh; uint32_t got = b.movingIntervalMs(); expect(got >= w.s * 1000 - 5 && got <= w.s * 1000 + 5, "the table"); }
  uint32_t last = 1000000; for (double v = 0; v < 150; v += 0.5) { b.speedKmh = v; expect(b.movingIntervalMs() <= last, "never longer when faster"); last = b.movingIntervalMs(); }
  b.movingMs = 90000; b.speedKmh = 45; expect(b.movingIntervalMs() == 180000, "follows the chosen moving interval"); b.movingMs = 60000;
  b.start(0); b.sent(100000, LA, LO);
  b.speedKmh = 45; expect(!b.due(100000 + 119000, true, LA + 1500 * M, LO) && b.due(100000 + 120000, true, LA + 1500 * M, LO), "at 45 km/h: after 120 s");
  b.speedKmh = 90; expect(b.due(100000 + 60000, true, LA + 1500 * M, LO), "at 90 km/h: after 60 s");
  expect(!b.due(100000 + 60000, true, LA + 150 * M, LO), "still needs the distance moved");
  b.speedKmh = 0; expect(!b.due(100000 + 599000, true, LA, LO) && b.due(100000 + 600000, true, LA, LO), "standing still: the standing-still interval, as before");
  b.movingMs = 30000; b.speedKmh = 100; expect(!b.due(100000 + 29999, true, LA + 900 * M, LO), "never closer than 30 s"); b.movingMs = 60000;
  expect(!b.turnAllowed(100000 + 44999, LA + 100 * M, LO) && b.turnAllowed(100000 + 45000, LA + 100 * M, LO), "turn: 45 s after the last beacon");
  expect(!b.turnAllowed(100000 + 60000, LA + 49 * M, LO) && b.turnAllowed(100000 + 60000, LA + 51 * M, LO), "turn: 50 m from it");
  b.smart = false; expect(!b.turnAllowed(100000 + 60000, LA + 100 * M, LO), "off: no turn beacons"); b.smart = true;
  b.start(200000); expect(!b.turnAllowed(300000, LA + 100 * M, LO), "no turn beacon before the first beacon");
  b.sent(0xFFFFFFFFu - 10000, LA, LO); expect(b.turnAllowed(40000, LA + 100 * M, LO), "across the clock wrapping round");
  printf("all %d smart beacon tests passed\n", n); return 0;
}
