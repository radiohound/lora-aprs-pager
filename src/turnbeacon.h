// Turn beacons ("corner pegging"): an extra beacon soon after the direction of travel has changed a lot, so a track drawn from beacons follows
// the corners. The direction is the GPS course, compared with the direction I was going at the last beacon. A turn counts once the new
// direction is steady, so the beacon goes out just after the corner, not in the middle of it. Plain C++, tested in test/host/test_turnbeacon.cpp.
// The limits on how often (time and distance since the last beacon) are in beacon.h.
#pragma once
#include <stdint.h>
#include "headingup.h"                     // huWrap, huDiff

static const double TB_MIN_KMH = 8.0;      // slower than this (walking) the course wanders too much to call it a turn
static const double TB_STEADY_DEG = 10.0;  // readings this close together are "steady"
static const int TB_STEADY_READINGS = 3;
static const uint32_t TB_FRESH_MS = 10000; // a turn not confirmed by a reading for this long is forgotten (the GPS went to sleep)

// How big a change counts: more at low speed, where the course is less steady. 60 degrees at 8 km/h, 38 at 30, about 32 at 100.
inline double turnThresholdDeg(double kmh) { double t = 30.0 + 240.0 / (kmh < 1 ? 1 : kmh); return t > 60.0 ? 60.0 : t; }

struct TurnWatch {
  double ref = -1;                         // the direction at the last beacon (-1 = not known yet)
  double last = -1; int steady = 0;        // the last reading and how many steady ones in a row
  bool pending = false; uint32_t pendingAt = 0; double angle = 0;   // a turn waiting to be beaconed
};

// One speed and course reading from a valid fix. course < 0 = none.
inline void turnFeed(TurnWatch &w, double kmh, double course, uint32_t now) {
  if (kmh < TB_MIN_KMH || course < 0 || course > 360) { w.steady = 0; w.last = -1; return; }   // stopped: ref is kept (a turn after a red light counts)
  w.steady = (w.last >= 0 && huDiff(course, w.last) <= TB_STEADY_DEG) ? (w.steady < TB_STEADY_READINGS ? w.steady + 1 : w.steady) : 1;
  w.last = huWrap(course);
  if (w.steady < TB_STEADY_READINGS) return;
  if (w.ref < 0) { w.ref = w.last; return; }
  double a = huDiff(w.last, w.ref);
  if (a >= turnThresholdDeg(kmh)) { w.pending = true; w.pendingAt = now; w.angle = a; } else w.pending = false;   // turned back: nothing to report
}
inline bool turnDue(const TurnWatch &w, uint32_t now) { return w.pending && (uint32_t)(now - w.pendingAt) <= TB_FRESH_MS; }
// Any beacon went out (turn or not): compare from the direction I am going now, if that is steady.
inline void turnSent(TurnWatch &w) { w.ref = w.steady >= TB_STEADY_READINGS ? w.last : -1; w.pending = false; }
