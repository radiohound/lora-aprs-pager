// Heading-up map: the direction I am moving is at the top of the screen. The direction comes from the GPS (course over ground), which only
// means something while moving: below a walking pace it is noise, so the last direction is held (like a car navigator at a red light).
// Until a direction is known the map stays north-up. Plain C++, tested in test/host/test_headingup.cpp.
#pragma once
#include <math.h>
#include <stdint.h>

static const double HU_MIN_KMH = 4.0;      // slower than this the course is not believed
static const double HU_STEP_DEG = 5.0;     // smaller changes of direction do not turn the map (it would redraw all the time)
static const int HU_MOVING_FIXES = 2;      // this many readings in a row above the minimum speed first (one jump on a still pager can show speed)
// Waiting at a light, a wandering position (signals off buildings) can look like movement for a few seconds and turn the arrow. So after a
// stop (and at start-up) more is asked. The gyro (gyroturn.h), when it has run since before the stop, knows how far the pager has turned: a
// course that agrees with the direction I had before the stop plus that turn is believed at once. One that disagrees must show real, steady
// travel first (the pager may have been moved, or the held direction may be wrong). Without the gyro: the position has moved well away from
// where I stopped, or the speed is clearly a moving one.
static const int HU_STOP_FIXES = 3;        // this many readings in a row below the minimum speed make a stop (one slow reading does not)
static const double HU_LEAVE_M = 15.0;     // moved this far from where I stopped: believed again
static const double HU_SURE_KMH = 10.0;    // or this fast,
static const int HU_SURE_FIXES = 3;        // for this many readings in a row
static const double HU_AGREE_DEG = 30.0;   // GPS and gyro agree within this
static const double HU_OVER_M = 30.0;      // against the gyro the GPS wins only this far from the stop,
static const int HU_OVER_FIXES = 8;        // after this many moving readings in a row,
static const double HU_OVER_SPREAD = 30.0; // each within this of the one before
struct HuGyro { bool ok; uint32_t run; double deg; };    // ok: readings are arriving; deg: degrees turned within this run

// What happened to the direction, for the log (times, speeds and directions only, no positions).
static const char HU_LOG_STOP = 'S';       // a stop: the direction is held
static const char HU_LOG_FAR = 'D';        // believed again: moved far enough
static const char HU_LOG_FAST = 'F';       // believed again: fast enough
static const char HU_LOG_HELD = 'H';       // after a stop, ignored a direction well away from the one held (once a stop)
static const char HU_LOG_AGREE = 'G';      // after a stop, a new direction believed because the gyro turned the same way
static const char HU_LOG_OVER = 'O';       // believed against the gyro: steady travel
static const char HU_LOG_TURN = 'T';       // the direction is now well away from the one last logged
static const double HU_LOG_DEG = 30.0;     // "well away"
static const int HU_LOG_N = 96;
struct HuLog { uint32_t utc; char what; int16_t kmh, course, held, gyro; };  // held: shown before this; gyro: what it expected; -1 = none

struct HeadingUp {
  bool have = false;                       // a direction has been seen since start-up
  double deg = 0;                          // the direction at the top of the screen, 0..360, clockwise from north
  int moving = 0;                          // readings in a row at or above HU_MIN_KMH
  bool stopped = true;                     // the stricter rules apply
  int slow = 0, sure = 0;                  // readings in a row below HU_MIN_KMH / at or above HU_SURE_KMH
  bool anchored = false; double stopLat = 0, stopLon = 0;     // where I stopped
  bool heldLogged = false, agreeLogged = false; double loggedDeg = -1;
  bool ref = false; double refDeg = 0, refGyro = 0; uint32_t refRun = 0;     // a direction believed while moving, and the gyro then
  bool acceptedNow = false, released = false; double acceptedCourse = 0;     // set by the last headingUpFeed: it believed this course (and the stop just ended)
  int steady = 0; double lastCourse = 0;                                     // moving readings in a row with much the same course
  double expected(const HuGyro &g) const {                                   // the direction the gyro says I have now; -1 = it cannot say
    if (!ref || !g.ok || g.run != refRun) return -1;
    double d = fmod(refDeg + g.deg - refGyro, 360.0); return d < 0 ? d + 360.0 : d;
  }
  HuLog log[HU_LOG_N]; uint32_t logN = 0;
  void note(char what, uint32_t utc, double kmh, double course, const HuGyro &g) {
    double e = expected(g);
    log[logN++ % HU_LOG_N] = {utc, what, (int16_t)lround(kmh), (int16_t)(course < 0 || course > 360 ? -1 : lround(course)),
                              (int16_t)(have ? lround(deg) : -1), (int16_t)(e < 0 ? -1 : lround(e))};
  }
};

inline double huWrap(double d) { d = fmod(d, 360.0); return d < 0 ? d + 360.0 : d; }
inline double huDiff(double a, double b) { double d = fabs(huWrap(a) - huWrap(b)); return d > 180.0 ? 360.0 - d : d; }

