#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "vrender.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
struct Rec { struct S { float x0, y0, x1, y1; vt::Style st; }; std::vector<S> s; void segment(float a, float b, float c, float d, const vt::Style &st) { s.push_back({a, b, c, d, st}); } };
static bool near(float a, float b) { return fabsf(a - b) < 0.6f; }
int main() {
  // a made-up tile: layer "roads", one line from the tile's centre (2048,2048) straight east by 512 units, class "primary"
  std::vector<uint8_t> geom = {9, 0x80, 0x20, 0x80, 0x20, 10, 0x80, 0x08, 0};     // MoveTo(2048,2048), LineTo(+512, 0)
  std::vector<uint8_t> ft = {0x12, 2, 0, 0, 0x18, 2, 0x22, (uint8_t)geom.size()}; ft.insert(ft.end(), geom.begin(), geom.end());
  std::vector<uint8_t> layer = {0x0a, 5, 'r','o','a','d','s', 0x12, (uint8_t)ft.size()}; layer.insert(layer.end(), ft.begin(), ft.end());
  const uint8_t kv[] = {0x1a, 5, 'c','l','a','s','s', 0x22, 9, 0x0a, 7, 'p','r','i','m','a','r','y'}; layer.insert(layer.end(), kv, kv + sizeof kv);
  std::vector<uint8_t> tile = {0x1a, (uint8_t)layer.size()}; tile.insert(tile.end(), layer.begin(), layer.end());
  // a view centred on the middle of tile (2637, 6342) at z14
  double n = 16384.0, lon = (2637.5) / n * 360.0 - 180.0, lat = atan(sinh(3.14159265358979323846 * (1 - 2 * 6342.5 / n))) * 180.0 / 3.14159265358979323846;
  vt::View v{lat, lon, 14, 0, 0, 0, 480, 222};
  Rec r; vt::DrawCount c; vt::drawPass(v, vt::PASS_ROAD_FILL, tile.data(), tile.size(), 2637, 6342, r, c);
  expect(r.s.size() == 1 && near(r.s[0].x0, 240) && near(r.s[0].y0, 111) && near(r.s[0].x1, 272) && near(r.s[0].y1, 111), "north up: 512 units east is 32 px right");
  expect(r.s.size() == 1 && r.s[0].st.rgb == 0xFFC85A && r.s[0].st.width == 4, "primary road colour and width");
  Rec q; vt::View e = v; e.headingDeg = 90; vt::drawPass(e, vt::PASS_ROAD_FILL, tile.data(), tile.size(), 2637, 6342, q, c);
  expect(q.s.size() == 1 && near(q.s[0].x1, 240) && near(q.s[0].y1, 79), "heading east: east is up");
  Rec z; vt::View h = v; h.zoom = 16; vt::drawPass(h, vt::PASS_ROAD_FILL, tile.data(), tile.size(), 2637, 6342, z, c);
  expect(z.s.size() == 1 && near(z.s[0].x1 - z.s[0].x0, 128) && z.s[0].st.width == 5, "z16 from the z14 tile: four times as long, a pixel wider");
  Rec k; vt::drawPass(v, vt::PASS_ROAD_CASING, tile.data(), tile.size(), 2637, 6342, k, c); expect(k.s.size() == 1 && k.s[0].st.width == 6, "casing under the road");
  Rec o; vt::drawPass(v, vt::PASS_CONTOUR, tile.data(), tile.size(), 2637, 6342, o, c); expect(o.s.empty(), "other layers are not drawn in this pass");
  Rec far; vt::drawPass(v, vt::PASS_ROAD_FILL, tile.data(), tile.size(), 2647, 6342, far, c); expect(far.s.empty(), "off the screen: skipped");
  int a0, b0, a1, b1; vt::tileRange(v, a0, b0, a1, b1); expect(a0 <= 2636 && a1 >= 2638 && b0 <= 6341 + 1 && b1 >= 6342, "tiles cover the turned screen");
  vt::tileRange(h, a0, b0, a1, b1); expect(a0 == 2637 && a1 == 2637, "at z16 one data tile covers the screen here");
  // names are collected from the longest piece in sight, and the zoom rules apply
  { std::vector<vt::Candidate> v1; vt::addCandidate(v1, "Main St", 10, 10, 30, 48, vt::LB_ROAD); vt::addCandidate(v1, "Main St", 90, 90, 80, 48, vt::LB_ROAD); vt::addCandidate(v1, "Main St", 5, 5, 20, 48, vt::LB_ROAD);
    expect(v1.size() == 1 && v1[0].x == 90 && v1[0].len == 80, "one name per road, on its longest piece"); }
  { std::vector<vt::Candidate> v2; std::vector<vt::Placed> m, t;
    vt::addCandidate(v2, "Low Road", 100, 100, 90, 48, vt::LB_ROAD); vt::addCandidate(v2, "High Road", 102, 101, 90, 56, vt::LB_ROAD);
    vt::addCandidate(v2, "Edge Road", 476, 50, 90, 56, vt::LB_ROAD); vt::addCandidate(v2, "Short Road", 300, 150, 10, 56, vt::LB_ROAD);
    vt::placeLabels(v2, 480, 222, {}, m, t);
    bool high = false, low = false, edge = false, shorty = false; int lowY = 0, highY = 0;
    for (auto &p : t) { if (!strcmp(p.c->text, "High Road")) { high = true; highY = p.y; } if (!strcmp(p.c->text, "Low Road")) { low = true; lowY = p.y; } if (!strcmp(p.c->text, "Edge Road")) edge = true; if (!strcmp(p.c->text, "Short Road")) shorty = true; }
    expect(high && (!low || abs(lowY - highY) >= 8), "the more important name wins; the other moves or is left out");
    expect(!edge && !shorty, "no name past the edge, none on a very short piece"); }
  { std::vector<vt::Candidate> v3; std::vector<vt::Placed> m, t;
    v3.push_back({"Spring", 100, 100, 0, 80, vt::LB_POINT, 0, 4}); v3.push_back({"Gate", 103, 101, 0, 20, vt::LB_POINT, 0, 4}); v3.push_back({"Peak", 240, 111, 0, 55, vt::LB_PEAK, 0, 0});
    vt::placeLabels(v3, 480, 222, {{230, 101, 250, 121}}, m, t);
    expect(m.size() == 1 && !strcmp(m[0].c->text, "Spring") && t.size() == 1, "overlapping and covered markers are dropped, the important one stays"); }
  // names run along their line, never upside down
  expect(vt::uprightAngle(0) == 0 && vt::uprightAngle(180) == 0 && vt::uprightAngle(135) == -45 && vt::uprightAngle(-135) == 45 && vt::uprightAngle(90) == 90 && vt::uprightAngle(-90) == 90, "angles are turned the readable way");
  { vt::Stretch s; for (int i = 0; i < 10; i++) s.add(100 + i * 10, 50 + (i % 2), 110 + i * 10, 50 + ((i + 1) % 2)); s.add(200, 50, 200, 80); s.flush();
    expect(fabsf(s.best - 100) < 2 && fabsf(s.bx - 150) < 1 && fabsf(s.bAngle) < 2, "many nearly straight pieces make one stretch; a corner ends it"); }
  { vt::Stretch s; s.add(300, 100, 240, 160); s.flush(); expect(fabsf(s.bAngle + 45) < 0.1f, "drawn right to left, still reads left to right"); }
  { std::vector<vt::Candidate> v4; std::vector<vt::Placed> m, t;
    vt::addCandidate(v4, "Up Street", 100, 100, 120, 48, vt::LB_ROAD, 90); vt::addCandidate(v4, "Next Street", 120, 100, 120, 48, vt::LB_ROAD, 90);
    vt::addCandidate(v4, "Corner Street", 300, 8, 120, 48, vt::LB_ROAD, 90); vt::placeLabels(v4, 480, 222, {}, m, t);
    expect(t.size() == 2 && t[0].angle == 90, "side by side vertical names both fit; one that would leave the screen is left out"); }
  { std::vector<vt::Candidate> v5; std::vector<vt::Placed> m, t; v5.push_back({" ", 100, 100, 0, 70, vt::LB_POINT, 0, 13}); vt::placeLabels(v5, 480, 222, {}, m, t);
    expect(m.size() == 1 && t.empty(), "a parking symbol stands without a name"); }
  { int nb; const vt::Badge *B = vt::badges(nb); bool peak = false, gate = false, ok = true; for (int i = 1; i < nb; i++) { if (!strcmp(B[i].kind, "peak")) peak = true; if (!strcmp(B[i].kind, "gate")) gate = true; if (!B[i].letters[0]) ok = false; }
    expect(!peak && !gate && ok, "peaks never get a symbol; kinds without one are left out"); }
  { std::vector<vt::Candidate> v6; std::vector<vt::Placed> m, t; vt::addCandidate(v6, "Ridge Trail", 200, 100, 150, 50, vt::LB_TRAIL, 0); vt::placeLabels(v6, 480, 222, {}, m, t);
    expect(t.size() == 1 && t[0].x == 200 && t[0].y == 90, "a trail name goes above its trail");
    vt::placeLabels(v6, 480, 222, {{150, 80, 250, 94}}, m, t); expect(t.size() == 1 && t[0].y == 110, "or below, when above is taken");
    v6[0].angle = 90; v6[0].y = 110; vt::placeLabels(v6, 480, 222, {}, m, t); expect(t.size() == 1 && t[0].x == 210 && t[0].y == 110, "beside a trail that runs up the screen, still parallel");
    std::vector<vt::Candidate> v7; vt::addCandidate(v7, "Main St", 200, 100, 150, 48, vt::LB_ROAD, 0); vt::placeLabels(v7, 480, 222, {}, m, t); expect(t.size() == 1 && t[0].y == 100, "a street name stays on its street"); }
  { std::vector<vt::Candidate> v8; std::vector<vt::Placed> m, t; v8.push_back({"Spring", 200, 100, 0, 80, vt::LB_POINT, 0, 4}); vt::placeLabels(v8, 480, 222, {}, m, t);
    expect(t.size() == 1 && t[0].x == 200 - 18 && t[0].y == 109, "a point's name is centred below its marker");
    vt::placeLabels(v8, 480, 222, {{180, 110, 220, 120}}, m, t); expect(t.size() == 1 && t[0].x == 182 && t[0].y == 83, "or centred above it"); }
  { char o[28]; vt::shortName(o, sizeof o, "Post Street"); expect(!strcmp(o, "Post Street"), "a short name is left alone");
    vt::shortName(o, sizeof o, "Japanese American Internment Memorial"); expect(!strcmp(o, "Japanese American..."), "cut at a word");
    vt::shortName(o, sizeof o, "Supercalifragilisticexpialidocious"); expect(strlen(o) == 22 && !strcmp(o + 19, "..."), "one long word is cut in the middle");
    vt::shortName(o, sizeof o, "California and Powell streets"); expect(strlen(o) <= 22 && !strcmp(o, "California and..."), "no space before the dots"); }
  { std::vector<vt::Candidate> v9; std::vector<vt::Placed> m, t;
    v9.push_back({"Old Statue", 200, 96, 0, 90, vt::LB_POINT, 0, 7}); v9[0].prio = 46; vt::addCandidate(v9, "Main Street", 200, 100, 150, 48, vt::LB_ROAD, 0);
    vt::placeLabels(v9, 480, 222, {}, m, t); expect(t.size() == 1 && !strcmp(t[0].c->text, "Main Street") && m.empty(), "a street name wins over a city landmark in the same place"); }
  { std::vector<vt::Candidate> va; std::vector<vt::Placed> m, t;
    va.push_back({"Trailhead", 200, 100, 0, 90, vt::LB_POINT, 0, 2}); vt::addCandidate(va, "Main Street", 200, 100, 150, 56, vt::LB_ROAD, 0);
    vt::placeLabels(va, 480, 222, {}, m, t); expect(m.size() == 1 && !strcmp(m[0].c->text, "Trailhead"), "a trailhead keeps its place"); }
  { std::vector<vt::Candidate> vb; std::vector<vt::Placed> m, t; static char nm[6][8];
    for (int i = 0; i < 6; i++) { vt::Candidate c{}; snprintf(c.text, sizeof c.text, "Site %d", i); c.x = 60 + i * 70; c.y = 100; c.prio = 46; c.kind = vt::LB_POINT; c.badge = 7; vb.push_back(c); }
    vt::placeLabels(vb, 480, 222, {}, m, t); expect(m.size() == 6 && t.size() == 3, "at most three landmark names; their markers all stay"); (void)nm; }
  { std::vector<vt::Candidate> j;                                          // a street in four short pieces, one a block
    for (int i = 0; i < 4; i++) vt::addRuns(j, "Third Street", {{100.f + i * 33, 50, 130.f + i * 33, 50}}, 48, vt::LB_ROAD);
    vt::joinRuns(j); expect(j.size() == 1 && fabsf(j[0].len - 129) < 0.5f && fabsf(j[0].x - 164.5f) < 0.5f && j[0].angle == 0, "pieces in a straight line are one stretch");
    std::vector<vt::Candidate> k; vt::addRuns(k, "Divided Way", {{100, 50, 140, 50}, {141, 62, 181, 62}}, 48, vt::LB_ROAD); vt::joinRuns(k); expect(fabsf(k[0].len - 40) < 0.5f, "the other side of a divided road stays separate");
    std::vector<vt::Candidate> g; vt::addRuns(g, "Gap Road", {{100, 50, 140, 50}, {170, 50, 220, 50}}, 48, vt::LB_ROAD); vt::joinRuns(g); expect(fabsf(g[0].len - 50) < 0.5f && fabsf(g[0].x - 195) < 0.5f, "a real gap is not bridged");
    std::vector<vt::Candidate> c2; vt::addRuns(c2, "Corner St", {{100, 50, 150, 50}, {150, 50, 150, 130}}, 48, vt::LB_ROAD); vt::joinRuns(c2); expect(fabsf(c2[0].len - 80) < 0.5f && c2[0].angle == 90, "round a corner: the longer side"); }
  { std::vector<vt::Candidate> sl; std::vector<vt::Placed> m, t; vt::addCandidate(sl, "Long Street", 200, 100, 200, 48, vt::LB_ROAD, 0);
    vt::placeLabels(sl, 480, 222, {{180, 90, 220, 110}}, m, t); expect(t.size() == 1 && t[0].y == 100 && abs(t[0].x - 200) > 40, "a name slides along its street to find room");
    std::vector<vt::Candidate> ed; vt::addCandidate(ed, "Edge Street", 34, 100, 54, 48, vt::LB_ROAD, 0); vt::placeLabels(ed, 480, 222, {}, m, t); expect(t.size() == 1 && t[0].x > 34 && t[0].x <= 40, "and slides in from the screen edge"); }
  { auto ab = [](const char *in, const char *want) { char b[64]; snprintf(b, sizeof b, "%s", in); vt::abbreviateStreet(b); if (strcmp(b, want)) printf("  got '%s' for '%s'\n", b, in); return strcmp(b, want) == 0; };
    expect(ab("Sutter Street", "Sutter St") && ab("South 2nd Street", "S 2nd St") && ab("Heritage Trail", "Heritage Tr") && ab("Saratoga Avenue", "Saratoga Ave"), "road words shortened");
    expect(ab("Court Street", "Court St") && ab("Trail Ridge Road", "Trail Ridge Rd") && ab("Avenue of the Stars", "Avenue of the Stars") && ab("Broadway", "Broadway") && ab("Street", "Street"), "only the type word at the end");
    expect(ab("North Road", "North Rd") && ab("Main Street North", "Main St N") && ab("West Valley Freeway", "W Valley Fwy") && ab("The Alameda", "The Alameda") && ab("Maiden Lane", "Maiden Ln"), "directions"); }
  { Rec a, b; vt::View vv{lat, lon, 14, 0, 0, 0, 480, 222}; vt::DrawCount cc; vt::drawPass(vv, vt::PASS_TRAIL_CASING, tile.data(), tile.size(), 2637, 6342, a, cc);
    expect(a.s.empty(), "no trail edge unless asked for");
    expect(!strcmp(vt::passLayer(vt::PASS_TRAIL_CASING), "trails_osm") && vt::passUsesRoadFile(vt::PASS_TRAIL_CASING) && vt::PASS_TRAIL_CASING + 1 == vt::PASS_TRAIL, "the edge is drawn just under the trails"); }
  expect(vt::numberOnlyName("Forest Route 3N30") && vt::numberOnlyName("FS 4N02") && vt::numberOnlyName("N/A") && !vt::numberOnlyName("Forest Road") && !vt::numberOnlyName("FS 12 Ridge") && !vt::numberOnlyName("Main Street"), "route numbers are not names");
  { char o[28]; vt::asciiName(o, sizeof o, "Ca\xc3\xb1" "ada Rd", 10); expect(!strcmp(o, "Canada Rd"), "accents are dropped"); vt::asciiName(o, 6, "Longer name", 11); expect(!strcmp(o, "Longe"), "cut to fit"); }
  { float a = -100, b = 50, c2 = 100, d = 50; expect(vt::clipSegment(a, b, c2, d, 0, 0, 480, 222) && a == 0 && c2 == 100, "a segment is cut at the edge"); float e = -10, f = -10, g = -5, h2 = 300; expect(!vt::clipSegment(e, f, g, h2, 0, 0, 480, 222), "off the screen"); }
  { auto sl = [](const char *s) { vt::Slice x; x.p = (const uint8_t *)s; x.n = strlen(s); return x; };
    expect(vt::poiRule(sl("parking"))->zoom == 14 && vt::poiRule(sl("trailhead"))->prio == 90 && !vt::poiRule(sl("peak")), "point rules"); }
  printf(fails ? "%d FAILED\n" : "all vector drawing tests passed\n", fails); return fails ? 1 : 0;
}
