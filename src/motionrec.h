// A record of how the pager was moving beside what the GPS said, one line every 5 s while the screen is on: for working out how to tell "truly
// still" (desk) from "stopped in a car" and "driving smoothly". Kept in RAM only (an hour), printed over USB (I). No positions.
#pragma once
#include <math.h>
#include <stdint.h>

static const int MREC_N = 720;
static const uint32_t MREC_MS = 5000;
// shake: root mean square of the acceleration without gravity, and peak: its largest, both in the sensor's own units; turn: degrees turned
struct MotionRec { uint32_t utc; uint16_t shake, peak, samples; int16_t turn; uint8_t steps, kmh, strong, flags; };   // flags: 1 position used, 2 driving, 4 gyro ready

struct MotionStats {                         // collects acceleration readings between two records
  double sq = 0, most = 0; uint32_t n = 0;
  void sample(double x, double y, double z) { double m = x * x + y * y + z * z; sq += m; if (m > most) most = m; n++; }
  void take(uint16_t &shake, uint16_t &peak, uint16_t &samples) {
    double r = n ? sqrt(sq / n) : 0, p = sqrt(most);
    shake = (uint16_t)(r > 65535 ? 65535 : lround(r)); peak = (uint16_t)(p > 65535 ? 65535 : lround(p)); samples = (uint16_t)(n > 65535 ? 65535 : n);
    sq = most = 0; n = 0;
  }
};
struct MotionLog {
  MotionRec r[MREC_N]; uint32_t count = 0;
  void add(const MotionRec &m) { r[count++ % MREC_N] = m; }
  uint32_t first() const { return count > MREC_N ? count - MREC_N : 0; }
  const MotionRec &at(uint32_t i) const { return r[i % MREC_N]; }
};
