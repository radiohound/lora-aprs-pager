// Voice over LoRa, 2400 EC: filling the holes where frames were lost. Uses Codec2's own tables (quantise.h of the pinned library, unchanged).
// A lost frame is replaced by a guess made from the frames around it, the way the simulator tested it (docs/voice.md):
//   one lost frame:  the voicing and the LSP indexes (the shape of the sound) are averaged between the frames before and after; pitch and loudness are held
//   two in a row:    the frame before, repeated quietly (and the second one leans on the frame after, if it is known)
//   three or more:   silence (Walter prefers silence for long gaps)
// The trap at 2400: pitch and loudness (the "WoE" index) are coded as a CHANGE from the previous frame, so a frame that is lost or guessed wrongly disturbs the next
// few. Tracker follows what the decoder believes (xq) and picks the index that changes it least.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "voicefec.h"
extern "C" {
#include "defines.h"
#include "quantise.h"
}

namespace vfill {
static const int FIELDS = 14;                          // 2400 frame: voicing x2, WoE (8 bits), 10 LSPs, 2 spare bits (as Codec2 packs them)
static const float GEC[2] = { 0.8f, 0.9f };
inline int fieldBits(int i) { return i < 2 ? 1 : i == 2 ? 8 : i < 13 ? lsp_bits(i - 3) : 2; }
inline void rd(const uint8_t *f, int *x) { unsigned n = 0; for (int i = 0; i < FIELDS; i++) x[i] = codec2_unpack(f, &n, fieldBits(i)); }
inline void wr(const int *x, uint8_t *f) { memset(f, 0, 6); unsigned n = 0; for (int i = 0; i < FIELDS; i++) pack(f, &n, x[i], fieldBits(i)); }

struct Tracker {
  float xq[2] = { 0, 0 };
  void reset() { xq[0] = xq[1] = 0; }
  // Call for every frame the decoder is given (real or guessed), in order.
  void step(const uint8_t *frame) { int x[FIELDS]; rd(frame, x); const int n = x[2]; for (int i = 0; i < 2; i++) xq[i] = GEC[i] * xq[i] + ge_cb[0].cb[2 * n + i]; }
  // A guess for a lost frame: prev = the frame before it (always), next = the one after (or nullptr if not known).
  void guess(const uint8_t *prev, const uint8_t *next, uint8_t *out) const {
    int x[FIELDS]; rd(prev, x);
    if (next) { int y[FIELDS]; rd(next, y); x[0] = x[1]; x[1] = y[0]; for (int i = 3; i < 13; i++) x[i] = (x[i] + y[i] + 1) / 2; }
    int bi = 0; float bd = 1e9f;                       // the index whose decoded change stays closest to nothing: pitch and loudness held
    for (int n = 0; n < 256; n++) { const float d0 = (GEC[0] - 1) * xq[0] + ge_cb[0].cb[2 * n], d1 = (GEC[1] - 1) * xq[1] + ge_cb[0].cb[2 * n + 1]; const float d = d0 * d0 * 100 + d1 * d1; if (d < bd) { bd = d; bi = n; } }
    x[2] = bi; wr(x, out);
  }
};
// Fades 160 samples (8 kHz) from gain g0 to g1.
inline void fade(int16_t *s, int n, float g0, float g1) { for (int i = 0; i < n; i++) s[i] = (int16_t)(s[i] * (g0 + (g1 - g0) * i / n)); }

// The receiving side of 2400 EC, without any hardware (so it can be run on a computer against real speech): the frames of the transmission by number, which are
// there, and the rule for filling the others. Frame f is block f/6, number f%6 in it. ok[f]: 0 missing, 1 heard in a packet with a good CRC, 2 repaired from a damaged one.
struct EcRx {
  uint8_t (*fr)[6] = nullptr; uint8_t *ok = nullptr; int maxFrames = 0;            // storage (the caller provides it: PSRAM on the devices)
  Tracker track; uint8_t last[6] = {0}; bool haveLast = false;
  int fixedPk = 0, fixedFr = 0, guessed = 0, silent = 0;
  int maxSeq = -1; bool ended = false; int total = -1;                              // the sequence moving on: highest packet number passed, and the total once the end is known
  void reset() { if (fr) { memset(fr, 0, (size_t)maxFrames * 6); memset(ok, 0, maxFrames); } track.reset(); haveLast = false; fixedPk = fixedFr = guessed = silent = 0; maxSeq = -1; ended = false; total = -1; }
  // Has the packet that carries frame f been passed (heard or lost)? Even frames come in packet f/6, odd ones in the next.
  bool known(int f) const { const int pk = (f % 2 == 0) ? f / 6 : f / 6 + 1; return f >= 0 && f < maxFrames && (pk <= maxSeq || ended) && (!ended || f < 6 * (total - 1)); }
  // Takes the frames of a packet whose header was found believable. Returns how many frames were new.
  int store(const vf::Unpacked &u, bool crcGood) {
    int n = 0;
    for (int k = 0; k < vf::FRAMES_PER_PACKET; k++) {
      const int f = vf::frameIndex(u.seq, k); if (f < 0 || f >= maxFrames || !u.frameOk[k]) continue;
      if (crcGood) { memcpy(fr[f], u.frame[k], 6); __sync_synchronize(); ok[f] = 1; n++; }
      else if (ok[f] == 0) { memcpy(fr[f], u.frame[k], 6); __sync_synchronize(); ok[f] = 2; fixedFr++; n++; }
    }
    if (!crcGood && n > 0) fixedPk++;
    if ((int)u.seq > maxSeq) maxSeq = u.seq;
    return n;
  }
  // Gives the decoder frame f, or a guess for it, or silence. decode(frame6) must put 160 samples (8 kHz) in o; returns nothing. o gets silence for a gap of three or more.
  template <class Dec> void play(int f, int16_t *o, Dec decode) {
    if (f < 0 || f >= maxFrames) { memset(o, 0, 160 * 2); silent++; return; }
    if (ok[f]) { decode(fr[f]); track.step(fr[f]); memcpy(last, fr[f], 6); haveLast = true; return; }
    int s = f; while (s > 0 && !ok[s - 1] && s > f - 3) s--;                          // where this run of lost frames began (looking back 3 is enough to tell 'three or more')
    int e = f + 1; while (e < f + 3 && known(e) && !ok[e]) e++;                        // where it ends: the first heard frame, an unknown one, or far enough
    const int L = e - s, pos = f - s; const uint8_t *next = (known(e) && ok[e]) ? fr[e] : nullptr;
    if (L >= 3 || !haveLast) { memset(o, 0, 160 * 2); silent++; return; }
    uint8_t g[6]; track.guess(last, (L == 1 || pos == 1) ? next : nullptr, g); guessed++;
    decode(g); track.step(g); memcpy(last, g, 6); haveLast = true;
    if (L == 2) { if (pos == 0) fade(o, 160, 0.9f, 0.7f); else fade(o, 160, 0.7f, 0.8f); }
  }
};
}  // namespace vfill
