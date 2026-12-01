// Host test for src/tdeck_test/panturn.h.  Run:
//   c++ -std=c++17 -I src test/host/test_panturn.cpp -o /tmp/test_panturn && /tmp/test_panturn
#include <cstdio>
#include "tdeck_test/panturn.h"

static int fails = 0;
static void is(double right, double down, double heading, double east, double south, const char *what) {
  double e, s; panTurned(right, down, heading, e, s);
  if (fabs(e - east) > 1e-9 || fabs(s - south) > 1e-9) { fails++; printf("FAIL: %s: east %f south %f\n", what, e, s); }
}

int main() {
  is(1, 0, 0, 1, 0, "north up: right is east");
  is(0, -1, 0, 0, -1, "north up: up is north");
  is(0, -1, 90, 1, 0, "east up: up is east");
  is(1, 0, 90, 0, 1, "east up: right is south");
  is(0, -1, 180, 0, 1, "south up: up is south");
  is(0, -1, 270, -1, 0, "west up: up is west");
  is(1, 0, 270, 0, -1, "west up: right is north");
  printf(fails ? "%d FAILED\n" : "all panturn tests passed\n", fails);
  return fails ? 1 : 0;
}
