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
  // lost right after our transmission (on air 1500 to 4100 ms) while moving east at 72 km/h = 20 m/s; last real position at 1000 ms
  auto eastM = [](double lo) { return (lo + 122.0) * 111320.0 * cos(37.0 * 3.14159265358979 / 180); };
  { FixHold h; h.feed(true, 37.0, -122.0, 72.0, 90.0, 1000, 50); h.transmitted(1500, 4100); h.feed(false, 0, 0, 0, -1, 4200, 52);
    expect(h.show(4300, la, lo) == FIX_HELD && near(la, 37.0, 1e-9) && near(eastM(lo), 36.0, 0.5), "the estimate: half way through sending, 1.8 s on, 36 m east");
    expect(h.show(9000, la, lo) == FIX_HELD && near(eastM(lo), 36.0, 0.5), "it stays at that one spot");
    expect(h.show(12300, la, lo) == FIX_OLD && near(eastM(lo), 36.0, 0.5), "after 8 s: old, in the same place, no jump back");
    h.feed(true, 37.0, -121.998, 72.0, 90.0, 13000, 59);
    expect(h.show(13000, la, lo) == FIX_LIVE && lo == -121.998 && h.losses == 1 && h.txLosses == 1 && h.longestMs == 8800 && h.longestTxMs == 8800 && h.logN == 1 && h.log[0].afterTxMs == 100 && h.log[0].utc == 52, "back to real positions; the loss counted with its length"); }
  { FixHold h; h.feed(true, 37.0, -122.0, 100.0, 0.0, 1000, 0); h.transmitted(1200, 3800); h.feed(false, 0, 0, 0, -1, 3900, 0); h.show(4000, la, lo); expect(la > 37.0 && near(lo, -122.0, 1e-9), "north is up in latitude"); }
  // a position read after sending (it waited in the buffer) is already as new as the middle: nothing is added
  { FixHold h; h.transmitted(1500, 4100); h.feed(true, 37.0, -122.0, 72.0, 90.0, 4150, 0); h.feed(false, 0, 0, 0, -1, 4300, 0); expect(h.show(4400, la, lo) == FIX_HELD && lo == -122.0, "never estimated backwards"); }
  // a last real position from long before says little: not carried forward
  { FixHold h; h.feed(true, 37.0, -122.0, 72.0, 90.0, 1000, 0); h.transmitted(20000, 22600); h.restarted(); h.feed(true, 37.0, -122.0, 72.0, 90.0, 5000, 0); h.transmitted(30000, 32600); h.feed(false, 0, 0, 0, -1, 32700, 0);
    expect(h.show(32800, la, lo) == FIX_HELD && lo == -122.0, "an old speed is not stretched over half a minute"); }
  // standing still, or no direction: the estimate is the last position
  { FixHold h; h.feed(true, 37.0, -122.0, 2.0, 45.0, 1000, 0); h.transmitted(1500, 4100); h.feed(false, 0, 0, 0, -1, 4200, 0); expect(h.show(5000, la, lo) == FIX_HELD && la == 37.0 && lo == -122.0, "slow: stays put");
    FixHold g; g.feed(true, 37.0, -122.0, 50.0, -1.0, 1000, 0); g.transmitted(1500, 4100); g.feed(false, 0, 0, 0, -1, 4200, 0); expect(g.show(5000, la, lo) == FIX_HELD && la == 37.0, "no direction: stays put"); }
  // lost for another reason
  { FixHold h; h.feed(true, 37.0, -122.0, 72.0, 90.0, 1000, 0); h.feed(false, 0, 0, 0, -1, 2000, 0);
    expect(h.show(2001, la, lo) == FIX_OLD && lo == -122.0 && h.losses == 1 && h.txLosses == 0, "no transmission: old at once, not carried on");
    h.transmitted(2100, 2500); expect(h.show(2600, la, lo) == FIX_OLD, "a transmission after the loss does not excuse it");
    h.feed(true, 37.0, -122.0, 72.0, 90.0, 3000, 0); expect(h.log[0].afterTxMs == -1 && h.longestTxMs == 0, "logged as not ours"); }
  { FixHold h; h.feed(true, 37.0, -122.0, 72.0, 90.0, 20000, 0); h.transmitted(500, 1000); h.feed(false, 0, 0, 0, -1, 20100, 0); expect(h.show(20200, la, lo) == FIX_OLD && h.txLosses == 0, "long after a transmission is not near it"); }
  // the receiver switched off and on: its first reports are not a loss, and the old position stays on show
  { FixHold h; h.feed(true, 37.0, -122.0, 72.0, 90.0, 1000, 0); h.transmitted(1200, 1500); h.restarted(); h.feed(false, 0, 0, 0, -1, 1600, 0);
    expect(h.losses == 0 && h.show(1700, la, lo) == FIX_OLD && la == 37.0, "after a restart: old, not counted, not carried on"); }
  { FixHold h; h.feed(true, 37.0, -122.0, 0, -1, 1000, 0); for (int i = 0; i < 30; i++) { h.feed(false, 0, 0, 0, -1, 2000 + i * 100, 0); h.feed(true, 37.0, -122.0, 0, -1, 2050 + i * 100, 0); }
    expect(h.losses == 30 && h.logN == 30 && h.log[29 % HOLD_LOG].ms == 50, "the log keeps the latest ones"); }
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
