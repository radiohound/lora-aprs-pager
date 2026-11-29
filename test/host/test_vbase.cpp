// Host tests for src/vbase.h and the base map parts of src/vrender.h.  Run:  c++ -std=c++17 -I src test/host/test_vbase.cpp -o /tmp/test_vbase && /tmp/test_vbase
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "vrender.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
static vt::Slice S(const char *s) { vt::Slice r; r.p = (const uint8_t *)s; r.n = strlen(s); return r; }
// ---- a tiny vector tile writer ----
typedef std::vector<uint8_t> Buf;
static void vint(Buf &b, uint64_t v) { do { uint8_t c = v & 127; v >>= 7; b.push_back(c | (v ? 128 : 0)); } while (v); }
static void bytes(Buf &b, int field, const Buf &d) { vint(b, (field << 3) | 2); vint(b, d.size()); b.insert(b.end(), d.begin(), d.end()); }
static void text(Buf &b, int field, const std::string &s) { bytes(b, field, Buf(s.begin(), s.end())); }
static uint32_t zig(int v) { return (uint32_t)((v << 1) ^ (v >> 31)); }
struct Ft { int type; std::vector<std::pair<std::string, std::string>> tags; std::vector<std::vector<std::pair<int, int>>> parts; };
static Buf layer(const char *name, const std::vector<Ft> &fts) {
  Buf L; text(L, 1, name); std::vector<std::string> keys, vals;
  auto at = [](std::vector<std::string> &v, const std::string &s) { for (size_t i = 0; i < v.size(); i++) if (v[i] == s) return i; v.push_back(s); return v.size() - 1; };
  for (const Ft &f : fts) {
    Buf F, tags, geom; for (auto &t : f.tags) { vint(tags, at(keys, t.first)); vint(tags, at(vals, t.second)); }
    int x = 0, y = 0;
    for (auto &p : f.parts) {
      for (size_t i = 0; i < p.size(); i++) { if (i == 0) vint(geom, 9); else if (i == 1) vint(geom, ((p.size() - 1) << 3) | 2); vint(geom, zig(p[i].first - x)); vint(geom, zig(p[i].second - y)); x = p[i].first; y = p[i].second; }
      if (f.type == 3) vint(geom, 15);
    }
    bytes(F, 2, tags); vint(F, 3 << 3); vint(F, f.type); bytes(F, 4, geom); bytes(L, 2, F);
  }
  for (auto &k : keys) text(L, 3, k);
  for (auto &v : vals) { Buf V; text(V, 1, v); bytes(L, 4, V); }
  Buf T; bytes(T, 3, L); return T;
}
static Ft road(const char *kind, const char *detail, const char *name, const char *english = nullptr) {
  Ft f{2, {{"kind", kind}, {"kind_detail", detail}}, {{{1000, 2048}, {3000, 2048}}}};
  if (name) f.tags.push_back({"name", name}); if (english) f.tags.push_back({"name:en", english}); return f;
}
struct Rec { int segs = 0, spans = 0; long filled = 0; std::vector<vt::Style> st; std::vector<std::pair<int, std::pair<int, int>>> sp;
  void segment(float, float, float, float, const vt::Style &s) { segs++; st.push_back(s); }
  void span(int a, int b, int y, uint32_t) { spans++; filled += b - a + 1; sp.push_back({y, {a, b}}); } };

