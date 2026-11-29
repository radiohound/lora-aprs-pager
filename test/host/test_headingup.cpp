#include <stdio.h>
#include <string>
#include "headingup.h"
#include "nmea.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
static bool near(double a, double b) { return fabs(a - b) < 0.01; }
static bool feedLine(NmeaParser &p, const char *body) {                 // adds the checksum
  unsigned x = 0; for (const char *c = body; *c; c++) x ^= (unsigned char)*c;
  char l[140]; snprintf(l, sizeof l, "$%s*%02X\r\n", body, x); bool r = false; for (char *c = l; *c; c++) r |= p.feed(*c); return r;
}
int main() {
  HeadingUp h;
  expect(!h.have, "no direction at start (north up)");
  expect(!headingUpFeed(h, 40, 90) && !h.have, "one moving reading is not enough");
  expect(headingUpFeed(h, 40, 90) && h.have && near(h.deg, 90), "the second moving reading turns the map east");
  expect(!headingUpFeed(h, 40, 93), "3 degrees is ignored");
  expect(headingUpFeed(h, 40, 96) && near(h.deg, 96), "6 degrees turns the map");
  expect(!headingUpFeed(h, 0.5, 270) && near(h.deg, 96), "standing still: the direction is held");
  expect(!headingUpFeed(h, 6, 270) && near(h.deg, 96), "a single jump after standing still is ignored");
  expect(!headingUpFeed(h, 1, 270) && near(h.deg, 96), "and it was a single jump");
  expect(!headingUpFeed(h, 5, 200) && headingUpFeed(h, 5, 200) && near(h.deg, 200), "walking pace counts");
  expect(!headingUpFeed(h, 40, -1) && near(h.deg, 200), "no course given: held");
  headingUpFeed(h, 40, 358); headingUpFeed(h, 40, 358);
  expect(!headingUpFeed(h, 40, 1), "358 to 1 degrees is a 3 degree change");
  expect(near(huDiff(350, 10), 20) && near(huDiff(10, 350), 20) && near(huDiff(0, 180), 180), "differences go the short way round");
  // rotation: with heading east, a point due east goes to the top, a point due north goes to the left
  double x = 110, y = 100; headingUpRotate(90, 100, 100, x, y); expect(near(x, 100) && near(y, 90), "heading east: east is up");
  x = 100; y = 90; headingUpRotate(90, 100, 100, x, y); expect(near(x, 90) && near(y, 100), "heading east: north is left");
  x = 100; y = 110; headingUpRotate(180, 100, 100, x, y); expect(near(x, 100) && near(y, 90), "heading south: south is up");
  x = 107; y = 93; headingUpRotate(0, 100, 100, x, y); expect(near(x, 107) && near(y, 93), "heading north: nothing moves");
  // speed and course from RMC sentences
  NmeaParser p;
  expect(p.fix.velSeq == 0, "no velocity yet");
  feedLine(p, "GNRMC,120000.00,A,3752.89,N,12154.82,W,10.0,84.4,261126,,,A");
  expect(p.fix.velSeq == 1 && near(p.fix.speedKmh, 18.52) && near(p.fix.courseDeg, 84.4), "speed (knots to km/h) and course read");
  expect(p.fix.epoch != 0, "time still read");
  feedLine(p, "GNRMC,120001.00,A,3752.89,N,12154.82,W,0.02,,261126,,,A");
  expect(p.fix.velSeq == 2 && p.fix.courseDeg < 0, "an empty course is reported as none");
  feedLine(p, "GNRMC,120002.00,V,,,,,,,261126,,,N");
  expect(p.fix.velSeq == 2, "an invalid sentence gives no velocity");
  { auto close = [](double a, double b) { return fabs(a - b) < 0.01; };
    Chevron u = huChevron(0, 100, 100, 1); expect(close(u.tipX, 100) && close(u.tipY, 91) && close(u.leftX, 93) && close(u.rightX, 107) && close(u.notchY, 103), "chevron pointing up");
    Chevron e = huChevron(90, 100, 100, 1); expect(close(e.tipX, 109) && close(e.tipY, 100) && close(e.leftY, 93), "pointing east: the tip is to the right, the left corner above");
    Chevron d = huChevron(180, 100, 100, 2); expect(close(d.tipX, 100) && close(d.tipY, 118), "pointing south, twice the size"); }
  printf(fails ? "%d FAILED\n" : "all heading-up tests passed\n", fails); return fails ? 1 : 0;
}
