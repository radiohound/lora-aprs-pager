// Voice over LoRa: the error-corrected 2400 packet (mode "2400 EC"). Plain C++, no hardware: shared by the sender and the receiver, and tested on a computer.
// Design: docs/voice.md ("2400 EC"). A packet carries 6 Codec2 2400 frames of 48 bits (20 ms each, so 120 ms of sound), 53 bytes in all:
//   header 24 bits (kind+mode byte, 16-bit sequence) as 2 Golay words   48 bits
//   slow data, not protected                                            16 bits
//   6 frames x the 12 most important bits, each as one Golay word       144 bits
//   6 frames x the other 36 bits, not protected                         216 bits
//                                                                       424 bits = 53 bytes
// Golay (24,12) corrects up to 3 wrong bits per word and detects 4. Then bit i of the packet is sent at position i*151 mod 424, so one bad LoRa symbol
// (a burst of bits) does not land in one word. Frames are interleaved across two packets: see frameAt().
#pragma once
#include "psbss.h"
#include <stdint.h>
#include <string.h>

namespace vf {
static const int PACKET_BYTES = 53, PACKET_BITS = 424, FRAME_BYTES = 6, FRAME_BITS = 48, FRAMES_PER_PACKET = 6, PROT_BITS = 12;
// The protected bits of a 48-bit frame (bit 0 = the first bit packed): voicing, the pitch/loudness index, the top bits of the first two LSPs. Chosen by flipping each bit and measuring the harm.
static const uint8_t PROT[PROT_BITS] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14 };

// ---- Golay (24,12): the (23,12) code with generator 0xC75, plus an overall parity bit (bit 0 of the 24)
static uint32_t *golayTab = nullptr;                        // syndrome -> the error pattern of weight up to 3 (the code is perfect: all 2048 are used)
static bool golayReady = false;
inline uint32_t golayRem(uint32_t v) { for (int i = 22; i >= 11; i--) if ((v >> i) & 1) v ^= (uint32_t)0xC75 << (i - 11); return v & 0x7FF; }
inline int pop32(uint32_t v) { int n = 0; while (v) { n += v & 1; v >>= 1; } return n; }
inline void golayInit() {
  if (golayReady) return;
  if (!golayTab) golayTab = *psArray<uint32_t[2048]>();   // 8 KB, claimed at the first use
  golayTab[0] = 0;
  for (int a = 0; a < 23; a++) {
    golayTab[golayRem(1u << a)] = 1u << a;
    for (int b = a + 1; b < 23; b++) {
      golayTab[golayRem((1u << a) | (1u << b))] = (1u << a) | (1u << b);
      for (int c = b + 1; c < 23; c++) golayTab[golayRem((1u << a) | (1u << b) | (1u << c))] = (1u << a) | (1u << b) | (1u << c);
    }
  }
  golayReady = true;
}
inline uint32_t golayEnc(uint32_t d12) { d12 &= 0xFFF; const uint32_t c = (d12 << 11) | golayRem(d12 << 11); return (c << 1) | (uint32_t)(pop32(c) & 1); }
// Decodes a 24-bit word. dist = how many bits had to change (0..3 corrected for sure; 4 means "damaged beyond repair", the data is then not to be trusted).
inline uint32_t golayDec(uint32_t w24, int &dist) {
  golayInit();
  const uint32_t r = (w24 >> 1) & 0x7FFFFF, e = golayTab[golayRem(r)], c = r ^ e;
  dist = pop32(e) + (((pop32(c) & 1) != (w24 & 1)) ? 1 : 0);
  return c >> 11;
}

// ---- the packet
inline int protBitPos(int j) { return PROT[j]; }
inline bool isProt(int k, const uint8_t *prot = PROT) { for (int j = 0; j < PROT_BITS; j++) if (prot[j] == k) return true; return false; }
inline int frameBit(const uint8_t *f, int k) { return (f[k / 8] >> (7 - k % 8)) & 1; }
inline int spread(int i) { return (int)(((uint32_t)i * 151u) % PACKET_BITS); }

