// The stations heard, the most recently heard first in the list. A full table drops the one heard longest ago.
// Plain C++, tested in test/host/test_heard.cpp.
#pragma once
#include <stdint.h>
#include <string.h>

static const int HEARD_MAX = 24;
struct Heard {
  char call[10], via[10];            // via: the digipeater whose signal this was ("" = heard directly)
  double lat, lon; bool havePos;     // the last position it gave
  char table, sym;                   // the APRS symbol sent with it
  float rssi, snr;                   // of the last copy heard
  uint32_t at; uint16_t count; bool used;
};
struct HeardTable {
  Heard s[HEARD_MAX] = {};
  // pos: nullptr = this packet had no position (an earlier one is kept). Returns the station.
  Heard &add(const char *call, const char *via, const double *pos, float rssi, float snr, uint32_t now) {
    int slot = -1, freeSlot = -1, oldest = 0;
    for (int i = 0; i < HEARD_MAX; i++) {
      if (!s[i].used) { if (freeSlot < 0) freeSlot = i; continue; }
      if (strncmp(s[i].call, call, sizeof s[i].call - 1) == 0) { slot = i; break; }
      if (now - s[i].at > now - s[oldest].at) oldest = i;
    }
    if (slot < 0) { slot = freeSlot >= 0 ? freeSlot : oldest; s[slot] = Heard(); strncpy(s[slot].call, call, sizeof s[slot].call - 1); s[slot].used = true; }
    Heard &h = s[slot];
    strncpy(h.via, via, sizeof h.via - 1); h.via[sizeof h.via - 1] = 0;
    if (pos) { h.lat = pos[0]; h.lon = pos[1]; h.havePos = true; }
    h.rssi = rssi; h.snr = snr; h.at = now; if (h.count < 0xFFFF) h.count++;
    return h;
  }
  // Fills order[] with the used slots, newest first. Returns how many.
  int newestFirst(int order[HEARD_MAX], uint32_t now) const {
    int n = 0;
    for (int i = 0; i < HEARD_MAX; i++) {
      if (!s[i].used) continue;
      int j = n++;
      while (j > 0 && now - s[order[j - 1]].at > now - s[i].at) { order[j] = order[j - 1]; j--; }
      order[j] = i;
    }
    return n;
  }
};
