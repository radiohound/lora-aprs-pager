// Mac check for the vector map drawing: runs the same passes as the pager (src/vrender.h) over a route, without drawing. Prints a checksum of
// every line piece and every name it would write (to show that a speed change leaves the picture the same) and how long it took.
//   c++ -O2 -std=c++17 -Isrc tools/vt_bench.cpp -lz -o vt_bench
//   vt_bench terrain.pmtiles roads_west_of_-122.pmtiles roads_east.pmtiles route.csv        (route lines: ms,lat,lon,course,kmh)
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <map>
#include <zlib.h>
#include "vrender.h"
static bool rd(void *f, uint64_t at, uint32_t n, uint8_t *to) { return fseeko((FILE *)f, (off_t)at, SEEK_SET) == 0 && fread(to, 1, n, (FILE *)f) == n; }
static bool gunzip(const uint8_t *in, size_t n, std::vector<uint8_t> &out) {
  size_t s = vt::gzipStart(in, n); if (!s) return false;
  out.resize(vt::gzipSize(in, n));
  z_stream z = {}; if (inflateInit2(&z, -15) != Z_OK) return false;
  z.next_in = (Bytef *)(in + s); z.avail_in = (uInt)(n - s - 8); z.next_out = out.data(); z.avail_out = (uInt)out.size();
  int r = inflate(&z, Z_FINISH); inflateEnd(&z); return r == Z_STREAM_END;
}
static uint64_t H = 1469598103934665603ULL;
static void mix(const void *p, size_t n) { const uint8_t *b = (const uint8_t *)p; for (size_t i = 0; i < n; i++) H = (H ^ b[i]) * 1099511628211ULL; }
struct Hasher { void segment(float a, float b, float c, float d, const vt::Style &st) { int v[7] = {(int)lroundf(a * 8), (int)lroundf(b * 8), (int)lroundf(c * 8), (int)lroundf(d * 8), (int)st.rgb, st.width, st.dash}; mix(v, sizeof v); } };
int main(int argc, char **argv) {
  if (argc < 5) { fprintf(stderr, "usage: vt_bench terrain roadsA roadsB route.csv\n"); return 1; }
  FILE *f[3]; vt::PmTiles t[3];
  for (int i = 0; i < 3; i++) { f[i] = fopen(argv[1 + i], "rb"); if (!f[i] || !t[i].open(rd, f[i], gunzip)) { fprintf(stderr, "cannot open %s\n", argv[1 + i]); return 1; } }
  struct Pt { double lat, lon, crs; }; std::vector<Pt> route; FILE *r = fopen(argv[4], "r"); char line[200]; int ln = 0;
  while (r && fgets(line, sizeof line, r)) { long ms; double la, lo, c, k; if (sscanf(line, "%ld,%lf,%lf,%lf,%lf", &ms, &la, &lo, &c, &k) == 5 && ln++ % 3 == 0) route.push_back({la, lo, c < 0 ? 0 : c}); }
  const double places[3][2] = {{37.1875, -121.4290}, {37.7890, -122.4050}, {37.3350, -121.8900}};
  for (auto &p : places) for (int k = 0; k < 8; k++) route.push_back({p[0], p[1], k * 45.0});
  std::map<std::pair<int, std::pair<int, int>>, std::vector<uint8_t>> cache;
  auto tile = [&](int file, int z, int x, int y) -> const std::vector<uint8_t> & { auto key = std::make_pair(file, std::make_pair(x, y)); auto it = cache.find(key); if (it != cache.end()) return it->second; std::vector<uint8_t> d; if (!t[file].tile(z, x, y, d)) d.clear(); return cache[key] = std::move(d); };
  auto roadFile = [](int z, int x) { return (x + 0.5) / (double)(1UL << z) * 360.0 - 180.0 < -122.0 ? 2 : 1; };
  for (int zoom : {15, 16, 17}) for (int mode = 0; mode < 3; mode++) {                // everything, rules, rules + names
    H = 1469598103934665603ULL; unsigned long pieces = 0, nm = 0; double best = 1e9;
    for (int rep = 0; rep < 5; rep++) {
      auto t0 = std::chrono::steady_clock::now(); uint64_t h0 = 1469598103934665603ULL; H = h0; pieces = nm = 0;
      for (auto &p : route) {
        vt::View v{p.lat, p.lon, zoom, p.crs, 0, 0, 480, 222}; v.filter = mode != 0;
        int tx0, ty0, tx1, ty1; vt::tileRange(v, tx0, ty0, tx1, ty1); vt::DrawCount c; Hasher paint; std::vector<vt::Candidate> cand;
        for (int pass = 0; pass < vt::PASS_COUNT; pass++) for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) {
          const auto &d = tile(vt::passUsesRoadFile(pass) ? roadFile(14, tx) : 0, 14, tx, ty);
          if (!d.empty()) vt::drawPass(v, pass, d.data(), d.size(), tx, ty, paint, c, mode == 2 ? &cand : nullptr);
        }
        if (mode == 2) {
          for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) { const auto &d = tile(roadFile(14, tx), 14, tx, ty); if (!d.empty()) vt::collectPoints(v, d.data(), d.size(), tx, ty, cand); }
          std::vector<vt::Placed> marks, texts; vt::placeLabels(cand, 480, 222, {{230, 100, 251, 122}}, marks, texts);
          for (auto &m : marks) { int q[3] = {m.x, m.y, m.c->badge}; mix(q, sizeof q); }
          for (auto &m : texts) { int q[3] = {m.x, m.y, (int)lroundf(m.angle * 8)}; mix(q, sizeof q); mix(m.c->text, strlen(m.c->text)); }
          nm += texts.size();
        }
        pieces += c.segments;
      }
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); if (ms < best) best = ms;
    }
    printf("z%d %-14s checksum %016llx  %7lu pieces %5lu names  %7.2f ms for %zu frames\n", zoom, mode == 0 ? "everything" : mode == 1 ? "rules" : "rules + names", (unsigned long long)H, pieces, nm, best, route.size());
  }
  return 0;
}
