// Voice modem for the iPhone app: the phone does microphone, codec and speaker; the T-Beam moves voice packets between Bluetooth and
// the voice channel. The packets are the pager's (voicelink.h) and are not looked inside, except to check the call sign that opens a
// transmission. This file is the part without hardware (test/host/test_tbeam_voice.cpp); voice.h drives the radio.
//
// Over the BLE TNC link, KISS command 6 ("set hardware": other KISS programs ignore it). First data byte:
//   phone -> radio:  'V' on(1)/off(0) power(0 Low, 1 Medium, 2 High) sf   sf 7 or 8 (7 if left out); repeated every few seconds while on
//                    'T' packet                                           to be sent on the voice channel
//   radio -> phone:  'S' on(1)/off(0) why, the radio's call sign          answers every 'V'
//                    'D' as 'R', but the packet failed the radio's checksum: only error-corrected lengths, for the phone to repair
//                    'R' rssi(dBm, signed) snr(quarter dB, signed) packet
//   Radio settings (webform.h has the names and the checks):
//   phone -> radio:  'G'                        send me the settings
//                    'P' name=value lines       change these; all or nothing
//                    'B'                        send a position beacon now
//   radio -> phone:  'C' name=value lines       the settings, answering 'G' and a good 'P'
//                    'E' text                   why a 'P' was refused; nothing changed
//                    'M' text                   what became of a 'B'
#pragma once
#include <stdint.h>
#include <string.h>
#include "../ax25kiss.h"

namespace vm {
static const uint8_t KISS_CMD = 0x06;
static const float FREQ_MHZ = 433.2f;
static const int SF = 7;                             // or 8, for the slowest speech setting
static const size_t EC_BYTES = 53;                   // an error-corrected speech packet (54: the last one). Its bytes are scrambled
static const uint32_t KEEPALIVE_MS = 20000;         // no 'V' from the phone for this long: back to APRS
static const uint32_t MAX_OVER_MS = 35000;          // one transmission; the app stops itself at 30 s
static const uint32_t OVER_GAP_MS = 2000;           // this long without a packet: the next needs a new opening packet
static const size_t MAX_PACKET = 100;
enum Why : uint8_t { OK = 0, NO_CALL = 1, TX_OFF = 2, NO_RADIO = 3 };

// May this packet go on the air? A transmission must open with a CFG packet (kind 1: spreading factor, bandwidth, mode, call sign)
// carrying this station's call sign (any SSID); voice (2) and end (3) packets follow. In the error-corrected modes (4: Codec2 2400 EC,
// 6: neural EC) a voice packet's first byte cannot be read, so it is taken by its length. Nothing else is sent.
struct Gate {
  bool open = false, ec = false; uint32_t began = 0, last = 0;
  bool allow(const uint8_t *p, size_t n, const char *myCall, uint32_t now) {
    if (n < 3 || n > MAX_PACKET) return false;
    if (p[0] == 0x3C && p[1] == 0xFF && p[2] == 0x01) return false;            // an APRS frame: its first byte would read as "end"
    const int kind = p[0] >> 4;
    if (open && now - last > OVER_GAP_MS) open = false;
    // A call's two short notices, outside a transmission: "goodbye" (5) and "I am on the voice channel" (6), with this station's call sign.
    if ((kind == 5 || kind == 6) && n >= 6 && n <= 12) return strcmp(myCall, "N0CALL") && ax::sameBase((const char *)p + 3, n - 3, myCall);
    if (kind == 1 && n >= 7 && n <= 15) {
      if (!strcmp(myCall, "N0CALL") || !ax::sameBase((const char *)p + 6, n - 6, myCall)) return false;
      open = true; ec = (p[0] & 15) == 4 || (p[0] & 15) == 6; began = last = now; return true;
    }
    if (!open || now - began > MAX_OVER_MS) return false;
    const bool speech = ec ? (n == EC_BYTES || n == EC_BYTES + 1) : kind == 2;
    const bool closing = !speech && kind == 3 && n <= 15;
    if (!speech && !closing) return false;
    last = now; if (closing) open = false;
    return true;
  }
};

// Packets waiting for the radio.
class Queue {
 public:
  static const int N = 12;
  bool push(const uint8_t *p, size_t n) { if (n > MAX_PACKET || count_ >= N) return false; const int i = (head_ + count_) % N; memcpy(d_[i], p, n); len_[i] = (uint8_t)n; count_++; return true; }
  bool pop(uint8_t *out, size_t &n) { if (!count_) return false; n = len_[head_]; memcpy(out, d_[head_], n); head_ = (head_ + 1) % N; count_--; return true; }
  void clear() { head_ = count_ = 0; }
  int count() const { return count_; }
 private:
  uint8_t d_[N][MAX_PACKET]; uint8_t len_[N]; int head_ = 0, count_ = 0;
};

// A KISS command-6 frame. Returns its length, or 0 if it does not fit.
inline size_t frame(const uint8_t *d, size_t n, uint8_t *out, size_t cap) {
  const size_t len = ax::kissEncode(d, n, out, cap);
  if (len) out[1] = KISS_CMD;
  return len;
}
}  // namespace vm
