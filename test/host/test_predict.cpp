#include <cstdio>
#include <cstdlib>
#include <cmath>
#include "predict.h"
static int n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
static double metres(double la1, double lo1, double la2, double lo2) { double dy = (la2 - la1) * 111320.0, dx = (lo2 - lo1) * 111320.0 * cos(la1 * M_PI / 180); return sqrt(dx * dx + dy * dy); }
int main() {
  const double LA = 37.0, LO = -122.0;
  Predict p; double a, b;
  expect(!p.at_(0, -1, a, b), "no fix: nothing to add");
  p.fix(true, LA, LO, 50.0, 0.0, 1000); expect(p.at_(1000, -1, a, b), "a moving fix");
  expect(fabs(metres(LA, LO, a, b) - 50.0 / 3.6 * PR_LATENCY_S) < 0.05 && a > LA, "at once: ahead by the receiver's delay, to the north");
  expect(fabs(p.leadMetres(1500, -1) - 50.0 / 3.6 * 0.75) < 0.05, "half a second later: 0.75 s of travel");
  expect(fabs(p.leadMetres(2000, -1) - 50.0 / 3.6 * (PR_MAX_AGE_S + PR_LATENCY_S)) < 0.05, "a second later: the most");
  expect(fabs(p.leadMetres(9000, -1) - p.leadMetres(2000, -1)) < 1e-9, "if the GPS stops, the marker stops (never further than the most)");
  expect(p.leadMetres(9000, -1) <= 50.0 / 3.6 * 1.25 + 1e-9, "never more than 1.25 s of travel ahead");
  // directions
  p.fix(true, LA, LO, 36.0, 90.0, 0); p.at_(0, -1, a, b); expect(fabs(a - LA) < 1e-9 && b > LO, "east: longitude grows"); 
  p.fix(true, LA, LO, 36.0, 180.0, 0); p.at_(0, -1, a, b); expect(a < LA && fabs(b - LO) < 1e-9, "south");
  p.fix(true, LA, LO, 36.0, 0.0, 0); p.at_(0, 270.0, a, b); expect(fabs(a - LA) < 1e-9 && b < LO, "a given heading overrides the course (gyro-steadied)");
  p.fix(true, LA, LO, 36.0, -1.0, 0); expect(!p.at_(0, -1, a, b), "no direction at all: nothing");
  p.fix(true, LA, LO, 36.0, -1.0, 0); expect(p.at_(0, 10.0, a, b), "but the heading alone is enough");
  // slow: no lead, no sudden step on the way
  p.fix(true, LA, LO, 5.0, 0.0, 0); expect(!p.at_(100, -1, a, b), "walking: nothing");
  p.fix(true, LA, LO, 8.0, 0.0, 0); expect(!p.at_(100, -1, a, b), "at the lowest speed: nothing yet");
  { double prev = 0; for (double v = 8.0; v <= 12.0; v += 0.1) { p.fix(true, LA, LO, v, 0.0, 0); double l = p.leadMetres(1000, -1); expect(l >= prev - 1e-9, "the lead grows with the speed"); prev = l; } }
  { p.fix(true, LA, LO, 12.0, 0.0, 0); double full = p.leadMetres(500, -1); p.fix(true, LA, LO, 8.4, 0.0, 0); double part = p.leadMetres(500, -1); expect(part < full * 0.2, "just above the lowest speed the lead is small"); }
  p.fix(true, LA, LO, 50.0, 0.0, 0); p.fix(false, 0, 0, 0, 0, 10); expect(!p.at_(20, -1, a, b), "no fix: the real position (or the existing estimate)");
  // a drive at 50 km/h, fixes once a second exactly on the true track; the marker is drawn every 100 ms
  { double v = 50.0 / 3.6, worst = 0, back = 0, lastN = -1, biggestStep = 0; Predict q;
    for (int t = 0; t <= 600; t++) {                                         // 60 s in tenths of a second
      uint32_t ms = 1000 + t * 100; double now_s = t / 10.0;
      if (t % 10 == 0) q.fix(true, LA + v * now_s / 111320.0, LO, 50.0, 0.0, ms);      // a fix, measured 0.25 s earlier than it arrives
      double dn = LA, de = LO; if (!q.at_(ms, -1, dn, de)) { dn = q.lat; }
      double truth = LA + v * (now_s) / 111320.0;                            // where the car really is: on the track, 0.25 s later than the fix's own time
      if (t > 20) { double err = fabs((dn - LA - v * (now_s - 1.0 + 0.0)) * 111320.0); (void)err; }
      double shown = dn, trueNow = LA + v * (now_s + 0.25) / 111320.0;       // the fix says where the car was when measured (0.25 s ago): the truth now is 0.25 s further
      if (t > 20) worst = fmax(worst, fabs(shown - trueNow) * 111320.0);
      if (lastN >= 0) { double step = (shown - lastN) * 111320.0; if (step < -0.01) back = fmax(back, -step); biggestStep = fmax(biggestStep, step); }
      lastN = shown; (void)truth;
    }
    expect(worst < 0.2, "on a steady drive the marker is where the car really is, within 20 cm");
    expect(back < 0.01, "and never steps back"); expect(biggestStep < v * 0.1 * 1.05, "the biggest step is the car's travel in 0.1 s (no hops)"); }
  // the receiver's delay is not exactly what we assume: still close
  { double v = 50.0 / 3.6, worst = 0; Predict q;
    for (int t = 0; t <= 300; t++) { uint32_t ms = 1000 + t * 100; double now_s = t / 10.0; if (t % 10 == 0) q.fix(true, LA + v * (now_s - 0.05) / 111320.0, LO, 50.0, 0.0, ms);   // really only 0.05 s late
      double dn = LA, de = LO; q.at_(ms, -1, dn, de); if (t > 20) worst = fmax(worst, fabs(dn - (LA + v * now_s / 111320.0)) * 111320.0); }
    expect(worst < v * 0.25, "if the delay is really shorter, the marker is ahead by at most the difference"); }
  // stopping: the last fix still says 40 km/h, the car has stopped: the marker is ahead by at most a second and a quarter of travel, only until the next fix
  { Predict q; q.fix(true, LA, LO, 40.0, 0.0, 1000); double l = q.leadMetres(2000, -1); expect(l <= 40.0 / 3.6 * 1.25 + 1e-9, "overshoot at a stop is bounded"); q.fix(true, LA + l / 111320.0, LO, 0.0, 0.0, 2100); expect(!q.at_(2200, -1, a, b), "the next fix (stopped) ends it at once"); }
  printf("all %d predicted position tests passed\n", n); return 0;
}
