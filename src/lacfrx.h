// LACF 3.0.0-dev.2 (a draft, experimental; frame type 3C FF 03), for all four radios. The codec is lib/LacfFrame.
// Received: a frame is turned into the ordinary 3C FF 01 text frame, so the map, the station list, messages and the phone link
// treat it like any other. Sent (off unless switched on): our own text frames are turned into LACF. Repeated: a LACF frame is
// repeated as LACF, with the digipeater's signal report (RXT) added; a text frame stays text.
// Plain C++, tested on a PC in test/host/test_lacfrx.cpp.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "hb3.h"
#include "tocall_dev2.h"

namespace lacfrx {

inline bool isLacf(const uint8_t *f, size_t n) { return n >= 4 && f[0] == 0x3C && f[1] == 0xFF && f[2] == 0x03; }

inline void useList() { static bool listed = false; if (!listed) listed = hb3_set_list(DEV2_DESTINATIONS, DEV2_COUNT) == DEV2_COUNT; }

// A 3C FF 01 text frame -> a LACF frame in out. Returns its length, or 0 if this packet is to be sent as text: it cannot be
// encoded, or it is third-party traffic ("}..."), which comes from the internet for a station that may only read text.
// capb, if given, is the four capability bytes to carry.
inline size_t fromText(const uint8_t *f, size_t n, uint8_t *out, size_t cap, const uint8_t *capb = nullptr) {
  if (n < 4 || f[0] != 0x3C || f[1] != 0xFF || f[2] != 0x01) return 0;
  const uint8_t *colon = (const uint8_t *)memchr(f + 3, ':', n - 3);
  if (colon && colon + 1 < f + n && colon[1] == '}') return 0;
  useList();
  return hb3_encode_cap((const char *)f + 3, n - 3, nullptr, capb, out, cap < 255 ? cap : 255, nullptr);
}

// Writes "<\xff\x01" and the packet text into out. Returns the length, or a negative HB3_ERR_* (the frame is dropped; hb3_reason says why).
inline int toText(const uint8_t *f, size_t n, char *out, size_t cap, hb3_info_t *info = nullptr) {
  useList();
  if (cap < 8) return HB3_ERR_SIZE;
  const int len = hb3_decode(f, n, out + 3, cap - 4, info);
  if (len <= 0) return len ? len : HB3_ERR_SIZE;
  memcpy(out, "\x3c\xff\x01", 3);
  out[len + 3] = 0;
  return len + 3;
}

// ---- the signal report a relay adds: four bytes 0 to 89, on F4MLV's scales (moricef/LoRa_APRS_iGate, branch rxt)
inline uint8_t level(float v) { return v < 0 ? 0 : v > 89 ? 89 : (uint8_t)lroundf(v); }
inline uint8_t rssiByte(float dBm) { return level(dBm + 130.0f); }                                      // -130 dBm, 1 dB steps
inline uint8_t snrByte(float dB) { return level(((dB < -24 ? -24 : dB > 20 ? 20 : dB) + 24.0f) * 2); }  // -24 dB, 0.5 dB steps
inline uint8_t offsetByte(float hz) {                                                                  // +-2500 Hz, quadratic, 45 = none
  const float n = (hz < -2500 ? -2500 : hz > 2500 ? 2500 : hz) / 2500.0f;
  return level((n < 0 ? -sqrtf(-n) : sqrtf(n)) * 45 + 45);
}
inline uint8_t hopByte(uint32_t ms, int sf, float bwKHz) {                                             // exponential, in units of ten symbols
  const float unit = (float)(1UL << sf) / bwKHz * 10.0f;
  return level(logf(ms / unit + 1.0f) / logf(1.08f));
}

// What was measured when a frame was received.
struct Signal { float rssi = 0, snr = 0, offsetHz = 0; uint32_t doneMs = 0; };

// The repeat of a LACF frame. orig: the frame as received. text/textN: the 3C FF 01 packet with the path the digipeater chose.
// heldMs: from the end of reception to the end of this transmission. Returns the frame length, or 0: do not repeat it.
inline size_t repeat(const uint8_t *orig, size_t origN, const uint8_t *text, size_t textN, const char *mycall,
                     const Signal &s, uint32_t heldMs, int sf, float bwKHz, uint8_t *out, size_t cap) {
  if (textN < 4) return 0;
  useList();
  const uint8_t tuple[4] = {rssiByte(s.rssi), snrByte(s.snr), offsetByte(s.offsetHz), hopByte(heldMs, sf, bwKHz)};
  return hb3_relay_to(orig, origN, (const char *)text + 3, textN - 3, mycall, tuple, out, cap < 255 ? cap : 255);
}

// ---- our own packets, and the capability bytes that go with them now and then
static const uint32_t ANNOUNCE_MS = 3600000UL;          // spec: at start and after a change, then every one to six hours, on our own traffic

class Sender {
 public:
  bool on = false;                                       // the "send LACF" setting
  // What this station is. role: 1 listens, 2 digipeater, 5 iGate and digipeater. Cheap: call it whenever the settings may have changed.
  void station(bool sendLacf, int role, int sf, float bwKHz, int dBm, double mhz) {
    on = sendLacf;
    const int bw = bwKHz < 90 ? 0 : bwKHz < 190 ? 1 : bwKHz < 375 ? 2 : 3;
    const int freq = fabs(mhz - 433.775) < 0.002 ? 1 : fabs(mhz - 439.9125) < 0.002 ? 2 : fabs(mhz - 434.855) < 0.002 ? 3 : 0;
    const int f[7] = {role, 0, sf - 5, bw, 0, dBm < -63 ? -63 : dBm > 63 ? 63 : dBm, freq};
    have_ = hb3_cap_pack(f, me_) != 0;
  }
  // Our 3C FF 01 frame as LACF into out; 0 = send it as it is (switched off, or it cannot be sent as LACF). Follow with sent().
  size_t wrap(const uint8_t *f, size_t n, uint8_t *out, size_t cap, uint32_t now) {
    carrying_ = false;
    if (!on) return 0;
    if (have_ && (!announced_ || memcmp(me_, last_, 4) || (uint32_t)(now - at_) >= ANNOUNCE_MS)) {
      const size_t len = fromText(f, n, out, cap, me_);
      if (len) { carrying_ = true; return len; }         // too long with them: without
    }
    return fromText(f, n, out, cap);
  }
  void sent(uint32_t now) { if (carrying_) { announced_ = true; at_ = now; memcpy(last_, me_, 4); carrying_ = false; } }

 private:
  uint8_t me_[4] = {0}, last_[4] = {0};
  bool have_ = false, announced_ = false, carrying_ = false;
  uint32_t at_ = 0;
};

}  // namespace lacfrx
