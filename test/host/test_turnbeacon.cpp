#include <stdio.h>
#include <math.h>
#include "turnbeacon.h"
#include "beacon.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
static uint32_t t = 1000;
static void drive(TurnWatch &w, double kmh, double course, int n) { for (int i = 0; i < n; i++) turnFeed(w, kmh, course, t += 1000); }
int main() {
  expect(turnThresholdDeg(8) == 60 && fabs(turnThresholdDeg(30) - 38) < 0.01 && fabs(turnThresholdDeg(100) - 32.4) < 0.01 && turnThresholdDeg(3) == 60, "thresholds");
  TurnWatch w;
  drive(w, 50, 0, 5); expect(fabs(w.ref - 0) < 0.01 && !turnDue(w, t), "the first steady direction is the reference");
  drive(w, 50, 20, 5); expect(!turnDue(w, t), "20 degrees is not a turn");
  drive(w, 40, 90, 2); expect(!turnDue(w, t), "not before the new direction is steady");
  drive(w, 40, 90, 1); expect(turnDue(w, t) && fabs(w.angle - 90) < 0.01, "a 90 degree turn, once steady");
  turnSent(w); expect(!turnDue(w, t) && fabs(w.ref - 90) < 0.01, "after the beacon the new direction is the reference");
  drive(w, 40, 90, 5); expect(!turnDue(w, t), "no second beacon for the same turn");
  // a long gentle bend adds up
  for (int c = 90; c <= 135; c += 3) drive(w, 60, c, 1);
  expect(turnDue(w, t), "a gentle bend counts once it adds up");
  turnSent(w);
  // a corner while turning: readings that keep changing are not steady
  TurnWatch s; drive(s, 30, 0, 4); for (int c = 20; c <= 180; c += 20) drive(s, 30, c, 1); expect(!turnDue(s, t), "mid-turn: wait");
  drive(s, 30, 180, 3); expect(turnDue(s, t), "then it counts");
  // stop at a light, then turn: the reference from before the stop is used
  TurnWatch r; drive(r, 50, 0, 4); drive(r, 0, 123, 10); drive(r, 3, 250, 5); expect(!turnDue(r, t), "stopped or walking pace: nothing");
  drive(r, 20, 270, 3); expect(turnDue(r, t), "turn after a stop counts");
  // turning back, stale turns, noise
  TurnWatch b; drive(b, 50, 0, 4); drive(b, 50, 90, 3); drive(b, 50, 0, 3); expect(!turnDue(b, t), "turned back before it was sent: nothing");
  drive(b, 50, 90, 3); expect(turnDue(b, t) && !turnDue(b, t + 11000), "a turn is forgotten without fresh readings");
  TurnWatch n; drive(n, 50, 0, 4); for (int i = 0; i < 20; i++) drive(n, 20, (i % 2) ? 200 : 40, 1); expect(!turnDue(n, t), "a jumping course is never steady");
  TurnWatch u; drive(u, 50, 350, 4); drive(u, 50, 10, 3); expect(!turnDue(u, t), "350 to 10 is only 20 degrees");
  // a beacon sent while not steady: the next steady direction becomes the reference
  TurnWatch m; drive(m, 0, 0, 1); turnSent(m); expect(m.ref < 0, "no reference when sent standing still"); drive(m, 50, 45, 3); expect(fabs(m.ref - 45) < 0.01 && !turnDue(m, t), "reference set quietly");
  // limits in the scheduler
  BeaconScheduler bs; bs.smart = true; bs.start(0);
  expect(!bs.turnAllowed(100000, 37.0, -122.0), "no turn beacon before the first beacon");
  bs.sent(100000, 37.0, -122.0);
  expect(!bs.turnAllowed(100000 + 44000, 37.001, -122.0), "not within 45 s");
  expect(!bs.turnAllowed(100000 + 46000, 37.0003, -122.0), "not within 50 m");
  expect(bs.turnAllowed(100000 + 46000, 37.001, -122.0), "after 45 s and 111 m");
  printf(fails ? "%d FAILED\n" : "all turn beacon tests passed\n", fails); return fails ? 1 : 0;
}
