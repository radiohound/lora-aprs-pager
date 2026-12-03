// A steadier direction for the heading-up map and the arrow: the gyro carries the direction between the GPS readings, and each GPS course gently
// corrects it. So the map turns smoothly through a corner instead of in the GPS's one-a-second steps, and a transmission, which spoils the GPS
// course for a few seconds, does not pull the arrow off: the gyro holds the direction meanwhile. Plain C++, tested in test/host/test_headingfilter.cpp.
// It sits behind headingup.h, which still decides when a GPS course is believed (moving, not just after a stop...): only those courses reach `gps()`.
#pragma once
#include "headingup.h"

static const double HF_GAIN = 0.30;          // how much of the difference from each GPS course is taken at once
static const double HF_SNAP_DEG = 35.0;      // a GPS course this far from the direction ...
static const int HF_SNAP_N = 3;              // ... this many readings in a row wins at once (the pager moved on its mount, or the gyro drifted)
static const uint32_t HF_TX_GUARD_MS = 3000; // the GPS course is not believed during a transmission and this long after it
static const double HF_TURNING_DEG = 6.0;    // the gyro turned more than this since the last GPS reading: the GPS course lags a turn, so it is not used to correct then
static const double HF_REDRAW_DEG = 2.0;     // the map is redrawn when the direction has changed this much

inline double huSigned(double to, double from) { double d = fmod(huWrap(to) - huWrap(from) + 540.0, 360.0) - 180.0; return d; }   // -180..180

static const uint8_t HF_EV_SNAP = 1, HF_EV_TURNING = 2;   // what the last GPS course did (for the heading record)
struct HeadingFilter {
  uint8_t ev = 0;
  bool have = false; double deg = 0;         // the direction at the top of the screen, 0..360
  bool gyroOk = false; uint32_t run = 0; double lastG = 0; int bad = 0; double turned = 0;     // turned: how far the gyro has moved the direction since the last GPS course
  // The gyro, read about ten times a second. `moving`: the arrow follows my travel (not stopped): only then does the gyro move it, because a
  // pager turned in the hand at a red light says nothing about the way I will go. Returns true when the direction changed.
  bool gyro(const HuGyro &g, bool moving) {
    bool changed = false;
    if (g.ok) {
      if (have && moving && gyroOk && g.run == run && g.deg != lastG) { deg = huWrap(deg + (g.deg - lastG)); turned += fabs(g.deg - lastG); changed = true; }
      lastG = g.deg; run = g.run;              // always followed, so the turning done while stopped is not added later
    }
    gyroOk = g.ok;
    return changed;
  }
  // One GPS course that headingup.h believes. trusted: false during a transmission and just after (the receiver is badly disturbed): the gyro holds.
  // snapNow: just after a stop, when headingup.h has already checked the course against the gyro: take it at once. Returns true when it changed.
  bool gps(double course, bool trusted, bool snapNow) {
    double c = huWrap(course), before = deg; bool turning = turned > HF_TURNING_DEG; turned = 0; ev = 0;
    if (!trusted) return false;
    if (!have) { have = true; deg = c; bad = 0; return true; }
    if (!gyroOk || snapNow) { deg = c; bad = 0; return deg != before; }     // without the gyro it is the GPS alone, as before
    double e = huSigned(c, deg);
    if (turning) { bad = 0; ev |= HF_EV_TURNING; return false; }                                  // in a corner the gyro leads the GPS: no correction towards its lagging course
    if (fabs(e) > HF_SNAP_DEG) { if (++bad >= HF_SNAP_N) { deg = c; bad = 0; ev |= HF_EV_SNAP; } }
    else { bad = 0; deg = huWrap(deg + HF_GAIN * e); }
    return deg != before;
  }
  void reset() { have = false; bad = 0; turned = 0; gyroOk = false; }
};
