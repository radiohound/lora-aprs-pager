#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>
#include "chargercfg.h"
static int n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
struct Chip { std::map<uint8_t, uint8_t> r{{0x04, 0x20}, {0x07, 0x9D}}; std::vector<int> writes; bool dead = false, stuck = false;
  bool apply(int *w = nullptr) { return chargerApply([&](uint8_t g, uint8_t &v) { if (dead) return false; v = r[g]; return true; }, [&](uint8_t g, uint8_t v) { writes.push_back(g); if (!stuck) r[g] = v; return true; }, w); } };
int main() {
  expect(chargerCurrentMa(0x20) == 2048, "the chip's default current");
  expect(chargerCurrentMa(chargerWantCurrent(0x20)) == 704, "704 mA wanted");
  expect(chargerWantCurrent(0xA0) == 0x8B, "the top bit is kept");
  expect(chargerWantTimer(0x9D) == 0x8D, "watchdog off, termination and safety timer kept");
  { Chip c; int w = 0; expect(c.apply(&w) && w == 2 && c.r[0x07] == 0x8D && c.r[0x04] == 0x0B, "from the defaults both are set"); expect(c.writes[0] == 0x07 && c.writes[1] == 0x04, "the watchdog first");
    w = 0; expect(c.apply(&w) && w == 0, "nothing written when already right");
    c.r[0x04] = 0x20; w = 0; expect(c.apply(&w) && w == 1 && c.r[0x04] == 0x0B, "put back when it has changed"); }
  { Chip c; c.dead = true; expect(!c.apply() && c.writes.empty(), "an unread chip is not written"); }
  { Chip c; c.stuck = true; expect(!c.apply(), "a write that does not hold is reported"); }
  printf("all %d charger setting tests passed\n", n); return 0;
}
