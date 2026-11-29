#include <stdio.h>
#include <string.h>
#include "vfiles.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
static bool cell(double la, double lo, const char *want) { char c[10]; vt::gridCell(la, lo, c, sizeof c); if (strcmp(c, want)) printf("  got %s for %.3f %.3f\n", c, la, lo); return strcmp(c, want) == 0; }
int main() {
  expect(cell(37.19, -121.43, "n36w122") && cell(37.789, -122.405, "n36w124") && cell(38.01, -121.0, "n38w122"), "grid squares near the Bay Area");
  expect(cell(36.0, -122.0, "n36w122") && cell(35.999, -122.001, "n34w124"), "the edges belong to the square north and east of them");
  expect(cell(50.35, 7.6, "n50e006") && cell(-33.9, 151.2, "s34e150"), "other hemispheres");
  { double la, lo; vt::tileCentre(14, 2665, 6362, la, lo); expect(fabs(lo - (-121.4319)) < 0.02 && la > 37 && la < 38, "a tile's middle"); }
  { uint8_t h[127] = {0}; auto put = [&](int at, double v) { int32_t i = (int32_t)lround(v * 1e7); for (int k = 0; k < 4; k++) h[at + k] = (uint8_t)((uint32_t)i >> (8 * k)); };
    put(102, -121.569); put(106, 37.024); put(110, -121.300); put(114, 37.318);
    vt::Bounds b = vt::headerBounds(h); expect(b.contains(37.1875, -121.429) && !b.contains(37.5, -121.429) && !b.contains(37.1875, -121.6), "coverage from the header");
    // zoom 15: the tile holding the west edge counts although its middle is outside; the one west of it does not
    int x = (int)floor((-121.569 + 180.0) / 360.0 * 32768.0), y = 12724; double la, lo; vt::tileCentre(15, x, y, la, lo);
    expect(b.overlapsTile(15, x, y) && !b.overlapsTile(15, x - 1, y) && !b.overlapsTile(15, x, y - 400), "tiles on the edge of the coverage"); }
  printf(fails ? "%d FAILED\n" : "all vector file tests passed\n", fails); return fails ? 1 : 0;
}
