#include <stdio.h>
#include <string>
#include "headingup.h"
#include "gyroturn.h"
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
  const double LA = 37.0, LO = -122.0, M = 1.0 / 111195.0;          // one metre of latitude
  double at = 0;                                                    // metres north of the start
  auto feed = [&](double kmh, double course) { return headingUpFeed(h, kmh, course, LA + at * M, LO, 1000); };
  auto drive = [&](double kmh, double course) { at += kmh / 3.6; return feed(kmh, course); };      // one second further on
  expect(!h.have, "no direction at start (north up)");
  expect(!drive(40, 90) && !h.have, "one moving reading is not enough");
  expect(!drive(40, 90) && !h.have, "at the start, two are not either (not yet 15 m)");
  expect(drive(40, 90) && h.have && near(h.deg, 90), "driving off turns the map east");
  expect(!drive(40, 93), "3 degrees is ignored");
  expect(drive(40, 96) && near(h.deg, 96), "6 degrees turns the map");
  expect(!feed(0.5, 270) && near(h.deg, 96) && !h.stopped, "one slow reading: held, not yet a stop");
  drive(30, 120); expect(drive(30, 120) && near(h.deg, 120) && !h.stopped, "and driving on needs only the usual two readings");
  feed(1, -1); feed(0, 270); feed(0.5, 270); expect(h.stopped, "three slow readings are a stop");
  { bool any = false; for (int i = 0; i < 6; i++) any |= feed(i % 3 == 2 ? 2 : 6, 210); expect(!any && near(h.deg, 120), "wandering at a light, the position staying put: the arrow does not turn"); }
  at += 10; expect(!feed(7, 210) && !feed(7, 210) && near(h.deg, 120), "a 10 m wander is ignored too");
  expect(!feed(12, 210) && !feed(14, 210) && near(h.deg, 120), "two fast readings are not enough");
  feed(1, 0);
  expect(!feed(12, 210) && !feed(14, 210), "and a slow one starts the count again");
  expect(feed(15, 210) && near(h.deg, 210) && !h.stopped, "three fast readings in a row are believed");
  for (int i = 0; i < 3; i++) feed(0, -1);
  { int secs = 0; while (secs < 30 && !drive(5, 300)) secs++; expect(near(h.deg, 300) && secs >= 8 && secs <= 12, "walking off: believed after about 15 m"); }
  expect(drive(5, 200) && near(h.deg, 200), "then walking pace turns at once");
  expect(!drive(40, -1) && near(h.deg, 200), "no course given: held");
  drive(40, 358); drive(40, 358);
  expect(!drive(40, 1), "358 to 1 degrees is a 3 degree change");
  expect(near(huDiff(350, 10), 20) && near(huDiff(10, 350), 20) && near(huDiff(0, 180), 180), "differences go the short way round");
  { HeadingUp g; bool any = false; for (int i = 0; i < 8; i++) any |= headingUpFeed(g, 6, 45, LA + (i % 2) * 5 * M, LO); expect(!any && !g.have, "at start-up a wandering position gives no direction"); }
  // the log: stop, one ignored direction, moving again, then turns of 30 degrees or more (small steps add up)
  { HeadingUp g; double y = 0; auto go = [&](double kmh, double c, double metres, uint32_t t) { y += metres; headingUpFeed(g, kmh, c, LA + y * M, LO, t); };
    for (int i = 0; i < 3; i++) go(40, 0, 11, 1);
    for (int i = 0; i < 5; i++) go(0, -1, 0, 2);
    for (int i = 0; i < 5; i++) go(6, 90, 0, 3);
    go(0, -1, 0, 4); go(6, 90, 0, 5); go(6, 90, 0, 5);
    go(20, 0, 20, 6);
    for (int c = 10; c <= 40; c += 10) go(30, c, 8, 7 + c);
    std::string w; for (uint32_t i = 0; i < g.logN; i++) w += g.log[i % HU_LOG_N].what;
    expect(w == "HDSHDT", ("the log reads " + w).c_str());
    expect(g.log[3].course == 90 && g.log[3].held == 0 && g.log[3].kmh == 6 && g.log[3].utc == 3, "what was ignored is recorded");
    for (int i = 0; i < 300; i++) go(30, (i % 2) * 90, 8, 100 + i);
    expect(g.logN > HU_LOG_N && g.log[(g.logN - 1) % HU_LOG_N].utc == 399, "the log keeps the latest"); }
  // with the gyro: drive east, stop. The gyro knows whether the pager turned.
  auto start = [&](HeadingUp &g, double &y) { HuGyro q = {true, 1, 500}; for (int i = 0; i < 5; i++) { y += 11; headingUpFeed(g, 40, 90, LA + y * M, LO, 1, q); }
    for (int i = 0; i < 4; i++) headingUpFeed(g, 0, -1, LA + y * M, LO, 2, q); };
  { HeadingUp g; double y = 0; start(g, y); expect(g.stopped && near(g.deg, 90), "gyro: stopped heading east");
    bool any = false; for (int i = 0; i < 40; i++) any |= headingUpFeed(g, i % 4 == 3 ? 5 : 14, 200, LA + (y + 20) * M, LO, 3, {true, 1, 502});
    expect(!any && near(g.deg, 90), "GPS says it turned, fast and 20 m off, the gyro says not: held (without the gyro this would be believed)");
    expect(g.log[(g.logN - 1) % HU_LOG_N].what == HU_LOG_HELD && g.log[(g.logN - 1) % HU_LOG_N].gyro == 92, "and the log shows what the gyro expected"); }
  { HeadingUp g; double y = 0; start(g, y); headingUpFeed(g, 5, 92, LA + y * M, LO, 3, {true, 1, 500});
    expect(!headingUpFeed(g, 5, 97, LA + y * M, LO, 3, {true, 1, 500}) == false && near(g.deg, 97) && g.stopped, "driving straight off: followed at once");
    headingUpFeed(g, 6, 118, LA + y * M, LO, 3, {true, 1, 500}); headingUpFeed(g, 6, 140, LA + y * M, LO, 3, {true, 1, 500}); headingUpFeed(g, 6, 160, LA + y * M, LO, 3, {true, 1, 500});
    expect(near(g.deg, 118), "agreement is with the direction before the stop: small errors cannot add up"); }
  { HeadingUp g; double y = 0; start(g, y); HuGyro right = {true, 1, 590}; headingUpFeed(g, 6, 175, LA + y * M, LO, 3, right);
    expect(headingUpFeed(g, 6, 182, LA + y * M, LO, 3, right) && near(g.deg, 182), "turning right from the stop: followed at once");
    expect(g.log[(g.logN - 1) % HU_LOG_N].what == HU_LOG_AGREE, "logged as the gyro agreeing"); }
  { HeadingUp g; double y = 0; start(g, y); HuGyro still = {true, 1, 500}; int secs = 0;     // the pager was turned on its mount, then driven at 20 km/h
    while (secs < 60 && g.stopped) { secs++; headingUpFeed(g, 20, 270, LA + (y + secs * 5.6) * M, LO, 4, still); }
    expect(near(g.deg, 270) && secs == 8 && g.log[(g.logN - 1) % HU_LOG_N].what == HU_LOG_OVER, "steady travel wins over the gyro after 8 readings"); }
  { HeadingUp g; double y = 0; start(g, y); HuGyro still = {true, 1, 500}; int secs = 0;     // the same on foot
    while (secs < 90 && g.stopped) { secs++; headingUpFeed(g, 5, 270, LA + (y + secs * 1.39) * M, LO, 4, still); }
    expect(near(g.deg, 270) && secs >= 20 && secs <= 24, "and walking, after 30 m: never stuck"); }
  { HeadingUp g; double y = 0; start(g, y); bool any = false;                                // jumping courses far away
    for (int i = 0; i < 30; i++) any |= headingUpFeed(g, 14, i % 2 ? 200 : 300, LA + (y + 60) * M, LO, 4, {true, 1, 500});
    expect(!any, "courses that jump about never win over the gyro"); }
  { HeadingUp g; double y = 0; start(g, y); HuGyro again = {true, 2, 0};                     // the screen was off: a new run
    for (int i = 0; i < 4; i++) headingUpFeed(g, 12, 200, LA + y * M, LO, 5, again);
    expect(near(g.deg, 200), "after a break in the gyro the GPS rule alone is used"); }
  // the turn itself, from rotation readings: yaw anticlockwise in the sensor is a left turn
  { GyroTurn t; auto yaw = [&](double d, uint32_t at) { double a = d * 3.14159265358979323846 / 360.0; gyroTurnSample(t, 0, 0, sin(a) * 16384, cos(a) * 16384, at); };
    yaw(0, 1000); expect(t.run == 1 && !gyroTurnReady(t, 1000), "not used in the first second");
    for (int i = 1; i <= 90; i++) yaw(-i * 4, 1000 + i * 40);
    expect(fabs(t.deg - 360) < 0.1 && gyroTurnReady(t, 4600), "a full turn to the right counts +360");
    expect(!gyroTurnReady(t, 4600 + 4000), "old readings are not used");
    yaw(10, 20000); expect(t.run == 2 && fabs(t.deg - 360) < 0.1, "after a gap: a new run, nothing added");
    gyroTurnStopped(t); yaw(50, 20040); expect(t.run == 3, "and after switching off"); }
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
