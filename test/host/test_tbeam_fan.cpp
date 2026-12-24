#include <cassert>
#include <cmath>
#include <cstdio>
#include "../../src/tbeam/fan.h"
int main() {
  Thermal t;
  thermalStep(t, 30); assert(!t.fan && !t.hot);
  thermalStep(t, 44.9f); assert(!t.fan);
  thermalStep(t, 45); assert(t.fan && !t.hot);
  thermalStep(t, 41); assert(t.fan);                      // still cooling
  thermalStep(t, NAN); assert(t.fan);
  thermalStep(t, 40); assert(!t.fan);
  thermalStep(t, 66); assert(t.fan && t.hot);
  assert(thermalLevel(t, 2) == 1 && thermalLevel(t, 1) == 1 && thermalLevel(t, 0) == 0);
  thermalStep(t, 62); assert(t.hot);
  thermalStep(t, 60); assert(!t.hot && t.fan && thermalLevel(t, 2) == 2);
  puts("fan tests passed");
}
