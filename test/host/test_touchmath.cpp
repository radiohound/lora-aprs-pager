#include <cstdio>
#include "touchmath.h"
static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
int main() {
  const TmPt at[4] = {{20, 36}, {300, 36}, {300, 220}, {20, 220}};
  // a controller reporting x and y swapped, y mirrored, at 1.5 times the screen's scale, with an offset
  auto rawOf = [](TmPt s) { return TmPt{(240 - s.y) * 1.5f + 7, s.x * 1.5f + 3}; };
  TmPt raw[4]; for (int i = 0; i < 4; i++) raw[i] = rawOf(at[i]);
  TmCal c = tmFit(raw, at); CHECK(c.ok); CHECK(c.swap);
  for (TmPt s : {TmPt{20, 36}, TmPt{160, 120}, TmPt{300, 220}, TmPt{57, 190}}) { TmPt r = rawOf(s), m = c.map(r.x, r.y); CHECK(fabsf(m.x - s.x) < 0.5f && fabsf(m.y - s.y) < 0.5f); }
  // plain controller (no swap), x mirrored
  auto rawOf2 = [](TmPt s) { return TmPt{320 - s.x, s.y}; };
  for (int i = 0; i < 4; i++) raw[i] = rawOf2(at[i]);
  c = tmFit(raw, at); CHECK(c.ok); CHECK(!c.swap);
  { TmPt r = rawOf2({100, 100}), m = c.map(r.x, r.y); CHECK(fabsf(m.x - 100) < 0.5f && fabsf(m.y - 100) < 0.5f); }
  // four touches at one place: refused
  for (int i = 0; i < 4; i++) raw[i] = {50, 50}; CHECK(!tmFit(raw, at).ok);
  CHECK(tmInSquare({10, 10}, {10, 10}, 10)); CHECK(tmInSquare({15, 5}, {10, 10}, 10)); CHECK(!tmInSquare({15.1f, 10}, {10, 10}, 10));
  CHECK(tmPick({11, 10}, {10, 10}, {22, 10}) == TM_RIGHT); CHECK(tmPick({20, 10}, {10, 10}, {22, 10}) == TM_WRONG);
  CHECK(tmPick({10, 40}, {10, 10}, {22, 10}) == TM_NEITHER);
  std::vector<float> v = {5, 1, 3, 2, 4, 6, 7, 8, 9, 10};
  CHECK(tmPercentile(v, 0.9f) == 9); CHECK(tmPercentile(v, 0.5f) == 5); CHECK(tmPercentile({}, 0.5f) == 0); CHECK(fabsf(tmMean(v) - 5.5f) < 1e-4f);
  TmRand a, b; for (int i = 0; i < 5; i++) CHECK(a.next() == b.next()); for (int i = 0; i < 50; i++) { int r = a.range(3, 7); CHECK(r >= 3 && r <= 7); }
  printf(bad ? "FAILED\n" : "ok\n"); return bad != 0;
}
