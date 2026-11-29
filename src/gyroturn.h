// How far the pager has turned, from the motion chip's "game rotation vector" (gyro + accelerometer, no compass). Only the turning about the
// VERTICAL is used, added up from reading to reading, so the way the pager is mounted does not matter, as long as it does not move on its
// mount. It knows no north: only differences mean something, and only between readings of one unbroken run (`run`). Plain C++, tested in
// test/host/test_headingup.cpp.
#pragma once
#include <math.h>
#include <stdint.h>

static const uint32_t GT_FRESH_MS = 3000;     // no reading for this long: not to be used now
static const uint32_t GT_GAP_MS = 5000;       // no reading for this long: turns may have been missed, a new run starts
static const uint32_t GT_WARMUP_MS = 1000;    // the first readings after switching on are not used

struct GyroTurn {
  bool have = false; double q[4] = {0, 0, 0, 1};     // the last rotation (x, y, z, w)
  double deg = 0;                                    // degrees turned, clockwise like a compass course (not wrapped)
  uint32_t at = 0, since = 0, run = 0, samples = 0;
};

// One rotation reading, in any fixed scale (it is normalised here).
inline void gyroTurnSample(GyroTurn &t, double x, double y, double z, double w, uint32_t now) {
  double n = sqrt(x * x + y * y + z * z + w * w);
  if (n <= 0) return;
  x /= n; y /= n; z /= n; w /= n;
  if (!t.have || (uint32_t)(now - t.at) > GT_GAP_MS) { t.run++; t.since = now; }
  else {                                             // d = new * conjugate(old): the turn between them, in world axes (z is up)
    double ax = x, ay = y, az = z, aw = w, bx = -t.q[0], by = -t.q[1], bz = -t.q[2], bw = t.q[3];
    double dz = aw * bz + ax * by - ay * bx + az * bw, dw = aw * bw - ax * bx - ay * by - az * bz;
    if (dw < 0) { dz = -dz; dw = -dw; }
    t.deg -= 2.0 * atan2(dz, dw) * 180.0 / 3.14159265358979323846;   // the sensor counts anticlockwise
  }
  t.q[0] = x; t.q[1] = y; t.q[2] = z; t.q[3] = w; t.have = true; t.at = now; t.samples++;
}
inline void gyroTurnStopped(GyroTurn &t) { t.have = false; }          // switched off: what comes next is a new run
inline bool gyroTurnReady(const GyroTurn &t, uint32_t now) {          // signed: "now" may be a moment before the latest reading
  return t.have && (int32_t)(now - t.at) <= (int32_t)GT_FRESH_MS && (int32_t)(now - t.since) >= (int32_t)GT_WARMUP_MS;
}
