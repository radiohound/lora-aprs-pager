// Host tests for src/batterywarn.h and src/tones.h.  Run:  c++ -std=c++17 -I src test/host/test_batterywarn.cpp -o /tmp/test_batterywarn && /tmp/test_batterywarn
#include <cstdio>
#include <cstdlib>
#include "batterywarn.h"
#include "tones.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
// feeds the same reading n times; returns the events seen as a number: one digit each, in order
static long feed(BatteryWatch &w, int n, int pct, int mv, bool ext = false) { long seen = 0; for (int i = 0; i < n; i++) { int e = w.feed(pct, mv, ext); if (e) seen = seen * 10 + e; } return seen; }
int main() {
  { BatteryWatch w; expect(feed(w, 100, 80, 3900) == 0, "a good battery says nothing");
    expect(feed(w, 3, 20, 3900) == 0 && feed(w, 1, 20, 3900) == BATW_LOW, "20 %: warned at the fourth reading in a row");
    expect(feed(w, 100, 19, 3900) == 0, "once only");
    expect(feed(w, 4, 10, 3900) == BATW_VERY_LOW && feed(w, 100, 5, 3900) == 0, "10 %: the stronger warning, once"); }
  { BatteryWatch w; expect(feed(w, 3, 80, 3550) == 0 && feed(w, 1, 80, 3900) == 0 && feed(w, 3, 80, 3550) == 0, "a short dip (a transmission) is not enough");
    expect(feed(w, 1, 80, 3550) == BATW_LOW, "low by voltage although the gauge says 80 %"); }
  { BatteryWatch w; expect(feed(w, 20, 5, 3900) == BATW_VERY_LOW, "straight to very low: one warning, not two");
    expect(feed(w, 20, 0, 3400) == 0, "the gauge's 0 % never switches off by itself"); }
  { BatteryWatch w; long s = feed(w, 4, 3, 3290); expect(s == BATW_EMPTY, "empty by voltage");
    expect(feed(w, 3, 3, 3290) == 0 && feed(w, 1, 3, 3290) == BATW_EMPTY, "and again after four more, if the pager is still running");
    BatteryWatch v; expect(feed(v, 3, 50, 3200) == 0 && feed(v, 1, 50, 3800) == 0 && feed(v, 3, 50, 3200) == 0, "a dip that recovers does not switch off"); }
  { BatteryWatch w; feed(w, 4, 15, 3700); expect(feed(w, 10, 15, 3700, true) == 0 && w.told == 0, "on USB: nothing, and the warnings are ready again");
    expect(feed(w, 4, 15, 3700) == BATW_LOW, "warned again after charging"); expect(feed(w, 50, 3, 3000, true) == 0, "never switches off on external power"); }
  { BatteryWatch w; expect(feed(w, 20, -1, 0) == 0, "no readings: nothing");
    expect(feed(w, 3, -1, 3290) == 0 && feed(w, 1, -1, 0) == 0 && feed(w, 1, -1, 3290) == BATW_EMPTY, "a failed reading does not break the row");
    BatteryWatch v; expect(feed(v, 8, 18, 9999) == BATW_LOW, "a nonsense voltage is ignored, the percentage still counts"); }
  // the countdown to the switch-off: at zero it MUST say "now", once
  { BatteryOff o; expect(o.step(5000, false) == BATOFF_IDLE && !o.counting(), "not counting until started");
    o.start(100000); expect(o.counting() && o.secondsLeft(100000) >= 30 && o.step(100000, false) == BATOFF_COUNTING, "30 s to go");
    expect(o.step(129000, false) == BATOFF_COUNTING && o.secondsLeft(129000) == 2, "still counting at 29 s");
    expect(o.step(130001, false) == BATOFF_NOW, "time is up: switch off");
    expect(o.step(130002, false) == BATOFF_IDLE && o.secondsLeft(130002) == 0, "said once"); }
  { BatteryOff o; o.start(100000); expect(o.step(110000, true) == BATOFF_CANCELLED && !o.counting() && o.step(200000, false) == BATOFF_IDLE, "USB cancels it for good");
    o.start(0xFFFFF000u); expect(o.step(0xFFFFF100u, false) == BATOFF_COUNTING && o.step(0xFFFFF000u + 31000u, false) == BATOFF_NOW, "across the millisecond counter's wrap"); }
  // the sounds
  int lengths[4] = {0}; for (int k = 1; k <= 3; k++) { int n = 0; const Tone *t = warningTones(k, n); std::vector<int16_t> s; bool quietEnds = true;
    for (int i = 0; i < n; i++) { size_t at = s.size(); makeTone(t[i], 12000, s); lengths[k] += t[i].ms; if (s.size() > at && (abs(s[at]) > 200 || abs(s.back()) > 200)) quietEnds = false; }
    int top = 0; for (int16_t v : s) top = abs(v) > top ? abs(v) : top;
    expect(n > 0 && quietEnds && top > 11000 && top <= 12000 && s.size() == (size_t)lengths[k] * 16, "each sound: right length, in range, no clicks at the joins"); }
  expect(lengths[1] < lengths[2] && lengths[2] < lengths[3] && lengths[3] < 2000, "the more urgent, the longer; all under 2 s");
  { int n = 9; expect(warningTones(0, n) == nullptr && n == 0, "no other sounds"); }
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
