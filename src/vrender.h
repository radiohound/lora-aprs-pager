// Drawing vector tiles as a map, turned so that any direction is at the top. Plain C++: it hands screen points to a "painter" (the pager's
// screen buffer, or a Mac preview). Lines only so far: no names, no points of interest, no filled areas, no terrain shading.
// Used by the application at zooms 15 to 17 (src/app/vecmap.h); tested in test/host/test_vrender.cpp.
#pragma once
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "vtiles.h"
#include "vlabels.h"
#include "vbase.h"
#include "vwide.h"

namespace vt {

struct Style { uint32_t rgb; uint8_t width; uint8_t dash; };                // dash: 0 solid, else dash length in pixels

enum Pass { PASS_CONTOUR, PASS_WATER, PASS_STREAM, PASS_ROAD_CASING, PASS_ROAD_FILL, PASS_TRAIL_CASING, PASS_TRAIL, PASS_COUNT };
inline const char *passLayer(int pass) {
  static const char *N[PASS_COUNT] = {"contours", "water", "streams", "roads", "roads", "trails_osm", "trails_osm"};
  return N[pass];
}
inline bool passUsesRoadFile(int pass) { return pass >= PASS_ROAD_CASING; }   // two files: terrain (contours, water, streams) and roads

// ---- What is drawn, and from which zoom. Lower zooms' tiles are already thinned when the maps are built; the zoom 14 tiles hold nearly
// everything, so for views at 15 to 17 (which use them) the pager chooses. Modelled on terrain-pipeline's rules, a step later for the pager's
// small, sharp screen. `filter` off = draw everything (to compare).
// What the rules need to know about a road. A layer lists each tag name once, so their places are looked up once per layer (RoadKeys), and
// each road's tags are then gone through a single time (roadInfo). Searching them by name for every question was slower than drawing
// the lines the rules hide.
struct RoadKeys {
  int cls = -1, name = -1, rank = -1, surface = -1, tracktype = -1;
  int kind = -1, detail = -1, english = -1;                                  // the base map's (vbase.h)
  void findBase(const Layer &L) {
    for (size_t i = 0; i < L.keys.size(); i++) { const Slice &k = L.keys[i];
      if (k.is("kind")) kind = (int)i; else if (k.is("kind_detail")) detail = (int)i; else if (k.is("name")) name = (int)i; else if (k.is("name:en")) english = (int)i; }
  }
  void find(const Layer &L) {
    for (size_t i = 0; i < L.keys.size(); i++) { const Slice &k = L.keys[i];
      if (k.is("class")) cls = (int)i; else if (k.is("name")) name = (int)i; else if (k.is("rank")) rank = (int)i; else if (k.is("surface")) surface = (int)i; else if (k.is("tracktype")) tracktype = (int)i; }
  }
};
struct RoadInfo { bool primary = false, secondary = false, local = false, unpaved = false; int rank = 1; Slice name; BaseWay way = BW_NONE; uint8_t level = 0; bool link = false; };
// The same for a road of the base map: its kind says what it is drawn as.
inline RoadInfo baseRoadInfo(const Layer &L, const RoadKeys &K, const Feature &ft) {
  RoadInfo r; Slice kind, detail, name, english; const uint8_t *p = ft.tags.p, *end = p + ft.tags.n;
  while (p < end) {
    int key = (int)varint(p, end); uint64_t v = varint(p, end);
    if (v >= L.values.size() || (key != K.kind && key != K.detail && key != K.name && key != K.english)) continue;
    double num; Slice t; if (!value(L, (size_t)v, num, t)) continue;
    if (key == K.kind) kind = t; else if (key == K.detail) detail = t; else if (key == K.name) name = t; else english = t;
  }
  r.way = baseWay(kind, detail); r.name = baseName(name, english);
  r.level = (uint8_t)wideLevel(kind, detail); r.link = wideIsLink(detail);
  r.primary = r.way == BW_PRIMARY; r.secondary = r.way == BW_SECONDARY; r.unpaved = r.way == BW_TRACK;
  r.local = r.way == BW_SERVICE || r.way == BW_DRIVEWAY;                     // the two that are hidden as driveways
  r.rank = r.primary ? 3 : r.secondary ? 2 : 1;
  return r;
}
inline bool baseIsTrail(const RoadInfo &r) { return r.way == BW_TRAIL || r.way == BW_FOOTWAY; }
// Is this road of the base map drawn in this pass (roads in the road passes, paths in the trail passes)?
inline bool baseInPass(bool trailPass, int zoom, bool filter, const RoadInfo &r) {
  if (r.way == BW_NONE || baseIsTrail(r) != trailPass) return false;
  if (filter && zoom < 17 && r.way == BW_DRIVEWAY) return false;
  if (filter && zoom < 17 && r.way == BW_FOOTWAY && !r.name.n) return false;
  return true;
}
inline RoadInfo roadInfo(const Layer &L, const RoadKeys &K, const Feature &ft) {
  RoadInfo r; const uint8_t *p = ft.tags.p, *end = p + ft.tags.n;
  while (p < end) {
    uint64_t k = varint(p, end), v = varint(p, end);
    int key = (int)k;
    if (v >= L.values.size() || (key != K.cls && key != K.name && key != K.rank && key != K.surface && key != K.tracktype)) continue;
    double num; Slice t; if (!value(L, (size_t)v, num, t)) continue;
    if (key == K.cls) { r.primary = t.is("primary"); r.secondary = t.is("secondary"); r.local = t.is("local"); }
    else if (key == K.name) r.name = t;
    else if (key == K.rank) r.rank = (int)num;
    else if (key == K.tracktype) { if (t.n) r.unpaved = true; }
    else if (t.n >= 3) {                                                    // surface: only these count as unpaved
      switch (t.p[0]) { case 'd': if (t.is("dirt")) r.unpaved = true; break; case 'g': if (t.is("gravel") || t.is("ground") || t.is("grass")) r.unpaved = true; break;
        case 'u': if (t.is("unpaved")) r.unpaved = true; break; case 'c': if (t.is("compacted")) r.unpaved = true; break; case 'f': if (t.is("fine_gravel")) r.unpaved = true; break;
        case 's': if (t.is("sand")) r.unpaved = true; break; case 'm': if (t.is("mud")) r.unpaved = true; break; case 'e': if (t.is("earth")) r.unpaved = true; break;
        case 'p': if (t.is("pebblestone")) r.unpaved = true; break; }
    }
  }
  return r;
}
// a paved local road with no name: mostly driveways, parking aisles and the like
inline bool drivewayLike(const RoadInfo &r) { return r.local && !r.name.n && !r.unpaved; }

// Colours and widths close to the raster tiles' (tdtiles.py).
inline bool styleFor(int pass, int zoom, bool filter, const Layer &L, const Feature &ft, const RoadInfo &road, Style &st) {   // road: for the road passes
  double num = 0; Slice text;
  st.dash = 0;
  if (pass == PASS_CONTOUR) {
    bool index = property(L, ft, "index", num, text) && (num == 1 || text.is("1"));
    if (zoom < 14 && !index) return false;
    st.rgb = index ? 0x8C6A45 : 0xB39D85; st.width = 1; return true;
  }
  if (pass == PASS_WATER) { st.rgb = 0x73A6E6; st.width = 2; return true; }
  if (pass == PASS_STREAM) {
    int order = 1; if (property(L, ft, "order", num, text)) order = (int)num;
    if (zoom < 12 && order < 4) return false;
    if (filter && order < (zoom >= 16 ? 2 : 3)) return false;
    st.rgb = 0x3373D9; st.width = order >= 4 ? 3 : order >= 3 ? 2 : 1; return true;
  }
  if (pass == PASS_TRAIL_CASING) { if (zoom < 12) return false; st.rgb = 0xFAF9F4; st.width = 4; return true; }       // a light edge under the whole trail, for shaded ground
  if (pass == PASS_TRAIL) { if (zoom < 12) return false; st.rgb = 0xBF1A1A; st.width = 1; st.dash = 4; return true; }
  bool primary = road.primary, secondary = road.secondary, dirt = !primary && !secondary && road.unpaved;
  if (filter && zoom < 17 && drivewayLike(road)) return false;
  uint32_t rgb = 0xFFFFFF; int w = 2;
  if (primary) { rgb = 0xFFC85A; w = 4; } else if (secondary) { rgb = 0xFFE182; w = 4; } else if (dirt) { rgb = 0xBE9664; w = 1; }
  if (zoom >= 16 && !dirt) w += 1;
  if (road.way == BW_SERVICE && zoom < 17) w = 1;                            // the base map's service roads and alleys: thinner (his own maps never set `way`)
  if (zoom <= 12 && !primary && !secondary) return false;
  if (pass == PASS_ROAD_CASING) { if (dirt) return false; st.rgb = (primary || secondary) ? 0x6B5636 : 0xA39A90; st.width = (uint8_t)(w + 2); }   // a light edge on local streets
  else { st.rgb = rgb; st.width = (uint8_t)w; }
  return true;
}
// The name to write along a road or trail, or false. Main roads and trails from zoom 15, other streets from 16.
inline bool lineName(int pass, int zoom, const Layer &L, const Feature &ft, const RoadInfo &road, char *out, size_t n, uint8_t &prio, bool base = false) {
  if (pass != PASS_ROAD_FILL && pass != PASS_TRAIL) return false;
  Slice t;
  if (pass == PASS_TRAIL && !base) { double num = 0; if (!property(L, ft, "name", num, t)) return false; } else t = road.name;
  if (!t.n) return false;
  int rank = pass == PASS_TRAIL ? 1 : road.rank;
  if (base && zoom == WIDE_MOST) { if (pass == PASS_TRAIL) return false; }                     // the base map names streets at 14 too, where there is room
  else if (pass == PASS_TRAIL ? zoom < 15 : zoom < (rank >= 2 ? 15 : 16)) return false;       // not at this zoom: do not even copy the name
  char full[64]; asciiName(full, sizeof full, (const char *)t.p, t.n);
  if (numberOnlyName(full)) return false;
  abbreviateStreet(full);
  shortName(out, n, full);
  prio = (uint8_t)(pass == PASS_TRAIL ? 50 : 44 + 4 * rank);
  if (base && zoom == WIDE_MOST && road.level >= 2 && rank < 2) prio = 50;
  return true;
}

// In the base map a path beside a street often carries the street's name. When both are in sight only the street is named.
inline void dropTrailTwins(std::vector<Candidate> &v) {
  size_t o = 0;
  for (size_t i = 0; i < v.size(); i++) {
    bool twin = false;
    if (v[i].kind == LB_TRAIL) for (size_t j = 0; j < v.size() && !twin; j++) twin = v[j].kind == LB_ROAD && strcmp(v[j].text, v[i].text) == 0;
    if (!twin) { if (o != i) v[o] = v[i]; o++; }                             // copied, not moved: the entries still ahead are compared against
  }
  v.resize(o);
}

// ---- points of interest: the zoom each first shows at on the PC map (terrain-pipeline's POI_MIN_ZOOM) and which wins when two meet ----
struct PoiRule { const char *kind; uint8_t zoom, prio; };
inline const PoiRule *poiRule(const Slice &kind) {
  static const PoiRule R[] = {{"ranger", 11, 86}, {"lighthouse", 11, 60}, {"campground", 12, 88}, {"trailhead", 12, 90}, {"info", 12, 78}, {"spring", 12, 80},
    {"water", 13, 82}, {"hut", 13, 84}, {"boat_launch", 13, 72}, {"entrance", 13, 74}, {"beach", 13, 60}, {"mine", 13, 49}, {"restroom", 14, 68},
    {"picnic", 14, 64}, {"shelter", 14, 62}, {"rest_site", 14, 56}, {"shower", 14, 54}, {"parking", 14, 70}, {"museum", 14, 50}, {"monument", 14, 48},
    {"attraction", 14, 46}, {"viewpoint", 14, 30}, {"ford", 14, 76}, {"guidepost", 15, 44}, {"gate", 15, 75}, {"exhibit", 16, 40}, {"bbq", 16, 38}, {"telephone", 17, 32}};
  for (const PoiRule &r : R) if (kind.is(r.kind)) return &r;
  return nullptr;
}
// Shown one zoom later than on the PC map: at view zoom z, points whose first zoom is z-1 or lower (the zoom stored in the tile wins over the
// table). A peak is a cross with its name or height (never an icon).
inline bool poiCandidate(int zoom, bool filter, const Layer &L, const Feature &ft, char *label, size_t n, uint8_t &prio, uint8_t &kind, uint8_t &badge, bool base = false) {
  double num = 0; Slice k, t;
  if (!property(L, ft, "kind", num, k)) return false;
  if (base) { const char *as = basePoiKind(k); if (!as) return false; k.p = (const uint8_t *)as; k.n = strlen(as); }
  bool peak = k.is("peak");
  badge = 0;
  if (!peak) { int nb; const Badge *B = badges(nb); for (int i = 1; i < nb; i++) if (k.is(B[i].kind)) badge = (uint8_t)i; if (!badge) return false; }   // no symbol for it: not shown
  const PoiRule *r = poiRule(k);
  int first = r ? r->zoom : 13; prio = r ? r->prio : 34;
  if (base && k.is("parking")) { first = 16; prio = 40; }                    // every city car park is in the base map: only at the closest zoom
  if (property(L, ft, peak ? "xz" : "mz", num, t) && num > 0) first = (int)num;
  if (peak) prio = (property(L, ft, "prio", num, t) && num > 0 && num < 100) ? (uint8_t)num : 55;
  if (first >= 17) prio = 20;
  if (filter && first > zoom - 1) return false;
  kind = peak ? LB_PEAK : LB_POINT;
  label[0] = 0;
  int nb; if (peak || badges(nb)[badge].named) {
    Slice name; if (property(L, ft, "name", num, t)) name = t;
    if (base) { Slice english; if (property(L, ft, "name:en", num, t)) english = t; name = baseName(name, english); }
    if (name.n) { char full[64]; asciiName(full, sizeof full, (const char *)name.p, name.n); shortName(label, n, full); }
  }
  if (peak && !label[0]) {                                                   // the height: "elev_m", or the base map's "elevation" (a number or text, metres)
    double metres = 0;
    if (!base) { if (property(L, ft, "elev_m", num, t)) metres = num; }
    else if (property(L, ft, "elevation", num, t)) { metres = num; if (t.n && t.n < 12) { char b[12]; memcpy(b, t.p, t.n); b[t.n] = 0; metres = atof(b); } }
    if (metres > 0) snprintf(label, n, "%d'", (int)lround(metres * 3.28084));
  }
  return true;
}

struct View {
  double lat, lon; int zoom; double headingDeg;        // the direction at the top of the screen (0 = north up)
  int x0, y0, w, h;                                    // the part of the screen to draw in; the position is in its middle
  bool filter;                                         // the zoom rules above (off = draw everything)
  bool trailCasing = false;                            // a light edge round trails (over terrain)
  bool base = false;                                   // the tile being drawn is from the public base map (vbase.h)
  View(double la, double lo, int z, double hd, int ax, int ay, int aw, int ah) : lat(la), lon(lo), zoom(z), headingDeg(hd), x0(ax), y0(ay), w(aw), h(ah), filter(true) {}
  int from = -1;                                       // draw from this zoom's tiles instead (enlarged), when there are none at the usual one
  int dataZoom() const { return from >= 0 && from < zoom ? from : zoom > 14 ? 14 : zoom; }
};
inline void worldPx(double lat, double lon, int z, double &x, double &y) {
  double n = 256.0 * (double)(1UL << z), r = lat * 3.14159265358979323846 / 180.0;
  x = (lon + 180.0) / 360.0 * n; y = (1.0 - log(tan(r) + 1.0 / cos(r)) / 3.14159265358979323846) / 2.0 * n;
}
// The data tiles needed: those touching a square, centred on the position, as wide as the screen area's diagonal (nothing is missing when turned).
inline void tileRange(const View &v, int &tx0, int &ty0, int &tx1, int &ty1) {
  double cx, cy; worldPx(v.lat, v.lon, v.zoom, cx, cy);
  double half = sqrt((double)v.w * v.w + (double)v.h * v.h) / 2.0 + 4, tile = 256.0 * (double)(1 << (v.zoom - v.dataZoom()));
  tx0 = (int)floor((cx - half) / tile); tx1 = (int)floor((cx + half) / tile); ty0 = (int)floor((cy - half) / tile); ty1 = (int)floor((cy + half) / tile);
}

struct DrawCount { unsigned long features = 0, points = 0, segments = 0; };
// Draws one pass of one data tile. P needs segment(x0, y0, x1, y1, style), with points in screen coordinates.
// `layer`: read another layer than the pass's usual one (the agency trails file calls its layer "trails").
template <class P> inline void drawPass(const View &v, int pass, const uint8_t *data, size_t n, int tx, int ty, P &painter, DrawCount &count, std::vector<Candidate> *names = nullptr, const char *layer = nullptr) {
  double cx, cy; worldPx(v.lat, v.lon, v.zoom, cx, cy);
  double tile = 256.0 * (double)(1 << (v.zoom - v.dataZoom()));
  double a = -v.headingDeg * 3.14159265358979323846 / 180.0; float c = (float)cos(a), s = (float)sin(a);
  float midX = v.x0 + v.w / 2.0f, midY = v.y0 + v.h / 2.0f;
  float ox = (float)(tx * tile - cx), oy = (float)(ty * tile - cy);              // the tile's corner, seen from the position
  float minX = (float)v.x0 - 8, maxX = (float)(v.x0 + v.w) + 8, minY = (float)v.y0 - 8, maxY = (float)(v.y0 + v.h) + 8;
  if (pass == PASS_TRAIL_CASING && !v.trailCasing) return;
  bool trailPass = pass == PASS_TRAIL_CASING || pass == PASS_TRAIL;
  if (v.base && (pass == PASS_CONTOUR || pass == PASS_WATER)) return;        // no contours; its water areas are filled by drawBaseAreas
  const char *want = layer ? layer : !v.base ? passLayer(pass) : pass == PASS_STREAM ? "water" : "roads";   // the base map: trails are among its roads
  forEachLayer(data, n, [&](const Layer &L) {
    if (!L.name.is(want)) return;
    float k = (float)(tile / L.extent);
    bool roads = pass == PASS_ROAD_CASING || pass == PASS_ROAD_FILL; RoadKeys keys;
    bool baseRoads = v.base && (roads || trailPass); if (baseRoads) keys.findBase(L); else if (roads) keys.find(L);
    for (const Slice &fs : L.features) {
      Feature ft = feature(fs);
      if (ft.type == 1) continue;
      Style st; RoadInfo road;
      if (baseRoads) { road = baseRoadInfo(L, keys, ft); if (!baseInPass(trailPass, v.zoom, v.filter, road)) continue; }
      else if (roads) road = roadInfo(L, keys, ft);
      bool wide = v.base && v.zoom <= WIDE_MOST;
      if (wide && trailPass && (v.zoom < 13 || road.way != BW_TRAIL)) continue;      // zoomed out: only paths proper, from zoom 13
      if (v.base && pass == PASS_STREAM) {
        if (ft.type != 2) continue;                                          // areas are filled, not outlined
        double num = 0; Slice kind; if (!property(L, ft, "kind", num, kind)) continue;
        uint32_t rgb = 0x3373D9; int w = wide ? wideStream(v.zoom, kind, rgb) : baseStreamWidth(kind, v.zoom); if (!w) continue;
        if (wide && property(L, ft, "layer", num, kind) && (num < 0 || (kind.n && kind.p[0] == '-'))) continue;     // underground
        st.rgb = rgb; st.width = (uint8_t)w; st.dash = 0;
      } else if (wide && roads) {
        uint32_t rgb; int w;
        if (!wideRoad(v.zoom, road.level, road.link, road.way == BW_TRACK, pass == PASS_ROAD_CASING, rgb, w)) continue;
        if (road.way == BW_SERVICE || road.way == BW_DRIVEWAY) continue;
        st.rgb = rgb; st.width = (uint8_t)w; st.dash = 0;
      } else if (!styleFor(pass, v.zoom, v.filter, L, ft, road, st)) continue;
      count.features++;
      char label[28]; uint8_t prio = 0; bool wantName = names && lineName(pass, v.zoom, L, ft, road, label, sizeof label, prio, v.base);
      static std::vector<Run> runs; runs.clear();
      Stretch run; if (wantName) run.all = &runs;                              // the straight stretches in sight: where the name can go
      float px = 0, py = 0, sx = 0, sy = 0; bool have = false;
      auto place = [&](int32_t x, int32_t y, float &X, float &Y) { float dx = ox + x * k, dy = oy + y * k; X = midX + dx * c - dy * s; Y = midY + dx * s + dy * c; };
      auto seg = [&](float X0, float Y0, float X1, float Y1) {
        if ((X0 < minX && X1 < minX) || (X0 > maxX && X1 > maxX) || (Y0 < minY && Y1 < minY) || (Y0 > maxY && Y1 > maxY)) return;
        count.segments++; painter.segment(X0, Y0, X1, Y1, st);
        if (wantName) { float a0 = X0, b0 = Y0, a1 = X1, b1 = Y1; if (clipSegment(a0, b0, a1, b1, (float)v.x0, (float)v.y0, (float)(v.x0 + v.w), (float)(v.y0 + v.h))) {
          run.add(a0, b0, a1, b1); } }
      };
      forEachPoint(ft,
        [&](int32_t x, int32_t y) { count.points++; place(x, y, px, py); sx = px; sy = py; have = true; },
        [&](int32_t x, int32_t y) { count.points++; float X, Y; place(x, y, X, Y); if (have) seg(px, py, X, Y); px = X; py = Y; have = true; },
        [&] { if (have) seg(px, py, sx, sy); });
      if (wantName) { run.flush(); for (Run &r : runs) { r.x0 -= v.x0; r.x1 -= v.x0; r.y0 -= v.y0; r.y1 -= v.y0; } addRuns(*names, label, runs, prio, pass == PASS_TRAIL ? LB_TRAIL : LB_ROAD); }
    }
  }, want);
}
// The points of interest of one tile of the roads file, as candidates (screen positions relative to the drawing area).
inline void collectPoints(const View &v, const uint8_t *data, size_t n, int tx, int ty, std::vector<Candidate> &names) {
  double cx, cy; worldPx(v.lat, v.lon, v.zoom, cx, cy);
  double tile = 256.0 * (double)(1 << (v.zoom - v.dataZoom()));
  double a = -v.headingDeg * 3.14159265358979323846 / 180.0; float c = (float)cos(a), s = (float)sin(a);
  float ox = (float)(tx * tile - cx), oy = (float)(ty * tile - cy);
  forEachLayer(data, n, [&](const Layer &L) {
    if (!L.name.is(v.base ? "pois" : "poi") || (v.base && v.zoom < 13)) return;
    float k = (float)(tile / L.extent);
    for (const Slice &fs : L.features) {
      Feature ft = feature(fs);
      if (ft.type != 1) continue;
      float X = 0, Y = 0; bool have = false;
      forEachPoint(ft, [&](int32_t x, int32_t y) { float dx = ox + x * k, dy = oy + y * k; X = v.w / 2.0f + dx * c - dy * s; Y = v.h / 2.0f + dx * s + dy * c; have = true; }, [](int32_t, int32_t) {}, [] {});
      if (!have || X < 0 || Y < 0 || X >= v.w || Y >= v.h) continue;
      char label[28]; uint8_t prio = 0, kind = 0, badge = 0;
      if (!poiCandidate(v.zoom, v.filter, L, ft, label, sizeof label, prio, kind, badge, v.base)) continue;
      if (!label[0]) { snprintf(label, sizeof label, " "); }
      // two points with the same name (two "Parking") each keep their marker: they are only merged when they are the same spot
      Candidate q; snprintf(q.text, sizeof q.text, "%s", label); q.x = X; q.y = Y; q.len = 0; q.prio = prio; q.kind = kind; q.angle = 0; q.badge = badge; names.push_back(std::move(q));
    }
  }, v.base ? "pois" : "poi");
}

// The base map's water areas of one data tile, filled. P needs span(xFirst, xLast, y, rgb) as well. To be drawn before the lines.
static const uint32_t BASE_WATER_RGB = 0xAAD3F0;
template <class P> inline void drawBaseAreas(const View &v, const uint8_t *data, size_t n, int tx, int ty, P &painter, DrawCount &count) {
  double cx, cy; worldPx(v.lat, v.lon, v.zoom, cx, cy);
  double tile = 256.0 * (double)(1 << (v.zoom - v.dataZoom()));
  double a = -v.headingDeg * 3.14159265358979323846 / 180.0; float c = (float)cos(a), s = (float)sin(a);
  float midX = v.x0 + v.w / 2.0f, midY = v.y0 + v.h / 2.0f;
  float ox = (float)(tx * tile - cx), oy = (float)(ty * tile - cy);
  forEachLayer(data, n, [&](const Layer &L) {
    if (!L.name.is("water")) return;
    float k = (float)(tile / L.extent), lim = (float)L.extent;
    static std::vector<float> xy; static std::vector<int> ends;
    for (const Slice &fs : L.features) {
      Feature ft = feature(fs); if (ft.type != 3) continue;
      double num = 0; Slice kind; if (property(L, ft, "kind", num, kind) && !baseAreaShown(kind, v.zoom)) continue;
      xy.clear(); ends.clear(); int ringStart = 0;
      auto ring = [&]() { int n2 = (int)xy.size() / 2; if (n2 - ringStart >= 3) { ends.push_back(n2); ringStart = n2; } else xy.resize(2 * ringStart); };
      // areas reach a little past their tile (the buffer): cut to the tile, so neighbours do not paint over each other's edges
      auto add = [&](int32_t x, int32_t y) { float fx = std::min(lim, std::max(0.0f, (float)x)), fy = std::min(lim, std::max(0.0f, (float)y));
        float dx = ox + fx * k, dy = oy + fy * k; xy.push_back(midX + dx * c - dy * s); xy.push_back(midY + dx * s + dy * c); count.points++; };
      forEachPoint(ft, add, add, ring);
      count.features++;
      fillRings(xy, ends, v.x0, v.y0, v.x0 + v.w, v.y0 + v.h, [&](int xa, int xb, int y) { painter.span(xa, xb, y, BASE_WATER_RGB); });
    }
  }, "water");
}

// Place names and route signs of one base map tile, for the wide views. Positions are relative to the drawing area.
inline void collectWide(const View &v, const uint8_t *data, size_t n, int tx, int ty, std::vector<Place> &places, std::vector<Shield> &shields) {
  double cx, cy; worldPx(v.lat, v.lon, v.zoom, cx, cy);
  double tile = 256.0 * (double)(1 << (v.zoom - v.dataZoom()));
  double a = -v.headingDeg * 3.14159265358979323846 / 180.0; float c = (float)cos(a), s = (float)sin(a);
  float ox = (float)(tx * tile - cx), oy = (float)(ty * tile - cy);
  forEachLayer(data, n, [&](const Layer &L) {
    bool isPlaces = L.name.is("places"), isRoads = L.name.is("roads");
    if (!isPlaces && !isRoads) return;
    float k = (float)(tile / L.extent);
    auto place = [&](int32_t x, int32_t y, float &X, float &Y) { float dx = ox + x * k, dy = oy + y * k; X = v.w / 2.0f + dx * c - dy * s; Y = v.h / 2.0f + dx * s + dy * c; };
    for (const Slice &fs : L.features) {
      Feature ft = feature(fs); double num = 0; Slice kind, detail, t;
      if (!property(L, ft, "kind", num, kind)) continue;
      if (property(L, ft, "kind_detail", num, t)) detail = t;
      if (isPlaces) {
        if (ft.type != 1) continue;
        int rank = 0; if (property(L, ft, "population_rank", num, t)) rank = (int)num;
        bool big = false; int weight = placeWeight(v.zoom, kind, detail, rank, big); if (!weight) continue;
        float X = -1, Y = -1; forEachPoint(ft, [&](int32_t x, int32_t y) { place(x, y, X, Y); }, [](int32_t, int32_t) {}, [] {});
        if (X < 0 || Y < 0 || X >= v.w || Y >= v.h) continue;
        Slice name, english; if (property(L, ft, "name", num, t)) name = t; if (property(L, ft, "name:en", num, t)) english = t;
        name = baseName(name, english); if (!name.n) continue;
        Place p; char full[64]; asciiName(full, sizeof full, (const char *)name.p, name.n); shortName(p.text, sizeof p.text, full); p.x = X; p.y = Y; p.weight = weight; p.big = big; places.push_back(p);
      } else {
        if (v.zoom > WIDE_MOST || ft.type != 2) continue;
        int level = wideLevel(kind, detail);
        int least = v.zoom <= 7 ? 6 : v.zoom <= 9 ? 5 : v.zoom <= 12 ? 4 : 3;
        if (level < least || wideIsLink(detail)) continue;
        Slice network, shield, ref; if (property(L, ft, "network", num, t)) network = t; if (property(L, ft, "shield_text", num, t)) shield = t; if (property(L, ft, "ref", num, t)) ref = t;
        Shield sh; if (!shieldText(network, shield, ref, sh.text, sizeof sh.text)) continue;
        sh.level = (uint8_t)level;
        sh.style = (level == 6 && (network.is("US:I") || !(network.n >= 3 && memcmp(network.p, "US:", 3) == 0))) ? 1 : 0;
        float px = 0, py = 0;
        forEachPoint(ft, [&](int32_t x, int32_t y) { place(x, y, px, py); },
          [&](int32_t x, int32_t y) { float X, Y; place(x, y, X, Y); float x0 = px, y0 = py, x1 = X, y1 = Y; px = X; py = Y;
            if (shields.size() < 600 && clipSegment(x0, y0, x1, y1, 14, 10, v.w - 14.0f, v.h - 10.0f)) { float len = sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
              if (len >= 6) { sh.x = (x0 + x1) / 2; sh.y = (y0 + y1) / 2; sh.run = len; shields.push_back(sh); } } },
          [] {});
      }
    }
  });
}
}  // namespace vt
