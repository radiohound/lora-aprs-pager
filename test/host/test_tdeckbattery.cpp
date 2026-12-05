#include <assert.h>
#include <stdio.h>
#include "boards/tdeck/battery.h"

int main() {
  assert(cellPercent(3000) == 0 && cellPercent(3300) == 0 && cellPercent(4150) == 100 && cellPercent(4300) == 100);
  assert(cellPercent(3830) == 50);
  for (int v = 3300; v < 4200; v++) assert(cellPercent(v + 1) >= cellPercent(v));      // never falls as the voltage rises

  TDeckBattery b;
  b.feed(4800); assert(b.usb && b.mv == 0 && b.pct == -1);                             // started on USB: nothing known
  b.feed(3980); assert(!b.usb && b.mv == 3980 && b.pct == 80);                         // unplugged: the first reading counts at once
  b.feed(3780); assert(b.mv == 3930);                                                  // a dip is smoothed
  int kept = b.pct;
  b.feed(4800); assert(b.usb && b.mv == 0 && b.pct == kept);                           // plugged in: the last estimate stays
  b.feed(4100); assert(b.mv == 4100);                                                  // and is replaced at once afterwards
  b.feed(0); assert(!b.usb && b.mv == 0);
  puts("tdeckbattery ok");
}
