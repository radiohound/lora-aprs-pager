// Shaded terrain where there is no picture for the zoom being drawn: a piece of a coarser tile, enlarged. 10 m elevation data holds no more
// than a zoom 14 picture shows, so such terrain is only needed up to 14 and is enlarged for 15 to 17. Plain C++, tested in
// test/host/test_vterrain.cpp.
#pragma once
#include <stdint.h>

namespace vt {

static const int TERRAIN_MOST_UP = 3;           // at most this many zoom levels (8 times): 14 serves 17
static const int TERRAIN_SIDE = 256;

// Pixels are the pager's: RGB565 with the two bytes swapped. The pictures are grey, and the six green bits are the finest measure of it.
inline int greyOf(uint16_t stored) { uint16_t c = (uint16_t)((stored << 8) | (stored >> 8)); return (c >> 5) & 63; }
inline uint16_t pixelOfGrey(int g6) { uint16_t c = (uint16_t)(((g6 >> 1) << 11) | (g6 << 5) | (g6 >> 1)); return (uint16_t)((c << 8) | (c >> 8)); }

// Fills `to` (256 x 256) with the part of the tile `from`, `up` zoom levels out, that covers child (x, y): smoothly (each new pixel is
// weighed from the four old ones round its middle; at the tile's edge the outermost ones are repeated).
inline void enlargeTerrain(const uint16_t *from, int up, uint32_t x, uint32_t y, uint16_t *to) {
  const int parts = 1 << up, piece = TERRAIN_SIDE >> up;
  const int left = (int)(x & (parts - 1)) * piece, top = (int)(y & (parts - 1)) * piece;
  const int ONE = 2 * parts;                                    // positions in steps of 1/ONE of an old pixel
  uint16_t pix[64]; for (int g = 0; g < 64; g++) pix[g] = pixelOfGrey(g);
  int16_t xa[TERRAIN_SIDE], xb[TERRAIN_SIDE], xf[TERRAIN_SIDE];
  auto split = [&](int i, int base, int16_t &a, int16_t &b, int16_t &f) {
    int at = base * ONE + 2 * i + 1 - parts;                    // the new pixel's middle, measured from the middle of old pixel 0
    int lo = at >= 0 ? at / ONE : -1; int frac = at - lo * ONE;
    a = (int16_t)(lo < 0 ? 0 : lo); b = (int16_t)(lo + 1 > TERRAIN_SIDE - 1 ? TERRAIN_SIDE - 1 : lo + 1); f = (int16_t)frac;
  };
  for (int i = 0; i < TERRAIN_SIDE; i++) split(i, left, xa[i], xb[i], xf[i]);
  for (int j = 0; j < TERRAIN_SIDE; j++) {
    int16_t ya, yb, yf; split(j, top, ya, yb, yf);
    const uint16_t *r0 = from + ya * TERRAIN_SIDE, *r1 = from + yb * TERRAIN_SIDE;
    uint16_t *out = to + j * TERRAIN_SIDE;
    for (int i = 0; i < TERRAIN_SIDE; i++) {
      int above = greyOf(r0[xa[i]]) * (ONE - xf[i]) + greyOf(r0[xb[i]]) * xf[i];
      int below = greyOf(r1[xa[i]]) * (ONE - xf[i]) + greyOf(r1[xb[i]]) * xf[i];
      out[i] = pix[(above * (ONE - yf) + below * yf + ONE * ONE / 2) / (ONE * ONE)];
    }
  }
}
}  // namespace vt
