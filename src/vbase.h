// The public base map: vector tiles in the Protomaps "basemap" layout (https://docs.protomaps.com/basemaps/layers), made from OpenStreetMap,
// for places where the card has no roads file of the other kind (src/vrender.h). This file says what each of its roads, waters and points is
// in the drawing rules' own terms, and fills its water areas. It has no contours and no terrain. Plain C++, tested in test/host/test_vbase.cpp.
#pragma once
#include <math.h>
#include <string.h>
#include <vector>
#include <algorithm>
#include "vtiles.h"

namespace vt {

// What a road in the base map is drawn as.
enum BaseWay : uint8_t {
  BW_NONE,        // not drawn: railways, ferries, sidewalks, crossings, platforms, indoor corridors, runways
  BW_PRIMARY,     // motorways, trunk and primary roads
  BW_SECONDARY,   // secondary and tertiary roads
  BW_LOCAL,       // residential, unclassified, living and pedestrian streets
  BW_SERVICE,     // service roads: unnamed ones are mostly driveways (hidden below zoom 17)
  BW_DRIVEWAY,    // driveways, parking aisles, alleys: hidden below zoom 17 even with a name
  BW_TRACK,       // unpaved tracks
  BW_TRAIL,       // paths, bridleways, cycleways: drawn as trails
  BW_FOOTWAY      // footways and steps: trails; unnamed ones are mostly city paving (hidden below zoom 17 when `filter` is on)
};
inline BaseWay baseWay(const Slice &kind, const Slice &detail) {
  auto d = [&](const char *s) { return detail.is(s); };
  if (kind.is("highway")) return BW_PRIMARY;
  if (kind.is("major_road")) return (d("trunk") || d("trunk_link") || d("primary") || d("primary_link")) ? BW_PRIMARY : BW_SECONDARY;
  if (kind.is("minor_road")) {
    if (d("service")) return BW_SERVICE;
    if (d("driveway") || d("parking_aisle") || d("alley")) return BW_DRIVEWAY;
    return BW_LOCAL;
  }
  if (kind.is("path")) {
    if (d("sidewalk") || d("crossing") || d("corridor") || d("pier") || d("platform")) return BW_NONE;
    if (d("driveway") || d("alley")) return BW_DRIVEWAY;
    if (d("pedestrian")) return BW_LOCAL;
    if (d("track")) return BW_TRACK;
    if (d("footway") || d("steps")) return BW_FOOTWAY;
    return BW_TRAIL;
  }
  if (kind.is("other")) {
    if (d("living_street")) return BW_LOCAL;
    if (d("alley") || d("driveway")) return BW_DRIVEWAY;
    if (d("track")) return BW_TRACK;
    return BW_NONE;                                                          // platforms, bus ways, via ferratas and the like
  }
  return BW_NONE;                                                            // rail, ferry, aeroway, pier
}

// The name to show. The pager's font is plain ASCII with accented Latin letters stripped of their accents, so a name in another script (Greek,
// Cyrillic, Arabic, ...) is replaced by the map's English name where there is one, and otherwise left out.
inline bool fontCanShow(const Slice &s) {
  for (size_t i = 0; i < s.n; i++) {
    uint8_t c = s.p[i];
    if (c < 0x80) continue;
    if (c == 0xC3 && i + 1 < s.n) { i++; continue; }                         // U+00C0 .. U+00FF: accented Latin letters
    if (c == 0xE2) { i += 2; continue; }                                     // curly quotes and dashes
    return false;
  }
  return s.n > 0;
}
inline Slice baseName(const Slice &name, const Slice &english) { return fontCanShow(name) ? name : fontCanShow(english) ? english : Slice(); }

// The lettered circle's kind (vlabels.h) for a point of the base map, or nullptr: not shown. "peak" is answered as itself.
inline const char *basePoiKind(const Slice &k) {
  static const char *const M[][2] = {{"peak", "peak"}, {"camp_site", "campground"}, {"campground", "campground"}, {"trailhead", "trailhead"},
    {"viewpoint", "viewpoint"}, {"spring", "spring"}, {"drinking_water", "water"}, {"attraction", "attraction"}, {"memorial", "monument"},
    {"monument", "monument"}, {"museum", "museum"}, {"ranger_station", "ranger"}, {"information", "info"}, {"toilets", "restroom"},
    {"restroom", "restroom"}, {"parking", "parking"}, {"beach", "beach"}, {"slipway", "boat_launch"}, {"shelter", "shelter"}};
  for (auto &m : M) if (k.is(m[0])) return m[1];
  return nullptr;
}

// Cuts an unpacked base map tile down to the layers the pager uses, in place, and gives back the rest of the memory. Land use and buildings
// are often most of a tile (96 % of it in one view of the French Alps) and are never drawn. "earth" is small and is kept so that a tile with
// nothing else on it still counts as a tile.
inline bool baseLayerUsed(const Slice &name) { return name.is("roads") || name.is("water") || name.is("places") || name.is("pois") || name.is("earth"); }
inline void keepBaseLayers(std::vector<uint8_t> &tile) {
  uint8_t *data = tile.data(); const uint8_t *p = data, *end = data + tile.size(); size_t out = 0; Field f;
  const uint8_t *start = p;
  while (nextField(p, end, f)) {
    bool keep = false;
    if (f.number == 3 && f.wire == 2) { const uint8_t *q = f.bytes.p, *qe = q + f.bytes.n; Field g; while (nextField(q, qe, g)) if (g.number == 1) { keep = baseLayerUsed(g.bytes); break; } }
    size_t n = (size_t)(p - start);
    if (keep) { memmove(data + out, start, n); out += n; }
    start = p;
  }
  std::vector<uint8_t>(data, data + out).swap(tile);
}

// Water: areas (lakes, sea, wide rivers) are filled, lines (rivers, canals, streams) are drawn.
inline bool baseAreaShown(const Slice &kind, int zoom) { return zoom >= 17 || !(kind.is("swimming_pool") || kind.is("fountain")); }
// The width of a water line at this zoom, 0 = not drawn.
inline int baseStreamWidth(const Slice &kind, int zoom) {
  if (kind.is("river")) return 3;
  if (kind.is("canal")) return zoom < 12 ? 0 : 2;
  if (kind.is("stream")) return zoom < 15 ? 0 : 1;
  return (zoom >= 16 && (kind.is("drain") || kind.is("ditch"))) ? 1 : 0;
}

// Fills one area (all its rings together, even-odd, so islands stay land) with level runs: span(xFirst, xLast, y). Only inside the
// rectangle x0..x1-1, y0..y1-1. `xy` holds x, y pairs; `ends` the number of points up to the end of each ring.
template <class Span> inline void fillRings(const std::vector<float> &xy, const std::vector<int> &ends, int x0, int y0, int x1, int y1, Span span) {
  if (ends.empty() || xy.size() < 6) return;
  float lo = 1e9f, hi = -1e9f; for (size_t i = 1; i < xy.size(); i += 2) { lo = std::min(lo, xy[i]); hi = std::max(hi, xy[i]); }
  int first = std::max(y0, (int)ceilf(lo - 0.5f)), last = std::min(y1 - 1, (int)floorf(hi - 0.5f));
  if (first > last) return;
  struct Edge { float yLo, yHi, x, slope; };
  static std::vector<Edge> edges; static std::vector<float> cut; edges.clear();
  int from = 0;
  for (int end : ends) {
    for (int i = from, j = end - 1; i < end; j = i++) {
      float ax = xy[2 * j], ay = xy[2 * j + 1], bx = xy[2 * i], by = xy[2 * i + 1];
      if (ay == by) continue;
      if (ay > by) { std::swap(ax, bx); std::swap(ay, by); }
      if (by <= first + 0.5f || ay > last + 0.5f) continue;                  // no row in sight crosses it
      edges.push_back({ay, by, ax, (bx - ax) / (by - ay)});
    }
    from = end;
  }
  for (int y = first; y <= last; y++) {
    float yc = y + 0.5f; cut.clear();
    for (const Edge &e : edges) if (yc >= e.yLo && yc < e.yHi) cut.push_back(e.x + e.slope * (yc - e.yLo));
    std::sort(cut.begin(), cut.end());
    for (size_t i = 0; i + 1 < cut.size(); i += 2) {
      int a = std::max(x0, (int)ceilf(cut[i] - 0.5f)), b = std::min(x1 - 1, (int)floorf(cut[i + 1] - 0.5f));
      if (a <= b) span(a, b, y);
    }
  }
}
}  // namespace vt
