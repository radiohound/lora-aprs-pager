// Touch gestures, apart from the hardware: a tap, a one-finger drag (pan) and a two-finger pinch (zoom). It is fed what the touch controller
// reports (how many fingers, where the first two are) and says what happened. Coordinates are the controller's own units; the caller turns them
// into screen pixels. Plain C++, tested in test/host/test_touchgesture.cpp.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

struct TgPt { float x, y; };
enum TgKind { TG_NONE = 0, TG_TAP, TG_PAN, TG_ZOOM };
struct TgEvent {
  TgKind kind = TG_NONE;
  TgPt at{0, 0};        // TG_TAP: where the finger was (the mean of its reports). TG_PAN: where the drag began
  TgPt from{0, 0}, to{0, 0};   // TG_PAN: the finger's last place and its place now
  int steps = 0;        // TG_ZOOM: +1 = fingers moved apart (zoom in), -1 = together (zoom out), one zoom level each
};

struct TgState {
  static constexpr uint32_t QUIET_MS = 90;     // no report for this long: the fingers are up
  static constexpr float PINCH_STEP = 1.25f;   // the distance between the fingers has to change by this factor for one zoom level
  float slop = 12;                             // how far (controller units) a finger may move and still count as a tap
  bool down = false, panning = false, pinching = false, multi = false;
  TgPt start{0, 0}, last{0, 0}; float sx = 0, sy = 0; int ns = 0;
  float d0 = 0; uint32_t lastReport = 0;

  static float dist(TgPt a, TgPt b) { return hypotf(a.x - b.x, a.y - b.y); }

  // fingers: how many the controller reports now (0 = it says nobody; -1 = no new report this time). a, b: the first two.
  TgEvent feed(uint32_t now, int fingers, TgPt a, TgPt b) {
    TgEvent e;
    if (fingers < 0) {                                              // nothing new: the touch is over once it has been quiet for a while
      if (down && now - lastReport > QUIET_MS) return lift(e);
      return e;
    }
    if (fingers == 0) return down ? lift(e) : e;
    lastReport = now;
    if (!down) { down = true; panning = pinching = multi = false; start = last = a; sx = sy = 0; ns = 0; d0 = 0; }
    if (fingers >= 2) {
      if (!pinching) { pinching = multi = true; panning = false; d0 = dist(a, b); return e; }
      float d = dist(a, b);
      while (d0 > 1 && abs(e.steps) < 3) {                             // a big move can be more than one level (at most three at once)
        if (d >= d0 * PINCH_STEP) { e.steps++; d0 *= PINCH_STEP; }
        else if (d * PINCH_STEP <= d0) { e.steps--; d0 /= PINCH_STEP; }
        else break;
      }
      if (e.steps) e.kind = TG_ZOOM;
      return e;
    }
    if (multi) return e;                                            // one finger left after a pinch: nothing more until all are up
    sx += a.x; sy += a.y; ns++;
    if (!panning && dist(a, start) > slop) { panning = true; last = start; }
    if (panning) { e.kind = TG_PAN; e.at = start; e.from = last; e.to = a; last = a; }
    return e;
  }
  TgEvent lift(TgEvent e) {
    if (!panning && !multi && ns > 0) { e.kind = TG_TAP; e.at = {sx / ns, sy / ns}; }
    down = panning = pinching = multi = false; ns = 0;
    return e;
  }
};
