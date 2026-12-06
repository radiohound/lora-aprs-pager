// Touch screen arithmetic, apart from the hardware: the calibration (used by the application and by src/tdeck_touchtest) and the numbers of the
// hit-counting test. Plain C++, tested in test/host/test_touchmath.cpp.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <algorithm>
#include <vector>
#include <stdio.h>
#include <string>
#include <string.h>

struct TmPt { float x, y; };

// Raw touch-controller coordinates -> screen pixels. The controller's axes may be swapped, mirrored or scaled differently from the screen, so
// they are worked out from four touches at known places (top left, top right, bottom right, bottom left of the screen).
struct TmCal {
  bool swap = false, ok = false; float ax = 0, bx = 1, ay = 0, by = 1;
  TmPt map(float rx, float ry) const { float a = swap ? ry : rx, b = swap ? rx : ry; return {ax + bx * a, ay + by * b}; }
};
// raw[0..3]: where the controller said the four touches were, in the order TL, TR, BR, BL; at[0..3]: where they really were on the screen.
inline TmCal tmFit(const TmPt raw[4], const TmPt at[4]) {
  TmCal c;
  float dxr = (raw[1].x - raw[0].x + raw[2].x - raw[3].x) / 2, dyr = (raw[1].y - raw[0].y + raw[2].y - raw[3].y) / 2;     // along the screen's top edge
  c.swap = fabsf(dyr) > fabsf(dxr);
  auto A = [&](int i) { return c.swap ? raw[i].y : raw[i].x; };      // the raw axis that follows the screen's x
  auto B = [&](int i) { return c.swap ? raw[i].x : raw[i].y; };
  float aL = (A(0) + A(3)) / 2, aR = (A(1) + A(2)) / 2, bT = (B(0) + B(1)) / 2, bB = (B(2) + B(3)) / 2;
  float sxL = (at[0].x + at[3].x) / 2, sxR = (at[1].x + at[2].x) / 2, syT = (at[0].y + at[1].y) / 2, syB = (at[2].y + at[3].y) / 2;
  if (fabsf(aR - aL) < 1e-3f || fabsf(bB - bT) < 1e-3f) return c;      // the four touches were not four different places
  c.bx = (sxR - sxL) / (aR - aL); c.ax = sxL - c.bx * aL;
  c.by = (syB - syT) / (bB - bT); c.ay = syT - c.by * bT;
  c.ok = true; return c;
}

inline bool tmInSquare(TmPt p, TmPt centre, float size) { return fabsf(p.x - centre.x) <= size / 2 && fabsf(p.y - centre.y) <= size / 2; }
inline float tmDist(TmPt a, TmPt b) { return hypotf(a.x - b.x, a.y - b.y); }

// Two neighbouring marks, the one wanted and the other: which did the touch fall nearest to?
enum TmPick { TM_RIGHT, TM_WRONG, TM_NEITHER };      // NEITHER: farther than the spacing from both
inline TmPick tmPick(TmPt p, TmPt wanted, TmPt other) {
  float dw = tmDist(p, wanted), dO = tmDist(p, other), spacing = tmDist(wanted, other);
  if (std::min(dw, dO) > spacing) return TM_NEITHER;
  return dw <= dO ? TM_RIGHT : TM_WRONG;
}

// The value below which a fraction q (0..1) of the numbers fall (nearest rank).
inline float tmPercentile(std::vector<float> v, float q) {
  if (v.empty()) return 0;
  std::sort(v.begin(), v.end()); size_t i = (size_t)ceilf(q * v.size()); if (i) i--; return v[std::min(i, v.size() - 1)];
}
inline float tmMean(const std::vector<float> &v) { if (v.empty()) return 0; float s = 0; for (float x : v) s += x; return s / v.size(); }

// The same layout on every run: a small fixed random-number generator, so results can be compared.
struct TmRand { uint32_t s = 12345; uint32_t next() { s = s * 1664525u + 1013904223u; return s >> 8; } int range(int lo, int hi) { return lo + (int)(next() % (uint32_t)(hi - lo + 1)); } };

