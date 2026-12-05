// Host test for src/tdeck_test/gpshunt.h.  Run:
//   c++ -std=c++17 -I src test/host/test_gpshunt.cpp -o /tmp/test_gpshunt && /tmp/test_gpshunt
#include <cstdio>
#include "tdeck_test/gpshunt.h"

static int fails = 0;
static void expect(bool c, const char *what) { if (!c) { fails++; printf("FAIL: %s\n", what); } }

int main() {
  GpsHunt h; h.start(1000, 0);
  expect(h.now().rxPin == 44 && h.now().baud == 38400, "starts on pin 44 at 38400");
  expect(!h.step(3999, 0) && h.at == 0, "stays for the whole try");
  expect(h.step(4000, 1) && h.now().baud == 9600, "one good sentence is not enough");
  expect(!h.step(5000, 2) && !h.found, "a sentence from the last setting does not count");
  expect(!h.step(5100, 3) && h.found, "two good sentences: found");
  expect(!h.step(99000, 3) && h.at == 1, "found is kept, also when the GPS goes quiet");
  GpsHunt n; n.start(0, 0); uint32_t t = 0; int changes = 0;
  for (int i = 0; i < GPS_SETTING_COUNT; i++) { t += GPS_TRY_MS; changes += n.step(t, 0); }
  expect(changes == GPS_SETTING_COUNT && n.at == 0 && n.rounds == 1, "nothing heard: round to the start again");
  GpsHunt w; w.start(0xFFFFFF00u, 0);
  expect(!w.step(100, 0) && w.step(0xFFFFFF00u + GPS_TRY_MS, 0), "across the clock wrapping around");
  printf(fails ? "%d FAILED\n" : "all gpshunt tests passed\n", fails);
  return fails ? 1 : 0;
}
