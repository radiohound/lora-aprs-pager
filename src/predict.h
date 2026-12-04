// My position on the screen, a little ahead of the last GPS fix. A fix says where I was when the receiver measured it (a moment ago), and it
// arrives only once a second, so a map that shows the fix itself is always behind and hops: you drive past a street before it shows you there.
// Here the fix is moved on along the direction of travel by the time since it arrived plus a small allowance for the receiver's own delay, and
// no further than PR_MAX_LEAD_S of travel, so if the GPS stops the marker stops instead of running away. Only the DISPLAY uses this: beacons,
// distances and the saved position stay the real fix. Plain C++, tested in test/host/test_predict.cpp.
#pragma once
#include <cmath>
#include <cstdint>

static const double PR_LATENCY_S = 0.25;     // the receiver's own delay between measuring a fix and the pager getting it (an estimate)
static const double PR_MAX_AGE_S = 1.0;      // a fix is used for this long after it arrived (GPS fixes come once a second); then the marker waits
static const double PR_MIN_KMH = 8.0;        // slower than this the marker does not move on at all ...
static const double PR_FULL_KMH = 12.0;      // ... and from this speed it moves on in full (between: in proportion, so there is no sudden step)

struct Predict {
  bool have = false; double lat = 0, lon = 0, kmh = 0, course = -1; uint32_t at = 0;     // the last fix, and when it arrived
  void fix(bool valid, double la, double lo, double speedKmh, double courseDeg, uint32_t now) {
    if (!valid) { have = false; return; }
    have = true; lat = la; lon = lo; kmh = speedKmh; course = courseDeg; at = now;
  }
  // How far ahead of the fix the marker is drawn now, in metres (0 when not moving, or without a direction).
  double leadMetres(uint32_t now, double headingDeg) const {
    double dir = headingDeg >= 0 ? headingDeg : course;
    if (!have || dir < 0 || kmh < PR_MIN_KMH) return 0.0;
    double age = (uint32_t)(now - at) / 1000.0; if (age > PR_MAX_AGE_S) age = PR_MAX_AGE_S;
    double ramp = fmin(1.0, (kmh - PR_MIN_KMH) / (PR_FULL_KMH - PR_MIN_KMH));
    return kmh / 3.6 * (age + PR_LATENCY_S) * ramp;
  }
  // The position to draw. headingDeg < 0: use the course of the fix. Returns false when there is nothing to add (draw the fix).
  bool at_(uint32_t now, double headingDeg, double &outLat, double &outLon) const {
    double m = leadMetres(now, headingDeg); if (m <= 0.0) return false;
    double dir = (headingDeg >= 0 ? headingDeg : course) * 3.14159265358979323846 / 180.0;
    outLat = lat + m * cos(dir) / 111320.0; outLon = lon + m * sin(dir) / (111320.0 * cos(lat * 3.14159265358979323846 / 180.0));
    return true;
  }
};
