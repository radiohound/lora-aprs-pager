// The list of stations heard. Plain C++ (no Arduino), tested in test/host/test_stations.cpp.
// Used by the pager and T-Deck application (src/app) and the T-Beam (src/tbeam).
#pragma once
#include <stdint.h>
#include <string.h>
#include "aprs.h"

struct Station { char call[10]; double lat, lon; char table, sym; uint32_t heard, first, heardUtc, firstUtc; float rssi, snr; bool used;      // heard/first: millis(); heardUtc/firstUtc: real time (0 = clock not set)

                 uint16_t count; char raw[121], path[40], via[10], comment[44]; bool noPos; };   // noPos: heard (it repeated our packet) but we do not know where it is   // raw = the last packet as text; via = the digipeater that repeated it ("" = heard directly)

// The entry for `call`, or the one to take for it: a free one, else the one heard longest ago. `same` = it is already this station's.
inline Station *stationSlot(Station *t, int n, const char *call, bool &same) {
  Station *slot = nullptr, *oldest = nullptr; same = false;
  for (int k = 0; k < n; k++) {
    Station &s = t[k];
    if (s.used && strcmp(s.call, call) == 0) { same = true; return &s; }
    if (!s.used && !slot) slot = &s;
    if (s.used && (!oldest || s.heard < oldest->heard)) oldest = &s;
  }
  return slot ? slot : oldest;
}
inline void stationKeepRaw(Station &s, const char *rawText, size_t rawLen) {
  size_t k = rawLen < sizeof s.raw - 1 ? rawLen : sizeof s.raw - 1;
  for (size_t i = 0; i < k; i++) s.raw[i] = (rawText[i] >= 32 && rawText[i] < 127) ? rawText[i] : '.';
  s.raw[k] = 0;
}
// A position packet was heard. nowMs: the device's millisecond clock; utc: real time, 0 = not known.
inline void stationHeard(Station *t, int n, const AprsPos &p, float rssi, float snr, const char *rawText, size_t rawLen, uint32_t nowMs, uint32_t utc) {
  bool same; Station *slot = stationSlot(t, n, p.call, same);
  if (!same) { slot->count = 0; slot->first = nowMs; slot->firstUtc = utc; }
  slot->heardUtc = utc;
  if (slot->count < 65535) slot->count++;
  strncpy(slot->call, p.call, 9); slot->call[9] = 0;
  slot->lat = p.lat; slot->lon = p.lon; slot->table = p.table; slot->sym = p.sym; slot->noPos = false;
  slot->heard = nowMs; slot->rssi = rssi; slot->snr = snr; slot->used = true;
  strncpy(slot->comment, p.comment, sizeof slot->comment - 1); slot->comment[sizeof slot->comment - 1] = 0;
  stationKeepRaw(*slot, rawText, rawLen);
  aprsPathInfo(rawText, rawLen, slot->path, sizeof slot->path, slot->via, sizeof slot->via);
}
// A station repeated one of our packets and we heard it: it goes on the list (or its entry is refreshed). The signal figures are its own.
// What we already know from its own packets stays; a new entry has no position until it sends one.
inline void stationRepeater(Station *t, int n, const char *call, float rssi, float snr, const char *rawText, size_t rawLen, uint32_t nowMs, uint32_t utc) {
  bool same; Station *slot = stationSlot(t, n, call, same);
  if (!same) {
    memset(slot, 0, sizeof *slot);
    strncpy(slot->call, call, 9); slot->table = '/'; slot->sym = '#'; slot->noPos = true; slot->first = nowMs; slot->firstUtc = utc; slot->used = true;
    strncpy(slot->comment, "Repeated our packet", sizeof slot->comment - 1);
    stationKeepRaw(*slot, rawText, rawLen);
    aprsPathInfo(rawText, rawLen, slot->path, sizeof slot->path, slot->via, sizeof slot->via); slot->via[0] = 0;   // what we heard was its own transmission
  }
  slot->heard = nowMs; slot->heardUtc = utc; slot->rssi = rssi; slot->snr = snr; if (slot->count < 65535) slot->count++;
}
