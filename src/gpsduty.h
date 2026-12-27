// How long the GPS sleeps between fixes while the screen is off. Plain C++, tested in test/host/test_gpsduty.cpp.
// Short interval while the pager is moving; after enough wake-ups in a row that found it in the same place, or found no fix at all (probably indoors
// and not going anywhere), the long interval. Enough = at least two, and long enough to cover the hold time (GPS_HOLD_S, 4 minutes: a stop light can easily
// last over a minute, and the long sleep must not start in the middle of it). A fix that shows movement brings the short interval back at once.
#pragma once
#include <stdint.h>
#include "geo.h"

struct GpsAdaptive {
  int still = 0;                       // consecutive wake-ups that found us in the same place or found no fix
  int need = 2;                        // how many of those start the long interval (set by gpsAdaptiveNext from the hold time)
  double prevLat = 999, prevLon = 999; // the last fix a wake-up got (999 = none yet)
  bool motionAware = false;            // the motion sensor is running: standing still can sleep much longer, a movement wakes the GPS at once
  bool motionWakeSeen = false; uint32_t lastMotionWakeMs = 0;   // when a movement last woke the GPS (rate limit)
  bool motionSeen = false;             // the sensor has reported movement since the last wake-up ended
};
static const int GPS_HOLD_S = 240;                 // after the last movement, keep the short interval at least this long before the long sleep
inline int gpsStillNeeded(int moveSec, int holdSec) { int n = (moveSec > 0 && holdSec > 0) ? (holdSec + moveSec - 1) / moveSec : 2; return n < 2 ? 2 : n; }
static const uint32_t GPS_MOTION_GAP_MS = 60000;   // a movement wakes the GPS at most once a minute (vibration, a pager carried in a bag)
static const double GPS_STILL_M = 40.0;   // two fixes closer than this (GPS jitter included) count as standing still
// With the motion sensor running and nothing reported, a GPS "move" has to be bigger to be believed: indoors the position wanders (40 and 48 m
// seen on a pager lying still). A bigger move still counts, in case the sensor misses a smooth ride.
static const double GPS_WANDER_M = 150.0;

inline void gpsAdaptiveReset(GpsAdaptive &a, bool haveFix, double lat, double lon) {   // the screen has just gone off
  a.still = 0; a.prevLat = haveFix ? lat : 999; a.prevLon = haveFix ? lon : 999;
}
// How long one wake-up may search before giving up, and how long to sleep after a miss. `misses` = wake-ups in a row without a fresh fix.
// Until the first fix since start-up the GPS gets a long search: a first fix can take minutes, and cutting it off early can stop it ever arriving.
// The limits still end, so a pager indoors does not search all the time.
static const uint32_t GPS_FIRST_LIMIT_MS = 300000;                                     // no fix since start-up
static const uint32_t GPS_LIMIT_MS = 30000, GPS_LIMIT_1_MS = 90000, GPS_LIMIT_2_MS = 180000;   // had a fix: 0, 1, 2 or more misses
inline uint32_t gpsAwakeLimit(bool everFix, int misses) {
  if (!everFix) return GPS_FIRST_LIMIT_MS;
  return misses <= 0 ? GPS_LIMIT_MS : (misses == 1 ? GPS_LIMIT_1_MS : GPS_LIMIT_2_MS);
}
// `misses` includes the one that has just ended. Two quick retries, then 5 minutes (or the long interval if that is longer);
// with a fix behind us, five misses in a row stretch it to 15 minutes.
inline uint32_t gpsMissSleep(bool everFix, int misses, int stillMin) {
  if (misses < 3) return 60000UL;
  uint32_t mins = stillMin > 5 ? stillMin : 5;
  if (everFix && misses >= 5 && mins < 15) mins = 15;
  return mins * 60000UL;
}

// A wake-up that the receiver did not hear: it stays silent for the whole search. So after a wake-up, check that data arrives, and if it does
// not, wake it again. An awake receiver sends hundreds of characters a second, so a handful (line noise) does not count as an answer.
static const uint32_t GPS_ANSWER_BYTES = 20;
static const uint32_t GPS_REWAKE_FAST_MS = 1500, GPS_REWAKE_SLOW_MS = 5000;   // the first 5 retries quickly, then every 5 s
static const int GPS_REWAKE_FAST_TRIES = 5, GPS_REOPEN_FROM_TRY = 3;           // from the 3rd retry the serial port is reopened too
enum GpsRewake { GPS_WAIT = 0, GPS_SEND_AGAIN = 1, GPS_REOPEN_AND_SEND = 2 };
// sinceSendMs: since the wake bytes were last sent; bytes: received in this wake-up; tries: retries made so far.
inline GpsRewake gpsRewakeStep(uint32_t sinceSendMs, uint32_t bytes, int tries) {
  if (bytes >= GPS_ANSWER_BYTES) return GPS_WAIT;
  if (sinceSendMs < (tries < GPS_REWAKE_FAST_TRIES ? GPS_REWAKE_FAST_MS : GPS_REWAKE_SLOW_MS)) return GPS_WAIT;
  return tries + 1 >= GPS_REOPEN_FROM_TRY ? GPS_REOPEN_AND_SEND : GPS_SEND_AGAIN;
}

// Call when a wake-up ends. Returns how long to sleep, in milliseconds.
// stillMin is the long interval; with a motion sensor it is the backstop check (nothing moved, but keep the GPS data fresh), so it can be long.
inline uint32_t gpsAdaptiveNext(GpsAdaptive &a, bool gotFix, double lat, double lon, int moveSec, int stillMin, int holdSec = 0) {
  a.need = gpsStillNeeded(moveSec, holdSec);
  double stillM = (a.motionAware && !a.motionSeen) ? GPS_WANDER_M : GPS_STILL_M;
  a.motionSeen = false;
  if (gotFix) {
    if (a.prevLat < 900 && geoDistKm(a.prevLat, a.prevLon, lat, lon) * 1000.0 < stillM) a.still++; else a.still = 0;
    a.prevLat = lat; a.prevLon = lon;
  } else a.still++;
  return a.still >= a.need ? (uint32_t)stillMin * 60000UL : (uint32_t)moveSec * 1000UL;
}

// For a board that stays awake while moving (T-Deck): at a check with a fresh fix, is it still on the move? If so the check is counted here and the
// GPS stays on. If not, nothing is changed, and the caller sleeps it as usual (gpsAdaptiveNext).
inline bool gpsStayOn(GpsAdaptive &a, double lat, double lon, int moveSec, int stillMin, int holdSec) {
  GpsAdaptive next = a;
  gpsAdaptiveNext(next, true, lat, lon, moveSec, stillMin, holdSec);
  if (next.still >= next.need) return false;
  a = next; return true;
}

// The motion sensor reported movement (tilt or significant motion). Returns true if the GPS should wake now: it was in the long sleep and the
// last movement wake was at least GPS_MOTION_GAP_MS ago. Either way the pager counts as moving, so the short interval applies again.
inline bool gpsAdaptiveOnMotion(GpsAdaptive &a, uint32_t nowMs) {
  if (!a.motionAware) return false;
  a.motionSeen = true;
  bool wasLong = a.still >= a.need;
  a.still = 0;
  if (!wasLong) return false;
  if (a.motionWakeSeen && (uint32_t)(nowMs - a.lastMotionWakeMs) < GPS_MOTION_GAP_MS) { a.still = a.need; return false; }   // too soon: stay in the long sleep
  a.motionWakeSeen = true; a.lastMotionWakeMs = nowMs;
  return true;
}
