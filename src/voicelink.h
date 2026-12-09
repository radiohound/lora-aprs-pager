// Voice over LoRa: the packet layout shared by the sender and the receiver (both devices).
// Plain C++. All on one frequency. Before a test the sender announces its settings (a CFG packet) at the CONTROL setting, SF7 / 125 kHz, which
// the receiver listens on by default; both then switch to the announced settings; the sender ends with END packets, and both go back to control.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "loraparams.h"

namespace vl {
static const float FREQ_MHZ = 433.2f;            // control and voice
static const int CONTROL_SF = 7;                 // control setting: SF7, 125 kHz, coding rate 4/5
static const int FRAMES = 8;                     // Codec2 frames in a voice packet: 160 ms of speech (20 ms frames at 3200 and 2400 bit/s)
static const int MAX_PACKETS = 200;              // 32 s
enum Kind : uint8_t { K_CFG = 1, K_VOICE = 2, K_END = 3, K_RESULT = 4, K_BYE = 5, K_HELLO = 6 };
enum Mode : uint8_t { MODE_3200 = 0, MODE_2400 = 1, MODE_1200 = 2, MODE_1600 = 3 };   // 1200 is still decoded (alpha.12 sent it) but no longer offered

// 3200 and 2400: 20 ms frames (160 samples at 8 kHz), 8 per packet; 1600 and 1200: 40 ms frames (320 samples), 4 per packet. Always 160 ms of speech per packet.
inline int frameBytes(int mode) { return (mode == MODE_3200 || mode == MODE_1600) ? 8 : 6; }
inline int frameSamples(int mode) { return (mode == MODE_1200 || mode == MODE_1600) ? 320 : 160; }
inline int framesPer(int mode) { return (mode == MODE_1200 || mode == MODE_1600) ? 4 : FRAMES; }
inline int payloadBytes(int mode) { return framesPer(mode) * frameBytes(mode); }
// Does a packet (160 ms of speech) go out faster than real time at 125 kHz? Needed: under 150 ms on the air (SF7 up to 3200, SF8 only 1600, SF9 and above nothing).
inline int modeFromRate(int rate) { return rate == 3200 ? MODE_3200 : rate == 1600 ? MODE_1600 : rate == 1200 ? MODE_1200 : MODE_2400; }
// Optional backup copy: each voice packet also carries the PREVIOUS packet's speech again, as four Codec2 700C frames (28 bits each, packed into 14 bytes), so a lost
// packet can be filled in from the next one (heard at lower quality, and 160 ms later). The sender announces it in the CFG packet (CFG_BACKUP in the bandwidth byte);
// an older receiver ignores that byte and the extra bytes at the end of the packet.
static const int BACKUP_BYTES = 14;
static const uint8_t CFG_BACKUP = 0x80;
inline int packetBytes(int mode, bool backup) { return 3 + payloadBytes(mode) + (backup ? BACKUP_BYTES : 0); }
inline bool fitsRealTime(int sf, int rate, bool backup = false) { return loraAirtimeMs(sf, 125.0, packetBytes(modeFromRate(rate), backup)) < 150.0; }
// Brings a combination that cannot keep up to one that can: first a lower speech rate, then a lower spreading factor. True when it changed something.
inline bool fixVoiceParams(int &sf, int &rate) {
  bool ch = false;
  while (!fitsRealTime(sf, rate) && (rate > 1600 || sf > 5)) { if (rate > 2400) rate = 2400; else if (rate > 1600) rate = 1600; else sf--; ch = true; }
  return ch;
}
// With the backup copy: it is dropped first if it does not fit (SF7 + 3200 + backup is 144 ms, SF8 has no room at any rate), so the range setting stays as chosen.
inline bool fixVoiceParams(int &sf, int &rate, bool &backup) {
  bool ch = false;
  if (backup && !fitsRealTime(sf, rate, true)) { backup = false; ch = true; }
  return fixVoiceParams(sf, rate) || ch;
}
// The 700C frames are 28 bits each (codec2_encode puts each in 4 bytes, the last 4 bits unused). Four of them go into 14 bytes, most significant bit first.
inline void pack700c(const uint8_t *frames16, uint8_t *out14) {
  memset(out14, 0, BACKUP_BYTES); int bit = 0;
  for (int f = 0; f < 4; f++) for (int b = 0; b < 28; b++, bit++) if ((frames16[f * 4 + b / 8] >> (7 - b % 8)) & 1) out14[bit / 8] |= (uint8_t)(0x80 >> (bit % 8));
}
inline void unpack700c(const uint8_t *in14, uint8_t *frames16) {
  memset(frames16, 0, 16); int bit = 0;
  for (int f = 0; f < 4; f++) for (int b = 0; b < 28; b++, bit++) if ((in14[bit / 8] >> (7 - bit % 8)) & 1) frames16[f * 4 + b / 8] |= (uint8_t)(0x80 >> (b % 8));
}
inline int modeRate(int mode) { return mode == MODE_3200 ? 3200 : mode == MODE_1600 ? 1600 : mode == MODE_1200 ? 1200 : 2400; }
// The weakest signal-to-noise ratio the radio can still decode, at 125 kHz, by spreading factor (SX126x data sheet): SF7 -7.5 dB, each step 2.5 dB.
inline float snrLimit(int sf) { return -2.5f * (sf - 4); }
// Receiver sensitivity at 125 kHz, a little on the cautious side because of local noise: SF7 -118 dBm, each step 2.5 dB.
inline float sensitivity(int sf) { return -118.0f - 2.5f * (sf - 7); }
inline float bwKHz(int code) { return code == 1 ? 250.0f : code == 2 ? 500.0f : 125.0f; }

// byte 0: kind in the high four bits, Codec2 mode in the low four; bytes 1 and 2: sequence number (CFG: session number), low byte first.
//   CFG payload:   spreading factor, bandwidth code (0 = 125, 1 = 250, 2 = 500 kHz), mode, then the call sign as text
//   VOICE payload: FRAMES Codec2 frames, then (only when the CFG packet announced it) BACKUP_BYTES: the previous packet's speech in Codec2 700C
//   HELLO (just joined the voice channel; repeated until the other station has been heard): the call sign of the sender, as text
//   BYE (the call is over, on the voice channel): the call sign of the one who ends it, as text
//   END payload:   number of voice packets (2 bytes, low first), then the call sign as text
//   RESULT (receiver to sender, after END): packets received, packets sent, RSSI average and worst (dBm, signed byte each), SNR average in half dB
//                  (signed byte), length of the loss map, the loss map (bit n set = packet n lost), then the receiver's call sign as text
inline int putHeader(uint8_t *o, Kind k, int mode, uint16_t seq) { o[0] = (uint8_t)((k << 4) | (mode & 15)); o[1] = (uint8_t)seq; o[2] = (uint8_t)(seq >> 8); return 3; }
inline bool getHeader(const uint8_t *p, int len, Kind &k, int &mode, uint16_t &seq) {
  if (len < 3) return false;
  int kk = p[0] >> 4; if (kk < K_CFG || kk > K_HELLO) return false;
  k = (Kind)kk; mode = p[0] & 15; seq = (uint16_t)(p[1] | (p[2] << 8)); return true;
}

// The receiver's report after a transmission (K_RESULT), packed and unpacked here so it can be tested on a computer.
struct Result {
  int got = 0, total = 0, rssiAvg = 0, rssiMin = 0, mapBytes = 0; float snr = 0;      // snr: average, in dB (kept in half dB)
  uint8_t map[(MAX_PACKETS + 7) / 8 + 1] = {0}; char call[12] = "";
  bool lost(int i) const { return i >= 0 && i < total && i / 8 < mapBytes && ((map[i / 8] >> (i % 8)) & 1); }
};
// heard[i] says whether packet i arrived. Returns the length written (at most 3 + 6 + 26 + 9 bytes).
inline int packResult(uint8_t *o, int mode, int got, int total, float rssiAvg, float rssiMin, float snrAvg, const bool *heard, const char *call) {
  if (total > MAX_PACKETS) total = MAX_PACKETS;
  int m = putHeader(o, K_RESULT, mode, 0); const int mapBytes = (total + 7) / 8;
  o[m++] = (uint8_t)got; o[m++] = (uint8_t)total; o[m++] = (uint8_t)(int8_t)lroundf(rssiAvg); o[m++] = (uint8_t)(int8_t)lroundf(rssiMin); o[m++] = (uint8_t)(int8_t)lroundf(2 * snrAvg);
  o[m++] = (uint8_t)mapBytes; for (int b = 0; b < mapBytes; b++) o[m + b] = 0;
  for (int i = 0; i < total; i++) if (!heard[i]) o[m + i / 8] |= (uint8_t)(1 << (i % 8));
  m += mapBytes; int cl = (int)strlen(call); if (cl > 9) cl = 9; memcpy(o + m, call, cl); return m + cl;
}
inline bool unpackResult(const uint8_t *p, int len, Result &r) {
  Kind k; int mode; uint16_t seq; if (!getHeader(p, len, k, mode, seq) || k != K_RESULT || len < 9) return false;
  r.got = p[3]; r.total = p[4]; r.rssiAvg = (int8_t)p[5]; r.rssiMin = (int8_t)p[6]; r.snr = (int8_t)p[7] / 2.0f; r.mapBytes = p[8];
  if (r.total > MAX_PACKETS || r.mapBytes > (int)sizeof r.map || 9 + r.mapBytes > len) return false;
  memcpy(r.map, p + 9, r.mapBytes);
  int cl = len - 9 - r.mapBytes; if (cl < 0) cl = 0; if (cl > 11) cl = 11; memcpy(r.call, p + 9 + r.mapBytes, cl); r.call[cl] = 0; return true;
}
inline int packHello(uint8_t *o, const char *call) { int m = putHeader(o, K_HELLO, 0, 0); int cl = (int)strlen(call); if (cl > 9) cl = 9; memcpy(o + m, call, cl); return m + cl; }
inline bool unpackHello(const uint8_t *p, int len, char *call12) {
  Kind k; int mode; uint16_t seq; if (!getHeader(p, len, k, mode, seq) || k != K_HELLO) return false;
  int cl = len - 3; if (cl > 11) cl = 11; if (cl < 0) cl = 0; memcpy(call12, p + 3, cl); call12[cl] = 0; return true;
}
inline int packBye(uint8_t *o, const char *call) { int m = putHeader(o, K_BYE, 0, 0); int cl = (int)strlen(call); if (cl > 9) cl = 9; memcpy(o + m, call, cl); return m + cl; }
inline bool unpackBye(const uint8_t *p, int len, char *call12) {
  Kind k; int mode; uint16_t seq; if (!getHeader(p, len, k, mode, seq) || k != K_BYE) return false;
  int cl = len - 3; if (cl > 11) cl = 11; if (cl < 0) cl = 0; memcpy(call12, p + 3, cl); call12[cl] = 0; return true;
}
}  // namespace vl
