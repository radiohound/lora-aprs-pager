// c++ -std=c++17 -I../../src test_tbeam_voice.cpp && ./a.out
#include <math.h>
#include "tbeam/webform.h"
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
  // error-corrected modes: speech packets are taken by length, only inside a transmission that announced such a mode
  uint8_t ecCfg[11] = {0x16, 0, 0, 7, 0x40, 6}; memcpy(ecCfg + 6, "K6ATV", 5);
  uint8_t ec[54]; memset(ec, 0x5A, sizeof ec);
  vm::Gate e;
  CHECK(!e.allow(ec, 53, "K6ATV", 1000));
  CHECK(e.allow(ecCfg, 11, "K6ATV", 1000));
  CHECK(e.allow(ec, 53, "K6ATV", 1120));
  ec[0] = 0x3C; CHECK(e.allow(ec, 53, "K6ATV", 1240));                             // looks like "end" by its first byte: still speech
  ec[0] = 0x10; CHECK(e.allow(ec, 54, "K6ATV", 1360));                             // or like an opening packet
  CHECK(!e.allow(ec, 52, "K6ATV", 1380));
  CHECK(e.allow(end, 10, "K6ATV", 1480));
  CHECK(!e.allow(ec, 53, "K6ATV", 1600));
  CHECK(g.allow(cfg, 11, "K6ATV", 90000) && !g.allow(ec, 54, "K6ATV", 90100));       // not in a plain mode
  // the settings over Bluetooth
  PagerSettings s; strcpy(s.call, "K6ATV-14"); int power = 1; double mhz = 433.2; std::string err; int puts = 0;
  auto put = [&](const char *, const char *) { puts++; };
  const std::string all = phoneSettingsText(s, power, mhz);
  CHECK(all.find("call=K6ATV-14\n") != std::string::npos && all.find("tbpwr=1\n") != std::string::npos && all.find("vfreq=433.2000\n") != std::string::npos);
  CHECK(all.size() < 700);
  CHECK(phoneApply(all, s, power, mhz, err, put) && puts > 20);                        // what was sent is accepted back
  CHECK(phoneApply("comment=hi = there\nfreq=434.0\ntbpwr=2\nvfreq=433.45\n", s, power, mhz, err, put));
  CHECK(!strcmp(s.comment, "hi = there") && s.freqMHz == 434.0 && power == 2 && fabs(mhz - 433.45) < 1e-6 && !strcmp(s.call, "K6ATV-14"));
  puts = 0;
  CHECK(!phoneApply("comment=x\nsf=13\n", s, power, mhz, err, put) && !err.empty() && puts == 0 && !strcmp(s.comment, "hi = there"));
  CHECK(!phoneApply("vfreq=145.0\n", s, power, mhz, err, put) && !phoneApply("tbpwr=3\n", s, power, mhz, err, put));
  CHECK(!phoneApply("nonsense=1\n", s, power, mhz, err, put) && !phoneApply("call\n", s, power, mhz, err, put) && puts == 0);
  vm::Queue q; size_t len; uint8_t out[vm::MAX_PACKET];
  for (int i = 0; i < vm::Queue::N; i++) { voice[1] = (uint8_t)i; CHECK(q.push(voice, 53)); }
  CHECK(!q.push(voice, 53));
  CHECK(q.pop(out, len) && len == 53 && out[1] == 0);
  uint8_t k[64], data[4] = {'S', 1, 0xC0, 0xDB};
  const size_t kn = vm::frame(data, 4, k, sizeof k);
  CHECK(kn == 9 && k[0] == 0xC0 && k[1] == 6 && k[kn - 1] == 0xC0);
  {   // a call's notices go out by themselves, with our call sign only
    vm::Gate c; const uint8_t bye[] = {0x50, 0, 0, 'N', '0', 'A', 'B', 'C', '-', '7'}, hello[] = {0x60, 0, 0, 'N', '0', 'A', 'B', 'C'}, other[] = {0x50, 0, 0, 'N', '0', 'X', 'Y', 'Z'};
    CHECK(c.allow(bye, sizeof bye, "N0ABC-4", 1000)); CHECK(c.allow(hello, sizeof hello, "N0ABC", 1000));
    CHECK(!c.allow(other, sizeof other, "N0ABC", 1000)); CHECK(!c.allow(bye, sizeof bye, "N0CALL", 1000)); CHECK(!c.open);
  }
  printf("%d checks, %d failures\n", n, bad);
  return bad != 0;
}
