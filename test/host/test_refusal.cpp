// Host tests for src/refusal.h.  Run:  c++ -std=c++17 -I src test/host/test_refusal.cpp -o /tmp/test_refusal && /tmp/test_refusal
#include <cstdio>
#include <cstring>
#include "refusal.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
int main() {
  for (int r = 1; r < REF_COUNT; r++) { RefusalText t = refusalText(r);
    expect(strlen(t.title) > 0 && strlen(t.why) > 0 && strlen(t.todo) > 0, "each says what happened, why, and what to do");
    // the box is 440 px: the title in letters 18 px wide, the two lines in letters 12 px wide
    expect(strlen(t.title) * 18 <= 420 && strlen(t.why) * 12 <= 420 && strlen(t.todo) * 12 <= 420, "each line fits the box"); }
  expect(!strlen(refusalText(0).title) && !strlen(refusalText(99).title), "nothing for no refusal or an unknown one");
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
