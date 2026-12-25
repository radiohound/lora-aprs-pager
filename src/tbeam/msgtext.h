// Word-wrapping a message onto the 21-character lines of the display. Plain C++, host-tested.
#pragma once
#include <string.h>

static const int WRAP_COLS = 21, WRAP_LINES = 4;

// Fills up to WRAP_LINES lines; returns how many. Words are kept whole unless one is longer than a line. Text that does not fit ends "..".
static inline int wrapText(const char *t, char out[WRAP_LINES][WRAP_COLS + 1]) {
  int n = 0; const char *p = t;
  while (n < WRAP_LINES) {
    while (*p == ' ') p++;
    if (!*p) break;
    int len = (int)strlen(p);
    if (len > WRAP_COLS) {
      len = WRAP_COLS;
      while (len > 0 && p[len] != ' ') len--;
      if (!len) len = WRAP_COLS;                       // one long word: cut it
    }
    memcpy(out[n], p, len); out[n][len] = 0; p += len; n++;
  }
  while (*p == ' ') p++;
  if (*p && n) { int l = (int)strlen(out[n - 1]); if (l > WRAP_COLS - 2) l = WRAP_COLS - 2; strcpy(out[n - 1] + l, ".."); }
  return n;
}
