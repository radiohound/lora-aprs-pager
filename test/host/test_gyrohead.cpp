#include <stdio.h>
#include <stdlib.h>
#include "gyrohead.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
static const double PI_ = 3.14159265358979323846;
struct Q { double x, y, z, w; };
static Q mul(Q a, Q b) { return {a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y, a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x, a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w, a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z}; }
static Q axis(double x, double y, double z, double deg) { double s = sin(deg * PI_ / 360), c = cos(deg * PI_ / 360); return {x*s, y*s, z*s, c}; }
static const Q MOUNT = mul(axis(1, 0, 0, 68), axis(0, 1, 0, 25));          // the pager tilted on its mount
static GyroHead h; static uint32_t t = 1000; static double hdg = 0;
static void run(double seconds, double degPerSec) {                         // 25 samples a second, turning (clockwise positive)
  for (int i = 0; i < (int)(seconds * 25 + 0.5); i++) { t += 40; hdg += degPerSec / 25.0; Q q = mul(axis(0, 0, 1, -hdg), MOUNT); gyroSample(h, q.x*16384, q.y*16384, q.z*16384, q.w*16384, t); }
}
int main() {
  expect(!gyroWantsGps(h, 40, t), "no samples yet");
  run(10, 0); expect(fabs(h.g) < 0.01 && !gyroWantsGps(h, 40, t), "still: nothing");
  run(3, 30); expect(fabs(h.g - 90) < 0.5, "a 90 degree right turn is measured, though the pager is tilted");
  expect(!gyroWantsGps(h, 40, t), "not while still turning");
  run(4, 0); expect(gyroWantsGps(h, 40, t), "settled after the turn: wake the GPS");
  expect(!gyroWantsGps(h, 40, t + 5000), "old samples are not acted on");
  gyroRebase(h); expect(!gyroWantsGps(h, 40, t), "after a beacon the count starts again");
  run(2, -10); run(4, 0); expect(fabs(gyroSinceBase(h) + 20) < 0.5 && !gyroWantsGps(h, 40, t), "20 degrees left is not enough");
  run(2, -12); run(4, 0); expect(gyroWantsGps(h, 40, t), "adds up to 44 left: enough at 40 km/h (36 needed)");
  expect(!gyroWantsGps(h, 12, t), "but not at low speed (50 needed at 12 km/h)");
  gyroRebase(h); run(12, 6); run(4, 0); expect(gyroWantsGps(h, 60, t), "a slow bend counts once it adds up");
  gyroRebase(h); run(6, 60); run(4, 0); expect(!gyroWantsGps(h, 40, t), "a full circle ends where it began");
  // calibration
  double e = 0; GyroHead keep = h;
  expect(!gyroCalibrate(h, 5, 100, t, &e), "too slow to calibrate");
  expect(gyroCalibrate(h, 50, 100, t, &e) && isnan(e) && fabs(huDiff(gyroHeading(h), 100)) < 0.01, "first calibration");
  run(3, 30); expect(fabs(huDiff(gyroHeading(h), 190)) < 0.5, "the gyro carries the heading through a turn");
  expect(!gyroCalibrate(h, 50, 150, t, &e), "not during a turn");
  run(3, 0); expect(gyroCalibrate(h, 50, 193, t, &e) && fabs(e - 3) < 0.5, "the error before correcting is reported");
  run(3, 0); h.offset = ghWrap180(358 - h.g); expect(gyroCalibrate(h, 50, 2, t, &e) && fabs(e - 4) < 0.01, "the error goes the short way round north");
  // millisecond roll-over and a missing history
  GyroHead r; uint32_t tt = 0xFFFFF000u; for (int i = 0; i < 300; i++) { tt += 40; gyroSample(r, 0, 0, 0, 1, tt); }
  expect(gyroChange(r, 3000, tt) < 0.01, "history works across the roll-over");
  GyroHead s; gyroSample(s, 0, 0, 0, 1, 500); expect(gyroChange(s, 3000, 500) > 900, "history too short is not 'settled'");
  gyroSample(s, 0, 0, 0, 0, 600); expect(s.samples == 1, "an empty sample is ignored");
  // samples arriving in bunches once a second (as through light sleep)
  GyroHead b; uint32_t bt = 0; double bh = 0; for (int sec = 0; sec < 20; sec++) { bt += 1000; for (int i = 0; i < 25; i++) { if (sec >= 5 && sec < 8) bh += 30.0 / 25; Q q = mul(axis(0, 0, 1, -bh), MOUNT); gyroSample(b, q.x, q.y, q.z, q.w, bt); } }
  expect(fabs(b.g - 90) < 0.5 && gyroWantsGps(b, 40, bt), "once-a-second bunches: the turn is still measured and found");
  { GyroHead a; t = 200000; hdg = 0; h = a; run(10, 0);
    expect(gyroFresh(h, t - 5), "a reading stamped a moment after 'now' is fresh, not ancient");
    run(3, 30); expect(!gyroWantsGps(h, 40, t - 5), "and does not make a turn look finished"); run(4, 0); expect(gyroWantsGps(h, 40, t - 5), "found when it really is"); }
  // the early wake
  { GyroHead a; hdg = 0; t = 100000; h = a; run(10, 0); run(3, 30); run(4, 0); GyroWake w;
    expect(!gyroWakeWanted(w, h, 40, false, 0, t), "no wake before the first beacon");
    expect(!gyroWakeWanted(w, h, 40, true, 30000, t), "not within 35 s of a beacon");
    expect(gyroWakeWanted(w, h, 40, true, 36000, t), "a settled turn, long enough after a beacon: wake");
    gyroWakeStart(w, h, t); expect(w.active && fabs(w.turned - 90) < 0.5 && !gyroWakeWanted(w, h, 40, true, 60000, t), "one at a time");
    expect(gyroWakeStep(w, false, false, t + 20000) == GW_HOLD, "waiting for a fix");
    expect(gyroWakeStep(w, true, false, t + 25000) == GW_HOLD && gyroWakeStep(w, true, false, t + 54000) == GW_HOLD, "fixed: kept awake 30 s for a turn still to come");
    expect(gyroWakeStep(w, true, true, t + 40000) == GW_HOLD, "a turn seen by the GPS is held for the beacon");
    expect(gyroWakeStep(w, true, false, t + 55000) == GW_NO_TURN, "30 s of fix without a turn: give up");
    expect(gyroWakeStep(w, false, false, t + 60000) == GW_TIMEOUT, "60 s: give up");
    gyroWakeEnd(w, h, t); expect(!w.active && fabs(gyroSinceBase(h)) < 0.01, "counting starts again");
    run(3, 30); run(4, 0); expect(!gyroWakeWanted(w, h, 40, true, 60000, w.lastEnd + 10000), "not again straight away");
    run(25, 0); expect(gyroWakeWanted(w, h, 40, true, 60000, t), "after 30 s a new turn may wake again"); }
  printf(fails ? "%d FAILED\n" : "all gyro heading tests passed\n", fails); return fails ? 1 : 0;
}
