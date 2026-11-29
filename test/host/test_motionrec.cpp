#include <stdio.h>
#include "motionrec.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
int main() {
  MotionStats s; uint16_t a, p, n;
  s.take(a, p, n); expect(!a && !p && !n, "nothing yet");
  s.sample(3, 4, 0); s.sample(0, 0, 5); s.take(a, p, n); expect(a == 5 && p == 5 && n == 2, "size of each reading, whatever its direction");
  s.sample(100, 0, 0); s.sample(0, 0, 0); s.sample(0, 0, 0); s.sample(0, 0, 0); s.take(a, p, n); expect(a == 50 && p == 100 && n == 4, "one knock: the peak shows it");
  s.sample(1e6, 0, 0); s.take(a, p, n); expect(a == 65535 && p == 65535, "limited");
  static MotionLog g; for (int i = 0; i < MREC_N + 7; i++) { MotionRec m = {}; m.utc = i; g.add(m); }
  expect(g.first() == 7 && g.at(g.first()).utc == 7 && g.at(g.count - 1).utc == MREC_N + 6, "keeps the latest hour, in order");
  printf(fails ? "%d FAILED\n" : "all motion record tests passed\n", fails); return fails ? 1 : 0;
}
