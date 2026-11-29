// Host tests for src/fixhold.h.  Run:  c++ -std=c++17 -I src test/host/test_fixhold.cpp -o /tmp/test_fixhold && /tmp/test_fixhold
#include <cstdio>
#include "fixhold.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
static bool near(double a, double b, double e) { return fabs(a - b) < e; }
int main() {
  double la = 0, lo = 0;
  { FixHold h; expect(h.show(0, la, lo) == FIX_NONE, "nothing before the first fix");
    h.feed(false, 0, 0, 0, -1, 100, 0); expect(h.show(100, la, lo) == FIX_NONE && h.losses == 0, "no fix yet is not a loss");
    h.feed(true, 37.0, -122.0, 72.0, 90.0, 1000, 50); expect(h.show(1000, la, lo) == FIX_LIVE && la == 37.0 && lo == -122.0, "a real fix is shown where it is"); }
  // lost while we are sending, moving east at 72 km/h = 20 m/s; last real position at 1000 ms
  auto eastM = [](double lo) { return (lo + 122.0) * 111320.0 * cos(37.0 * 3.14159265358979 / 180); };
  { FixHold h; h.feed(true, 37.0, -122.0, 72.0, 90.0, 1000, 50); h.txBegins(); h.feed(false, 0, 0, 0, -1, 2000, 52);
    expect(h.show(2000, la, lo) == FIX_HELD && near(la, 37.0, 1e-9) && near(eastM(lo), 20.0, 0.3), "one second on: 20 m east");
    expect(h.show(2900, la, lo) == FIX_HELD && near(eastM(lo), 20.0, 0.3), "it moves in steps, not in between");
    h.show(3000, la, lo); expect(near(eastM(lo), 40.0, 0.3), "two seconds: 40 m");
    h.txEnded(3600); h.show(4000, la, lo); expect(near(eastM(lo), 60.0, 0.3), "three: 60 m");
    h.show(7000, la, lo); expect(near(eastM(lo), 60.0, 0.3), "no more than three steps");
    expect(h.show(10001, la, lo) == FIX_OLD && near(eastM(lo), 60.0, 0.3), "after 8 s lost: old, in the same place");
    h.feed(true, 37.0, -121.998, 72.0, 90.0, 10500, 59);
    expect(h.show(10500, la, lo) == FIX_LIVE && lo == -121.998 && h.losses == 1 && h.txLosses == 1 && h.logN == 1 && h.log[0].afterTxMs == 0 && h.log[0].ms == 8500 && h.log[0].utc == 52, "back to real positions; the loss counted"); }
  // a transmission that does not disturb the GPS: only real positions are ever shown
  { FixHold h; h.feed(true, 37.0, -122.0, 72.0, 90.0, 1000, 0); h.txBegins(); h.feed(true, 37.0, -121.9998, 72.0, 90.0, 2000, 0); expect(h.show(2500, la, lo) == FIX_LIVE && lo == -121.9998, "fix kept: nothing estimated");
    h.feed(true, 37.0, -121.9996, 72.0, 90.0, 3000, 0); h.txEnded(3600); expect(h.show(3600, la, lo) == FIX_LIVE && h.losses == 0, "and nothing counted"); }
  // lost just after the end of sending (reports read afterwards)
  { FixHold h; h.feed(true, 37.0, -122.0, 100.0, 0.0, 1000, 0); h.txBegins(); h.txEnded(3600); h.feed(false, 0, 0, 0, -1, 3700, 0); expect(h.show(3700, la, lo) == FIX_HELD && la > 37.0 && near(lo, -122.0, 1e-9) && h.txLosses == 1, "counted as ours; north is up in latitude"); }
  // standing still, or no direction: the estimate is the last position
  { FixHold h; h.feed(true, 37.0, -122.0, 2.0, 45.0, 1000, 0); h.txBegins(); h.feed(false, 0, 0, 0, -1, 2000, 0); expect(h.show(4000, la, lo) == FIX_HELD && la == 37.0 && lo == -122.0, "slow: stays put");
    FixHold g; g.feed(true, 37.0, -122.0, 50.0, -1.0, 1000, 0); g.txBegins(); g.feed(false, 0, 0, 0, -1, 2000, 0); expect(g.show(4000, la, lo) == FIX_HELD && la == 37.0, "no direction: stays put"); }
  // lost for another reason
  { FixHold h; h.feed(true, 37.0, -122.0, 72.0, 90.0, 1000, 0); h.feed(false, 0, 0, 0, -1, 2000, 0);
    expect(h.show(2001, la, lo) == FIX_OLD && lo == -122.0 && h.losses == 1 && h.txLosses == 0, "no transmission: old at once, not carried on");
    h.txBegins(); h.txEnded(2500); expect(h.show(2600, la, lo) == FIX_OLD, "a transmission after the loss does not excuse it");
    h.feed(true, 37.0, -122.0, 72.0, 90.0, 3000, 0); expect(h.log[0].afterTxMs == -1 && h.longestTxMs == 0, "logged as not ours"); }
  { FixHold h; h.feed(true, 37.0, -122.0, 72.0, 90.0, 20000, 0); h.txBegins(); h.txEnded(1000); h.feed(false, 0, 0, 0, -1, 20100, 0); expect(h.show(20200, la, lo) == FIX_OLD && h.txLosses == 0, "long after a transmission is not near it"); }
  // the receiver switched off and on: its first reports are not a loss, and the old position stays on show
  { FixHold h; h.feed(true, 37.0, -122.0, 72.0, 90.0, 1000, 0); h.txBegins(); h.txEnded(1500); h.restarted(); h.feed(false, 0, 0, 0, -1, 1600, 0);
    expect(h.losses == 0 && h.show(1700, la, lo) == FIX_OLD && la == 37.0, "after a restart: old, not counted, not carried on"); }
  { FixHold h; h.feed(true, 37.0, -122.0, 0, -1, 1000, 0); for (int i = 0; i < 30; i++) { h.feed(false, 0, 0, 0, -1, 2000 + i * 100, 0); h.feed(true, 37.0, -122.0, 0, -1, 2050 + i * 100, 0); }
    expect(h.losses == 30 && h.logN == 30 && h.log[29 % HOLD_LOG].ms == 50, "the log keeps the latest ones"); }
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
