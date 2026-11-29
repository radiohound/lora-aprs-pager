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
  // signal strength: the desk wander. "Valid" reports with one strong satellite, drifting away smoothly
  { Sim s; auto rep = [&](double m, int strong, double alt = 50) { s.t += 1000; return s.g.feed(true, LA + m * M, LO, 20, s.t, s.t / 1000, 12, 1.3, strong, true, alt); };
    bool any = false; for (int i = 0; i < 40; i++) any |= rep(i * 6, 1) || s.g.beaconOk(); expect(!any, "never strong: nothing believed");
    for (int i = 0; i < 15; i++) rep(0, 9); expect(s.g.beaconOk(), "good signals: believed, and sent after 10 s");
    bool all = true; for (int i = 0; i < 5; i++) all &= rep(0, 1); expect(all && s.g.beaconOk(), "a lapse of 5 s is let pass (a transmission)");
    any = false; for (int i = 0; i < 200; i++) any |= rep(10 + i * 6, i % 7 == 6 ? 3 : 1) || s.g.beaconOk(); expect(!any, "weak and drifting for minutes: nothing believed or sent");
    expect(s.story().find('W') != std::string::npos && s.g.weakSkipped >= 200, "logged and counted");
    expect(rep(3, 8) && !s.g.beaconOk(), "good again: shown, beacon waits"); for (int i = 0; i < 12; i++) rep(3, 8); expect(s.g.beaconOk(), "then sent");
    expect(s.story().find('G') != std::string::npos, "logged as good again");
    expect(!rep(3, 12, -1018) && !s.g.beaconOk(), "1018 m below sea level: not used, however strong"); expect(rep(3, 12, -400), "400 m below is possible") ; }
  { Sim s; auto rep = [&](double alt) { s.t += 1000; return s.g.feed(true, LA, LO, 0, s.t, s.t / 1000, 12, 1.0, 9, true, alt); };
    for (int i = 0; i < 15; i++) rep(50); expect(!rep(1500), "up 1450 m in a second: held like a jump"); expect(rep(55), "and back");
    double a = 55; bool all = true; for (int i = 0; i < 600; i++) { a += 6; all &= rep(a); } expect(all, "a balloon going up at 6 m/s");
    for (int i = 0; i < 100; i++) { a -= 60; if (a < 0) a = 0; all &= rep(a); } expect(all, "and coming down at 60 m/s"); }
  { Sim s; s.t += 1000; expect(s.g.feed(true, LA, LO, 0, s.t, 1, 6, 1.0, -1), "no signal list from the receiver: not checked"); }
  { Sim s; for (int i = 0; i < 15; i++) { s.t += 1000; s.g.feed(true, LA, LO, 0, s.t, 1, 9, 1.0, 9); } s.g.restarted(); s.t += 60000;
    expect(!s.g.feed(true, LA, LO, 0, s.t, 1, 9, 1.0, 1), "after a sleep the signals must be good again, whatever they were before"); }
  // strict and eased signal rules. v: km/h; each report one second on, moving north at `real` km/h
  { Sim s; double y = 0; auto rep = [&](double v, int strong, double real = -1, double course = 0) { s.t += 1000; y += (real < 0 ? v : real) / 3.6; return s.g.feed(true, LA + y * M, LO, v, s.t, s.t / 1000, 10, 1.1, strong, true, 50, course); };
    bool any = false; for (int i = 0; i < 120; i++) any |= rep(5, 3 + i % 3, 0) || s.g.beaconOk(); expect(!any, "the desk: 3 to 5 strong satellites is never enough");
    for (int i = 0; i < 60; i++) any |= rep(23, 5); expect(!any && !s.g.driving, "nor at the 23 km/h it made up");
    for (int i = 0; i < 60; i++) any |= rep(45, 5, 3); expect(!any && !s.g.driving, "45 km/h reported while the position barely moves: not driving");
    for (int i = 0; i < 60; i++) any |= rep(45, 5, -1, (i / 5) % 2 ? 90 : 0); expect(!any && !s.g.driving, "a course that keeps jumping: not driving");
    for (int i = 0; i < 60; i++) any |= rep(50, 3); expect(!any, "3 strong is too few even at speed");
    rep(0, 5);
    int first = -1; for (int i = 1; i <= 30 && first < 0; i++) if (rep(50, 5)) first = i;
    expect(first == 11 && s.g.driving, "really driving with 5 strong: used after 10 s");
    expect(!s.g.beaconOk(), "no beacon yet"); for (int i = 0; i < 12; i++) rep(50, 4); expect(s.g.beaconOk(), "then beacons, with 4");
    bool all = true; for (int i = 0; i < 20; i++) all &= rep(20, 4); expect(all && s.g.driving, "between 15 and 30 km/h it stays driving");
    for (int i = 0; i < 5; i++) rep(3, 4); rep(25, 4); for (int i = 0; i < 9; i++) all &= rep(3, 4); expect(all && s.g.driving, "a short slowing does not end it");
    for (int i = 0; i < 10; i++) rep(0, 4); expect(!s.g.driving && !rep(0, 4), "stopped for 10 s: strict again, 4 is not enough");
    expect(rep(0, 6), "6 is");
    for (int i = 0; i < 15; i++) rep(50, 7); expect(s.g.driving, "driving with good signals");
    s.none(8); rep(50, 5); expect(s.g.driving, "a gap of 8 s: still driving"); s.none(12); rep(50, 5); expect(!s.g.driving, "12 s without a position: strict again");
    for (int i = 0; i < 15; i++) rep(50, 5); expect(s.g.driving, "and confirmed again"); s.g.restarted(); expect(!s.g.driving, "off with the GPS");
    expect(s.story().find('D') != std::string::npos && s.story().find('N') != std::string::npos, "both changes are logged"); }
  // a receiver stuck below the ground
  { Sim s; auto rep = [&](int strong, double alt) { s.t += 1000; s.g.feed(true, LA, LO, 0, s.t, s.t / 1000, 10, 1.0, strong, true, alt); return s.g.wantsReset(s.t); };
    bool any = false; for (int i = 0; i < 300; i++) any |= rep(2, -1018); expect(!any, "weak signals: no restart (it may recover when it hears better)");
    for (int i = 0; i < 59; i++) any |= rep(13, -1018); expect(!any, "not before 60 reports"); expect(rep(13, -1018), "then a restart is wanted");
    s.g.resetDone(s.t, 1); expect(s.g.resets == 1 && !s.g.wantsReset(s.t), "done");
    expect(!s.g.beaconOk(), "no beacon straight after a restart");
    { FixGate k = s.g; uint32_t t = s.t; for (int i = 0; i < 5; i++) { t += 1000; k.feed(true, LA, LO, 0, t, 1, 10, 1.0, 9, true, 50); } expect(!k.beaconOk(), "nor in its first seconds"); for (int i = 0; i < 8; i++) { t += 1000; k.feed(true, LA, LO, 0, t, 1, 10, 1.0, 9, true, 50); } expect(k.beaconOk(), "after 10 s steady"); }
    int secs = 0; while (secs < 1000 && !rep(13, -1018)) secs++; expect(secs >= 298 && secs <= 300, "again no sooner than 5 minutes");
    s.g.resetDone(s.t, 1); secs = 0; while (secs < 2000 && !rep(13, -1018)) secs++; expect(secs >= 598 && secs <= 600, "then 10 minutes");
    for (int k = 0; k < 4; k++) { s.g.resetDone(s.t, 1); secs = 0; while (secs < 4000 && !rep(13, -1018)) secs++; } expect(secs >= 1798 && secs <= 1800, "never more than 30 apart");
    rep(13, 50); any = false; for (int i = 0; i < 60; i++) any = rep(13, -1018); expect(any, "after a usable position it starts afresh"); }
  // times that wrap
  { Sim s; s.t = 0xFFFFFFFFu - 15000; ready(s); s.none(15); s.fix(0); expect(s.untilBeacon(0) == 10, "across the millisecond counter's wrap"); }
  printf(fails ? "%d FAILED\n" : "all fix-gate tests passed\n", fails); return fails ? 1 : 0;
}
