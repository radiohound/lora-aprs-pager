#include <cstdio>
#include "touchgesture.h"
static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
int main() {
  TgPt z{0, 0};
  { // a tap: a few reports close together, then the finger lifts (reported as nobody)
    TgState g; uint32_t t = 0;
    CHECK(g.feed(t += 10, 1, {100, 100}, z).kind == TG_NONE);
    CHECK(g.feed(t += 10, 1, {102, 101}, z).kind == TG_NONE);
    TgEvent e = g.feed(t += 10, 0, z, z); CHECK(e.kind == TG_TAP); CHECK(fabsf(e.at.x - 101) < 0.01f && fabsf(e.at.y - 100.5f) < 0.01f);
    CHECK(g.feed(t += 10, 0, z, z).kind == TG_NONE);
  }
  { // a tap that ends by the reports stopping
    TgState g; g.feed(0, 1, {50, 60}, z); g.feed(10, -1, z, z);
    CHECK(g.feed(50, -1, z, z).kind == TG_NONE); CHECK(g.feed(120, -1, z, z).kind == TG_TAP);
  }
  { // a drag: no tap, pan events carry where it moved from and to; the first one covers the whole way from the start
    TgState g; uint32_t t = 0; g.feed(t += 10, 1, {100, 100}, z);
    CHECK(g.feed(t += 10, 1, {106, 100}, z).kind == TG_NONE);               // inside the slop
    TgEvent e = g.feed(t += 10, 1, {120, 100}, z); CHECK(e.kind == TG_PAN); CHECK(e.from.x == 100 && e.to.x == 120); CHECK(e.at.x == 100);
    e = g.feed(t += 10, 1, {130, 95}, z); CHECK(e.kind == TG_PAN); CHECK(e.from.x == 120 && e.to.x == 130 && e.to.y == 95);
    CHECK(g.feed(t += 10, 0, z, z).kind == TG_NONE);                       // lifting after a drag is not a tap
  }
  { // a pinch: fingers 40 apart. Apart by 1.25 times = one level in; together by the same = one level out; no pan and no tap afterwards
    TgState g; uint32_t t = 0; const float K = TgState::PINCH_STEP;
    auto pair = [&](float d) { return g.feed(t += 10, 2, {100, 100}, {100 + d, 100}); };
    g.feed(t += 10, 1, {100, 100}, z);
    CHECK(pair(40).kind == TG_NONE);                                         // 40 is the start
    CHECK(pair(40 * K - 2).kind == TG_NONE);                                 // not yet
    TgEvent e = pair(40 * K + 0.5f); CHECK(e.kind == TG_ZOOM && e.steps == 1);
    CHECK(pair(40 * K * K - 1).kind == TG_NONE);                             // measured from the new distance
    e = pair(40 * K * K + 0.5f); CHECK(e.kind == TG_ZOOM && e.steps == 1);
    e = pair(40); CHECK(e.kind == TG_ZOOM && e.steps == -2);                 // a big move back: two levels at once
    TgState h; t = 0; h.feed(t += 10, 2, {100, 100}, {200, 100});
    e = h.feed(t += 10, 2, {100, 100}, {100 + 100 / K + 1, 100}); CHECK(e.kind == TG_NONE);
    e = h.feed(t += 10, 2, {100, 100}, {100 + 100 / K - 0.5f, 100}); CHECK(e.kind == TG_ZOOM && e.steps == -1);
    CHECK(h.feed(t += 10, 1, {135, 100}, z).kind == TG_NONE);               // one finger left after the pinch: no pan
    CHECK(h.feed(t += 10, 1, {200, 100}, z).kind == TG_NONE);
    CHECK(h.feed(t += 10, 0, z, z).kind == TG_NONE);                        // and no tap
    CHECK(h.feed(t += 10, 1, {50, 50}, z).kind == TG_NONE); CHECK(h.feed(t += 10, 0, z, z).kind == TG_TAP);  // a new touch works again
  }
  { // a very big spread gives at most three levels at once
    TgState g; g.feed(10, 2, {100, 100}, {110, 100}); TgEvent e = g.feed(20, 2, {100, 100}, {400, 100}); CHECK(e.kind == TG_ZOOM && e.steps == 3);
  }
  printf(bad ? "FAILED\n" : "ok\n"); return bad != 0;
}
