// The T-Deck keyboard sends typed characters; the application expects the pager's keys, pressed and released (src/keymap.h). This turns one
// character into the pager keys that type it: Shift tapped for a capital, Alt (and Shift) held for digits and symbols.
// Plain C++, tested against the pager's text field in test/host/test_typedkeys.cpp.
#pragma once
#include <stdint.h>
#include "../../keymap.h"

static const int TYPED_MOST = 6;                     // the longest: Alt down, Shift down, key down and up, Shift up, Alt up
static const uint8_t KEY_DOWN_BIT = 0x80;

inline uint8_t typedRawFor(const char (*layer)[10], char c) {
  for (int i = 0; i < 40; i++) if (layer[i / 10][i % 10] == c) return i == 9 ? KEY_P : (uint8_t)(i + 1);     // the last column's top key arrives as 97
  return 0;
}
// c: the character the keyboard sent (8 = Backspace, 13 = Enter). Fills out[] with events (bit 7 = pressed). Returns how many, 0 = no such key.
inline int typedKeys(uint8_t c, uint8_t out[TYPED_MOST]) {
  int n = 0;
  auto tap = [&](uint8_t raw) { out[n++] = raw | KEY_DOWN_BIT; out[n++] = raw; };
  if (c == 8) { tap(KEY_BACKSPACE); return n; }
  if (c == 13) { tap(KEY_ENTER); return n; }
  if (c == ' ') { tap(KEY_SPACE); return n; }
  if (c < 33 || c > 126) return 0;
  if (uint8_t raw = typedRawFor(KEYMAP_BASE, (char)c)) { tap(raw); return n; }
  if (c >= 'A' && c <= 'Z') if (uint8_t raw = typedRawFor(KEYMAP_BASE, (char)(c + 32))) { tap(KEY_SHIFT); tap(raw); return n; }
  if (uint8_t raw = typedRawFor(KEYMAP_SYMBOL, (char)c)) { out[n++] = KEY_ALT | KEY_DOWN_BIT; tap(raw); out[n++] = KEY_ALT; return n; }
  if (uint8_t raw = typedRawFor(KEYMAP_SYMBOL2, (char)c)) {
    out[n++] = KEY_ALT | KEY_DOWN_BIT; out[n++] = KEY_SHIFT | KEY_DOWN_BIT; tap(raw); out[n++] = KEY_SHIFT; out[n++] = KEY_ALT; return n;
  }
  return 0;                                           // a character the pager's keyboard cannot type
}
