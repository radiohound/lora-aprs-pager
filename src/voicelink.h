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
static const int MAX_PACKETS = 255;              // the report carries the count in one byte: 255 is the most. 41 s at 160 ms a packet; 30 s of 2400 EC (120 ms, plus the extra last packet) is 251
enum Kind : uint8_t { K_CFG = 1, K_VOICE = 2, K_END = 3, K_RESULT = 4, K_BYE = 5, K_HELLO = 6 };
enum Mode : uint8_t { MODE_3200 = 0, MODE_2400 = 1, MODE_1200 = 2, MODE_1600 = 3, MODE_2400EC = 4, MODE_NEURAL = 5, MODE_NEURAL_EC = 6 };   // 1200 is still decoded (alpha.12 sent it) but no longer offered. 2400EC: 2400 bit/s speech, 120 ms packets, interleaved and error-corrected (voicefec.h); an older build refuses a call that asks for it
static const int RATE_2400EC = 2401;             // the speech-rate setting that selects MODE_2400EC (shown as "2400 EC")
inline bool isEC(int mode) { return mode == MODE_2400EC; }              // Codec2's error-corrected mode; neural voice's is MODE_NEURAL_EC
static const int RATE_NEURAL = 2402, RATE_NEURAL_EC = 2403;             // neural voice at 2400 bit/s, plain and error-corrected (the Pi's numbers)
inline bool isNeural(int mode) { return mode == MODE_NEURAL || mode == MODE_NEURAL_EC; }

// 3200 and 2400: 20 ms frames (160 samples at 8 kHz), 8 per packet; 1600 and 1200: 40 ms frames (320 samples), 4 per packet. Always 160 ms of speech per packet.
inline int frameBytes(int mode) { return (mode == MODE_3200 || mode == MODE_1600) ? 8 : 6; }
inline int frameSamples(int mode) { return (mode == MODE_1200 || mode == MODE_1600) ? 320 : 160; }
inline int framesPer(int mode) { return (mode == MODE_1200 || mode == MODE_1600) ? 4 : (mode == MODE_2400EC || mode == MODE_NEURAL_EC) ? 6 : FRAMES; }      // 2400EC: 6 frames in a 120 ms block
inline int packetMs(int mode) { return (mode == MODE_2400EC || mode == MODE_NEURAL_EC) ? 120 : 160; }                                                   // the speech in one packet
inline int payloadBytes(int mode) { return framesPer(mode) * frameBytes(mode); }
// Does a packet (160 ms of speech) go out faster than real time at 125 kHz? Needed: under 150 ms on the air (SF7 up to 3200, SF8 only 1600, SF9 and above nothing).
inline int modeFromRate(int rate) { return rate == RATE_NEURAL ? MODE_NEURAL : rate == RATE_NEURAL_EC ? MODE_NEURAL_EC : rate == RATE_2400EC ? MODE_2400EC : rate == 3200 ? MODE_3200 : rate == 1600 ? MODE_1600 : rate == 1200 ? MODE_1200 : MODE_2400; }
// Optional backup copy: each voice packet also carries the PREVIOUS packet's speech again, as four Codec2 700C frames (28 bits each, packed into 14 bytes), so a lost
// packet can be filled in from the next one (heard at lower quality, and 160 ms later). The sender announces it in the CFG packet (CFG_BACKUP in the bandwidth byte);
// an older receiver ignores that byte and the extra bytes at the end of the packet.
static const int BACKUP_BYTES = 14;
static const uint8_t CFG_BACKUP = 0x80;
// Slow data: every voice packet carries two more bytes (after the speech and the backup copy), announced by CFG_SLOW in the CFG packet (an older receiver ignores them).
// A cycle of 10 packets (1.6 s) carries a 20-byte block; packet number seq (mod 10) carries block bytes 2k and 2k+1. See the block layout below.
// The last packet of a transmission is one byte longer: EOT_BYTE after its slow data, so the receiver knows at once that the transmission is over.
static const int SLOW_BYTES = 2, SLOW_CYCLE = 10, SLOW_BLOCK = 20;
static const uint8_t CFG_SLOW = 0x40;
static const uint8_t EOT_BYTE = 0x04;
inline int packetBytes(int mode, bool backup, bool slow = false) { return (mode == MODE_2400EC || mode == MODE_NEURAL_EC) ? 53 : mode == MODE_NEURAL ? 3 + payloadBytes(mode) : 3 + payloadBytes(mode) + (backup ? BACKUP_BYTES : 0) + (slow ? SLOW_BYTES : 0); }      // 2400EC: always 53 bytes, header and slow data inside (voicefec.h), no backup copy
// The longest packet of a transmission (with slow data and the end byte) must still go out faster than real time.
inline bool fitsRealTime(int sf, int rate, bool backup = false) { const int m = modeFromRate(rate); if ((m == MODE_2400EC || isNeural(m)) && backup) return false; return loraAirtimeMs(sf, 125.0, packetBytes(m, backup, true) + 1) < ((m == MODE_2400EC || m == MODE_NEURAL_EC) ? 120.0 : 150.0); }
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
inline int modeRate(int mode) { return mode == MODE_NEURAL ? RATE_NEURAL : mode == MODE_NEURAL_EC ? RATE_NEURAL_EC : mode == MODE_2400EC ? RATE_2400EC : mode == MODE_3200 ? 3200 : mode == MODE_1600 ? 1600 : mode == MODE_1200 ? 1200 : 2400; }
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

