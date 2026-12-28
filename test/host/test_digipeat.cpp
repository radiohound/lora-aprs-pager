#include "../../src/digipeat.h"
#include <cstdio>
#include <string>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static const char *CALL = "N0TST-3";
static std::string path(const char *p, dg::Mode m, dg::Why *w = nullptr) {
  char o[96] = ""; dg::Why r = dg::newPath(p, strlen(p), CALL, m, o, sizeof o); if (w) *w = r; return r == dg::OK ? o : "";
}
static dg::Why why(const char *p, dg::Mode m) { dg::Why w; path(p, m, &w); return w; }
static std::string frame(const char *t) { return std::string("\x3c\xff\x01") + t; }
static dg::Why consider(dg::Digi &d, const char *t, dg::Mode m, uint32_t now, bool mov = false, bool hasPos = false, double la = 0, double lo = 0) {
  std::string f = frame(t); return d.consider((const uint8_t *)f.data(), f.size(), CALL, m, mov, 100, hasPos, la, lo, now, 0);
}
static void heard(dg::Digi &d, const char *t) { std::string f = frame(t); d.heard((const uint8_t *)f.data(), f.size()); }
int main() {
  using namespace dg;
  // path rules (the Pi's tests)
  CHECK(path("WIDE1-1", FILL_IN) == "N0TST-3*");
  CHECK(path("WIDE1-1,WIDE2-1", FILL_IN) == "N0TST-3*,WIDE2-1");
  CHECK(path("WIDE2-1", FILL_IN) == "");  CHECK(why("WIDE2-1", FILL_IN) == W_NOT_SERVED);
  CHECK(path("WIDE2-1", WIDE) == "N0TST-3*");
  CHECK(path("WIDE2-2", WIDE) == "N0TST-3*,WIDE2-1");
  CHECK(path("N0DIGI*,WIDE2-1", WIDE) == "N0DIGI*,N0TST-3*");
  CHECK(why("WIDE7-7", WIDE) == W_NOT_SERVED);                       // big floods are not served
  CHECK(path("N0TST-3", FILL_IN) == "N0TST-3*");
  CHECK(path("N0DIGI*,N0TST-3", FILL_IN) == "N0DIGI*,N0TST-3*");
  CHECK(why("N0TST-3*,WIDE2-1", WIDE) == W_ALREADY_US);
  CHECK(why("WIDE3-5", WIDE) == W_PATH_RULE);
  CHECK(why("", WIDE) == W_NO_HOPS);
  CHECK(why("WIDE1-1", OFF) == W_OFF);
  CHECK(why("A,B,C,D,E,F,G,WIDE2-2", WIDE) == W_NOT_SERVED);
  CHECK(why("A*,B*,C*,D*,E*,F*,G*,WIDE2-2", WIDE) == W_TOO_LONG);
  CHECK(path("WIDE1-1,NOGATE", FILL_IN) == "N0TST-3*,NOGATE");
  CHECK(path("WIDE1-1,RFONLY", FILL_IN) == "N0TST-3*,RFONLY");
  CHECK(path("wide1-1", FILL_IN) == "N0TST-3*");                     // case does not matter
  CHECK(why("WIDE1-1*", FILL_IN) == W_NO_HOPS);                      // already used, nothing after it
  // decide
  char o[256];
  std::string t = "N0TEST-7>APLRT1,WIDE1-1:>hi";
  CHECK(decide(t.c_str(), t.size(), CALL, FILL_IN, o, sizeof o) == OK && std::string(o) == "N0TEST-7>APLRT1,N0TST-3*:>hi");
  t = "N0TST-3>APLPIK,WIDE1-1:>me"; CHECK(decide(t.c_str(), t.size(), CALL, FILL_IN, o, sizeof o) == W_OWN);
  t = "no colon here"; CHECK(decide(t.c_str(), t.size(), CALL, FILL_IN, o, sizeof o) == W_NOT_APRS);
  t = "AB>APLRT1,WIDE1-1:>x"; CHECK(decide(t.c_str(), t.size(), CALL, FILL_IN, o, sizeof o) == W_BAD_SENDER);
  t = "N0TEST-7>APLRT1:>no path"; CHECK(decide(t.c_str(), t.size(), CALL, FILL_IN, o, sizeof o) == W_NO_HOPS);
  t = "N0TEST-7>APLRT1,WIDE1-1:>a:b>c,d"; CHECK(decide(t.c_str(), t.size(), CALL, FILL_IN, o, sizeof o) == OK && std::string(o) == "N0TEST-7>APLRT1,N0TST-3*:>a:b>c,d");   // ':' and '>' inside the content
  // call sign validity
  CHECK(callsignValid("K6ATV-4")); CHECK(callsignValid("K6ATV")); CHECK(callsignValid("W1AW")); CHECK(callsignValid("WLNK-1"));
  CHECK(!callsignValid("AB")); CHECK(!callsignValid("K6ATV-123")); CHECK(!callsignValid("K6ATV-08")); CHECK(!callsignValid("NOCALLATALL"));
  // the same packet through different paths has the same key; different content does not
  { Parts a, b, c; std::string x = "A1BCD>APX,WIDE1-1:>hello", y = "A1BCD>APX,N0DIG*,WIDE1-1:>hello", z = "A1BCD>APX,WIDE1-1:>hellp";
    split(x.data(), x.size(), a); split(y.data(), y.size(), b); split(z.data(), z.size(), c);
    CHECK(packetKey(a) == packetKey(b)); CHECK(packetKey(a) != packetKey(c)); CHECK(usedHops(b.path, b.pathN) == 1 && usedHops(a.path, a.pathN) == 0); }
  // the queue: 3.5 s wait, plain frames only, dedupe 30 s
  { Digi d; uint32_t t0 = 1000;
    CHECK(consider(d, "N0TEST-7>APLRT1,WIDE1-1:>hi", FILL_IN, t0) == OK);
    CHECK(d.pending() == 1); CHECK(d.due(t0 + 3499) == nullptr);
    Job *j = d.due(t0 + 3500); CHECK(j && std::string(j->text + 3, j->len - 3) == "N0TEST-7>APLRT1,N0TST-3*:>hi" && (uint8_t)j->text[0] == 0x3C);
    d.sent(j, t0 + 3500); CHECK(d.repeated == 1 && d.pending() == 0);
    CHECK(consider(d, "N0TEST-7>APLRT1,WIDE1-1:>hi", FILL_IN, t0 + 5000) == W_DUPLICATE);        // again within 30 s
    CHECK(consider(d, "N0TEST-7>APLRT1,WIDE1-1:>hi", FILL_IN, t0 + 31000) == OK);                  // later: new again
    CHECK(consider(d, "N0TEST-8>APLRT1,WIDE1-1:>hi", OFF, t0) == W_OFF);
    std::string f = "\x3c\xff\x02N0TEST-9>APLRT1,WIDE1-1:>hi"; CHECK(d.consider((const uint8_t *)f.data(), f.size(), CALL, FILL_IN, false, 100, false, 0, 0, t0, 0) == W_NOT_PLAIN);
    f = "N0TEST-9>APLRT1,WIDE1-1:>hi"; CHECK(d.consider((const uint8_t *)f.data(), f.size(), CALL, FILL_IN, false, 100, false, 0, 0, t0, 0) == W_NOT_PLAIN); }
  // the jitter stays within 0 to 0.5 s and the clock may wrap
  { Digi d; std::string f = frame("N0TEST-7>APLRT1,WIDE1-1:>hi"); uint32_t now = 0xFFFFFF00u;
    CHECK(d.consider((const uint8_t *)f.data(), f.size(), CALL, FILL_IN, false, 100, false, 0, 0, now, 499) == OK);
    CHECK(d.due(now + 3500 + 498) == nullptr); CHECK(d.due(now + 3500 + 499) != nullptr); }
  // cancel on hear: another station repeats it during the wait
  { Digi d; consider(d, "N0TEST-7>APLRT1,WIDE1-1:>hi", FILL_IN, 0);
    heard(d, "N0TEST-7>APLRT1,WIDE1-1:>hi");                                                       // the same copy again: not a repeat
    CHECK(d.pending() == 1);
    heard(d, "N0TEST-7>APLRT1,N0DIG-10*:>hi");                                                     // N0DIG-10 repeated it
    CHECK(d.pending() == 0 && d.cancelled == 1 && d.due(5000) == nullptr);
    consider(d, "N0TEST-6>APLRT1,WIDE1-1:>hi", FILL_IN, 100);
    heard(d, "N0TEST-6>APLRT1,N0DIG-10*:>other text");                                             // another packet
    CHECK(d.pending() == 1); }
  // the other digipeater marks only the last used entry: still one more hop than we heard
  { Digi d; consider(d, "N0TEST-7>APLRT1,N0ONE*,WIDE2-1:>hi", WIDE, 0); CHECK(d.pending() == 1);
    heard(d, "N0TEST-7>APLRT1,N0ONE,N0TWO*:>hi");
    CHECK(d.pending() == 0 && d.cancelled == 1); }
  // channel busy: tries again, gives up after five
  { Digi d; consider(d, "N0TEST-7>APLRT1,WIDE1-1:>hi", FILL_IN, 0); uint32_t now = 4000;
    for (int i = 0; i < 4; i++) { Job *j = d.due(now); CHECK(j); d.busy(j, now, 0); now += 1000; CHECK(d.pending() == 1); }
    Job *j = d.due(now); CHECK(j); d.busy(j, now, 0); CHECK(d.pending() == 0 && d.reason[W_BUSY] == 1); }
  // at most eight repeats a minute
  { Digi d; uint32_t now = 0; int sent = 0;
    for (int i = 0; i < 10; i++) { char b[80]; snprintf(b, sizeof b, "N0TEST-%d>APLRT1,WIDE1-1:>msg %d", 1 + i % 9, i);
      consider(d, b, FILL_IN, now); now += 4000; Job *j = d.due(now); if (j) { d.sent(j, now); sent++; } }
    CHECK(sent == 8); CHECK(d.reason[W_RATE] == 2); }
  // the queue holds four
  { Digi d; for (int i = 0; i < 5; i++) { char b[80]; snprintf(b, sizeof b, "N0TEST-%d>APLRT1,WIDE1-1:>m", 1 + i); Why w = consider(d, b, FILL_IN, 0); CHECK(i < 4 ? w == OK : w == W_QUEUE_FULL); } }
  // moving stations only
  { Digi d; const double la = 37.0, lo = -121.0;
    CHECK(consider(d, "N0TEST-7>APLRT1,WIDE1-1:!pos", FILL_IN, 0, true, true, la, lo) == OK);          // first time: counts as moved
    CHECK(consider(d, "N0TEST-7>APLRT1,WIDE1-1:!pos2", FILL_IN, 40000, true, true, la + 0.0003, lo) == W_NOT_MOVED);   // 33 m
    CHECK(consider(d, "N0TEST-7>APLRT1,WIDE1-1:!pos3", FILL_IN, 80000, true, true, la + 0.0020, lo) == OK);           // 222 m from the kept one
    CHECK(consider(d, "N0TEST-7>APLRT1,WIDE1-1:!pos4", FILL_IN, 120000, true, true, la + 0.0020, lo) == W_NOT_MOVED);
    CHECK(consider(d, "N0TEST-7>APLRT1,WIDE1-1:>status", FILL_IN, 160000, true, false) == OK);        // no position: repeated
    d.clear();
    CHECK(consider(d, "N0TEST-5>APLRT1,WIDE1-1:!posA", FILL_IN, 200000, false, true, la, lo) == OK);  // the option off: everything
    CHECK(consider(d, "N0TEST-5>APLRT1,WIDE1-1:!posB", FILL_IN, 240000, false, true, la, lo) == OK); }
  { double m = metresBetween(37.0, -121.0, 37.001, -121.0); CHECK(m > 110 && m < 112); }
  if (!fails) printf("digipeat: all ok\n");
  return fails ? 1 : 0;
}
