// Host tests for src/vterrain.h.  Run:  c++ -std=c++17 -I src test/host/test_vterrain.cpp -o /tmp/test_vterrain && /tmp/test_vterrain
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "vterrain.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
int main() {
  bool back = true; for (int g = 0; g < 64; g++) if (vt::greyOf(vt::pixelOfGrey(g)) != g) back = false;
  expect(back, "grey to pixel and back");
  expect(vt::pixelOfGrey(63) == 0xFFFF && vt::pixelOfGrey(0) == 0, "white and black");
  std::vector<uint16_t> from(65536), to(65536);
  // a flat picture stays flat, whichever piece and however much
  for (auto &p : from) p = vt::pixelOfGrey(40);
  bool flat = true; for (int up = 1; up <= 3; up++) { vt::enlargeTerrain(from.data(), up, (1u << up) - 1, (1u << up) - 1, to.data()); for (auto p : to) if (vt::greyOf(p) != 40) flat = false; }
  expect(flat, "flat stays flat");
  // left half dark, right half light: each child shows its own half
  for (int j = 0; j < 256; j++) for (int i = 0; i < 256; i++) from[j * 256 + i] = vt::pixelOfGrey(i < 128 ? 10 : 50);
  vt::enlargeTerrain(from.data(), 1, 1000, 6, to.data()); expect(vt::greyOf(to[128 * 256 + 5]) == 10 && vt::greyOf(to[128 * 256 + 250]) == 10, "an even x is the left half");
  vt::enlargeTerrain(from.data(), 1, 1001, 6, to.data()); expect(vt::greyOf(to[128 * 256 + 5]) == 50 && vt::greyOf(to[128 * 256 + 250]) == 50, "an odd x is the right half");
  // top and bottom the same way
  for (int j = 0; j < 256; j++) for (int i = 0; i < 256; i++) from[j * 256 + i] = vt::pixelOfGrey(j < 128 ? 10 : 50);
  vt::enlargeTerrain(from.data(), 1, 0, 3, to.data()); expect(vt::greyOf(to[5 * 256 + 128]) == 50, "an odd y is the bottom half");
  // a slope comes out as a smooth slope: never down, and no step bigger than one shade
  for (int j = 0; j < 256; j++) for (int i = 0; i < 256; i++) from[j * 256 + i] = vt::pixelOfGrey(i / 4);
  for (int up = 1; up <= 3; up++) {
    vt::enlargeTerrain(from.data(), up, 0, 0, to.data()); bool smooth = true;
    for (int i = 1; i < 256; i++) { int d = vt::greyOf(to[i]) - vt::greyOf(to[i - 1]); if (d < 0 || d > 1) smooth = false; }
    int want = (255 >> up) / 4; expect(smooth && abs(vt::greyOf(to[255]) - want) <= 1, "a slope stays a smooth slope and covers the right piece");
  }
  // neighbouring children meet without a jump
  vt::enlargeTerrain(from.data(), 1, 0, 0, to.data()); int edge = vt::greyOf(to[255]);
  vt::enlargeTerrain(from.data(), 1, 1, 0, to.data()); expect(abs(vt::greyOf(to[0]) - edge) <= 1, "two children join up");
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
