// Heading-up map: the direction I am moving is at the top of the screen. The direction comes from the GPS (course over ground), which only
// means something while moving: below a walking pace it is noise, so the last direction is held (like a car navigator at a red light).
// Until a direction is known the map stays north-up. Plain C++, tested in test/host/test_headingup.cpp.
#pragma once
#include <math.h>

static const double HU_MIN_KMH = 4.0;      // slower than this the course is not believed
static const double HU_STEP_DEG = 5.0;     // smaller changes of direction do not turn the map (it would redraw all the time)
static const int HU_MOVING_FIXES = 2;      // this many readings in a row above the minimum speed first (one jump on a still pager can show speed)

struct HeadingUp {
  bool have = false;                       // a direction has been seen since start-up
  double deg = 0;                          // the direction at the top of the screen, 0..360, clockwise from north
  int moving = 0;                          // readings in a row at or above HU_MIN_KMH
};

inline double huWrap(double d) { d = fmod(d, 360.0); return d < 0 ? d + 360.0 : d; }
inline double huDiff(double a, double b) { double d = fabs(huWrap(a) - huWrap(b)); return d > 180.0 ? 360.0 - d : d; }

// One velocity reading from the GPS. course < 0 = the receiver gave none. Returns true when the direction at the top has changed.
inline bool headingUpFeed(HeadingUp &h, double speedKmh, double course) {
  if (speedKmh < HU_MIN_KMH || course < 0 || course > 360) { h.moving = 0; return false; }
  if (h.moving < HU_MOVING_FIXES) h.moving++;
  if (h.moving < HU_MOVING_FIXES) return false;
  if (h.have && huDiff(course, h.deg) < HU_STEP_DEG) return false;
  h.have = true; h.deg = huWrap(course); return true;
}

// Where a point of the north-up map goes when `deg` is turned to the top, around (cx, cy). Screen coordinates (y downwards). This is the same
// turn the map picture gets from pushRotateZoom with angle -deg, so markers stay on their places.
inline void headingUpRotate(double deg, double cx, double cy, double &x, double &y) {
  double a = -deg * 3.14159265358979323846 / 180.0, dx = x - cx, dy = y - cy;
  x = cx + dx * cos(a) - dy * sin(a);
  y = cy + dx * sin(a) + dy * cos(a);
}
