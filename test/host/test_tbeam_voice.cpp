// c++ -std=c++17 -I../../src test_tbeam_voice.cpp && ./a.out
#include <cstdio>
#include "tbeam/voicemodem.h"
static int bad = 0, n = 0;
#define CHECK(x) do { n++; if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
int main() {
  uint8_t cfg[12] = {0x15, 0, 0, 7, 0x40, 5}; memcpy(cfg + 6, "K6ATV", 5);        // 11 bytes
  uint8_t voice[53] = {0x25, 0, 0}, end[10] = {0x35, 0, 0, 1, 0};
  vm::Gate g;
  CHECK(!g.allow(voice, 53, "K6ATV-14", 1000));                                    // nothing before an opening packet
  CHECK(g.allow(cfg, 11, "K6ATV-14", 1000));                                       // same call sign, another SSID
  CHECK(g.allow(voice, 53, "K6ATV-14", 1160));
  CHECK(g.allow(end, 10, "K6ATV-14", 1320));
  CHECK(!g.allow(voice, 53, "K6ATV-14", 1480));                                    // ended
  CHECK(!g.allow(cfg, 11, "N0CALL", 2000));
  CHECK(!g.allow(cfg, 11, "W1ABC", 2000));
  CHECK(g.allow(cfg, 11, "K6ATV", 2000));
  CHECK(!g.allow(voice, 53, "K6ATV", 2000 + vm::OVER_GAP_MS + 1));                 // a gap closes it
  CHECK(g.allow(cfg, 11, "K6ATV", 10000));
  uint32_t t = 10000; while (t < 10000 + vm::MAX_OVER_MS - 160) { t += 160; CHECK(g.allow(voice, 53, "K6ATV", t)); }
  CHECK(!g.allow(voice, 53, "K6ATV", 10000 + vm::MAX_OVER_MS + 1));                // too long
  CHECK(!g.allow((const uint8_t *)"<\xff\x01K6ATV>X:hi", 14, "K6ATV", t));         // not an APRS back door
  vm::Queue q; size_t len; uint8_t out[vm::MAX_PACKET];
  for (int i = 0; i < vm::Queue::N; i++) { voice[1] = (uint8_t)i; CHECK(q.push(voice, 53)); }
  CHECK(!q.push(voice, 53));
  CHECK(q.pop(out, len) && len == 53 && out[1] == 0);
  uint8_t k[64], data[4] = {'S', 1, 0xC0, 0xDB};
  const size_t kn = vm::frame(data, 4, k, sizeof k);
  CHECK(kn == 9 && k[0] == 0xC0 && k[1] == 6 && k[kn - 1] == 0xC0);
  printf("%d checks, %d failures\n", n, bad);
  return bad != 0;
}
