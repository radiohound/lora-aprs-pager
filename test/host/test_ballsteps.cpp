// Host test for src/boards/tdeck/ballsteps.h.  Run:
//   c++ -std=c++17 -I src test/host/test_ballsteps.cpp -o /tmp/test_ballsteps && /tmp/test_ballsteps
#include <cstdio>
#include "boards/tdeck/ballsteps.h"

static int fails = 0;
static void expect(bool c, const char *what) { if (!c) { fails++; printf("FAIL: %s\n", what); } }

int main() {
  BallSteps b;
  expect(b.take(0) == 0, "nothing yet");
  expect(b.take(1) == 0, "one count is not a step");
  expect(b.take(2) == 1, "the second count makes the step");
  expect(b.take(2) == 0, "a step is given once");
  expect(b.take(7) == 2, "five more counts: two steps");
  expect(b.take(8) == 1, "the left-over count is kept");
  b.skip(15);
  expect(b.take(16) == 0, "skipped counts are forgotten");
  expect(b.take(17) == 1, "counting goes on after a skip");
  BallSteps w; w.skip(0xFFFFFFFFu);
  expect(w.take(1) == 1, "across the counter wrapping around");
  BallSteps three;
  expect(three.take(7, 3) == 2 && three.take(9, 3) == 1, "another number of counts per step");
  printf(fails ? "%d FAILED\n" : "all ballsteps tests passed\n", fails);
  return fails ? 1 : 0;
}
