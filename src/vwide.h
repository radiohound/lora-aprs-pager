// The public base map zoomed out (zooms 6 to 14), where it can stand in for raster tiles: which roads, trails and water lines are drawn at
// each zoom and how wide, plus what only these views need, place names and route number signs. Plain C++, tested in test/host/test_vbase.cpp.
#pragma once
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include <algorithm>
#include "vtiles.h"
#include "vbase.h"
#include "vlabels.h"

namespace vt {

static const int WIDE_MOST = 14;                       // at this zoom and below these rules apply to the base map

// How much a road matters: 6 motorway, 5 trunk, 4 primary, 3 secondary, 2 tertiary, 1 an ordinary street, 0 anything else.
inline int wideLevel(const Slice &kind, const Slice &detail) {
  auto starts = [&](const char *s) { size_t k = strlen(s); return detail.n >= k && memcmp(detail.p, s, k) == 0; };
  if (kind.is("highway")) return 6;
  if (kind.is("major_road")) return starts("trunk") ? 5 : starts("primary") ? 4 : starts("secondary") ? 3 : 2;
  if (kind.is("minor_road")) return 1;
  return 0;
}
inline bool wideIsLink(const Slice &detail) { return detail.n > 5 && memcmp(detail.p + detail.n - 5, "_link", 5) == 0; }

// A road at a wide zoom: false = not drawn. `casing`: the pass under the road (a darker edge). Zoomed far out only the biggest roads are
// left, without edges; at 14 ordinary streets appear as thin lines.
inline bool wideRoad(int zoom, int level, bool link, bool track, bool casing, uint32_t &rgb, int &width) {
  int least = zoom <= 7 ? 6 : zoom <= 9 ? 5 : zoom <= 11 ? 4 : zoom <= 12 ? 3 : 1;
  if (track) { if (zoom < 13 || casing) return false; rgb = 0xBE9664; width = 1; return true; }
  if (level < least) return false;
  if (link && (zoom < 12 || (zoom == 12 && level < 6))) return false;
  if (zoom <= 7) width = 1;
  else if (zoom <= 9) width = level == 6 ? 2 : 1;
  else if (zoom <= 11) width = level == 6 ? 3 : level == 5 ? 2 : 1;
  else if (zoom <= 12) width = level == 6 ? 3 : level >= 4 ? 2 : 1;
  else width = level == 6 ? 4 : level >= 4 ? 3 : level >= 2 ? 2 : 1;
  if (link) width = 1;
  rgb = level == 6 ? 0xFFC85A : level >= 2 ? 0xFFE182 : 0xFFFFFF;
  if (zoom <= 11) { if (casing) return false; rgb = level == 6 ? 0xE08A1E : level == 5 ? 0xD9A23C : 0xB8A06A; return true; }
  if (zoom <= 12) {
    if (level <= 3) { if (casing) return false; rgb = 0xB8A06A; return true; }
    if (casing) { rgb = 0x8A6A3A; width += 1; }
    return true;
  }
  if (casing) { rgb = level >= 2 ? 0x8A744E : 0xB5ADA2; width += level >= 2 ? 2 : 1; }
  return true;
}
// A water line at a wide zoom: width 0 = not drawn. Zoomed out, canals are left out and rivers are thin and pale: many are the middle lines
// of channels already filled as water, or creeks that run underground without being marked so at these zooms.
inline int wideStream(int zoom, const Slice &kind, uint32_t &rgb) {
  rgb = zoom <= 12 ? 0x7FB2E6 : 0x3373D9;
  if (kind.is("river")) return zoom <= 12 ? 1 : 2;
  if (kind.is("canal")) return zoom >= 13 ? 1 : 0;
  if (kind.is("stream")) return zoom >= 14 ? 1 : 0;                          // in the hills they are most of what there is
  return 0;
}

// ---- place names ----
struct Place { char text[28]; float x, y; int weight; bool big; };       // x, y relative to the drawing area
// Is a place of this kind named at this zoom, and how much does it matter? 0 = not named. rank: the map's population rank (bigger = more people).
inline int placeWeight(int zoom, const Slice &kind, const Slice &detail, int rank, bool &big) {
  big = false;
  if (kind.is("neighbourhood")) return zoom >= 13 ? 20 + rank : 0;
  if (!kind.is("locality")) return 0;
  if (detail.is("city")) { big = true; return 400 + rank * 10; }
  if (detail.is("town")) return zoom >= 7 ? 300 + rank * 5 : 0;
  if (detail.is("village")) return zoom >= 10 ? 200 + rank : 0;
  if (detail.is("hamlet")) return zoom >= 12 ? 100 + rank : 0;
  return 0;
}

// ---- route number signs ----
struct Shield { char text[9]; float x, y, run; uint8_t level, style; };    // style: 0 white with a dark edge, 1 blue (US interstate and motorways)
// What a sign says, from the road's tags: in the US the number alone ("101"), elsewhere the road's reference without spaces ("A41").
inline bool shieldText(const Slice &network, const Slice &shield, const Slice &ref, char *out, size_t n) {
  bool us = network.n >= 3 && memcmp(network.p, "US:", 3) == 0;
  const Slice &use = (us && shield.n) ? shield : ref.n ? ref : shield;
  size_t o = 0;
  for (size_t i = 0; i < use.n && use.p[i] != ';'; i++) { uint8_t c = use.p[i]; if (c == ' ') continue; if (c >= 0x80 || o + 1 >= n) return false; out[o++] = (char)c; }
  out[o] = 0;
  return o > 0 && o <= 7;
}
static const int SHIELD_MOST = 7;                      // signs on one screen
static const float SHIELD_APART = 170;                 // pixels between two signs of the same route

inline int shieldHalfWidth(const char *t) { return 3 * (int)strlen(t) + 3; }
// Chooses where place names and signs go: places first (the ones that matter most), then signs on the biggest roads. Each takes its room
// from `used`, which already holds what must stay clear; the street names are placed after, around them.
inline void placeWide(std::vector<Place> &places, std::vector<Shield> &shields, int zoom, int w, int h, std::vector<Box> &used, std::vector<Place> &outPlaces, std::vector<Shield> &outShields) {
  outPlaces.clear(); outShields.clear();
  const int mostPlaces = zoom <= 8 ? 14 : zoom <= 12 ? 10 : 5;
  std::stable_sort(places.begin(), places.end(), [](const Place &a, const Place &b) { return a.weight > b.weight; });
  for (const Place &p : places) {
    if ((int)outPlaces.size() >= mostPlaces) break;
    int tw = 6 * (int)strlen(p.text);
    Box q{(int)p.x - tw / 2 - 4, (int)p.y - 7, (int)p.x + tw / 2 + 4, (int)p.y + 7};
    if (q.x0 < 0 || q.y0 < 0 || q.x1 > w || q.y1 > h || boxHits(used, q)) continue;
    bool twice = false; for (const Place &o : outPlaces) if (!strcmp(o.text, p.text)) twice = true;
    if (twice) continue;
    used.push_back(q); outPlaces.push_back(p);
  }
  // bigger roads first; among equals the longest straight stretch, where a sign plainly belongs to its road
  std::stable_sort(shields.begin(), shields.end(), [](const Shield &a, const Shield &b) { return a.level != b.level ? a.level > b.level : a.run > b.run; });
  const int mostSigns = zoom >= 13 ? 4 : SHIELD_MOST;                       // close in, the street names need the room
  for (const Shield &s : shields) {
    if ((int)outShields.size() >= mostSigns) break;
    int half = shieldHalfWidth(s.text);
    Box q{(int)s.x - half - 2, (int)s.y - 8, (int)s.x + half + 2, (int)s.y + 8};
    if (q.x0 < 0 || q.y0 < 0 || q.x1 > w || q.y1 > h || boxHits(used, q)) continue;
    bool near = false;
    for (const Shield &o : outShields) if (!strcmp(o.text, s.text) && (o.x - s.x) * (o.x - s.x) + (o.y - s.y) * (o.y - s.y) < SHIELD_APART * SHIELD_APART) near = true;
    if (near) continue;
    used.push_back(q); outShields.push_back(s);
  }
}
// A peak is a cross WITH its name or height: where the text found no room, the cross goes too.
inline void dropBarePeaks(std::vector<Placed> &marks, const std::vector<Placed> &texts) {
  size_t o = 0;
  for (size_t i = 0; i < marks.size(); i++) {
    bool bare = marks[i].c->kind == LB_PEAK;
    if (bare) for (const Placed &t : texts) if (t.c == marks[i].c && t.c->text[0] != ' ') bare = false;
    if (!bare) marks[o++] = marks[i];
  }
  marks.resize(o);
}
}  // namespace vt
