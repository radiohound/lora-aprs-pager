#include <stdio.h>
#include <initializer_list>
#include "voicelink.h"
#include "loraparams.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
int main() {
  using namespace vl;
  uint8_t b[300]; Kind k; int mode; uint16_t seq;
  expect(putHeader(b, K_VOICE, MODE_2400, 513) == 3 && getHeader(b, 3, k, mode, seq) && k == K_VOICE && mode == MODE_2400 && seq == 513, "header round trip, sequence over 255");
  expect(!getHeader(b, 2, k, mode, seq), "a header needs 3 bytes");
  b[0] = 0x00; expect(!getHeader(b, 3, k, mode, seq), "kind 0 is not a packet of ours");
  b[0] = 0x70; expect(!getHeader(b, 3, k, mode, seq), "kind 7 is not one either");
  expect(payloadBytes(MODE_1200) == 24 && payloadBytes(MODE_1600) == 32 && framesPer(MODE_1600) * frameSamples(MODE_1600) == FRAMES * 160 && modeFromRate(1600) == MODE_1600 && modeRate(MODE_1600) == 1600 && modeFromRate(1200) == MODE_1200, "1200: 4 frames of 40 ms, still 160 ms a packet");
  expect(loraAirtimeMs(8, 125.0, 3 + payloadBytes(MODE_1600)) < 150.0 && loraAirtimeMs(8, 125.0, 3 + payloadBytes(MODE_2400)) > 160.0, "at SF8 only 1600 keeps up with real time");
  { bool ok = true; for (int sf = 5; sf <= 12; sf++) for (int r : {1600, 2400, 3200}) { int s2 = sf, r2 = r; fixVoiceParams(s2, r2); ok = ok && fitsRealTime(s2, r2) && (fitsRealTime(sf, r) == (s2 == sf && r2 == r)); }
    int s = 8, r = 3200; fixVoiceParams(s, r); int s9 = 9, r9 = 2400; fixVoiceParams(s9, r9); int s7 = 7, r7 = 3200; bool c7 = fixVoiceParams(s7, r7);
    expect(ok && s == 8 && r == 1600 && s9 == 8 && r9 == 1600 && !c7 && s7 == 7 && r7 == 3200, "every combination ends up at one that keeps up; SF8 3200 -> 1600, SF9 -> SF8, SF7 3200 stays"); }
  expect(payloadBytes(MODE_2400) == 48 && payloadBytes(MODE_3200) == 64 && 3 + payloadBytes(MODE_3200) <= 72, "voice payload: 8 frames of 6 or 8 bytes");
  expect(snrLimit(7) == -7.5f && snrLimit(5) == -2.5f && snrLimit(12) == -20.0f, "SNR limits by spreading factor");
  expect(sensitivity(7) == -118.0f && sensitivity(9) == -123.0f, "sensitivity by spreading factor");
  expect(bwKHz(0) == 125.0f && bwKHz(1) == 250.0f && bwKHz(2) == 500.0f && bwKHz(9) == 125.0f, "bandwidth codes");
  // a report
  bool heard[MAX_PACKETS]; for (int i = 0; i < MAX_PACKETS; i++) heard[i] = true; heard[0] = false; heard[9] = false; heard[37] = false;
  int n = packResult(b, MODE_2400, 35, 38, -79.4f, -81.6f, 12.25f, heard, "K6ATV-6");
  Result r; expect(unpackResult(b, n, r), "a report unpacks");
  expect(r.got == 35 && r.total == 38 && r.rssiAvg == -79 && r.rssiMin == -82 && r.snr == 12.5f && r.mapBytes == 5 && strcmp(r.call, "K6ATV-6") == 0, "report fields (RSSI rounded to dB, SNR to half dB)");
  expect(r.lost(0) && r.lost(9) && r.lost(37) && !r.lost(1) && !r.lost(8) && !r.lost(36) && !r.lost(38) && !r.lost(-1), "loss map, edges included");
  expect(n == 3 + 6 + 5 + 7, "report length: header 3, six fields, map, call sign");
  // the longest transmission: 187 packets, 30 s, and a long call sign (cut at 9)
  n = packResult(b, MODE_3200, 187, 187, -50, -64, 12.5f, heard, "K6ATV-12345");
  expect(unpackResult(b, n, r) && r.total == 187 && r.mapBytes == 24 && strcmp(r.call, "K6ATV-123") == 0 && n <= 3 + 6 + 26 + 9, "a 30 s report fits, call sign cut at 9");
  expect(r.lost(0) && r.lost(9) && !r.lost(100), "loss map of the long report");
  // positive-looking and extreme values
  n = packResult(b, MODE_2400, 0, 0, 0, 0, -20.0f, heard, "");
  expect(unpackResult(b, n, r) && r.got == 0 && r.total == 0 && r.mapBytes == 0 && r.snr == -20.0f && r.call[0] == 0, "an empty report, negative SNR, no call sign");
  // damaged ones are refused
  n = packResult(b, MODE_2400, 35, 38, -79, -80, 12, heard, "K6ATV-6");
  expect(!unpackResult(b, 8, r), "too short");
  expect(!unpackResult(b, 9 + 2, r), "a loss map that does not fit in the packet is refused");
  b[0] = (uint8_t)((K_VOICE << 4) | MODE_2400); expect(!unpackResult(b, n, r), "a voice packet is not a report");
  b[0] = (uint8_t)((K_RESULT << 4) | MODE_2400); b[4] = 250; expect(!unpackResult(b, n, r), "a total beyond the limit is refused");
  // the goodbye
  { uint8_t g[20]; char who[12]; int n = packBye(g, "K6ATV-12345"); expect(n == 3 + 9 && unpackBye(g, n, who) && strcmp(who, "K6ATV-123") == 0, "bye carries the call sign, cut at 9");
    n = packBye(g, "K6ATV-4"); expect(unpackBye(g, n, who) && strcmp(who, "K6ATV-4") == 0, "bye round trip");
    putHeader(g, K_VOICE, MODE_2400, 1); expect(!unpackBye(g, 8, who), "a voice packet is not a bye"); expect(getHeader(g, 3, k, mode, seq) && k == K_VOICE, "header unchanged"); }
  { uint8_t g[20]; char who[12]; int n = packHello(g, "K6ATV-4"); expect(n == 3 + 7 && unpackHello(g, n, who) && strcmp(who, "K6ATV-4") == 0, "hello round trip");
    expect(!unpackBye(g, n, who) && getHeader(g, n, k, mode, seq) && k == K_HELLO, "a hello is not a bye"); n = packBye(g, "K6ATV-4"); expect(!unpackHello(g, n, who), "and a bye is not a hello"); }
  // the backup copy
  { uint8_t f[16], g[16], o[14]; for (int i = 0; i < 16; i++) f[i] = (uint8_t)(i * 37 + 11);
    for (int fr = 0; fr < 4; fr++) f[fr * 4 + 3] &= 0xF0;                           // 28 bits per frame: the last 4 bits of the 4th byte are unused
    pack700c(f, o); unpack700c(o, g); expect(memcmp(f, g, 16) == 0, "700C backup: four frames pack into 14 bytes and unpack unchanged");
    for (int i = 0; i < 16; i++) f[i] = 0xFF; for (int fr = 0; fr < 4; fr++) f[fr * 4 + 3] = 0xF0; pack700c(f, o); unpack700c(o, g);
    bool all = true; for (int i = 0; i < 14; i++) if (o[i] != 0xFF) all = false; expect(all && memcmp(f, g, 16) == 0, "all ones: 112 bits fill the 14 bytes exactly");
    expect(BACKUP_BYTES == 14 && packetBytes(MODE_3200, true) == 3 + 64 + 14 && packetBytes(MODE_2400, false) == 3 + 48, "packet sizes with and without the backup copy"); }
  expect(fitsRealTime(7, 3200, true) && fitsRealTime(7, 2400, true) && fitsRealTime(7, 1600, true), "SF7: every rate fits with the backup copy (144, 123, 98 ms)");
  expect(!fitsRealTime(8, 1600, true) && fitsRealTime(8, 1600, false), "SF8: 1600 fits only without the backup copy (175 ms with, 144 without)");
  expect(fitsRealTime(7, 3200) == fitsRealTime(7, 3200, false), "the default argument means no backup copy");
  { int sf = 8, rate = 1600; bool bk = true; expect(fixVoiceParams(sf, rate, bk) && !bk && sf == 8 && rate == 1600, "SF8 + 1600 + backup: the backup goes, the range setting stays");
    sf = 7; rate = 3200; bk = true; expect(!fixVoiceParams(sf, rate, bk) && bk && rate == 3200, "SF7 + 3200 + backup is left alone");
    sf = 8; rate = 3200; bk = true; expect(fixVoiceParams(sf, rate, bk) && !bk && rate == 1600 && sf == 8, "SF8 + 3200 + backup: backup off, then 1600 as before");
    sf = 9; rate = 1600; bk = false; expect(fixVoiceParams(sf, rate, bk) && sf == 8, "no backup asked: the old correction applies"); }
  if (!fails) printf("all voicelink tests passed\n"); return fails ? 1 : 0;
}
