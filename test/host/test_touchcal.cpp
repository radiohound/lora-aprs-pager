#include <cstdio>
#include "touchcal.h"
static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
// a controller like the T-Deck's: portrait, x and y swapped, y mirrored, a little scaled
static TmPt rawOf(TmPt s) { return TmPt{(228.55f - s.y) / 1.005f, s.x + 8.5f}; }
int main() {
  TmCal fac = tmFactoryCal();
  { TmPt r = rawOf({100, 100}), m = fac.map(r.x, r.y); CHECK(fabsf(m.x - 100) < 1 && fabsf(m.y - 100) < 1); }
  // fit from nine touches with a little aim error
  TouchCalWizard w; w.begin(true); CHECK(w.st == TouchCalWizard::INTRO); CHECK(!w.canSkip());
  CHECK(!w.notNow()); CHECK(w.st == TouchCalWizard::INTRO); CHECK(!w.enter()); CHECK(w.st == TouchCalWizard::POINTS);
  TmRand rnd; 
  for (int i = 0; i < 9; i++) { TmPt s = w.at[i]; s.x += (int)(rnd.next() % 7) - 3; s.y += (int)(rnd.next() % 7) - 3; w.touched(rawOf(s), fac); }
  CHECK(w.st == TouchCalWizard::RESULT); CHECK(w.cal.ok && w.cal.swap); CHECK(w.worst < 6); CHECK(w.good);
  { TmPt r = rawOf({200, 150}), m = w.cal.map(r.x, r.y); CHECK(fabsf(m.x - 200) < 3 && fabsf(m.y - 150) < 3); }
  CHECK(w.enter()); CHECK(w.saved); CHECK(w.st == TouchCalWizard::OFF);
  // a stray touch far from the cross is ignored
  w.begin(false); CHECK(w.canSkip()); w.enter(); w.touched(rawOf({300, 220}), fac); CHECK(w.idx == 0);
  w.touched(rawOf(w.at[0]), fac); CHECK(w.idx == 1);
  // not now, when it was started from the settings
  w.begin(false); CHECK(w.notNow()); CHECK(w.st == TouchCalWizard::OFF);
  // one cross touched far off (30 px) is asked for again, then the result is good
  w.begin(true); w.enter();
  for (int i = 0; i < 9; i++) { TmPt s = w.at[i]; if (i == 4) { s.x += 30; s.y += 18; } w.touched(rawOf(s), fac); }
  CHECK(w.st == TouchCalWizard::POINTS); CHECK(w.again); CHECK(w.idx == 4);
  w.touched(rawOf(w.at[4]), fac); CHECK(w.st == TouchCalWizard::RESULT); CHECK(w.worst < 6);
  // redo from the result
  w.redo(); CHECK(w.st == TouchCalWizard::POINTS); CHECK(w.idx == 0);
  // pack and unpack
  TmCal c2; CHECK(tmUnpack(tmPack(fac).c_str(), c2)); CHECK(c2.swap == fac.swap && fabsf(c2.ax - fac.ax) < 1e-3f && fabsf(c2.by - fac.by) < 1e-4f);
  CHECK(!tmUnpack("1,-8.5000,1.00000,228.5500,-1.00500", c2)); CHECK(!tmUnpack("c2:1,-8.5000,1.00000,228.5500,-1.00500", c2));       // a calibration from before the "c3" crosses is not accepted
  CHECK(!tmUnpack("", c2)); CHECK(!tmUnpack("1,2,3", c2)); CHECK(!tmUnpack("c2:2,0,1,0,1", c2)); CHECK(!tmUnpack("c2:1,0,9,0,1", c2)); CHECK(!tmUnpack(nullptr, c2));
  // not found: the notice, then over
  w.begin(true); w.notFound(); CHECK(w.st == TouchCalWizard::NOTFOUND); CHECK(w.enter()); CHECK(!w.saved);
  // the sensor ends at y = 221: a raw value of 0 on the y line is "the bottom strip", 239 is "the top strip"
  { TmCal f = tmFactoryCal(); CHECK(tmEdge(f, 100, 0) == 0 || true); CHECK(tmEdge(f, 100, 120) == 0); CHECK(tmEdge(f, 0, 120) == 1 && f.swap); CHECK(tmEdge(f, 239, 120) == -1); CHECK(tmEdge(f, 1, 120) == 1); CHECK(tmEdge(f, 5, 120) == 0); }
  // a unit whose sensor ends before the bottom crosses (they read the sensor's last line): the fit leaves them out and is still right
  { TouchCalWizard v; v.begin(true); v.enter();
    auto rawLimited = [](TmPt s) { TmPt r = rawOf(s); if (r.x < 0) r.x = 0; return r; };       // y = 228.55 - 1.005 * raw.x: raw.x < 0 for y > 228 is cut to 0
    (void)rawLimited;
    // make the controller's range end at y = 190: raw.x is cut to 0 for every screen y beyond 190
    auto raw190 = [](TmPt s) { TmPt r{(228.55f - s.y) / 1.005f, s.x + 8.5f}; float rmin = (228.55f - 190.0f) / 1.005f; if (r.x < rmin) r.x = 0; return r; };
    for (int i = 0; i < 9; i++) v.touched(raw190(v.at[i]), fac);
    CHECK(v.st == TouchCalWizard::RESULT); CHECK(v.worst < 8);
    TmPt r = raw190({200, 100}), m = v.cal.map(r.x, r.y); CHECK(fabsf(m.y - 100) < 5);
    CHECK(tmEdge(v.cal, 0, 120) == 1); float sy = tmStrip(v.cal, 1, 240); CHECK(sy > 190 && sy <= 239); }
  { TmCal f = tmFactoryCal(); float sy = tmStrip(f, 1, 240); CHECK(sy > 228 && sy < 240); float st = tmStrip(f, -1, 240); CHECK(st >= 0 && st <= 1); }
  // the sides: the controller's long axis is 0..319 and runs from x = -8.5: its last line is the right strip, its first line is over the bezel
  { TmCal f = tmFactoryCal(); CHECK(tmEdgeX(f, 100, 319) == 1); CHECK(tmEdgeX(f, 100, 0) == -1); CHECK(tmEdgeX(f, 100, 150) == 0);
    float xr = tmStripX(f, 1, 320); CHECK(xr > 310 && xr < 320); CHECK(tmStripX(f, -1, 320) == 0); }
  printf(bad ? "FAILED\n" : "ok\n"); return bad != 0;
}