int main() {
  // what each kind of way is drawn as
  auto way = [](const char *k, const char *d) { return vt::baseWay(S(k), S(d)); };
  expect(way("highway", "motorway") == vt::BW_PRIMARY && way("major_road", "primary") == vt::BW_PRIMARY && way("major_road", "tertiary") == vt::BW_SECONDARY, "main roads");
  expect(way("minor_road", "residential") == vt::BW_LOCAL && way("minor_road", "service") == vt::BW_SERVICE && way("minor_road", "parking_aisle") == vt::BW_DRIVEWAY && way("other", "living_street") == vt::BW_LOCAL, "streets");
  expect(way("path", "sidewalk") == vt::BW_NONE && way("path", "crossing") == vt::BW_NONE && way("rail", "rail") == vt::BW_NONE && way("other", "platform") == vt::BW_NONE && way("ferry", "") == vt::BW_NONE, "left out");
  expect(way("path", "track") == vt::BW_TRACK && way("path", "path") == vt::BW_TRAIL && way("path", "cycleway") == vt::BW_TRAIL && way("path", "footway") == vt::BW_FOOTWAY && way("path", "pedestrian") == vt::BW_LOCAL, "paths");
  // names
  expect(vt::fontCanShow(S("Main Street")) && vt::fontCanShow(S("Rue H\xc3\xa9" "bert")) && vt::fontCanShow(S("O\xe2\x80\x99" "Farrell")) && !vt::fontCanShow(S("\xd0\x9c\xd0\xb8\xd1\x80")) && !vt::fontCanShow(S("")), "what the font can show");
  expect(vt::baseName(S("\xd0\x9c\xd0\xb8\xd1\x80"), S("Mir")).is("Mir") && vt::baseName(S("\xd0\x9c\xd0\xb8\xd1\x80"), S("")).n == 0 && vt::baseName(S("Via Roma"), S("Rome Street")).is("Via Roma"), "the local name if it can be shown, else English, else none");
  // point kinds
  expect(!strcmp(vt::basePoiKind(S("camp_site")), "campground") && !strcmp(vt::basePoiKind(S("drinking_water")), "water") && !strcmp(vt::basePoiKind(S("toilets")), "restroom") && vt::basePoiKind(S("hotel")) == nullptr, "point kinds");
  // water lines by zoom
  expect(vt::baseStreamWidth(S("river"), 15) == 3 && vt::baseStreamWidth(S("stream"), 14) == 0 && vt::baseStreamWidth(S("stream"), 16) == 1 && vt::baseStreamWidth(S("ditch"), 15) == 0, "water lines");

  // filling: a 10 x 10 square with a 4 x 4 hole
  { std::vector<float> xy = {0, 0, 10, 0, 10, 10, 0, 10, 3, 3, 7, 3, 7, 7, 3, 7}; std::vector<int> ends = {4, 8}; long n = 0; bool inHole = false;
    vt::fillRings(xy, ends, 0, 0, 100, 100, [&](int a, int b, int y) { n += b - a + 1; if (y >= 3 && y < 7 && a <= 5 && b >= 5) inHole = true; });
    expect(n == 84 && !inHole, "a square with a hole fills 100 - 16 pixels");
    n = 0; vt::fillRings(xy, ends, 0, 0, 5, 2, [&](int a, int b, int) { n += b - a + 1; }); expect(n == 10, "filling stays inside the rectangle"); }

  // drawing a base tile
  const int z = 14; double lat = 37.0, lon = -122.0, wx, wy; vt::worldPx(lat, lon, z, wx, wy); int tx = (int)(wx / 256), ty = (int)(wy / 256);
  double n = 16384.0, clon = (tx + 0.5) / n * 360 - 180, clat = atan(sinh(3.14159265358979323846 * (1 - 2 * (ty + 0.5) / n))) * 180 / 3.14159265358979323846;
  auto draw = [&](const Buf &tile, int zoom, int pass, std::vector<vt::Candidate> *names = nullptr) {
    vt::View v{clat, clon, zoom, 0, 0, 0, 480, 222}; v.base = true; Rec r; vt::DrawCount c; vt::drawPass(v, pass, tile.data(), tile.size(), tx, ty, r, c, names); return r; };
  Buf roads = layer("roads", {road("major_road", "primary", "Grand Avenue"), road("path", "sidewalk", nullptr), road("rail", "rail", "Line"), road("path", "path", "Ridge Trail")});
  expect(draw(roads, 15, vt::PASS_ROAD_FILL).segs == 1, "road pass: the primary road only (no sidewalk, no railway, no path)");
  expect(draw(roads, 15, vt::PASS_TRAIL).segs == 1, "trail pass: the path only");
  { Rec r = draw(roads, 15, vt::PASS_ROAD_FILL); expect(r.st.size() == 1 && r.st[0].rgb == 0xFFC85A, "primary colour"); }
  { std::vector<vt::Candidate> a, b; draw(roads, 15, vt::PASS_ROAD_FILL, &a); draw(roads, 15, vt::PASS_TRAIL, &b);
    expect(a.size() == 1 && !strcmp(a[0].text, "Grand Ave") && b.size() == 1 && !strcmp(b[0].text, "Ridge Tr") && b[0].kind == vt::LB_TRAIL, "road and trail names, abbreviated"); }
  Buf foot = layer("roads", {road("path", "footway", nullptr), road("minor_road", "service", nullptr), road("minor_road", "parking_aisle", "Lot")});
  expect(draw(foot, 16, vt::PASS_TRAIL).segs == 0 && draw(foot, 17, vt::PASS_TRAIL).segs == 1, "unnamed footways only at zoom 17");
  expect(draw(foot, 16, vt::PASS_ROAD_FILL).segs == 0 && draw(foot, 17, vt::PASS_ROAD_FILL).segs == 2, "driveways and unnamed service roads only at zoom 17");
  expect(draw(roads, 15, vt::PASS_CONTOUR).segs == 0, "no contours");
  Buf water = layer("water", {{3, {{"kind", "water"}}, {{{-200, -200}, {2048, -200}, {2048, 4296}, {-200, 4296}}}}, {2, {{"kind", "river"}}, {{{3000, 0}, {3000, 4096}}}}});
  { Rec r = draw(water, 15, vt::PASS_STREAM); expect(r.segs == 1 && r.st[0].width == 3, "the stream pass draws the river line, not the lake's outline"); }
  { vt::View v{clat, clon, 14, 0, 0, 0, 480, 222}; v.base = true; Rec r; vt::DrawCount c; vt::drawBaseAreas(v, water.data(), water.size(), tx, ty, r, c);
    int lo = 999, hi = -999; for (auto &s : r.sp) { lo = std::min(lo, s.second.first); hi = std::max(hi, s.second.second); }
    // the tile's left half, 128 px, centred: from x = 240 - 128 to 239; the buffer outside the tile is cut off
    expect(r.spans > 0 && lo == 112 && hi == 239, "the lake is filled, cut at the tile's edge"); }
  Buf pois = layer("pois", {{1, {{"kind", "peak"}, {"name", "High Point"}}, {{{2048, 2048}}}}, {1, {{"kind", "peak"}, {"elevation", "1000"}}, {{{2400, 2048}}}}, {1, {{"kind", "hotel"}, {"name", "Inn"}}, {{{1700, 2048}}}}});
  { vt::View v{clat, clon, 15, 0, 0, 0, 480, 222}; v.base = true; std::vector<vt::Candidate> c; vt::collectPoints(v, pois.data(), pois.size(), tx, ty, c);
    expect(c.size() == 2 && !strcmp(c[0].text, "High Point") && !strcmp(c[1].text, "3281'"), "peaks with a name or a height; other places left out"); }
  // a path with a street's name is not named twice; others stay
  { std::vector<vt::Candidate> v; vt::addCandidate(v, "Quai", 10, 10, 50, 50, vt::LB_TRAIL); vt::addCandidate(v, "Quai", 10, 30, 50, 56, vt::LB_ROAD); vt::addCandidate(v, "Ridge Tr", 90, 90, 50, 50, vt::LB_TRAIL);
    vt::dropTrailTwins(v); expect(v.size() == 2 && v[0].kind == vt::LB_ROAD && !strcmp(v[1].text, "Ridge Tr"), "the street keeps the name"); }
  { Buf alley = layer("roads", {road("minor_road", "service", "Back Alley")}); Rec a = draw(alley, 15, vt::PASS_ROAD_FILL), b = draw(alley, 17, vt::PASS_ROAD_FILL);
    expect(a.st.size() == 1 && a.st[0].width == 1 && b.st.size() == 1 && b.st[0].width > 1, "a named service road is thinner below zoom 17"); }
  // the wide zooms (6 to 14): fewer roads further out
  { uint32_t c; int w;
    expect(vt::wideRoad(6, 6, false, false, false, c, w) && !vt::wideRoad(6, 5, false, false, false, c, w), "zoom 6: motorways only");
    expect(vt::wideRoad(10, 4, false, false, false, c, w) && !vt::wideRoad(10, 3, false, false, false, c, w) && !vt::wideRoad(10, 6, true, false, false, c, w), "zoom 10: down to primary, no ramps");
    expect(vt::wideRoad(12, 3, false, false, false, c, w) && !vt::wideRoad(12, 2, false, false, false, c, w), "zoom 12: down to secondary");
    expect(vt::wideRoad(14, 1, false, false, false, c, w) && w == 1 && !vt::wideRoad(12, 0, false, true, false, c, w) && vt::wideRoad(14, 0, false, true, false, c, w), "zoom 14: streets thin, tracks shown");
    expect(!vt::wideRoad(8, 6, false, false, true, c, w), "no road edges far out");
    uint32_t b; expect(vt::wideStream(10, S("canal"), b) == 0 && vt::wideStream(10, S("river"), b) == 1 && vt::wideStream(12, S("stream"), b) == 0 && vt::wideStream(14, S("stream"), b) == 1, "water lines zoomed out"); }
  // route signs
  { char t[9];
    expect(vt::shieldText(S("US:US"), S("101"), S("US 101;CA 128"), t, sizeof t) && !strcmp(t, "101"), "US: the number alone");
    expect(vt::shieldText(S("FR:A-road"), S("A41"), S("A 41"), t, sizeof t) && !strcmp(t, "A41"), "elsewhere: the reference without spaces");
    expect(vt::shieldText(S(""), S(""), S("B 27;E 41"), t, sizeof t) && !strcmp(t, "B27") && !vt::shieldText(S(""), S(""), S(""), t, sizeof t) && !vt::shieldText(S(""), S(""), S("LONGNAME99"), t, sizeof t), "the first of several; none or too long: no sign"); }
  // placing: bigger places first, one sign per stretch of a route, nothing over anything
  { std::vector<vt::Place> p = {{"Village", 100, 100, 200, false}, {"City", 103, 102, 500, true}, {"Edge", 2, 50, 900, true}};
    std::vector<vt::Shield> s = {{"101", 300, 100, 50, 6, 0}, {"101", 340, 100, 40, 6, 0}, {"101", 40, 180, 30, 6, 0}, {"5", 100, 100, 90, 6, 1}};
    std::vector<vt::Box> used; std::vector<vt::Place> op; std::vector<vt::Shield> os; vt::placeWide(p, s, 10, 480, 222, used, op, os);
    expect(op.size() == 1 && !strcmp(op[0].text, "City"), "the city wins over the village; nothing past the edge");
    expect(os.size() == 2 && !strcmp(os[0].text, "101") && os[0].x == 300 && os[1].x == 40, "signs of one route well apart; none over a name"); }
  // a peak without room for its text loses its cross
  { std::vector<vt::Candidate> c(2); c[0].kind = vt::LB_PEAK; snprintf(c[0].text, sizeof c[0].text, "100'"); c[1].kind = vt::LB_PEAK; snprintf(c[1].text, sizeof c[1].text, "200'");
    std::vector<vt::Placed> m = {{1, 1, &c[0], 0}, {2, 2, &c[1], 0}}, t = {{1, 1, &c[1], 0}}; vt::dropBarePeaks(m, t); expect(m.size() == 1 && m[0].c == &c[1], "no bare crosses"); }
  // cutting a tile down to what is drawn
  { Buf t = layer("landuse", {road("x", "y", "Big")}); Buf r = layer("roads", {road("major_road", "primary", "Grand Avenue")}), b = layer("buildings", {road("a", "b", "c")}), e = layer("earth", {road("earth", "", nullptr)});
    Buf all = t; all.insert(all.end(), r.begin(), r.end()); all.insert(all.end(), b.begin(), b.end()); all.insert(all.end(), e.begin(), e.end());
    Buf want = r; want.insert(want.end(), e.begin(), e.end()); vt::keepBaseLayers(all); expect(all == want, "land use and buildings dropped, roads and earth kept as they were");
    Buf none; vt::keepBaseLayers(none); expect(none.empty(), "an empty tile stays empty"); }
  // with no tile at the view's zoom, a wider zoom's tile is drawn larger
  { vt::View v{clat, clon, 14, 0, 0, 0, 480, 222}; v.base = true; v.from = 12; expect(v.dataZoom() == 12, "draws from zoom 12");
    vt::View u = v; u.from = -1; expect(u.dataZoom() == 14, "normally from its own zoom"); u.from = 14; expect(u.dataZoom() == 14, "the same zoom is not an enlargement");
    vt::View c{clat, clon, 16, 0, 0, 0, 480, 222}; expect(c.dataZoom() == 14, "close in: from 14 as before");
    // the zoom 12 tile around this spot, with one primary road across it: at zoom 14 it is four times as long as it would be at zoom 12
    int px = tx >> 2, py = ty >> 2; Buf wideTile = layer("roads", {road("major_road", "primary", "Big Road")});
    auto length = [&](int viewZoom, int from) { double lx = (px + 0.5) / 4096.0 * 360 - 180, ly = atan(sinh(3.14159265358979323846 * (1 - 2 * (py + 0.5) / 4096.0))) * 180 / 3.14159265358979323846;
      vt::View w{ly, lx, viewZoom, 0, 0, 0, 4000, 400}; w.base = true; w.from = from; struct L { float most = 0; void segment(float a, float b, float c2, float d, const vt::Style &) { float len = hypotf(c2 - a, d - b); if (len > most) most = len; } } p; vt::DrawCount n;
      vt::drawPass(w, vt::PASS_ROAD_FILL, wideTile.data(), wideTile.size(), px, py, p, n); return p.most; };
    float at12 = length(12, -1), at14 = length(14, 12);
    expect(at12 > 50 && fabsf(at14 - 4 * at12) < 1, "four times as long, from the same tile"); }
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