// ---- Calibration from nine touches (corners, edge middles, centre): a straight-line fit for each axis over all of them (least squares), so that
// the aim of the finger averages out. resid[i] is how far touch i lands from its cross after the fit. For nine points the corners are 0, 2, 8, 6
// (top left, top right, bottom right, bottom left); for four points they are 0, 1, 2, 3.
inline TmCal tmFitMany(const TmPt *raw, const TmPt *at, int n, float *resid) {
  TmCal c; if (n < 4) return c;
  const int tl = 0, tr = n == 9 ? 2 : 1, br = n == 9 ? 8 : 2, bl = n == 9 ? 6 : 3;
  float dxr = (raw[tr].x - raw[tl].x + raw[br].x - raw[bl].x) / 2, dyr = (raw[tr].y - raw[tl].y + raw[br].y - raw[bl].y) / 2;
  c.swap = fabsf(dyr) > fabsf(dxr);
  // A touch at the very end of the sensor's range (its first or last line) may have been farther out than it reads: such a point is left out of the
  // fit of that axis, which is how a unit whose sensor ends before a cross still gets a good calibration from the others.
  // The controller is portrait: its x runs 0..239 and its y 0..319.
  auto atEnd = [&](float r, float top) { return r <= 1.5f || r >= top - 1.5f; };
  auto fit = [&](bool xAxis, float &a, float &b) -> bool {      // the screen's x follows one raw axis, its y the other
    double sr = 0, ss = 0, srr = 0, srs = 0; int m = 0;
    for (int i = 0; i < n; i++) {
      double r = xAxis ? (c.swap ? raw[i].y : raw[i].x) : (c.swap ? raw[i].x : raw[i].y), s = xAxis ? at[i].x : at[i].y;
      const bool rawIsX = xAxis ? !c.swap : c.swap;               // which of the controller's own axes this one is
      if (atEnd((float)r, rawIsX ? 239.0f : 319.0f)) continue;
      sr += r; ss += s; srr += r * r; srs += r * s; m++;
    }
    if (m < 4) return false;
    double den = m * srr - sr * sr; if (fabs(den) < 1e-6) return false;
    b = (float)((m * srs - sr * ss) / den); a = (float)((ss - b * sr) / m); return true;
  };
  if (!fit(true, c.ax, c.bx) || !fit(false, c.ay, c.by)) return c;
  c.ok = true;
  if (resid) for (int i = 0; i < n; i++) {
    TmPt m = c.map(raw[i].x, raw[i].y);
    const float rb = c.swap ? raw[i].x : raw[i].y, topB = c.swap ? 239.0f : 319.0f, ra = c.swap ? raw[i].y : raw[i].x, topA = c.swap ? 319.0f : 239.0f;
    const float dx = (ra <= 1.5f || ra >= topA - 1.5f) ? 0.0f : m.x - at[i].x, dy = (rb <= 1.5f || rb >= topB - 1.5f) ? 0.0f : m.y - at[i].y;      // a reading at the sensor's end was left out of the fit, so it is not judged by it
    resid[i] = hypotf(dx, dy);
  }
  return c;
}
// What a T-Deck's controller gave in the hit-counting test: used until a calibration has been made, so that the first buttons can be touched.
// The touch sensor does not cover the whole screen on a T-Deck: its readings stop at the controller's first (or last) line, which is y = 221 on the
// screen (and about -18 above it). A touch at that line may be anywhere in the strip beyond it. tmEdge says so: the raw value on the controller's
// line that follows the screen's y, and the end it is at. Returns +1 for the bottom strip, -1 for the top one, 0 for a touch in the working area.
// tmStrip: where to put such a touch: halfway between where the sensor ends on this unit and the screen's edge (h = the screen's height in pixels).
inline float tmStrip(const TmCal &c, int edge, float h) {
  const float end = c.ay + (edge > 0 == (c.by < 0) ? 0.0f : c.by * 239.0f);     // the screen y at the sensor's end in question
  return edge > 0 ? std::min((end + h) / 2, h - 1) : std::max(end / 2, 0.0f);
}
inline int tmEdge(const TmCal &c, float rx, float ry) {
  const float b = c.swap ? rx : ry, top = (c.swap ? 239.0f : 319.0f) - 1.5f;       // the controller's x runs 0..239, its y 0..319
  if (b <= 1.5f) return c.by < 0 ? 1 : -1;
  if (b >= top) return c.by < 0 ? -1 : 1;
  return 0;
}
// The same for the screen's x: +1 for the right strip, -1 for the left one (which is over the bezel on a T-Deck), 0 in the working area.
inline int tmEdgeX(const TmCal &c, float rx, float ry) {
  const float a = c.swap ? ry : rx, top = (c.swap ? 319.0f : 239.0f) - 1.5f;
  if (a <= 1.5f) return c.bx > 0 ? -1 : 1;
  if (a >= top) return c.bx > 0 ? 1 : -1;
  return 0;
}
inline float tmStripX(const TmCal &c, int edge, float w) {
  const float rawMax = c.swap ? 319.0f : 239.0f;
  const float end = c.ax + (edge > 0 == (c.bx > 0) ? c.bx * rawMax : 0.0f);      // the screen x at the sensor's end in question
  return edge > 0 ? std::min((end + w) / 2, w - 1) : std::max(end / 2, 0.0f);
}
inline TmCal tmFactoryCal() { TmCal c; c.swap = true; c.ok = true; c.ax = -8.5f; c.bx = 1.0f; c.ay = 228.55f; c.by = -1.005f; return c; }
// Kept in flash as text: "c3:swapped,ax,bx,ay,by". The "c3" says which crosses made it: a calibration from other crosses is not accepted (it is made again).
inline std::string tmPack(const TmCal &c) { char b[96]; snprintf(b, sizeof b, "c3:%d,%.4f,%.5f,%.4f,%.5f", c.swap ? 1 : 0, c.ax, c.bx, c.ay, c.by); return b; }
inline bool tmUnpack(const char *s, TmCal &out) {
  int sw; float ax, bx, ay, by; if (!s || strncmp(s, "c3:", 3) != 0 || sscanf(s + 3, "%d,%f,%f,%f,%f", &sw, &ax, &bx, &ay, &by) != 5) return false;
  if ((sw != 0 && sw != 1) || fabsf(bx) < 0.5f || fabsf(bx) > 2.0f || fabsf(by) < 0.5f || fabsf(by) > 2.0f || fabsf(ax) > 2000 || fabsf(ay) > 2000) return false;
  out.swap = sw == 1; out.ax = ax; out.bx = bx; out.ay = ay; out.by = by; out.ok = true; return true;
}
