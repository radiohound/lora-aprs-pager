#include <cassert>
#include <cstdio>
#include "../../src/tbeam/battery.h"
int main() {
  assert(battPercent(0) == -1 && battPercent(4.9f) == -1);
  assert(battPercent(6.0f) == 0 && battPercent(6.6f) == 0);
  assert(battPercent(8.4f) == 100);
  assert(battPercent(7.66f) == 50);                     // 3.83 V a cell
  for (int mv = 6600, last = 0; mv <= 8400; mv += 10) { int p = battPercent(mv / 1000.0f); assert(p >= last && p <= 100); last = p; }
  assert(battShow(-1, 7000) == SHOW_TIME);
  assert(battShow(80, 4999) == SHOW_TIME && battShow(80, 5000) == SHOW_BATT && battShow(80, 10000) == SHOW_TIME);
  assert(battShow(15, 0) == SHOW_BATT && battShow(15, 1000) == SHOW_NOTHING && battShow(16, 0) == SHOW_TIME);
  puts("battery tests passed");
}
