#include "../../src/ax25kiss.h"
#include <cstdio>
#include <string>
#include <vector>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
using namespace ax;
static std::string back(const std::vector<uint8_t> &f) { char o[400]; size_t n = ax25ToTnc2(f.data(), f.size(), o, sizeof o); return std::string(o, n); }
static std::vector<uint8_t> to(const char *t) { uint8_t o[400]; size_t n = tnc2ToAx25(t, strlen(t), o, sizeof o); return std::vector<uint8_t>(o, o + n); }
int main() {
  // a known frame, byte by byte: K6ATV-6>APZPGR,WIDE1-1:!x
  { auto f = to("K6ATV-6>APZPGR,WIDE1-1:!x");
    const uint8_t want[] = {0x82, 0xA0, 0xB4, 0xA0, 0x8E, 0xA4, 0xE0,       // APZPGR, C bit
                            0x96, 0x6C, 0x82, 0xA8, 0xAC, 0x40, 0x6C,       // K6ATV-6
                            0xAE, 0x92, 0x88, 0x8A, 0x62, 0x40, 0x63,       // WIDE1-1, last address
                            0x03, 0xF0, '!', 'x'};
    CHECK(f.size() == sizeof want && memcmp(f.data(), want, sizeof want) == 0); }
  // back again, with used hops
  CHECK(back(to("K6ATV-6>APZPGR,WIDE1-1:!x")) == "K6ATV-6>APZPGR,WIDE1-1:!x");
  CHECK(back(to("N0TEST-7>APLRT1,N0DIG-10*,N0TST-3*,WIDE2-1:>status")) == "N0TEST-7>APLRT1,N0DIG-10*,N0TST-3*,WIDE2-1:>status");
  CHECK(back(to("K6ATV>APRS:=3700.00N/12100.00W-hi")) == "K6ATV>APRS:=3700.00N/12100.00W-hi");               // no digipeaters, no SSID
  CHECK(back(to("K6ATV-15>APRS,WIDE1-1:x")) == "K6ATV-15>APRS,WIDE1-1:x");
  CHECK(back(to("k6atv-6>aprs:lower")) == "K6ATV-6>APRS:lower");                                               // upper-cased
  CHECK(back(to("K6ATV-6>APRS::W1AW     :hello{12")) == "K6ATV-6>APRS::W1AW     :hello{12");               // a message: ':' in the info
  { std::string raw = "K6ATV-6>APRS:"; raw += std::string("\x01\xC0\xDB\xFF", 4); auto f = to(raw.c_str()); CHECK(f.size() == 14 + 2 + 4); }
  // refused
  CHECK(to("K6ATV-6>APRS,A,B,C,D,E,F,G,H,I:x").empty());                                                      // nine digipeaters
  CHECK(to("K6ATV-16>APRS:x").empty()); CHECK(to("TOOLONGCALL>APRS:x").empty()); CHECK(to("K6ATV-6>:x").empty()); CHECK(to("K6ATV-6>APRS,,A:x").empty());
  CHECK(to("no colon").empty()); CHECK(to(">APRS:x").empty()); CHECK(to("K6ATV!>APRS:x").empty()); CHECK(to("K6ATV-6*>APRS:x").empty());
  CHECK(to("K6ATV-6>APRS-3:x").size() == 14 + 2 + 1);                                                          // an SSID on the destination is fine
  { std::string big = "K6ATV-6>APRS:" + std::string(256, 'x'); CHECK(to(big.c_str()).empty()); }
  { std::string ok = "K6ATV-6>APRS:" + std::string(255, 'x'); CHECK(to(ok.c_str()).size() == 14 + 2 + 255); }
  // frames from a phone that we cannot read
  { uint8_t f[] = {0x82, 0xA0, 0xB4, 0xA0, 0x8E, 0xA4, 0xE0, 0x96, 0x6C, 0x82, 0xA8, 0xAC, 0x40, 0x6D, 0x03, 0xF0, 'x'}; char o[100];
    CHECK(ax25ToTnc2(f, sizeof f, o, sizeof o) == strlen("K6ATV-6>APZPGR:x"));
    f[14] = 0x13; CHECK(ax25ToTnc2(f, sizeof f, o, sizeof o) == 0);                                           // not a UI frame
    f[14] = 0x03; f[15] = 0xCF; CHECK(ax25ToTnc2(f, sizeof f, o, sizeof o) == 0);                             // layer 3 protocol
    f[15] = 0xF0; CHECK(ax25ToTnc2(f, 10, o, sizeof o) == 0);                                                 // truncated
    f[13] = 0x6C; CHECK(ax25ToTnc2(f, sizeof f, o, sizeof o) == 0);                                           // no end of address field } }
  }
  // KISS framing: escapes, several frames in one write, one frame in several writes, other commands, junk before the first FEND
  { uint8_t d[] = {0x01, 0xC0, 0x02, 0xDB, 0x03}; uint8_t k[32]; size_t n = kissEncode(d, sizeof d, k, sizeof k);
    const uint8_t want[] = {0xC0, 0x00, 0x01, 0xDB, 0xDC, 0x02, 0xDB, 0xDD, 0x03, 0xC0}; CHECK(n == sizeof want && !memcmp(k, want, n));
    CHECK(kissEncode(d, sizeof d, k, 5) == 0);
    KissDecoder dec; std::vector<std::vector<uint8_t>> got;
    auto cb = [&](uint8_t cmd, const uint8_t *p, size_t l) { if ((cmd & 0x0F) == 0) got.emplace_back(p, p + l); };       // only command 0 is data
    for (size_t i = 0; i < n; i++) dec.feed(k + i, 1, cb);                                                    // one byte at a time
    CHECK(got.size() == 1 && got[0] == std::vector<uint8_t>(d, d + sizeof d));
    got.clear(); uint8_t two[64]; size_t a = kissEncode(d, 2, two, sizeof two), b = kissEncode(d + 2, 3, two + a, sizeof two - a);
    dec.feed(two, a + b, cb); CHECK(got.size() == 2 && got[0].size() == 2 && got[1].size() == 3);                  // two frames in one write
    got.clear(); const uint8_t junk[] = {0x11, 0x22}; dec.feed(junk, 2, cb); dec.feed(two, a, cb); CHECK(got.size() == 1);                            // junk after a frame is the start of the next one (a command byte 0x11, not data): ignored by the caller; the data frame after it still comes
    got.clear(); const uint8_t fends[] = {0xC0, 0xC0, 0xC0}; dec.feed(fends, 3, cb); CHECK(got.empty());                                              // empty frames are ignored
    int other = 0; KissDecoder d2; const uint8_t hw[] = {0xC0, 0x06, 0x01, 0x02, 0xC0, 0xC0, 0x10, 0x09, 0xC0};
    d2.feed(hw, sizeof hw, [&](uint8_t cmd, const uint8_t *, size_t) { other++; CHECK(cmd == 0x06 || cmd == 0x10); }); CHECK(other == 2);          // the caller decides: only cmd&0x0F == 0 is data
    KissDecoder d3; size_t cnt = 0; std::vector<uint8_t> huge(KissDecoder::CAP + 50, 0x41); uint8_t fe = 0xC0, zero = 0;
    d3.feed(&fe, 1, [&](uint8_t, const uint8_t *, size_t) { cnt++; }); d3.feed(&zero, 1, [&](uint8_t, const uint8_t *, size_t) { cnt++; });
    d3.feed(huge.data(), huge.size(), [&](uint8_t, const uint8_t *, size_t) { cnt++; }); d3.feed(&fe, 1, [&](uint8_t, const uint8_t *, size_t) { cnt++; });
    CHECK(cnt == 0);                                                                                           // too long: dropped, not cut
    d3.feed(two, a, [&](uint8_t, const uint8_t *, size_t) { cnt++; }); CHECK(cnt == 1);                        // and it carries on afterwards
  }
  // a whole round: packet -> frame -> KISS -> decoder -> frame -> packet
  { auto f = to("K6ATV-6>APZPGR,WIDE1-1:!/;hp=/fWP[ !G/A=000261T-LoRa T-Deck"); uint8_t k[400]; size_t n = kissEncode(f.data(), f.size(), k, sizeof k); std::string r;
    KissDecoder dec; dec.feed(k, n, [&](uint8_t, const uint8_t *p, size_t l) { r = back(std::vector<uint8_t>(p, p + l)); }); CHECK(r == "K6ATV-6>APZPGR,WIDE1-1:!/;hp=/fWP[ !G/A=000261T-LoRa T-Deck"); }
  // what a phone may have transmitted
  auto v = [](PhoneTx m, const char *me, const char *t) { return phoneMayTransmit(m, me, t, strlen(t)); };
  CHECK(v(TX_OFF, "K6ATV-6", "K6ATV-6>APRS::W1AW     :hi") == V_OFF);
  CHECK(v(TX_MESSAGES, "K6ATV-6", "K6ATV-6>APRS::W1AW     :hi{1") == V_OK);
  CHECK(v(TX_MESSAGES, "K6ATV-6", "K6ATV-14>APRS,WIDE1-1::W1AW     :hi") == V_OK);                              // any SSID of my call sign
  CHECK(v(TX_MESSAGES, "K6ATV-6", "k6atv>APRS::W1AW     :hi") == V_OK);
  CHECK(v(TX_MESSAGES, "K6ATV-6", "W1AW-9>APRS::K6ATV-6  :hi") == V_NOT_MY_CALL);
  CHECK(v(TX_MESSAGES, "K6ATV-6", "K6ATV>APRS:!3700.00N/12100.00W-") == V_NOT_MESSAGE);
  CHECK(v(TX_ANY, "K6ATV-6", "K6ATV>APRS:!3700.00N/12100.00W-") == V_OK);
  CHECK(v(TX_ANY, "K6ATV-6", "K6ATV>APRS:}W1AW>APRS,TCPIP,K6ATV*::K6ATV    :hi") == V_THIRD_PARTY);
  { const char *gated = "K6ATV-5>APLABS:}W1AW>APRS,TCPIP,K6ATV-5*::K6ATV    :hi{1";
    CHECK(v(TX_IGATE, "K6ATV-6", gated) == V_OK); CHECK(v(TX_ANY, "K6ATV-6", gated) == V_THIRD_PARTY);
    CHECK(v(TX_IGATE, "K6ATV-6", "K6ATV>APRS:}W1AW>APRS,TCPIP,K6ATV*:!3700.00N/12100.00W-") == V_THIRD_PARTY);        // only messages
    CHECK(v(TX_IGATE, "K6ATV-6", "K6ATV>APRS:}W1AW>APRS,TCPIP,N0CALL*::K6ATV    :hi") == V_THIRD_PARTY);              // not gated by me
    CHECK(v(TX_IGATE, "K6ATV-6", "K6ATV>APRS:}W1AW>APRS,K6ATV*::K6ATV    :hi") == V_THIRD_PARTY);                     // not marked TCPIP
    CHECK(v(TX_IGATE, "K6ATV-6", "W1AW>APRS:}W1AW>APRS,TCPIP,K6ATV*::K6ATV    :hi") == V_NOT_MY_CALL);
    CHECK(v(TX_IGATE, "K6ATV-6", "K6ATV>APRS:}") == V_THIRD_PARTY); CHECK(v(TX_IGATE, "K6ATV-6", "K6ATV>APRS,TCPIP*:>x") == V_INTERNET_PATH); }
  CHECK(v(TX_ANY, "K6ATV-6", "K6ATV>APRS,TCPIP*:>x") == V_INTERNET_PATH); CHECK(v(TX_ANY, "K6ATV-6", "K6ATV>APRS,qAR,W1AW:>x") == V_INTERNET_PATH);
  CHECK(v(TX_ANY, "K6ATV-6", "K6ATV>APRS,WIDE1-1,WIDE2-1:>x") == V_OK); CHECK(v(TX_ANY, "N0CALL", "N0CALL>APRS:>x") == V_NO_CALL);
  CHECK(v(TX_ANY, "K6ATV-6", "nonsense") == V_NOT_PACKET); CHECK(v(TX_ANY, "K6ATV-6", "K6ATV>APRS:>x") == V_OK);
  { std::string big = "K6ATV>APRS:" + std::string(250, 'x'); CHECK(phoneMayTransmit(TX_ANY, "K6ATV", big.c_str(), big.size()) == V_TOO_LONG); }
  CHECK(v(TX_ANY, "K6ATV-6", "K6ATVX>APRS:>x") == V_NOT_MY_CALL);
  if (!fails) printf("ax25kiss: all ok\n");
  return fails ? 1 : 0;
}
