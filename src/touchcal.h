// The touch screen set-up: nine crosses to touch, then a check of how well they were touched. The flow only: what is on the screen and the touch
// hardware belong to the application (app.cpp). Plain C++, tested in test/host/test_touchcal.cpp.
#pragma once
#include "touchmath.h"

struct TouchCalWizard {
  enum State { OFF, INTRO, POINTS, RESULT, NOTFOUND };
  static const int N = 9, WORST_OK = 12, WORST_FAIR = 20, RETRIES = 2;
  State st = OFF; bool first = false;              // first: the very first start, with no way out of it
  TmPt at[N] = {{20, 20}, {160, 20}, {300, 20}, {20, 110}, {160, 110}, {300, 110}, {20, 200}, {160, 200}, {300, 200}};      // 20 px in at the top and sides; the bottom row is higher because the touch sensor ends at y = 221 (the screen at 240)
  TmPt raw[N]; int idx = 0, retries = 0;           // the cross being asked for
  bool again = false;                              // asking again for one cross that landed far off
  TmCal cal; float resid[N] = {0}; float typical = 0, worst = 0; bool good = false; bool saved = false;

  void begin(bool firstStart) { st = INTRO; first = firstStart; idx = 0; retries = 0; again = false; saved = false; cal = TmCal(); }
  void notFound() { st = NOTFOUND; }
  bool canSkip() const { return !first && (st == INTRO); }
  // Start, or Done, or the notice read: the Enter key, the trackball or a touch on the button. Returns true when the wizard is over.
  bool enter() {
    if (st == INTRO) { st = POINTS; idx = 0; return false; }
    if (st == RESULT) { saved = true; st = OFF; return true; }
    if (st == NOTFOUND) { st = OFF; return true; }
    return false;
  }
  bool notNow() { if (canSkip()) { st = OFF; return true; } return false; }
  void redo() { if (st == RESULT) { st = POINTS; idx = 0; retries = 0; again = false; } }
  // A touch ended: the mean of where the controller put it (its own units, before any calibration). A touch nowhere near the cross is ignored.
  // `rough` maps the controller's units to the screen well enough to tell that (the factory values, until a calibration exists).
  void touched(TmPt rawMean, const TmCal &rough) {
    if (st != POINTS) return;
    TmPt s = rough.map(rawMean.x, rawMean.y);
    if (tmDist(s, at[idx]) > 70) return;
    raw[idx] = rawMean;
    if (again) { again = false; fitAll(); return; }
    if (++idx < N) return;
    fitAll();
  }
  int worstIndex() const { int w = 0; for (int i = 1; i < N; i++) if (resid[i] > resid[w]) w = i; return w; }
 private:
  void fitAll() {
    cal = tmFitMany(raw, at, N, resid);
    if (!cal.ok) { idx = 0; retries = 0; return; }                         // nine touches in one place: all again
    std::vector<float> r(resid, resid + N); typical = tmPercentile(r, 0.5f); worst = *std::max_element(r.begin(), r.end());
    if (worst > WORST_FAIR) {
      if (retries < RETRIES) { retries++; idx = worstIndex(); again = true; return; }       // ask again for the cross that went worst
      idx = 0; retries = 0; return;                                         // still bad: start all over
    }
    good = worst <= WORST_OK && typical <= 4; st = RESULT;
  }
};
