// Using the gyro to notice turns while the GPS sleeps. The motion chip's "game rotation vector" (gyro + accelerometer, no compass) says how
// the pager is turned. Only its turning about the VERTICAL is used, added up from sample to sample, so the way the pager is mounted does not
// matter, as long as it does not move on its mount. When that has turned far enough since the last beacon and has settled, the GPS is woken
// early; the GPS course then decides whether a turn beacon is sent (turnbeacon.h). The gyro alone never sends anything.
// While the GPS is awake and steady, the difference between the GPS course and the gyro heading is noted (calibration), so the gyro heading
// can be compared with the next GPS course. Plain C++, tested in test/host/test_gyrohead.cpp; tools/replay_gyro.cpp replays a drive.
#pragma once
#include <math.h>
#include <stdint.h>
#include "turnbeacon.h"                    // turnThresholdDeg, huWrap, huDiff

static const uint32_t GH_FRESH_MS = 3000;          // older samples than this: do not act on them
static const uint32_t GH_SETTLE_MS = 3000;         // "the turn is over": the heading changed less than GH_SETTLE_DEG over this long
static const double GH_SETTLE_DEG = 10.0;
static const double GH_CAL_QUIET_DEG = 4.0;        // calibrate only when the gyro turned less than this in the last 2 s (GPS lags in a turn)
static const double GH_CAL_MIN_KMH = 10.0;
static const int GH_HIST = 16;                     // heading history, one entry per GH_HIST_STEP_MS
static const uint32_t GH_HIST_STEP_MS = 500;

inline double ghWrap180(double d) { d = huWrap(d); return d > 180.0 ? d - 360.0 : d; }

struct GyroHead {
  bool have = false; double q[4] = {0, 0, 0, 1};   // the last rotation (x, y, z, w)
  double g = 0;                                    // degrees turned in all, clockwise like a compass course (not wrapped)
  uint32_t at = 0, samples = 0;
  double hg[GH_HIST]; uint32_t ht[GH_HIST]; int hn = 0, hi = 0;   // history ring
  bool cal = false; double offset = 0; uint32_t calAt = 0;        // GPS course = g + offset
  double base = 0; bool haveBase = false;                         // g at the last beacon (or at the last wake that came to nothing)
};

// One rotation sample, in any fixed scale (it is normalised here).
inline void gyroSample(GyroHead &h, double x, double y, double z, double w, uint32_t now) {
  double n = sqrt(x * x + y * y + z * z + w * w);
  if (n <= 0) return;
  x /= n; y /= n; z /= n; w /= n;
  if (h.have) {                                    // d = new * conjugate(old): the turn between them, in world axes (z is up)
    double ax = x, ay = y, az = z, aw = w, bx = -h.q[0], by = -h.q[1], bz = -h.q[2], bw = h.q[3];
    double dz = aw * bz + ax * by - ay * bx + az * bw, dw = aw * bw - ax * bx - ay * by - az * bz;
    if (dw < 0) { dz = -dz; dw = -dw; }
    h.g -= 2.0 * atan2(dz, dw) * 180.0 / 3.14159265358979323846;   // the sensor counts anticlockwise
  }
  h.q[0] = x; h.q[1] = y; h.q[2] = z; h.q[3] = w; h.have = true; h.at = now; h.samples++;
  int last = (h.hi + GH_HIST - 1) % GH_HIST;
  if (!h.hn || (uint32_t)(now - h.ht[last]) >= GH_HIST_STEP_MS) {
    h.hg[h.hi] = h.g; h.ht[h.hi] = now; h.hi = (h.hi + 1) % GH_HIST; if (h.hn < GH_HIST) h.hn++;
  }
  if (!h.haveBase) { h.base = h.g; h.haveBase = true; }
}

// How much the heading has varied over the last `ms` (largest difference from now). Returns 999 when the history does not reach back that far.
inline double gyroChange(const GyroHead &h, uint32_t ms, uint32_t now) {
  double worst = 0; bool reached = false;
  for (int k = 0; k < h.hn; k++) {                 // newest first
    int i = (h.hi + GH_HIST - 1 - k) % GH_HIST;
    double d = fabs(h.g - h.hg[i]); if (d > worst) worst = d;
    if ((int32_t)(now - h.ht[i]) >= (int32_t)ms) { reached = true; break; }
  }
  return reached ? worst : 999.0;
}
inline bool gyroFresh(const GyroHead &h, uint32_t now) { return h.have && (int32_t)(now - h.at) <= (int32_t)GH_FRESH_MS; }   // signed: "now" may be a moment before the reading
inline double gyroSinceBase(const GyroHead &h) { return ghWrap180(h.g - h.base); }
inline void gyroRebase(GyroHead &h) { h.base = h.g; h.haveBase = h.have; }

