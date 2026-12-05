#include <cstdio>
#include <cstdlib>
#include "gaugecap.h"
static int n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
int main() {
  expect(gaugeNeedsCapacity(3000), "the chip's default is corrected");
  expect(!gaugeNeedsCapacity(1500), "already right: nothing is written");
  expect(!gaugeNeedsCapacity(-1) && !gaugeNeedsCapacity(0) && !gaugeNeedsCapacity(65535), "an unread register leads to nothing");
  expect(gaugeNeedsCapacity(1400) && gaugeNeedsCapacity(2000), "any other believable value is corrected");
  printf("all %d gauge capacity tests passed\n", n); return 0;
}
