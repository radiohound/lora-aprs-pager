// Host test for src/tdeck_test/heard.h.  Run:
//   c++ -std=c++17 -I src test/host/test_heard.cpp -o /tmp/test_heard && /tmp/test_heard
#include <cstdio>
#include "tdeck_test/heard.h"

static int fails = 0;
static void expect(bool c, const char *what) { if (!c) { fails++; printf("FAIL: %s\n", what); } }

int main() {
  static HeardTable t; int order[HEARD_MAX];
  expect(t.newestFirst(order, 0) == 0, "empty");
  double here[2] = {37.5, -122.0};
  t.add("N0CALL-1", "", here, -90, 5, 1000);
  t.add("N0CALL-2", "DIGI-1", nullptr, -100, -3, 2000);
  expect(t.newestFirst(order, 3000) == 2 && !strcmp(t.s[order[0]].call, "N0CALL-2"), "newest first");
  expect(!t.s[order[0]].havePos && !strcmp(t.s[order[0]].via, "DIGI-1"), "no position; via kept");
  Heard &a = t.add("N0CALL-1", "DIGI-2", nullptr, -80, 7, 4000);
  expect(a.count == 2 && a.havePos && a.lat == 37.5 && a.rssi == -80 && !strcmp(a.via, "DIGI-2"), "same station: position kept, signal new");
  expect(t.newestFirst(order, 5000) == 2 && !strcmp(t.s[order[0]].call, "N0CALL-1"), "heard again moves to the top");
  expect(t.add("N0CALL-1", "", nullptr, -80, 7, 4001).via[0] == 0, "heard directly clears via");
  for (int i = 0; i < HEARD_MAX; i++) { char c[10]; snprintf(c, sizeof c, "X%d", i); t.add(c, "", nullptr, -90, 0, 5000 + i); }
  int n = t.newestFirst(order, 9000); bool old = false;
  for (int i = 0; i < n; i++) if (!strncmp(t.s[order[i]].call, "N0CALL", 6)) old = true;
  expect(n == HEARD_MAX && !old, "full: the longest unheard are dropped");
  static HeardTable w; w.add("A", "", nullptr, 0, 0, 0xFFFFFF00u); w.add("B", "", nullptr, 0, 0, 50);
  expect(w.newestFirst(order, 100) == 2 && !strcmp(w.s[order[0]].call, "B"), "across the clock wrapping around");
  printf(fails ? "%d FAILED\n" : "all heard tests passed\n", fails);
  return fails ? 1 : 0;
}
