// Finding the GPS by listening only: which pin it talks on and how fast. Each setting is tried for a while; the first one that gives two
// sentences with good checksums is kept. Plain C++, tested in test/host/test_gpshunt.cpp.
#pragma once
#include <stdint.h>

struct GpsSetting { int rxPin; uint32_t baud; };
// The pin the working CA2RXU firmware receives on (44) first, at its two speeds; then the other GPS pin.
static const GpsSetting GPS_SETTINGS[] = {{44, 38400}, {44, 9600}, {43, 38400}, {43, 9600}};
static const int GPS_SETTING_COUNT = sizeof GPS_SETTINGS / sizeof GPS_SETTINGS[0];
static const uint32_t GPS_TRY_MS = 3000, GPS_GOOD_NEEDED = 2;

struct GpsHunt {
  int at = 0; bool found = false; uint32_t since = 0, goodAtStart = 0; int rounds = 0;     // rounds: times every setting has failed
  const GpsSetting &now() const { return GPS_SETTINGS[at]; }
  void start(uint32_t ms, uint32_t good) { since = ms; goodAtStart = good; }
  // good: all good sentences so far. true: the setting changed and the port has to be opened again.
  bool step(uint32_t ms, uint32_t good) {
    if (found) return false;
    if (good - goodAtStart >= GPS_GOOD_NEEDED) { found = true; return false; }
    if (ms - since < GPS_TRY_MS) return false;
    at = (at + 1) % GPS_SETTING_COUNT; if (!at) rounds++;
    start(ms, good);
    return true;
  }
};
