// The smoothed fonts (DejaVu Sans, edges shaded) used on the narrow screen. The letters are in smoothfonts_data.h; each size is read once
// and then chosen with setFont like a built-in font. Always give setTextColor a background colour: the edges are shaded toward it.
#pragma once
#include <LovyanGFX.hpp>
#include "smoothfonts_data.h"

struct SmoothFont {
  lgfx::PointerWrapper data; lgfx::VLWfont font; bool tried = false, ok = false;
  const lgfx::IFont *get(const uint8_t *vlw, const lgfx::IFont *otherwise) {      // otherwise: if there is no memory for its tables
    if (!tried) { tried = true; data.set(vlw); ok = font.loadFont(&data); }
    return ok ? (const lgfx::IFont *)&font : otherwise;
  }
};
inline const lgfx::IFont *smooth18() { static SmoothFont f; return f.get(SMOOTH18_VLW, &lgfx::fonts::DejaVu18); }
inline const lgfx::IFont *smooth13() { static SmoothFont f; return f.get(SMOOTH13_VLW, &lgfx::fonts::DejaVu12); }
inline const lgfx::IFont *smooth15b() { static SmoothFont f; return f.get(SMOOTH15B_VLW, &lgfx::fonts::DejaVu18); }
inline const lgfx::IFont *smooth20b() { static SmoothFont f; return f.get(SMOOTH20B_VLW, &lgfx::fonts::DejaVu18); }
inline const lgfx::IFont *smooth10() { static SmoothFont f; return f.get(SMOOTH10_VLW, &lgfx::fonts::DejaVu9); }
inline const lgfx::IFont *smooth12b() { static SmoothFont f; return f.get(SMOOTH12B_VLW, &lgfx::fonts::DejaVu12); }
inline const lgfx::IFont *smooth12() { static SmoothFont f; return f.get(SMOOTH12_VLW, &lgfx::fonts::DejaVu12); }
inline const lgfx::IFont *smooth11() { static SmoothFont f; return f.get(SMOOTH11_VLW, &lgfx::fonts::DejaVu9); }