// Should the GPS be woken for a turn? kmh: the speed at the last GPS reading (it sets how big a turn counts, as for turn beacons).
inline bool gyroWantsGps(const GyroHead &h, double kmh, uint32_t now) {
  if (!gyroFresh(h, now) || !h.haveBase) return false;
  double need = turnThresholdDeg(kmh < GH_CAL_MIN_KMH ? GH_CAL_MIN_KMH : kmh);
  return fabs(gyroSinceBase(h)) >= need && gyroChange(h, GH_SETTLE_MS, now) <= GH_SETTLE_DEG;
}

// A GPS course from a valid fix, already steady (the caller checks that). Returns false if the gyro cannot be compared just now.
// error: what the gyro heading was off by BEFORE this calibration (NAN the first time).
inline bool gyroCalibrate(GyroHead &h, double kmh, double course, uint32_t now, double *error) {
  if (!gyroFresh(h, now) || kmh < GH_CAL_MIN_KMH || course < 0 || course > 360 || gyroChange(h, 2000, now) > GH_CAL_QUIET_DEG) return false;
  if (error) *error = h.cal ? ghWrap180(course - (h.g + h.offset)) : NAN;
  h.offset = ghWrap180(course - h.g); h.cal = true; h.calAt = now;
  return true;
}
inline double gyroHeading(const GyroHead &h) { return huWrap(h.g + h.offset); }   // only meaningful when h.cal

// ---- the early GPS wake: when, how long, and when to give up ----
static const uint32_t GW_MIN_SINCE_BEACON_MS = 35000;   // a turn beacon needs 45 s since the last beacon: waking sooner is no use
static const uint32_t GW_RETRY_MS = 30000;              // after a wake that sent nothing
static const uint32_t GW_LIMIT_MS = 60000;              // give up (a fix takes 7 to 30 s with the GPS supply off, then GW_AFTER_FIX_MS)
static const uint32_t GW_AFTER_FIX_MS = 30000;          // fixed this long and the course shows no turn: give up. Long enough for the second half of an S-bend

struct GyroWake {
  bool active = false; uint32_t start = 0, fixAt = 0; bool haveFix = false;
  bool ended = false; uint32_t lastEnd = 0;
  double turned = 0;                                    // what the gyro had seen when it asked
};
// Start one? (Also while the GPS happens to be awake: it then keeps it awake until the turn is confirmed or not.)
inline bool gyroWakeWanted(const GyroWake &w, const GyroHead &h, double kmh, bool beaconSent, uint32_t beaconAgeMs, uint32_t now) {
  if (w.active || !beaconSent || beaconAgeMs < GW_MIN_SINCE_BEACON_MS) return false;
  if (w.ended && (uint32_t)(now - w.lastEnd) < GW_RETRY_MS) return false;
  return gyroWantsGps(h, kmh, now);
}
inline void gyroWakeStart(GyroWake &w, const GyroHead &h, uint32_t now) { w.active = true; w.start = now; w.haveFix = false; w.turned = gyroSinceBase(h); }
enum GyroWakeStep { GW_HOLD, GW_NO_TURN, GW_TIMEOUT };
// While active: keep the GPS awake? freshFix: a fix from this GPS wake-up; turnPending: the GPS course shows a turn not yet sent.
inline GyroWakeStep gyroWakeStep(GyroWake &w, bool freshFix, bool turnPending, uint32_t now) {
  if (freshFix && !w.haveFix) { w.haveFix = true; w.fixAt = now; }
  if ((uint32_t)(now - w.start) >= GW_LIMIT_MS) return GW_TIMEOUT;
  if (w.haveFix && !turnPending && (uint32_t)(now - w.fixAt) >= GW_AFTER_FIX_MS) return GW_NO_TURN;
  return GW_HOLD;
}
// The wake is over, with or without a beacon. Count turning from here, so one turn cannot wake the GPS again and again.
inline void gyroWakeEnd(GyroWake &w, GyroHead &h, uint32_t now) { w.active = false; w.ended = true; w.lastEnd = now; gyroRebase(h); }
