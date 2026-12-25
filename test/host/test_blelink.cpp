#include <cstdio>
#include <cstring>
#include "blelink.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main() {
  using namespace bl;
  // when Bluetooth runs
  CHECK(!wanted(OFF, false));
  CHECK(wanted(ON, false));
  CHECK(!wanted(ON, true));                                  // a voice call, low battery, demo mode
  CHECK(!wanted(7, false));
  CHECK(!strcmp(modeName(ON), "On") && !strcmp(modeName(OFF), "Off"));
  // ring
  ByteRing<16> r; uint8_t a[20], b[20]; for (int i = 0; i < 20; i++) a[i] = (uint8_t)i;
  CHECK(r.push(a, 10)); CHECK(r.size() == 10);
  CHECK(!r.push(a, 6));                                      // 10 + 6 = 16 > capacity 15: all or nothing
  CHECK(r.dropped() == 1); CHECK(r.size() == 10);
  CHECK(r.pop(b, 4) == 4 && b[0] == 0 && b[3] == 3);
  CHECK(r.push(a, 9)); CHECK(r.size() == 15);               // wraps around
  CHECK(r.pop(b, 20) == 15); CHECK(b[0] == 4 && b[5] == 9 && b[6] == 0 && b[14] == 8);
  CHECK(r.size() == 0); CHECK(r.pop(b, 5) == 0);
  // limiter
  SendLimiter L; uint32_t t = 1000;
  for (int i = 0; i < 8; i++) { CHECK(L.allow(t + i * 100)); L.note(t + i * 100); }
  CHECK(!L.allow(t + 5000)); CHECK(!L.allow(t + 59999));
  CHECK(L.allow(t + 60000));                                 // the first one is a minute old
  L.note(t + 60000); CHECK(!L.allow(t + 60050));             // the second is not
  // queue
  PhoneQueue q; const char *x; size_t n;
  CHECK(!q.peek(x, n)); CHECK(q.push("A>B:hi", 6)); CHECK(q.push("C>D:yo", 6)); CHECK(q.push("E>F:1", 5)); CHECK(q.push("G>H:2", 5)); CHECK(!q.push("I>J:3", 5));
  CHECK(q.peek(x, n) && n == 6 && !strncmp(x, "A>B:hi", 6)); q.pop(); CHECK(q.peek(x, n) && !strncmp(x, "C>D:yo", 6));
  CHECK(q.push("I>J:3", 5)); CHECK(q.count() == 4); q.clear(); CHECK(q.count() == 0);
  char big[300]; memset(big, 'x', sizeof big); CHECK(!q.push(big, 300));
  // the 5 minutes at start
  Window w; CHECK(!w.expired(999999999u, false));                                   // never begun: never ends
  w.begin(1000); CHECK(!w.expired(1000 + 299999, false)); CHECK(w.expired(1000 + 300000, false)); CHECK(!w.expired(1000 + 400000, false));   // no phone: off, told once
  w.begin(1000); CHECK(!w.expired(2000, true)); CHECK(!w.expired(1000 + 3600000u, true));          // a phone connected: stays
  CHECK(!w.expired(4000000, false)); CHECK(!w.expired(4000000 + 1799999, false)); CHECK(w.expired(4000000 + 1800000, false));              // gone for 30 minutes: off
  w.begin(1000); w.expired(2000, true); w.expired(3000, false); CHECK(!w.expired(900000, true)); CHECK(!w.expired(1000000, false)); CHECK(!w.expired(1000000 + 1799999, false));   // back in time: the count starts again
  w.begin(1000); w.stop(); CHECK(!w.expired(900000, false));
  w.begin(0xFFFFF000u); CHECK(!w.expired(0x1000u, false)); CHECK(w.expired(0xFFFFF000u + 300000u, false));      // across the clock wrapping
  printf(fails ? "%d FAILED\n" : "all blelink tests passed\n", fails); return fails != 0;
}
