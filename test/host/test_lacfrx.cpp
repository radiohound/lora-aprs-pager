// Build with the codec: see the commands in the commit that added this file.
#include "../../src/lacfrx.h"
#include <cstdio>
#include <string>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static std::string bytes(const char *h) { std::string b; unsigned v; while (h[0] && sscanf(h, "%2x", &v) == 1) { b += (char)v; h += 2; } return b; }
// argv[1]: the reference vectors (test/vectors_hb3_v2.txt in the proposal repository): "<frame hex> <packet hex>" lines
int main(int argc, char **argv) {
  if (argc > 1) {
    FILE *v = fopen(argv[1], "r"); CHECK(v); static char line[2000]; int same = 0, total = 0;
    while (v && fgets(line, sizeof line, v)) {
      char a[900], b[900]; if (line[0] == '#' || sscanf(line, "%899s %899s", a, b) != 2) continue;
      const std::string want = a[0] == '-' ? "" : bytes(a), text = std::string("\x3c\xff\x01") + bytes(b);
      uint8_t out[256]; const size_t n = lacfrx::fromText((const uint8_t *)text.data(), text.size(), out, sizeof out);
      total++; if (std::string((char *)out, n) == want) same++;
    }
    printf("lacfrx: %d of %d reference vectors sent byte for byte\n", same, total); CHECK(total > 0 && same == total);
  }
  // the three transmissions of F4MLV's two-relay radio test of 15 December 2026 (his verify_air.py)
  const char *hex[3] = { "3cff0320822966f07000091100b45a3e4c41434633205445535420434841494e2041",
    "3cff0328822966f07000a02b8a85781100b45a3e4c41434633205445535420434841494e204138481a2481",
    "3cff0328822966f07000802b8a8578a00c67ea4c00b45a3e4c41434633205445535420434841494e204138481a245144082283" };
  const char *path[3] = { "WIDE1-1,WIDE2-1", "GENATX*,WIDE2-1", "GENATX,BALEST*" };
  for (int i = 0; i < 3; i++) {
    std::string f = bytes(hex[i]); char t[600]; hb3_info_t in; const int n = lacfrx::toText((const uint8_t *)f.data(), f.size(), t, sizeof t, &in);
    const std::string want = std::string("\x3c\xff\x01") + "F4MLV-2>APLRG1," + path[i] + ":>LACF3 TEST CHAIN A";
    CHECK(lacfrx::isLacf((const uint8_t *)f.data(), f.size()));
    CHECK(n == (int)want.size() && std::string(t, n) == want);
    CHECK(in.rxt.n == i);
    // damaged in the payload, cut short, or a text frame: nothing comes out
    std::string d = f; d[d.size() - (i == 0 ? 3 : 5 * i + 3)] ^= 1; CHECK(lacfrx::toText((const uint8_t *)d.data(), d.size(), t, sizeof t) < 0);
    CHECK(lacfrx::toText((const uint8_t *)f.data(), 8, t, sizeof t) < 0);
  }
  CHECK(!lacfrx::isLacf((const uint8_t *)"\x3c\xff\x01N0CALL>A:x", 12));
  if (!fails) printf("lacfrx: all ok\n");
  return fails ? 1 : 0;
}
