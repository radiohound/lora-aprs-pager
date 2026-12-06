// The map credits shown at start-up and in Help: the text of the credits.txt files that come with the maps on the card, made to fit the
// screen. Plain C++, tested in test/host/test_credits.cpp.
#pragma once
#include <string>
#include <vector>

// The screen's font is plain ASCII: the copyright sign becomes "(c)", other signs outside ASCII are dropped or simplified.
inline std::string creditsAscii(const std::string &in) {
  std::string out;
  for (size_t i = 0; i < in.size(); i++) {
    unsigned char c = (unsigned char)in[i];
    if (c < 0x80) { if (c == '\t') out += ' '; else if (c == '\n' || c >= 32) out += (char)c; continue; }
    if (c == 0xC2 && i + 1 < in.size() && (unsigned char)in[i + 1] == 0xA9) { out += "(c)"; i++; continue; }
    if (c >= 0xF0) i += 3; else if (c >= 0xE0) { i += 2; out += '\''; } else { i += 1; out += '?'; }     // e.g. curly quotes and dashes
  }
  return out;
}
// Break `text` into lines of at most `cols` characters, at spaces where possible (a longer word, such as a web address, is cut).
// Stops after `most` lines; returns false when text was left over.
inline bool creditsWrap(const std::string &text, size_t cols, size_t most, std::vector<std::string> &lines) {
  std::string t = creditsAscii(text);
  size_t i = 0;
  while (i < t.size()) {
    if (lines.size() >= most) return false;
    size_t end = t.find('\n', i); if (end == std::string::npos) end = t.size();
    if (end - i <= cols) { lines.push_back(t.substr(i, end - i)); i = end + 1; continue; }
    size_t cut = t.rfind(' ', i + cols);
    if (cut == std::string::npos || cut <= i) { lines.push_back(t.substr(i, cols)); i += cols; }
    else { lines.push_back(t.substr(i, cut - i)); i = cut + 1; }
  }
  return true;
}

// The credits window scrolls by itself when the text is taller than the window: it waits at the top, then moves up a pixel at a time, and
// stays at the end. All in pixels and milliseconds.
static const unsigned long CREDITS_TOP_MS = 3000, CREDITS_PX_MS = 90, CREDITS_END_MS = 2000, CREDITS_MIN_MS = 5000, CREDITS_MOST_MS = 60000;
inline int creditsScroll(unsigned long ms, int textPx, int viewPx) {
  int most = textPx - viewPx; if (most <= 0 || ms <= CREDITS_TOP_MS) return 0;
  unsigned long p = (ms - CREDITS_TOP_MS) / CREDITS_PX_MS;
  return p >= (unsigned long)most ? most : (int)p;
}
// May the window close by itself? Not before everything has been in view (with a pause at the end) and never before 5 s (the T-Deck's start-up screen passes 3.75 s, to leave time for my call sign); then when there is a
// position. After a minute it closes anyway.
inline bool creditsMayClose(unsigned long ms, int textPx, int viewPx, bool haveFix, unsigned long minMs = CREDITS_MIN_MS) {
  if (ms >= CREDITS_MOST_MS) return true;
  unsigned long seen = textPx <= viewPx ? 0 : CREDITS_TOP_MS + (unsigned long)(textPx - viewPx) * CREDITS_PX_MS + CREDITS_END_MS;
  return haveFix && ms >= (seen > minMs ? seen : minMs);
}
