// Which vector map file belongs to a place, for the card layout /LoRa_Tracker/Vector/ (roads/, trails/, land/, terrain/).
// Plain C++, tested in test/host/test_vfiles.cpp.
#pragma once
#include <math.h>
#include <stdio.h>
#include <stdint.h>

namespace vt {
// The name of the 2 x 2 degree grid square a place is in, as terrain-pipeline names them: "n36w122" covers latitude 36..38 and longitude
// -122..-120 (the figures are the square's south and west edges). Roads and agency-trail files carry these names. A file's own coverage is
// not used for them: neighbours overlap by 0.4 degrees, so more than one would claim a place.
inline void gridCell(double lat, double lon, char *out, size_t n) {
  int s = (int)floor(lat / 2.0) * 2, w = (int)floor(lon / 2.0) * 2;
  snprintf(out, n, "%c%02d%c%03d", s < 0 ? 's' : 'n', s < 0 ? -s : s, w < 0 ? 'w' : 'e', w < 0 ? -w : w);
}
// The middle of a tile.
inline void tileCentre(int z, int x, int y, double &lat, double &lon) {
  double n = (double)(1UL << z);
  lon = (x + 0.5) / n * 360.0 - 180.0;
  lat = atan(sinh(3.14159265358979323846 * (1.0 - 2.0 * (y + 0.5) / n))) * 180.0 / 3.14159265358979323846;
}
// What a PMTiles file says it covers (land and terrain files are picked by this).
struct Bounds {
  double w = 0, s = 0, e = 0, n = 0;
  bool contains(double lat, double lon) const { return lat >= s && lat <= n && lon >= w && lon <= e; }
  // Does any part of a tile lie inside? (A tile on the edge of a park holds terrain although its middle may be outside.)
  bool overlapsTile(int z, int x, int y) const {
    double k = (double)(1UL << z);
    double west = x / k * 360.0 - 180.0, east = (x + 1) / k * 360.0 - 180.0;
    double north = atan(sinh(3.14159265358979323846 * (1.0 - 2.0 * y / k))) * 180.0 / 3.14159265358979323846;
    double south = atan(sinh(3.14159265358979323846 * (1.0 - 2.0 * (y + 1) / k))) * 180.0 / 3.14159265358979323846;
    return west < e && east > w && south < n && north > s;
  }
};
// From the 127 byte PMTiles header: minimum longitude and latitude at bytes 102 and 106, maximum at 110 and 114, in degrees x 10 000 000.
inline Bounds headerBounds(const uint8_t *h) {
  auto i32 = [&](int at) { return (int32_t)((uint32_t)h[at] | ((uint32_t)h[at + 1] << 8) | ((uint32_t)h[at + 2] << 16) | ((uint32_t)h[at + 3] << 24)) / 1e7; };
  Bounds b; b.w = i32(102); b.s = i32(106); b.e = i32(110); b.n = i32(114); return b;
}
}  // namespace vt
