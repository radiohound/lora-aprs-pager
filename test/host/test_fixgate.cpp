#include <stdio.h>
#include <string>
#include "fixgate.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
const double LA = 37.0, LO = -122.0, M = 1.0 / 111195.0;      // one metre of latitude
struct Sim {
  FixGate g; uint32_t t = 100000; double at = 0;              // metres north of the start
  bool fix(double metres, double kmh = 0) { t += 1000; at = metres; return g.feed(true, LA + metres * M, LO, kmh, t, t / 1000, 6, 2.5); }
  void none(int secs) { for (int i = 0; i < secs; i++) { t += 1000; g.feed(false, 0, 0, 0, t, t / 1000, 0, 0); } }
  int untilBeacon(double metres, int most = 120) { for (int s = 1; s <= most; s++) { fix(metres); if (g.beaconOk()) return s; } return -1; }
  std::string story() { std::string s; for (uint32_t i = 0; i < g.logN; i++) s += g.log[i % FG_LOG_N].what; return s; }
};
int main() {
  { Sim s; expect(!s.g.beaconOk(), "nothing yet");
    expect(s.fix(0) && !s.g.beaconOk(), "the first fix shows at once, but no beacon yet");
    expect(s.untilBeacon(0) == 10, "a beacon after 10 s steady (11 readings)"); }
  auto ready = [](Sim &s) { s.untilBeacon(0); for (int i = 0; i < 5; i++) s.fix(0); };
  { Sim s; ready(s); s.none(2); expect(s.fix(3) && s.g.beaconOk(), "a short loss (a transmission): no wait"); }
  { Sim s; ready(s); s.none(56); expect(s.fix(5) && !s.g.beaconOk(), "after a long loss: shown, not sent");
    expect(s.untilBeacon(5) == 10, "sent after 10 s steady"); expect(s.story() == "SRS", s.story().c_str()); }
  // what happened: lost 56 s, back 9.3 km off for 4 s, gone again; lost for minutes, back 8.2 km off for 1 s
  { Sim s; ready(s); s.none(56); bool any = false; for (int i = 0; i < 4; i++) { any |= s.fix(9300); any |= s.g.beaconOk(); }
    expect(!any, "9.3 km away after 56 s: held, nothing shown or sent");
    s.none(330); for (int i = 0; i < 2; i++) { any |= s.fix(8200); any |= s.g.beaconOk(); }
    expect(!any, "8.2 km away after minutes: held too");
    s.none(20); expect(s.fix(4) && !s.g.beaconOk() && s.untilBeacon(4) == 10, "back where I was: believed at once, beacon after 10 s");
    expect(s.story() == "SRJXRJXRS", s.story().c_str()); expect(s.g.jumps == 2, "two jumps counted");
    const FgLog &j = s.g.log[2]; expect(j.metres > 9200 && j.metres < 9400 && j.sats == 6 && j.hdop10 == 25, "the log has distance, satellites, HDOP"); }
  // a wrong fix that holds out 10 s is still not believed; one that holds 30 s is (so a real move is never locked out)
  { Sim s; ready(s); s.none(30); int first = -1; for (int i = 1; i <= 40 && first < 0; i++) if (s.fix(20000)) first = i;
    expect(first == 31 && s.g.beaconOk(), "a jump is believed, and may be sent, after 30 s of agreeing readings"); }
  { Sim s; ready(s); bool any = false; for (int i = 0; i < 90; i++) any |= s.fix(i % 20 < 15 ? 15000 : 16000); expect(!any, "readings that keep moving about never add up to 30 s"); }
  { Sim s; ready(s); expect(!s.fix(3000), "a sudden jump with no loss is held as well"); expect(s.fix(2) && s.g.beaconOk(), "and the next good reading carries on"); }
  // real travel is not held: driving, and out of a tunnel
  { Sim s; ready(s); bool all = true; double y = 0; for (int i = 0; i < 600; i++) { y += 31; all &= s.fix(y, 112); } expect(all && s.g.beaconOk() && s.g.jumps == 0, "ten minutes at 112 km/h");
    s.none(100); y += 31 * 100; expect(s.fix(y, 112) && s.g.jumps == 0, "after 100 s in a tunnel, 3 km on: not a jump");
    for (int i = 0; i < 10; i++) { y += 31; s.fix(y, 112); } expect(s.g.beaconOk(), "and the beacon follows after 10 s on the move"); }
  { Sim s; ready(s); double y = 0; bool all = true; for (int i = 0; i < 300; i++) { y += i < 20 ? i * 1.5 : 31; all &= s.fix(y, i < 20 ? i * 5.4 : 112); } expect(all, "pulling away and speeding up"); }
  // switching the GPS off on purpose: no wait, but jumps are still checked
  { Sim s; ready(s); s.g.restarted(); s.t += 300000; s.none(8); s.g.restarted(); s.t += 300000; s.g.restarted();
    expect(s.fix(40) && s.g.beaconOk(), "after a planned sleep a fix may be sent at once");
    s.g.restarted(); s.t += 60000; expect(!s.fix(9000) && !s.g.beaconOk(), "a wild first fix after a sleep is held");
    s.g.restarted(); s.t += 3600000; expect(!s.fix(9000), "also after an hour: the time allowed for is limited"); }
  { Sim s; s.fix(0); s.g.restarted(); expect(s.fix(0) && !s.g.beaconOk(), "off before ever being steady: still waits"); }
  { Sim s; ready(s); s.g.restarted(); expect(s.g.beaconOk(), "a trusted position may still be beaconed while the GPS sleeps"); s.g.restarted(); expect(s.g.beaconOk(), "also if told twice"); }
  { Sim s; ready(s); s.none(30); s.fix(3); s.g.restarted(); expect(!s.g.beaconOk(), "put to sleep before it was trusted: not sent while asleep"); }
  { Sim s; ready(s); s.fix(9000); s.g.restarted(); expect(!s.g.beaconOk(), "nor a held jump"); }
  // times that wrap
  { Sim s; s.t = 0xFFFFFFFFu - 15000; ready(s); s.none(15); s.fix(0); expect(s.untilBeacon(0) == 10, "across the millisecond counter's wrap"); }
  printf(fails ? "%d FAILED\n" : "all fix-gate tests passed\n", fails); return fails ? 1 : 0;
}