// My position as a chevron (an arrow head) pointing `deg` clockwise from the top of the screen, centred on (cx, cy): the tip, the two
// rear corners and the notch between them. `scale` 1 = the filled arrow; a larger one gives its light edge.
struct Chevron { double tipX, tipY, leftX, leftY, rightX, rightY, notchX, notchY; };
inline Chevron huChevron(double deg, double cx, double cy, double scale) {
  static const double P[4][2] = {{0, -9}, {-7, 7}, {7, 7}, {0, 3}};                 // pointing up: tip, left, right, notch
  double a = deg * 3.14159265358979323846 / 180.0, c = cos(a), s = sin(a), out[4][2];
  for (int i = 0; i < 4; i++) { double x = P[i][0] * scale, y = P[i][1] * scale; out[i][0] = cx + x * c - y * s; out[i][1] = cy + x * s + y * c; }
  return {out[0][0], out[0][1], out[1][0], out[1][1], out[2][0], out[2][1], out[3][0], out[3][1]};
}

// One velocity reading from the GPS. course < 0 = the receiver gave none. Returns true when the direction at the top has changed.
inline double huMetres(double lat1, double lon1, double lat2, double lon2) {    // short distances only
  double k = 3.14159265358979323846 / 180.0, y = (lat2 - lat1) * k, x = (lon2 - lon1) * k * cos((lat1 + lat2) * k / 2);
  return sqrt(x * x + y * y) * 6371000.0;
}
inline bool headingUpFeed(HeadingUp &h, double speedKmh, double course, double lat, double lon, uint32_t utc = 0, HuGyro gyro = {false, 0, 0}) {
  h.acceptedNow = h.released = false;
  if (!h.anchored) { h.anchored = true; h.stopLat = lat; h.stopLon = lon; }
  if (speedKmh < HU_MIN_KMH) {
    h.moving = h.sure = h.steady = 0;
    if (h.slow < HU_STOP_FIXES && ++h.slow == HU_STOP_FIXES && !h.stopped) {
      h.stopped = true; h.heldLogged = h.agreeLogged = false; h.stopLat = lat; h.stopLon = lon; h.note(HU_LOG_STOP, utc, speedKmh, course, gyro);
    }
    return false;
  }
  h.slow = 0;
  if (course < 0 || course > 360) { h.moving = h.sure = h.steady = 0; return false; }
  if (h.moving < HU_MOVING_FIXES) h.moving++;
  h.sure = speedKmh >= HU_SURE_KMH ? (h.sure < HU_SURE_FIXES ? h.sure + 1 : h.sure) : 0;
  h.steady = h.steady && huDiff(course, h.lastCourse) <= HU_OVER_SPREAD ? (h.steady < HU_OVER_FIXES ? h.steady + 1 : h.steady) : 1;
  h.lastCourse = course;
  if (h.moving < HU_MOVING_FIXES) return false;
  bool release = false; char why = 0;
  if (h.stopped) {
    double expect = h.expected(gyro), moved = huMetres(h.stopLat, h.stopLon, lat, lon);
    bool far = moved >= HU_LEAVE_M, fast = h.sure >= HU_SURE_FIXES;
    bool agree = expect >= 0 && huDiff(course, expect) <= HU_AGREE_DEG;
    if (expect < 0) { release = far || fast; why = far ? HU_LOG_FAR : HU_LOG_FAST; }
    else if (agree) { release = far || fast; why = far ? HU_LOG_FAR : HU_LOG_FAST; }
    else { release = moved >= HU_OVER_M && h.steady >= HU_OVER_FIXES; why = HU_LOG_OVER; }
    if (!release && !agree) {
      if (!h.heldLogged && (!h.have || huDiff(course, h.deg) >= HU_LOG_DEG)) { h.heldLogged = true; h.note(HU_LOG_HELD, utc, speedKmh, course, gyro); }
      return false;
    }
    if (!release && !h.agreeLogged && huDiff(course, h.deg) >= HU_LOG_DEG) { h.agreeLogged = true; h.note(HU_LOG_AGREE, utc, speedKmh, course, gyro); h.loggedDeg = huWrap(course); }
    if (release) { h.stopped = false; h.note(why, utc, speedKmh, course, gyro); h.loggedDeg = huWrap(course); }
  }
  h.acceptedNow = true; h.acceptedCourse = huWrap(course); h.released = release;
  // only a direction believed while properly moving is kept to compare the gyro with: while stopped it stays the one from before the stop
  if (!h.stopped) { h.ref = gyro.ok; h.refDeg = huWrap(course); h.refGyro = gyro.deg; h.refRun = gyro.run; }
  if (h.have && huDiff(course, h.deg) < HU_STEP_DEG) return false;
  if (!h.stopped && h.loggedDeg >= 0 && huDiff(course, h.loggedDeg) >= HU_LOG_DEG) { h.note(HU_LOG_TURN, utc, speedKmh, course, gyro); h.loggedDeg = huWrap(course); }
  h.have = true; h.deg = huWrap(course); return true;
}

// Where a point of the north-up map goes when `deg` is turned to the top, around (cx, cy). Screen coordinates (y downwards). This is the same
// turn the map picture gets from pushRotateZoom with angle -deg, so markers stay on their places.
inline void headingUpRotate(double deg, double cx, double cy, double &x, double &y) {
  double a = -deg * 3.14159265358979323846 / 180.0, dx = x - cx, dy = y - cy;
  x = cx + dx * cos(a) - dy * sin(a);
  y = cy + dx * sin(a) + dy * cos(a);
}
