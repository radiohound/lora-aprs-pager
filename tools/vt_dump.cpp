// Mac check: read tiles with src/vtiles.h and print, per layer, the number of features and sums over their points. tools/check_vtiles.py
// compares this with the Python readers on the same tiles.   c++ -std=c++17 -Isrc tools/vt_dump.cpp -lz -o vt_dump
#include <cstdio>
#include <cstdlib>
#include <string>
#include <zlib.h>
#include "vtiles.h"
static bool rd(void *f, uint64_t at, uint32_t n, uint8_t *to) { return fseeko((FILE *)f, (off_t)at, SEEK_SET) == 0 && fread(to, 1, n, (FILE *)f) == n; }
static bool gunzip(const uint8_t *in, size_t n, std::vector<uint8_t> &out) {
  size_t s = vt::gzipStart(in, n); if (!s) return false;
  out.resize(vt::gzipSize(in, n));
  z_stream z = {}; if (inflateInit2(&z, -15) != Z_OK) return false;
  z.next_in = (Bytef *)(in + s); z.avail_in = (uInt)(n - s - 8); z.next_out = out.data(); z.avail_out = (uInt)out.size();
  int r = inflate(&z, Z_FINISH); inflateEnd(&z);
  return r == Z_STREAM_END && z.total_out == out.size();
}
int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "usage: vt_dump file.pmtiles z/x/y ...\n"); return 1; }
  FILE *f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 1; }
  vt::PmTiles t; if (!t.open(rd, f, gunzip)) { fprintf(stderr, "not a PMTiles v3 file\n"); return 1; }
  for (int i = 2; i < argc; i++) {
    int z, x, y; if (sscanf(argv[i], "%d/%d/%d", &z, &x, &y) != 3) continue;
    std::vector<uint8_t> data;
    if (!t.tile(z, x, y, data)) { printf("%s missing\n", argv[i]); continue; }
    printf("%s bytes %zu\n", argv[i], data.size());
    vt::forEachLayer(data.data(), data.size(), [&](const vt::Layer &L) {
      long long sx = 0, sy = 0, pts = 0, cls = 0;
      for (auto &s : L.features) {
        vt::Feature ft = vt::feature(s);
        auto add = [&](int32_t a, int32_t b) { sx += a; sy += b; pts++; };
        if (ft.type != 1) vt::forEachPoint(ft, add, add, [] {});
        double num; vt::Slice text; if (vt::property(L, ft, "class", num, text)) cls += text.n;
      }
      printf("  %.*s %zu %lld %lld %lld %lld\n", (int)L.name.n, (const char *)L.name.p, L.features.size(), pts, sx, sy, cls);
    });
  }
  return 0;
}
