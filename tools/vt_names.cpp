// Mac check: why are street and trail names left out? Runs the pager's drawing code (src/vrender.h) over test views and the drive route and
// sorts every name that the zoom rules allow and that is in sight into: written; stretch too short; would leave the screen; overlaps. For
// the "too short" ones it also asks: would joining that name's visible pieces ACROSS the map's separate road pieces have made it long enough?
//   c++ -O2 -std=c++17 -Isrc tools/vt_names.cpp -lz -o vt_names    (same arguments as vt_bench)
#include <cstdio>
#include <map>
#include <string>
#include <zlib.h>
#include "vrender.h"
static bool rd(void *f, uint64_t at, uint32_t n, uint8_t *to) { return fseeko((FILE *)f, (off_t)at, SEEK_SET) == 0 && fread(to, 1, n, (FILE *)f) == n; }
static bool gunzip(const uint8_t *in, size_t n, std::vector<uint8_t> &out) {
  size_t s = vt::gzipStart(in, n); if (!s) return false; out.resize(vt::gzipSize(in, n));
  z_stream z = {}; if (inflateInit2(&z, -15) != Z_OK) return false;
  z.next_in = (Bytef *)(in + s); z.avail_in = (uInt)(n - s - 8); z.next_out = out.data(); z.avail_out = (uInt)out.size();
  int r = inflate(&z, Z_FINISH); inflateEnd(&z); return r == Z_STREAM_END;
}
struct Null { void segment(float, float, float, float, const vt::Style &) {} };
struct Seg { float x0, y0, x1, y1; };
// The longest straight run that can be made from all of a name's visible segments, whatever piece or tile they came from: from each segment,
// take every other one lying along the same line (within `off` pixels and the usual bend), and follow them while the gaps stay small.
static float joined(const std::vector<Seg> &s) {
  float best = 0;
  for (const Seg &a : s) {
    float dx = a.x1 - a.x0, dy = a.y1 - a.y0, l = sqrtf(dx * dx + dy * dy); if (l < 0.5f) continue; float ux = dx / l, uy = dy / l;
    std::vector<std::pair<float, float>> on;
    for (const Seg &b : s) {
      auto off = [&](float x, float y) { return fabsf((x - a.x0) * uy - (y - a.y0) * ux); };
      if (off(b.x0, b.y0) > 4 || off(b.x1, b.y1) > 4) continue;
      float t0 = (b.x0 - a.x0) * ux + (b.y0 - a.y0) * uy, t1 = (b.x1 - a.x0) * ux + (b.y1 - a.y0) * uy;
      on.push_back({std::min(t0, t1), std::max(t0, t1)});
    }
    std::sort(on.begin(), on.end());
    float lo = on[0].first, hi = on[0].second;
    for (auto &p : on) { if (p.first > hi + 6) { best = std::max(best, hi - lo); lo = p.first; hi = p.second; } else hi = std::max(hi, p.second); }
    best = std::max(best, hi - lo);
  }
  return best;
}
int main(int argc, char **argv) {
  if (argc < 5) { fprintf(stderr, "usage: vt_names terrain roadsA roadsB route.csv\n"); return 1; }
  FILE *f[3]; vt::PmTiles t[3];
  for (int i = 0; i < 3; i++) { f[i] = fopen(argv[1 + i], "rb"); if (!f[i] || !t[i].open(rd, f[i], gunzip)) { fprintf(stderr, "cannot open %s\n", argv[1 + i]); return 1; } }
  struct Pt { double lat, lon, crs; }; std::vector<Pt> drive; FILE *r = fopen(argv[4], "r"); char line[200]; int ln = 0;
  while (r && fgets(line, sizeof line, r)) { long ms; double la, lo, c, k; if (sscanf(line, "%ld,%lf,%lf,%lf,%lf", &ms, &la, &lo, &c, &k) == 5 && ln++ % 3 == 0) drive.push_back({la, lo, c < 0 ? 0 : c}); }
  auto turns = [](double la, double lo) { std::vector<Pt> v; for (int k = 0; k < 8; k++) v.push_back({la, lo, k * 45.0}); return v; };
  std::vector<std::pair<const char *, std::vector<Pt>>> sets = {{"your drive", drive}, {"San Francisco", turns(37.7890, -122.4050)}, {"San Jose", turns(37.3350, -121.8900)}};
  std::map<std::pair<int, std::pair<int, int>>, std::vector<uint8_t>> cache;
  auto tile = [&](int file, int x, int y) -> const std::vector<uint8_t> & { auto key = std::make_pair(file, std::make_pair(x, y)); auto it = cache.find(key); if (it != cache.end()) return it->second; std::vector<uint8_t> d; if (!t[file].tile(14, x, y, d)) d.clear(); return cache[key] = std::move(d); };
  auto roadFile = [](int x) { return (x + 0.5) / 16384.0 * 360.0 - 180.0 < -122.0 ? 2 : 1; };
  for (auto &set : sets) for (int zoom : {15, 16, 17}) {
    double frames = set.second.size(), allowed = 0, written = 0, tooShort = 0, edge = 0, overlap = 0, saved = 0;
    std::map<std::string, int> examples;
    for (auto &p : set.second) {
      vt::View v{p.lat, p.lon, zoom, p.crs, 0, 0, 480, 222};
      int tx0, ty0, tx1, ty1; vt::tileRange(v, tx0, ty0, tx1, ty1); vt::DrawCount c; Null paint; std::vector<vt::Candidate> cand;
      std::map<std::string, std::vector<Seg>> segs;                             // every visible segment of each allowed name
      for (int pass = 0; pass < vt::PASS_COUNT; pass++) for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) {
        const auto &d = tile(vt::passUsesRoadFile(pass) ? roadFile(tx) : 0, tx, ty); if (d.empty()) continue;
        vt::drawPass(v, pass, d.data(), d.size(), tx, ty, paint, c, &cand);
        if (pass != vt::PASS_ROAD_FILL && pass != vt::PASS_TRAIL) continue;
        double cx, cy; vt::worldPx(v.lat, v.lon, v.zoom, cx, cy); double sz = 256.0 * (1 << (zoom - 14)), a = -v.headingDeg * 3.14159265358979 / 180; float co = cos(a), si = sin(a);
        float ox = tx * sz - cx, oy = ty * sz - cy;
        vt::forEachLayer(d.data(), d.size(), [&](const vt::Layer &L) {
          float k = sz / L.extent; vt::RoadKeys keys; keys.find(L);
          for (auto &fs : L.features) {
            vt::Feature ft = vt::feature(fs); if (ft.type == 1) continue;
            vt::RoadInfo ri; if (pass == vt::PASS_ROAD_FILL) ri = vt::roadInfo(L, keys, ft);
            vt::Style st; if (!vt::styleFor(pass, zoom, true, L, ft, ri, st)) continue;
            char name[28]; uint8_t pr; if (!vt::lineName(pass, zoom, L, ft, ri, name, sizeof name, pr)) continue;
            float px = 0, py = 0; auto place = [&](int32_t x, int32_t y, float &X, float &Y) { float dx = ox + x * k, dy = oy + y * k; X = 240 + dx * co - dy * si; Y = 111 + dx * si + dy * co; };
            vt::forEachPoint(ft, [&](int32_t x, int32_t y) { place(x, y, px, py); }, [&](int32_t x, int32_t y) { float X, Y; place(x, y, X, Y); float a0 = px, b0 = py, a1 = X, b1 = Y; if (vt::clipSegment(a0, b0, a1, b1, 0, 0, 480, 222)) segs[name].push_back({a0, b0, a1, b1}); px = X; py = Y; }, [] {});
          }
        }, vt::passLayer(pass));
      }
      for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) { const auto &d = tile(roadFile(tx), tx, ty); if (!d.empty()) vt::collectPoints(v, d.data(), d.size(), tx, ty, cand); }
      std::vector<vt::Placed> marks, texts; vt::placeLabels(cand, 480, 222, {{230, 100, 251, 122}}, marks, texts);
      for (auto &cd : cand) {
        if (cd.kind != vt::LB_ROAD && cd.kind != vt::LB_TRAIL) continue;
        allowed++;
        bool done = false; for (auto &x : texts) if (x.c == &cd) done = true;
        if (done) { written++; continue; }
        int tw = 6 * (int)strlen(cd.text);
        if (cd.len < tw * 0.7f || cd.len < 24) { tooShort++; float j = joined(segs[cd.text]); if (j >= tw * 0.7f && j >= 24) { saved++; examples[cd.text]++; } continue; }
        std::vector<vt::Candidate> alone = {cd}; std::vector<vt::Placed> m2, t2; vt::placeLabels(alone, 480, 222, {}, m2, t2);
        if (t2.empty()) edge++; else overlap++;
      }
    }
    printf("%-14s z%d: per screen %4.1f names allowed and in sight -> written %4.1f | too short %4.1f (of these long enough if pieces were joined: %4.1f) | off the edge %4.1f | overlap %4.1f\n",
           set.first, zoom, allowed / frames, written / frames, tooShort / frames, saved / frames, edge / frames, overlap / frames);
    if (zoom == 15 && std::string(set.first) == "San Francisco") { printf("      e.g. rejected as too short although the street is long enough:"); int n = 0; for (auto &e : examples) { if (n++ < 8) printf(" %s;", e.first.c_str()); } printf("\n"); }
  }
}
