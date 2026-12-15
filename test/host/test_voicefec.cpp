#include <stdio.h>
#include <stdlib.h>
#include "voicefec.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
static uint32_t rs = 12345; static uint32_t rnd() { rs = rs * 1664525u + 1013904223u; return rs >> 8; }
// brute-force reference: the nearest of the 4096 codewords
static uint32_t refDec(uint32_t w, int &dist) { uint32_t b = 0; dist = 99; for (uint32_t d = 0; d < 4096; d++) { int x = vf::pop32(w ^ vf::golayEnc(d)); if (x < dist) { dist = x; b = d; } } return b; }
static uint32_t flipRand(uint32_t w, int n) { uint32_t m = 0; while (vf::pop32(m) < n) m |= 1u << (rnd() % 24); return w ^ m; }
static bool protSame(const vf::Unpacked &u, const uint8_t f[6][6]) { for (int z = 0; z < 6; z++) { if (!u.frameOk[z]) return false; for (int j = 0; j < vf::PROT_BITS; j++) if (vf::frameBit(u.frame[z], vf::PROT[j]) != vf::frameBit(f[z], vf::PROT[j])) return false; } return true; }
int main() {
  using namespace vf; golayInit();
  { bool ok = true; for (uint32_t d = 0; d < 4096; d++) { int dist; ok = ok && golayDec(golayEnc(d), dist) == d && dist == 0; } expect(ok, "every 12-bit value survives encode then decode, no errors"); }
  { bool ok = true, ok2 = true; for (int t = 0; t < 20000; t++) { uint32_t d = rnd() & 0xFFF; int n = 1 + rnd() % 3; int dist; uint32_t r = golayDec(flipRand(golayEnc(d), n), dist); ok = ok && r == d && dist == n; }
    expect(ok, "1 to 3 wrong bits (parity bit included) are corrected and counted");
    for (int t = 0; t < 20000; t++) { uint32_t d = rnd() & 0xFFF; int dist; golayDec(flipRand(golayEnc(d), 4), dist); ok2 = ok2 && dist >= 4; }
    expect(ok2, "4 wrong bits are always flagged (distance 4 or more)"); }
  { bool ok = true; for (int t = 0; t < 3000; t++) { uint32_t w = rnd() & 0xFFFFFF; int d1, d2; uint32_t a = golayDec(w, d1), b = refDec(w, d2); if (d2 <= 3) ok = ok && a == b && d1 == d2; else ok = ok && d1 >= 4; } expect(ok, "agrees with a brute-force nearest-codeword search on random words"); }
  // packets
  uint8_t fr[6][6], slow[2], pk[53]; for (int i = 0; i < 6; i++) for (int j = 0; j < 6; j++) fr[i][j] = rnd(); slow[0] = rnd(); slow[1] = rnd();
  packPacket(pk, 0x21, 0xABCD, slow, fr);
  Unpacked u; expect(unpackPacket(pk, 53, u) && u.hdrOk && u.hdrByte == 0x21 && u.seq == 0xABCD && u.slow[0] == slow[0] && u.slow[1] == slow[1] && memcmp(u.frame, fr, sizeof fr) == 0 && u.totalFixed == 0 && u.avgDist == 0, "a clean packet unpacks to what was packed");
  expect(!unpackPacket(pk, 52, u), "a packet under 53 bytes is refused");
  { uint8_t pk2[54]; memcpy(pk2, pk, 53); pk2[53] = 0x04; expect(unpackPacket(pk2, 54, u) && u.seq == 0xABCD, "the end byte after the 53 is ignored"); }
  { bool allSeq = true; for (int s = 0; s < 65536; s += 257) { packPacket(pk, 0x23, s, slow, fr); allSeq = allSeq && unpackPacket(pk, 53, u) && u.seq == s && u.hdrByte == 0x23; } expect(allSeq, "sequence numbers over the whole 16 bits"); }
  // 1 to 3 wrong bits in each of the 8 words, flipped on the wire
  for (int wi = 0; wi < 8; wi++) {
    int pos0 = wi < 2 ? wi * 24 : 64 + (wi - 2) * 24;                        // word wi starts at this bit of the packet before spreading (the 16 slow bits sit after the 2 header words)
    bool ok = true;
    for (int n = 1; n <= 3; n++) for (int t = 0; t < 200; t++) {
      packPacket(pk, 0x21, 1234, slow, fr); uint32_t m = 0; while (pop32(m) < n) m |= 1u << (rnd() % 24);
      for (int b = 0; b < 24; b++) if ((m >> b) & 1) { int w = spread(pos0 + b); pk[w / 8] ^= 1 << (w % 8); }
      ok = ok && unpackPacket(pk, 53, u) && u.hdrOk && u.seq == 1234 && memcmp(u.frame, fr, sizeof fr) == 0 && u.slow[0] == slow[0] && u.totalFixed == n;
    }
    expect(ok, "1 to 3 wrong bits in one Golay word are all repaired");
    packPacket(pk, 0x21, 1234, slow, fr); for (int b = 0; b < 4; b++) { int w = spread(pos0 + b * 5); pk[w / 8] ^= 1 << (w % 8); }
    unpackPacket(pk, 53, u); expect(wi < 2 ? !u.hdrOk : !u.frameOk[wi - 2], "4 wrong bits in one word are flagged");
    if (wi >= 2) { bool others = true; for (int z = 0; z < 6; z++) if (z != wi - 2) others = others && u.frameOk[z]; expect(others && u.hdrOk, "and the other words are not blamed"); }
  }
  // a burst of consecutive bits on the wire (one bad LoRa symbol) must not put 4 errors in any one word
  for (int L = 1; L <= 8; L++) { bool ok = true; for (int s = 0; s + L <= PACKET_BITS; s++) { packPacket(pk, 0x21, 77, slow, fr); for (int b = 0; b < L; b++) pk[(s + b) / 8] ^= 1 << ((s + b) % 8); ok = ok && unpackPacket(pk, 53, u) && u.hdrOk && u.seq == 77 && protSame(u, fr); }
    char m[120]; snprintf(m, sizeof m, "a burst of %d consecutive wire bits anywhere: header and every protected word repaired", L); expect(ok, m); }
  // the frame order
  { const int B = 40; int seen[6 * B + 6]; memset(seen, 0, sizeof seen); bool ok = true;
    for (int p = 0; p <= B; p++) for (int k = 0; k < 6; k++) { int f = frameIndex(p, k); if (f < 0) { ok = ok && p == 0 && k % 2 == 1; continue; } if (f >= 6 * B) { ok = ok && p == B && k % 2 == 0; continue; } seen[f]++; }
    for (int f = 0; f < 6 * B; f++) ok = ok && seen[f] == 1; expect(ok, "every frame is carried by exactly one packet; the first has no odd frames, the extra last one no even ones"); }
  { bool ok = true, two = false; for (int p = 1; p < 60; p++) {          // lose packet p whole: which frames go, and how long are the runs
      bool lost[6 * 62 + 6] = {0}; for (int k = 0; k < 6; k++) { int f = frameIndex(p, k); if (f >= 0) lost[f] = true; }
      int run = 0, best = 0; for (int f = 0; f < 6 * 62; f++) { run = lost[f] ? run + 1 : 0; if (run > best) best = run; if (run == 2) two = true; }
      ok = ok && best <= 2; }
    expect(ok && two, "losing a whole packet leaves holes of one frame, or two where the blocks meet, never more"); }
  if (!fails) printf("all voicefec tests passed\n"); return fails ? 1 : 0;
}
