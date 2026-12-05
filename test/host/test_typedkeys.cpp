// Host test for src/boards/tdeck/typedkeys.h.  Run:
//   c++ -std=c++17 -I src test/host/test_typedkeys.cpp -o /tmp/test_typedkeys && /tmp/test_typedkeys
#include <cstdio>
#include <string>
#include "textedit.h"
#include "boards/tdeck/typedkeys.h"

static int fails = 0;
static TextEdit::R type(TextEdit &t, uint8_t c) {
  uint8_t e[TYPED_MOST]; int n = typedKeys(c, e); TextEdit::R last = TextEdit::NONE;
  for (int i = 0; i < n; i++) { TextEdit::R r = t.feed(e[i] & 0x7F, e[i] & 0x80); if (r != TextEdit::NONE) last = r; }
  return last;
}
int main() {
  std::string unable;                                                      // printable characters the pager cannot type
  for (int c = 32; c < 127; c++) {
    TextEdit t; uint8_t e[TYPED_MOST];
    if (!typedKeys(c, e)) { unable += (char)c; continue; }
    type(t, c); type(t, 'a');                                              // the next letter shows that no Shift or Alt was left behind
    char want[3] = {(char)c, 'a', 0};
    if (std::string(t.buf) != want) { fails++; printf("FAIL: '%c' typed gives \"%s\"\n", c, t.buf); }
  }
  printf("characters with no pager key: %s\n", unable.c_str());
  TextEdit m; for (const char *p = "Hello K6 :) <3"; *p; p++) type(m, *p);
  if (std::string(m.buf) != "Hello K6 :) <3") { fails++; printf("FAIL: sentence gives \"%s\"\n", m.buf); }
  type(m, 8); if (std::string(m.buf) != "Hello K6 :) <") { fails++; printf("FAIL: backspace\n"); }
  if (type(m, 13) != TextEdit::ENTER) { fails++; printf("FAIL: enter\n"); }
  TextEdit call; call.callMode = true; for (const char *p = "n0call-9"; *p; p++) type(call, *p);
  if (std::string(call.buf) != "N0CALL-9") { fails++; printf("FAIL: call sign gives \"%s\"\n", call.buf); }
  uint8_t e[TYPED_MOST]; if (typedKeys(0, e) || typedKeys(200, e)) { fails++; printf("FAIL: not a character\n"); }
  printf(fails ? "%d FAILED\n" : "all typedkeys tests passed\n", fails);
  return fails ? 1 : 0;
}
