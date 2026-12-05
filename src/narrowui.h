// The look of the narrow screen's pages: dark page, rounded cards, a blue title bar, the chosen row in a brighter blue, smoothed letters.
#pragma once
#include <LovyanGFX.hpp>
#include "smoothfonts.h"

#define NC565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
static const uint16_t NC_PAGE = NC565(14, 16, 20), NC_CARD = NC565(32, 36, 44), NC_HEAD = NC565(22, 52, 110), NC_PICK = NC565(30, 100, 215);
static const uint16_t NC_SOFT = NC565(180, 190, 205), NC_DIM = NC565(125, 134, 152), NC_LINE = NC565(55, 62, 76), NC_KEY = NC565(70, 80, 98);
static const uint16_t NC_NOTE = NC565(255, 220, 60), NC_GOOD = NC565(80, 230, 110), NC_AMBER = NC565(150, 104, 0), NC_GREEN = NC565(16, 104, 40);
// Text in a smoothed font, its edges shaded toward bg; leaves the small built-in font chosen, which the rest of the drawing expects.
inline int ncText(lgfx::LovyanGFX &D, const lgfx::IFont *f, int x, int y, uint16_t fg, uint16_t bg, const char *t) {
  D.setTextSize(1); D.setFont(f); D.setTextColor(fg, bg); D.setCursor(x, y); D.print(t); int w = D.textWidth(t); D.setFont(&lgfx::fonts::Font0); return w;
}
inline int ncWidth(lgfx::LovyanGFX &D, const lgfx::IFont *f, const char *t) { D.setTextSize(1); D.setFont(f); int w = D.textWidth(t); D.setFont(&lgfx::fonts::Font0); return w; }
inline void ncRight(lgfx::LovyanGFX &D, const lgfx::IFont *f, int right, int y, uint16_t fg, uint16_t bg, const char *t) { ncText(D, f, right - ncWidth(D, f, t), y, fg, bg, t); }
inline void ncMiddle(lgfx::LovyanGFX &D, const lgfx::IFont *f, int cx, int y, uint16_t fg, uint16_t bg, const char *t) { ncText(D, f, cx - ncWidth(D, f, t) / 2, y, fg, bg, t); }
