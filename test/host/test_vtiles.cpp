#include <stdio.h>
#include <string>
#include "vtiles.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
int main() {
  // tile numbers, as the PMTiles specification lists them
  expect(vt::tileId(0, 0, 0) == 0 && vt::tileId(1, 0, 0) == 1 && vt::tileId(1, 0, 1) == 2 && vt::tileId(1, 1, 1) == 3 && vt::tileId(1, 1, 0) == 4 && vt::tileId(2, 0, 0) == 5, "tile numbers");
  const uint8_t v[] = {0xac, 0x02, 0x7f}; const uint8_t *p = v; expect(vt::varint(p, v + 3) == 300 && vt::varint(p, v + 3) == 127, "varint");
  // a directory: 3 entries, ids 5, 6, 10; the second follows straight on from the first (offset written as 0)
  const uint8_t dir[] = {3, 5, 1, 4, 1, 2, 0, 100, 50, 70, 1, 0, 200, 1};
  std::vector<vt::Entry> e; expect(vt::parseDirectory(dir, sizeof dir, e) && e.size() == 3 && e[0].id == 5 && e[1].id == 6 && e[2].id == 10, "directory ids");
  expect(e[0].offset == 0 && e[1].offset == 100 && e[2].offset == 199 && e[1].run == 2 && e[2].run == 0 && e[2].length == 70, "directory offsets, runs, lengths");
  // gzip header
  uint8_t gz[24] = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 3}; gz[20] = 42; expect(vt::gzipStart(gz, 24) == 10 && vt::gzipSize(gz, 24) == 42, "gzip start and size");
  gz[3] = 8; gz[10] = 'a'; gz[11] = 0; expect(vt::gzipStart(gz, 24) == 12, "gzip with a file name"); gz[0] = 0; expect(vt::gzipStart(gz, 24) == 0, "not gzip");
  // the line example of the Mapbox Vector Tile specification: (2,2) (2,10) (10,10), and a closed ring
  const uint8_t geom[] = {9, 4, 4, 18, 0, 16, 16, 0, 15};
  vt::Feature f; f.geometry.p = geom; f.geometry.n = sizeof geom; std::string got; char b[24];
  vt::forEachPoint(f, [&](int x, int y) { snprintf(b, sizeof b, "M%d,%d ", x, y); got += b; }, [&](int x, int y) { snprintf(b, sizeof b, "L%d,%d ", x, y); got += b; }, [&] { got += "Z"; });
  expect(got == "M2,2 L2,10 L10,10 Z", "geometry commands");
  // a made-up tile: one layer "roads", one line with class = "path" and order = 3
  const uint8_t tile[] = {0x1a, 49, 0x0a, 5, 'r','o','a','d','s', 0x12, 14, 0x12, 4, 0, 0, 1, 1, 0x18, 2, 0x22, 4, 9, 4, 4, 0,
                          0x1a, 5, 'c','l','a','s','s', 0x1a, 5, 'o','r','d','e','r', 0x22, 6, 0x0a, 4, 'p','a','t','h', 0x22, 2, 0x28, 3};
  int layers = 0;
  vt::forEachLayer(tile, sizeof tile, [&](const vt::Layer &L) {
    layers++; expect(L.name.is("roads") && L.features.size() == 1 && L.keys.size() == 2 && L.values.size() == 2 && L.extent == 4096, "layer");
    vt::Feature ft = vt::feature(L.features[0]); double n = 0; vt::Slice s;
    expect(ft.type == 2 && vt::property(L, ft, "class", n, s) && s.is("path"), "a text property");
    expect(vt::property(L, ft, "order", n, s) && n == 3 && !vt::property(L, ft, "name", n, s), "a number property, and a missing one");
  });
  expect(layers == 1, "one layer");
  vt::forEachLayer(tile, 20, [&](const vt::Layer &) {}); expect(true, "a cut-off tile does not crash");
  printf(fails ? "%d FAILED\n" : "all vector tile tests passed\n", fails); return fails ? 1 : 0;
}