// (plain functions, not lambdas: on the device's compiler a lambda that advanced a counter left it unchanged, and the packet came out as garbage)
inline void putWord(uint8_t *pl, int &n, uint32_t d) { const uint32_t w = golayEnc(d); for (int i = 0; i < 24; i++) pl[n++] = (w >> i) & 1; }
inline uint32_t getBits(const uint8_t *q, int &pos, int bits) { uint32_t w = 0; for (int i = 0; i < bits; i++) { w |= (uint32_t)q[pos] << i; pos++; } return w; }
// frames: 6 frames of 6 bytes in packet order (see frameAt). hdrByte = kind << 4 | mode. slow = 2 bytes. Writes 53 bytes.
inline void packPacket(uint8_t *out, uint8_t hdrByte, uint16_t seq, const uint8_t *slow, const uint8_t frames[FRAMES_PER_PACKET][FRAME_BYTES], const uint8_t *prot = PROT) {
  golayInit();
  uint8_t pl[PACKET_BITS]; int n = 0;
  const uint32_t h = (uint32_t)hdrByte | ((uint32_t)seq << 8);
  putWord(pl, n, h & 0xFFF); putWord(pl, n, (h >> 12) & 0xFFF);
  for (int s = 0; s < 2; s++) for (int i = 0; i < 8; i++) pl[n++] = (slow[s] >> i) & 1;
  for (int z = 0; z < FRAMES_PER_PACKET; z++) { uint32_t d = 0; for (int j = 0; j < PROT_BITS; j++) d |= (uint32_t)frameBit(frames[z], prot[j]) << j; putWord(pl, n, d); }
  for (int z = 0; z < FRAMES_PER_PACKET; z++) for (int k = 0; k < FRAME_BITS; k++) if (!isProt(k, prot)) pl[n++] = frameBit(frames[z], k);
  uint8_t a[PACKET_BITS]; for (int i = 0; i < PACKET_BITS; i++) a[spread(i)] = pl[i];
  memset(out, 0, PACKET_BYTES); for (int i = 0; i < PACKET_BITS; i++) if (a[i]) out[i / 8] |= (uint8_t)(1 << (i % 8));
}

struct Unpacked {
  uint8_t hdrByte; uint16_t seq; uint8_t slow[2];
  uint8_t frame[FRAMES_PER_PACKET][FRAME_BYTES];
  int hdrDist[2];                                  // bits corrected in each header word (4 = not repairable)
  int frameDist[FRAMES_PER_PACKET];                // the same for each frame's protected word
  bool hdrOk;                                      // both header words repaired (3 or fewer wrong bits each)
  bool frameOk[FRAMES_PER_PACKET];                 // this frame's word was repaired
  float avgDist;                                   // mean over all 8 words: a damaged packet with a high mean is not to be believed
  int totalFixed;                                  // bits repaired in all 8 words
};
// len must be at least 53 (a last packet has one more byte, the end marker, which is not looked at here).
// prot: which 12 bits of each frame travelled in the protected words. Codec2's unless said otherwise (neural voice has its own).
inline bool unpackPacket(const uint8_t *in, int len, Unpacked &u, const uint8_t *prot = PROT) {
  if (len < PACKET_BYTES) return false;
  golayInit();
  uint8_t q[PACKET_BITS]; for (int i = 0; i < PACKET_BITS; i++) q[i] = (in[spread(i) / 8] >> (spread(i) % 8)) & 1;
  int pos = 0;
  int sum = 0;
  uint32_t d0 = golayDec(getBits(q, pos, 24), u.hdrDist[0]); uint32_t d1 = golayDec(getBits(q, pos, 24), u.hdrDist[1]);
  sum += u.hdrDist[0] + u.hdrDist[1];
  u.hdrOk = u.hdrDist[0] <= 3 && u.hdrDist[1] <= 3;
  const uint32_t h = d0 | (d1 << 12); u.hdrByte = (uint8_t)(h & 0xFF); u.seq = (uint16_t)(h >> 8);
  u.slow[0] = (uint8_t)getBits(q, pos, 8); u.slow[1] = (uint8_t)getBits(q, pos, 8);
  memset(u.frame, 0, sizeof u.frame);
  for (int z = 0; z < FRAMES_PER_PACKET; z++) {
    const uint32_t d = golayDec(getBits(q, pos, 24), u.frameDist[z]); sum += u.frameDist[z]; u.frameOk[z] = u.frameDist[z] <= 3;
    for (int j = 0; j < PROT_BITS; j++) if ((d >> j) & 1) u.frame[z][prot[j] / 8] |= (uint8_t)(0x80 >> (prot[j] % 8));
  }
  for (int z = 0; z < FRAMES_PER_PACKET; z++) for (int k = 0; k < FRAME_BITS; k++) if (!isProt(k, prot)) { const int bit = q[pos]; pos++; if (bit) u.frame[z][k / 8] |= (uint8_t)(0x80 >> (k % 8)); }
  u.avgDist = sum / 8.0f; u.totalFixed = sum;
  return true;
}

// ---- how the frames are spread over packets (sliding interleave): there are 6 frames in a 120 ms block. Packet p carries frames 0, 2, 4 of block p and
// frames 1, 3, 5 of block p-1 (position k in the packet: even k = this block, odd k = the previous one). So a lost packet costs every other frame of two blocks:
// holes of one frame, except where the two blocks meet (frames 6p-1 and 6p), a hole of two; the receiver plays block b when packet b+1 has arrived. One more packet at the end carries the odd frames of the last block.
inline int frameBlock(int p, int k) { return (k % 2 == 0) ? p : p - 1; }      // block number of position k in packet p (-1 = none: before the first block)
inline int frameIndex(int p, int k) { const int b = frameBlock(p, k); return b < 0 ? -1 : b * FRAMES_PER_PACKET + k; }     // frame number counted over the whole transmission, -1 = none

// The most the sender can put out at once: 30 s of sound is 250 blocks, so 251 packets (the last one carries the odd frames of the final block).
static const int MAX_PACKETS = 255;                // the report's counts are one byte (voicelink.h)
}  // namespace vf
