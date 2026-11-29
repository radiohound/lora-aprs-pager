// Mac preview of the public base map (src/vbase.h): one view, drawn with the pager's rules and name placing. Writes the lines and water as a
// PPM picture and the names and markers as a text list (tools/vt_preview.py puts them on). The line drawing and lettering here are simpler
// than on the pager: it shows what is drawn and where the names go, not the exact look.
//   c++ -O2 -std=c++17 -Isrc tools/vt_preview.cpp -lz -o vt_preview
//   vt_preview base.pmtiles lat lon zoom heading picture.ppm labels.txt
#include <cstdio>
#include <cstdlib>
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
static const int W = 480, H = 222;
struct Picture {
  std::vector<uint8_t> px = std::vector<uint8_t>(W * H * 3);
  void dot(int x, int y, uint32_t c) { if (x < 0 || y < 0 || x >= W || y >= H) return; uint8_t *p = &px[(y * W + x) * 3]; p[0] = c >> 16; p[1] = c >> 8; p[2] = c; }
  void span(int a, int b, int y, uint32_t c) { for (int x = a; x <= b; x++) dot(x, y, c); }
  void segment(float x0, float y0, float x1, float y1, const vt::Style &st) {
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy); int steps = (int)(len * 2) + 1; int w = st.width < 1 ? 1 : st.width;
    for (int i = 0; i <= steps; i++) { float t = (float)i / steps; if (st.dash && ((int)(t * len) / st.dash) % 2) continue; float cx = x0 + dx * t, cy = y0 + dy * t;
      for (int a = 0; a < w; a++) for (int b = 0; b < w; b++) dot((int)lroundf(cx + a - (w - 1) / 2.0f), (int)lroundf(cy + b - (w - 1) / 2.0f), st.rgb); }
  }
};
int main(int argc, char **argv) {
  if (argc < 8) { fprintf(stderr, "usage: vt_preview base.pmtiles lat lon zoom heading picture.ppm labels.txt\n"); return 1; }
  FILE *f = fopen(argv[1], "rb"); vt::PmTiles map; if (!f || !map.open(rd, f, gunzip)) { fprintf(stderr, "cannot open %s\n", argv[1]); return 1; }
  vt::View v{atof(argv[2]), atof(argv[3]), atoi(argv[4]), atof(argv[5]), 0, 0, W, H}; v.base = true;
  Picture pic; for (int y = 0; y < H; y++) pic.span(0, W - 1, y, 0xE9E8E0);
  int tx0, ty0, tx1, ty1; vt::tileRange(v, tx0, ty0, tx1, ty1);
  std::vector<std::vector<uint8_t>> tiles; std::vector<std::pair<int, int>> at; size_t biggest = 0;
  for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) { std::vector<uint8_t> d; if (map.tile(v.dataZoom(), tx, ty, d)) { if (d.size() > biggest) biggest = d.size(); tiles.push_back(std::move(d)); at.push_back({tx, ty}); } }
  size_t whole = 0, kept = 0; for (auto &d : tiles) { whole += d.size(); if (!getenv("VT_WHOLE")) vt::keepBaseLayers(d); kept += d.size(); }   // as the pager keeps them
  printf("unpacked %zu KB, kept %zu KB; ", whole / 1024, kept / 1024);
  vt::DrawCount count; std::vector<vt::Candidate> cand;
  for (size_t i = 0; i < tiles.size(); i++) vt::drawBaseAreas(v, tiles[i].data(), tiles[i].size(), at[i].first, at[i].second, pic, count);
  for (int pass = 0; pass < vt::PASS_COUNT; pass++) for (size_t i = 0; i < tiles.size(); i++) vt::drawPass(v, pass, tiles[i].data(), tiles[i].size(), at[i].first, at[i].second, pic, count, &cand);
  for (size_t i = 0; i < tiles.size(); i++) vt::collectPoints(v, tiles[i].data(), tiles[i].size(), at[i].first, at[i].second, cand);
  vt::dropTrailTwins(cand);
  std::vector<vt::Box> keep = {{233, 104, 248, 119}};
  std::vector<vt::Place> places, shownPlaces; std::vector<vt::Shield> signs, shownSigns;
  if (v.zoom <= vt::WIDE_MOST) { for (size_t i = 0; i < tiles.size(); i++) vt::collectWide(v, tiles[i].data(), tiles[i].size(), at[i].first, at[i].second, places, signs);
    vt::placeWide(places, signs, v.zoom, W, H, keep, shownPlaces, shownSigns); }
  std::vector<vt::Placed> marks, names; vt::placeLabels(cand, W, H, keep, marks, names);
  vt::dropBarePeaks(marks, names);
  FILE *o = fopen(argv[6], "wb"); fprintf(o, "P6\n%d %d\n255\n", W, H); fwrite(pic.px.data(), 1, pic.px.size(), o); fclose(o);
  FILE *l = fopen(argv[7], "w"); int nb; const vt::Badge *B = vt::badges(nb);
  for (auto &m : marks) fprintf(l, "mark\t%d\t%d\t%d\t%s\t%06x\n", m.x, m.y, m.c->kind == vt::LB_PEAK, m.c->kind == vt::LB_PEAK ? "x" : B[m.c->badge].letters, m.c->kind == vt::LB_PEAK ? 0 : B[m.c->badge].rgb);
  for (auto &t : names) if (t.c->text[0] != ' ') fprintf(l, "name\t%d\t%d\t%.1f\t%d\t%d\t%s\n", t.x, t.y, t.angle, t.c->kind, t.c->prio, t.c->text);
  for (auto &p : shownPlaces) fprintf(l, "place\t%d\t%d\t%d\t%s\n", (int)p.x, (int)p.y, p.big, p.text);
  for (auto &q : shownSigns) fprintf(l, "shield\t%d\t%d\t%d\t%s\n", (int)q.x, (int)q.y, q.style, q.text);
  fclose(l);
  printf("%zu signs, %zu places; ", shownSigns.size(), shownPlaces.size());
  printf("%zu tiles, largest %zu KB, %lu pieces, %zu names\n", tiles.size(), biggest / 1024, count.segments, names.size());
}
