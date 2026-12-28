// Build with the codec: see the commands in the commit that added this file.
#include "../../src/lacfrx.h"
#include "../../src/digipeat.h"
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
  // ---- dev.2's capability anchor (spec 12): role 5, model 31, SF12, BW125, CR 4/5, -9 dBm, frequency 3
  { const int f[7] = {5, 31, 7, 1, 0, -9, 3}; uint8_t b[4]; CHECK(hb3_cap_pack(f, b)); CHECK(!memcmp(b, "\xAF\xF4\x6E\x30", 4)); }
  // ---- our own packets: off sends nothing as LACF; on carries the capability bytes at start, after a change and after an hour
  { const std::string p = std::string("\x3c\xff\x01") + "N0CALL-7>APLRT1,WIDE1-1:>test";
    const uint8_t *d = (const uint8_t *)p.data(); uint8_t out[256]; char t[600]; hb3_info_t in; lacfrx::Sender s;
    s.station(false, 1, 12, 125, 22, 433.775); CHECK(s.wrap(d, p.size(), out, sizeof out, 0) == 0);
    s.station(true, 1, 12, 125, 22, 433.775);
    auto send = [&](uint32_t now) { const size_t n = s.wrap(d, p.size(), out, sizeof out, now); CHECK(n && lacfrx::toText(out, n, t, sizeof t, &in) == (int)p.size() && p == std::string(t, p.size())); s.sent(now); return in.has_cap; };
    CHECK(send(1000)); CHECK(!send(2000)); CHECK(send(1000 + lacfrx::ANNOUNCE_MS));
    s.station(true, 2, 12, 125, 22, 433.775); CHECK(send(1000 + lacfrx::ANNOUNCE_MS + 1));
    int f[7]; hb3_cap_parse(in.cap, f); CHECK(f[0] == 2 && f[1] == 0 && f[2] == 7 && f[3] == 1 && f[5] == 22 && f[6] == 1);
    const std::string third = std::string("\x3c\xff\x01") + "N0CALL-10>APLRG1:}X>APRS,TCPIP,N0CALL-10*::N0CALL-7 :hi";
    CHECK(s.wrap((const uint8_t *)third.data(), third.size(), out, sizeof out, 0) == 0); }
  // ---- a repeat: the path the digipeater chose, the content untouched, the signal report added
  { const std::string p = std::string("\x3c\xff\x01") + "N0CALL-7>APLRT1,WIDE1-1:>test", q = std::string("\x3c\xff\x01") + "N0CALL-7>APLRT1,N0DIG-10*:>test";
    uint8_t a[256], b[256]; char t[600]; hb3_info_t in;
    const size_t n = lacfrx::fromText((const uint8_t *)p.data(), p.size(), a, sizeof a); CHECK(n);
    const size_t m = lacfrx::repeat(a, n, (const uint8_t *)q.data(), q.size(), "N0DIG-10", {-100, 5, 0, 0}, 4000, 12, 125, b, sizeof b); CHECK(m > n);
    CHECK(lacfrx::toText(b, m, t, sizeof t, &in) == (int)q.size() && q == std::string(t, q.size()));
    CHECK(in.rxt.n == 1 && in.rxt.t[0][0] == 30 && in.rxt.t[0][1] == 58 && in.rxt.t[0][2] == 45);
    CHECK(lacfrx::repeat(a, n, (const uint8_t *)q.data(), q.size(), "N0OTHER", {}, 0, 12, 125, b, sizeof b) == 0); }
  // ---- the digipeater keeps the frame it has to repeat
  { dg::Digi d; const std::string p = std::string("\x3c\xff\x01") + "N0CALL-7>APLRT1,WIDE1-1:>test";
    CHECK(d.consider((const uint8_t *)p.data(), p.size(), "N0DIG-10", dg::FILL_IN, false, 0, false, 0, 0, 1000, 0) == dg::OK);
    uint8_t a[256]; const size_t n = lacfrx::fromText((const uint8_t *)p.data(), p.size(), a, sizeof a);
    d.keepOrigin(a, n, -90, 3, 100, 1000);
    dg::Job *j = d.due(20000); CHECK(j && j->originN == n && !memcmp(j->origin, a, n) && j->heardAt == 1000); if (j) d.drop(j); CHECK(d.pending() == 0); }
  if (!fails) printf("lacfrx: all ok\n");
  return fails ? 1 : 0;
}
