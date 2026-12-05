#include <cstdio>
#include <cstdlib>
#include <cmath>
#include "headingfilter.h"
static int n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
static bool near(double a, double b, double e) { return fabs(huSigned(a, b)) <= e; }
// a drive: the true direction `heading(t)`, the gyro turning with it (10 readings a second), the GPS reading it a second late, once a second
struct Sim {
  HeadingFilter f; double g = 0; uint32_t run = 1; double tm = 0; bool moving = true;
  double maxStep = 0, last = -1;
  Sim() { f.gyro({true, run, 0.0}, false); }                       // the first reading only sets the baseline
  void gyro(double dg, bool ok = true) { g += dg; f.gyro({ok, run, g}, moving); if (f.have) { if (last >= 0) maxStep = fmax(maxStep, fabs(huSigned(f.deg, last))); last = f.deg; } }
};
int main() {
  // a GPS course is taken at once at the start
  { HeadingFilter f; expect(f.gps(90, true, false) && f.have && near(f.deg, 90, 1e-9), "the first course"); }
  { HeadingFilter f; expect(!f.gps(90, false, false) && !f.have, "not trusted at the start: nothing yet"); }
  // steady driving: nothing moves
  { Sim s; s.f.gps(90, true, false); for (int t = 0; t < 600; t++) { s.gyro(0.0); if (t % 10 == 9) s.f.gps(90, true, false); } expect(near(s.f.deg, 90, 1e-6), "straight on: the direction stays"); }
  // a corner: 90 degrees to the right in 6 s (15 degrees a second); the GPS reports the direction of a second ago
  { Sim s; s.f.gps(0, true, false); HeadingFilter gpsOnly; gpsOnly.gyroOk = false; gpsOnly.gps(0, true, false); double maxGpsStep = 0, lastG = 0;
    for (int t = 0; t <= 100; t++) {
      double now = t / 10.0, truth = fmin(90.0, fmax(0.0, (now - 2.0) * 15.0));
      s.gyro(t > 20 && now <= 8.0 ? 1.5 : 0.0);
      if (t % 10 == 9) { double c = fmin(90.0, fmax(0.0, (now - 1.0 - 2.0) * 15.0)); s.f.gps(c, true, false); gpsOnly.gps(c, true, false); maxGpsStep = fmax(maxGpsStep, fabs(huSigned(gpsOnly.deg, lastG))); lastG = gpsOnly.deg; }
      if (now >= 4.0 && now <= 7.0) expect(fabs(huSigned(s.f.deg, truth)) <= 8.0, "through the corner the direction follows the turn closely");
    }
    expect(near(s.f.deg, 90, 2.0), "and ends on the new direction");
    expect(s.maxStep <= 2.0, "no jump between two readings of the gyro (10 a second)"); expect(maxGpsStep >= 14.0, "(the GPS alone moves in steps of the whole second's turn)"); }
  // a transmission: the GPS course is off by 60 degrees for 6 s; the pager does not use it; the gyro holds the direction
  { Sim s; s.f.gps(120, true, false); for (int t = 0; t < 300; t++) { s.gyro(0.0); if (t % 10 == 9) { bool tx = t >= 100 && t < 160; s.f.gps(tx ? 180 : 120, !tx, false); if (tx) expect(near(s.f.deg, 120, 1.0), "during the transmission the direction holds"); } } expect(near(s.f.deg, 120, 0.5), "and after it is where it was"); }
  { HeadingFilter f; f.gps(120, true, false); f.gyroOk = true; expect(!f.gps(200, false, false) && near(f.deg, 120, 1e-9), "a course that is not trusted changes nothing"); }
  // a gyro that drifts half a degree a second (far more than it does) is held by the GPS
  { Sim s; s.f.gps(45, true, false); double worst = 0; for (int t = 0; t < 3000; t++) { s.gyro(0.05); if (t % 10 == 9) s.f.gps(45, true, false); if (t > 100) worst = fmax(worst, fabs(huSigned(s.f.deg, 45))); } expect(worst <= 2.5, "a drifting gyro is corrected by every GPS reading"); }
  // the pager turned on its mount by 50 degrees with the car going straight: the GPS wins after 3 readings
  { Sim s; s.f.gps(90, true, false); s.gyro(50.0); expect(near(s.f.deg, 140, 1e-6), "the gyro followed the pager's turn at first");
    s.f.gps(90, true, false); expect(near(s.f.deg, 140, 1e-6), "the reading just after a turn is not used (a GPS course lags a turn)");
    s.f.gps(90, true, false); s.f.gps(90, true, false); expect(near(s.f.deg, 140, 1e-6), "two more readings do not decide it"); s.f.gps(90, true, false); expect(near(s.f.deg, 90, 1e-6), "the third puts the direction back"); }
  { Sim s; s.f.gps(90, true, false); s.gyro(50.0); s.f.gps(90, true, false); s.f.gps(90, true, false); s.f.gps(90, true, false); s.gyro(-48.0); s.f.gps(90, true, false); expect(near(s.f.deg, 90, 6.0), "a bad run is forgotten once the readings agree again"); }
  // stopped: the gyro does not move the arrow, and nothing is added later
  { Sim s; s.f.gps(10, true, false); s.moving = false; s.gyro(70.0); s.gyro(30.0); expect(near(s.f.deg, 10, 1e-9), "stopped: the direction is held"); s.moving = true; s.gyro(0.0); expect(near(s.f.deg, 10, 1e-9), "moving again: the turning done while stopped is not added"); s.gyro(5.0); expect(near(s.f.deg, 15, 1e-6), "but new turning is"); }
  // just after a stop, headingup.h has checked the course against the gyro: taken at once
  { Sim s; s.f.gps(10, true, false); s.f.gps(100, true, true); expect(near(s.f.deg, 100, 1e-9), "a course just after a stop is taken at once"); }
  // no gyro: the GPS alone
  { HeadingFilter f; f.gps(10, true, false); f.gyro({false, 0, 0}, true); f.gps(70, true, false); expect(near(f.deg, 70, 1e-9), "without the gyro the direction follows the GPS directly"); }
  // a gap in the gyro's readings starts a new run: nothing is added across it
  { Sim s; s.f.gps(10, true, false); s.gyro(10.0); double was = s.f.deg; s.run = 2; s.g = 500.0; s.f.gyro({true, s.run, s.g}, true); expect(near(s.f.deg, was, 1e-9), "a new run: no jump"); s.gyro(5.0); expect(near(s.f.deg, was + 5.0, 1e-6), "and it carries on from there"); }
  // across north
  { Sim s; s.f.gps(350, true, false); s.gyro(20.0); expect(near(s.f.deg, 10, 1e-6) && s.f.deg >= 0 && s.f.deg < 360, "turning through north"); s.f.gps(10, true, false); expect(near(s.f.deg, 10, 1e-6), "and a course there"); }
  // headingup.h: what it reports for the filter
  { HeadingUp h; const double LA = 37.0, LO = -122.0; bool first = false;
    for (int i = 0; i < 4; i++) { headingUpFeed(h, 40, 80, LA + i * 0.0003, LO); if (i == 0) first = h.acceptedNow; }
    expect(!first && h.acceptedNow && h.acceptedCourse == 80, "a course is reported once it is believed (the second moving reading)");
    for (int i = 0; i < 4; i++) headingUpFeed(h, 0, 80, LA, LO);
    expect(!h.acceptedNow && h.stopped, "stopped: nothing reported");
    for (int i = 0; i < 6; i++) { headingUpFeed(h, 40, 200, LA + 0.001 * (i + 1), LO); if (h.released) break; }
    expect(h.released && h.acceptedNow, "the course that ends a stop is reported as that"); headingUpFeed(h, 40, 202, LA + 0.01, LO); expect(h.acceptedNow && !h.released, "and the next one is an ordinary one"); }
  // what the last course did, for the record
  { Sim s; s.f.gps(90, true, false); s.gyro(50.0); s.f.gps(90, true, false); expect(s.f.ev == HF_EV_TURNING, "after a turn the course was not used for a correction");
    s.f.gps(90, true, false); expect(s.f.ev == 0, "an ordinary correction"); s.f.gps(90, true, false); s.f.gps(90, true, false); expect(s.f.ev == HF_EV_SNAP, "and the snap back"); }
  printf("all %d heading filter tests passed\n", n); return 0;
}