// ---- slow data: the 20-byte block (bytes 2k and 2k+1 go in the packet with sequence number k mod 10)
//   bytes 0-5   talker's call sign, M17 base-40 (up to 9 characters, SSID included), packets 0-2
//   bytes 6-11  receiver's call sign, the same, packets 3-5
//   bytes 12-17 talker's position: 24-bit latitude then 24-bit longitude, little endian; all 0xFF = no fix, packets 6-8
//   bytes 18-19 how the talker heard the OTHER side's last transmission: RSSI in dBm (signed byte, 0 = not heard yet), SNR in half dB (signed byte), packet 9
inline int b40(char c) { if (c >= 'a' && c <= 'z') c = (char)(c - 32); if (c >= 'A' && c <= 'Z') return 1 + (c - 'A'); if (c >= '0' && c <= '9') return 27 + (c - '0'); if (c == '-') return 37; if (c == '/') return 38; if (c == '.') return 39; return 0; }
inline void packCall(const char *s, uint8_t *o6) {
  int n = (int)strlen(s); if (n > 9) n = 9; uint64_t v = 0; for (int i = n - 1; i >= 0; i--) v = v * 40 + (uint64_t)b40(s[i]);
  for (int i = 0; i < 6; i++) o6[i] = (uint8_t)(v >> (8 * i));
}
inline void unpackCall(const uint8_t *i6, char *out10) {
  static const char A[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/."; uint64_t v = 0; for (int i = 5; i >= 0; i--) v = (v << 8) | i6[i];
  int n = 0; while (v && n < 9) { out10[n++] = A[v % 40]; v /= 40; } while (n > 0 && out10[n - 1] == ' ') n--; out10[n] = 0;
}
inline bool sameCall(const char *a, const char *b) { uint8_t x[6], y[6]; packCall(a, x); packCall(b, y); return !memcmp(x, y, 6); }
inline void packPos(bool fix, double lat, double lon, uint8_t *o6) {
  if (!fix) { memset(o6, 0xFF, 6); return; }
  if (lat < -90) lat = -90; if (lat > 90) lat = 90; while (lon < -180) lon += 360; while (lon > 180) lon -= 360;
  uint32_t a = (uint32_t)lround((lat + 90.0) / 180.0 * 16777214.0), o = (uint32_t)lround((lon + 180.0) / 360.0 * 16777214.0);
  for (int i = 0; i < 3; i++) { o6[i] = (uint8_t)(a >> (8 * i)); o6[3 + i] = (uint8_t)(o >> (8 * i)); }
}
inline bool unpackPos(const uint8_t *i6, double &lat, double &lon) {
  bool all = true; for (int i = 0; i < 6; i++) if (i6[i] != 0xFF) all = false; if (all) return false;
  uint32_t a = i6[0] | (i6[1] << 8) | ((uint32_t)i6[2] << 16), o = i6[3] | (i6[4] << 8) | ((uint32_t)i6[5] << 16);
  lat = a / 16777214.0 * 180.0 - 90.0; lon = o / 16777214.0 * 360.0 - 180.0; return true;
}
inline void packReport(bool heard, float rssi, float snr, uint8_t *o2) {
  if (!heard) { o2[0] = 0; o2[1] = 0; return; }
  long r = lroundf(rssi); if (r > -1) r = -1; if (r < -127) r = -127; long q = lroundf(2 * snr); if (q > 127) q = 127; if (q < -128) q = -128;
  o2[0] = (uint8_t)(int8_t)r; o2[1] = (uint8_t)(int8_t)q;
}
inline bool unpackReport(const uint8_t *i2, int &rssi, float &snr) { if (i2[0] == 0) return false; rssi = (int8_t)i2[0]; snr = (int8_t)i2[1] / 2.0f; return true; }
// The sender builds the block (position is refreshed at the start of every cycle) and takes two bytes of it for each packet.
inline void slowBlock(uint8_t *blk20, const char *me, const char *to, bool fix, double lat, double lon, bool heard, float rssi, float snr) {
  packCall(me, blk20); packCall(to, blk20 + 6); packPos(fix, lat, lon, blk20 + 12); packReport(heard, rssi, snr, blk20 + 18);
}
inline void slowBytes(const uint8_t *blk20, int seq, uint8_t *o2) { const int k = (seq % SLOW_CYCLE) * 2; o2[0] = blk20[k]; o2[1] = blk20[k + 1]; }
// The receiver collects the bytes. Bytes that arrive are kept: a lost packet's gap fills on the next cycle. The call signs may be put together from
// different cycles (they do not change); the position and the report are only used when all their bytes are from the same cycle, so a moving talker never gets a mixed position.
struct SlowRx {
  uint8_t b[SLOW_BLOCK]; uint16_t have; int cyc[SLOW_CYCLE];
  bool talkerOk, listenerOk, posOk, posFix, repOk, repHeard; char talker[10], listener[10]; double lat, lon; int rssi; float snr; int posUpdates;
  void reset() { memset(this, 0, sizeof *this); }
  enum { GOT_TALKER = 1, GOT_LISTENER = 2, GOT_POS = 4, GOT_REPORT = 8 };
  // Returns which items were completed or changed by this packet.
  int put(int seq, const uint8_t *two) {
    const int k = seq % SLOW_CYCLE; b[2 * k] = two[0]; b[2 * k + 1] = two[1]; have |= (uint16_t)(1 << k); cyc[k] = seq / SLOW_CYCLE; int m = 0;
    if (k < 3 && (have & 0x007) == 0x007) { char t[10]; unpackCall(b, t); if (!talkerOk || strcmp(t, talker)) { strcpy(talker, t); m |= GOT_TALKER; } talkerOk = true; }
    if (k >= 3 && k < 6 && (have & 0x038) == 0x038) { char t[10]; unpackCall(b + 6, t); if (!listenerOk || strcmp(t, listener)) { strcpy(listener, t); m |= GOT_LISTENER; } listenerOk = true; }
    if (k >= 6 && k < 9 && (have & 0x1C0) == 0x1C0 && cyc[6] == cyc[7] && cyc[7] == cyc[8]) { posFix = unpackPos(b + 12, lat, lon); posOk = true; posUpdates++; m |= GOT_POS; }
    if (k == 9) { int r; float q; const bool h = unpackReport(b + 18, r, q); if (!repOk || h != repHeard || (h && (r != rssi || q != snr))) m |= GOT_REPORT; repOk = true; repHeard = h; if (h) { rssi = r; snr = q; } }
    return m;
  }
};
// A packet is the last of a transmission when it is one byte longer than a normal one and that byte is EOT_BYTE.
inline bool isLastPacket(const uint8_t *p, int len, int mode, bool backup, bool slow) { return len == packetBytes(mode, backup, slow) + 1 && p[len - 1] == EOT_BYTE; }
// Damaged packets: a voice packet that arrived but failed its CRC. Its length is a normal packet's, or one more for the last packet (the end byte).
// Anything else with a bad CRC is not a voice packet we can recognise (a damaged LoRa header, another kind of packet): counted apart as "header errors".
inline bool isDamagedVoiceLen(int len, int mode, bool backup, bool slow) { const int pb = packetBytes(mode, backup, slow); return len == pb || len == pb + 1; }
// What a transmission lost, split three ways: n packets expected, got heard whole, damaged arrived with a bad CRC; the rest never arrived (not below 0).
inline int missingPackets(int n, int got, int damaged) { const int m = n - got - damaged; return m < 0 ? 0 : m; }
}  // namespace vl
