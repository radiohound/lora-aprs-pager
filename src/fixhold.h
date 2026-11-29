// My own marker when the GPS loses its fix. Transmitting deafens the GPS on this pager (the two antennas are side by side): for a few
// seconds around a transmission the receiver reports no fix. Then the marker stays on the map at ONE estimate: where I would have been
// half way through the transmission, from the last real position, speed and direction. It stays there until the fix is back; if that takes
// long it is shown as old, in the same place (no jump back). A fix lost for any other reason leaves the marker where the last REAL position
// was, shown as old. Only the map uses this: beacons, distances and the GPS icon use real fixes only. The losses are also counted.
// Plain C++, tested in test/host/test_fixhold.cpp.
#pragma once
#include <math.h>
#include <stdint.h>

static const uint32_t HOLD_AFTER_TX_MS = 6000;     // a loss that starts this soon after a transmission ended is counted as its doing
static const uint32_t HOLD_MOST_MS = 8000;         // an estimate is shown as current this long after the loss began, then as old
static const double HOLD_MIN_KMH = 4.0;            // slower than this the estimate is simply the last position
static const int HOLD_LOG = 12;                    // the last losses are kept for the log

enum FixShow : uint8_t { FIX_NONE, FIX_LIVE, FIX_HELD, FIX_OLD };    // nothing to show; a real fix; an estimate over a transmission; an old position

struct FixLoss { uint32_t utc; uint32_t ms; int32_t afterTxMs; };    // how long it lasted; how long after our transmission it began (-1: not near one)

struct FixHold {
  bool have = false, live = false, counting = false, byTx = false, anyTx = false;
  double lat = 0, lon = 0, kmh = 0, course = -1;
  uint32_t at = 0, txStart = 0, txEnd = 0, lostAt = 0, lostUtc = 0; int32_t lostAfterTx = -1;
  double estLat = 0, estLon = 0;              // the estimate for the present loss
  uint32_t losses = 0, txLosses = 0, longestMs = 0, longestTxMs = 0, sent = 0;
  FixLoss log[HOLD_LOG] = {}; uint32_t logN = 0;

  void transmitted(uint32_t start, uint32_t end) { txStart = start; txEnd = end; anyTx = true; sent++; }
  // The GPS has just been switched off or put to sleep: whatever it says until it has a fix again is not a loss.
  void restarted() { counting = false; live = false; byTx = false; }     // back to the last real position, shown as old
  // One position report from the receiver.
  void feed(bool valid, double la, double lo, double speedKmh, double courseDeg, uint32_t now, uint32_t utc) {
    if (valid) {
      if (!live && counting) end(now);
      live = true; have = true; counting = true; byTx = false;
      lat = la; lon = lo; kmh = speedKmh; course = courseDeg; at = now;
      return;
    }
    if (!live) return;                                          // already lost
    live = false;
    if (!counting) return;
    lostAt = now; lostUtc = utc;
    byTx = anyTx && (uint32_t)(now - txEnd) <= HOLD_AFTER_TX_MS;
    lostAfterTx = byTx ? (int32_t)(now - txEnd) : -1;
    losses++; if (byTx) { txLosses++; estimate(); }
  }
  // What the map should show now, and where.
  FixShow show(uint32_t now, double &outLat, double &outLon) const {
    if (!have) return FIX_NONE;
    outLat = lat; outLon = lon;
    if (live) return FIX_LIVE;
    if (!byTx) return FIX_OLD;
    outLat = estLat; outLon = estLon;
    return (uint32_t)(now - lostAt) <= HOLD_MOST_MS ? FIX_HELD : FIX_OLD;
  }
private:
  void estimate() {
    estLat = lat; estLon = lon;
    int32_t ms = (int32_t)(txStart + (txEnd - txStart) / 2 - at);      // from the last real position to the middle of the transmission
    // nothing to add if that position is as new as the middle (it was read after sending), or so old that it says little about now
    if (ms <= 0 || ms > (int32_t)HOLD_MOST_MS || kmh < HOLD_MIN_KMH || course < 0 || course > 360) return;
    double m = kmh / 3.6 * ms / 1000.0, a = course * 3.14159265358979323846 / 180.0;
    estLat = lat + m * cos(a) / 111320.0;
    estLon = lon + m * sin(a) / (111320.0 * cos(lat * 3.14159265358979323846 / 180.0));
  }
  void end(uint32_t now) {
    uint32_t len = now - lostAt;
    if (len > longestMs) longestMs = len;
    if (byTx && len > longestTxMs) longestTxMs = len;
    log[logN % HOLD_LOG] = {lostUtc, len, lostAfterTx}; logN++;
  }
};
