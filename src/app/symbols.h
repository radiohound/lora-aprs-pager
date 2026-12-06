// The APRS symbol icons, shared by the pager application and the T-Deck test. The firmware that includes this must embed src/symbols24.bin.
#pragma once
#include <LovyanGFX.hpp>
#include <algorithm>

// ---- APRS symbols: 24x24 icons (the size the T-Deck uses) baked into the firmware (src/symbols24.bin, made by tools/make_symbols.py from the aprs.fi set) ----
static const int ICON = 24;
extern const uint8_t symbolsBin[] asm("_binary_src_symbols24_bin_start");
// Draw the symbol centred on (cx, cy), alpha-blended over what is already in the frame buffer. Table '/' = primary, '\\' = alternate,
// and an overlay character (0-9, A-Z, or a-j in compressed packets for 0-9) = alternate symbol with that letter drawn on top (e.g. I& = iGate).
// Returns false when the code has no icon or the icon would run off the screen.
static void blendRec(uint16_t *px, const uint8_t *rec, int n = ICON * ICON) {      // n = pixels in the icon (24 x 24 symbols, 18 x 18 emoticons)
  // LovyanGFX reads and pushes uint16_t pixels BYTE-SWAPPED (swap565), while the icon files hold ordinary little-endian RGB565:
  // so swap each frame-buffer word before blending and swap the result back.
  auto sw = [](uint16_t v) { return (uint16_t)((v << 8) | (v >> 8)); };
  for (int k = 0; k < n; k++) {
    uint8_t a = rec[n * 2 + k];
    if (!a) continue;
    uint16_t fg = rec[k * 2] | (rec[k * 2 + 1] << 8);
    if (a == 255) { px[k] = sw(fg); continue; }
    uint16_t bg = sw(px[k]);
    int r = (((fg >> 11) & 31) * a + ((bg >> 11) & 31) * (255 - a)) / 255;
    int g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (255 - a)) / 255;
    int b = ((fg & 31) * a + (bg & 31) * (255 - a)) / 255;
    px[k] = sw((uint16_t)((r << 11) | (g << 5) | b));
  }
}
// The colour that stands for a symbol: the average of its icon's colours, counting the strongly coloured pixels most (so the black outline and the
// white do not turn every icon grey). Used for the small dots that stand for stations too close to show as icons. Returns false when the code has no icon.
static bool symbolColour(char table, char code, uint8_t &r, uint8_t &g, uint8_t &b) {
  int i = (int)code - 33; if (i < 0 || i >= 94) return false;
  const uint8_t *rec = symbolsBin + ((table == '/' ? 0 : 94) + i) * (ICON * ICON * 3);
  long sr = 0, sg = 0, sb = 0, sw = 0;
  for (int k = 0; k < ICON * ICON; k++) {
    const int a = rec[ICON * ICON * 2 + k]; if (a < 128) continue;
    const uint16_t c = rec[k * 2] | (rec[k * 2 + 1] << 8);
    const int pr = ((c >> 11) & 31) * 255 / 31, pg = ((c >> 5) & 63) * 255 / 63, pb = (c & 31) * 255 / 31;
    const int chroma = std::max(pr, std::max(pg, pb)) - std::min(pr, std::min(pg, pb)), wt = chroma * chroma / 8 + 1;      // strong colours count much more
    sr += (long)pr * wt; sg += (long)pg * wt; sb += (long)pb * wt; sw += wt;
  }
  if (!sw) return false;
  r = (uint8_t)(sr / sw); g = (uint8_t)(sg / sw); b = (uint8_t)(sb / sw); return true;
}
static bool drawSymbol(lgfx::LovyanGFX &D, int cx, int cy, char table, char code) {
  int i = (int)code - 33;
  if (i < 0 || i >= 94) return false;
  int x0 = cx - ICON / 2, y0 = cy - ICON / 2;
  if (x0 < 0 || y0 < 0 || x0 + ICON > D.width() || y0 + ICON > D.height()) return false;
  const int recSize = ICON * ICON * 3;
  char ov = table >= 'a' && table <= 'j' ? (char)('0' + (table - 'a')) : table;       // compressed packets send overlay digits as a-j
  bool overlay = (ov >= '0' && ov <= '9') || (ov >= 'A' && ov <= 'Z');
  uint16_t px[ICON * ICON];
  D.readRect(x0, y0, ICON, ICON, px);
  blendRec(px, symbolsBin + ((table == '/' ? 0 : 94) + i) * recSize);
  if (overlay) blendRec(px, symbolsBin + (2 * 94 + (ov - 33)) * recSize);
  D.pushImage(x0, y0, ICON, ICON, px);
  return true;
}
