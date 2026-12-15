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
  // damaged packets (Step 1 of the loss protection): right length or one more = damaged voice packet; anything else = header error
  { const int pb = packetBytes(MODE_2400, false, true);
    expect(isDamagedVoiceLen(pb, MODE_2400, false, true) && isDamagedVoiceLen(pb + 1, MODE_2400, false, true), "a damaged packet has the normal length, or one more for the last one");
    expect(!isDamagedVoiceLen(pb - 1, MODE_2400, false, true) && !isDamagedVoiceLen(pb + 2, MODE_2400, false, true) && !isDamagedVoiceLen(0, MODE_2400, false, true) && !isDamagedVoiceLen(255, MODE_2400, false, true), "other lengths are header errors");
    expect(isDamagedVoiceLen(packetBytes(MODE_3200, true, false), MODE_3200, true, false) && !isDamagedVoiceLen(packetBytes(MODE_3200, true, false), MODE_3200, false, false), "the length follows the session's mode, backup and slow flags, not the bytes");
    expect(missingPackets(45, 30, 12) == 3 && missingPackets(45, 45, 0) == 0 && missingPackets(10, 8, 5) == 0, "got + damaged + missing = total; never below 0");
    expect(30 + 12 + missingPackets(45, 30, 12) == 45, "the three counts add up to the total"); }
  // 2400 EC: 53-byte packets of 120 ms, SF7 only, no backup copy
  { expect(modeFromRate(RATE_2400EC) == MODE_2400EC && modeRate(MODE_2400EC) == RATE_2400EC && isEC(MODE_2400EC) && !isEC(MODE_2400) && packetMs(MODE_2400EC) == 120 && packetMs(MODE_2400) == 160 && framesPer(MODE_2400EC) == 6, "2400 EC: its own mode, 6 frames of 20 ms in 120 ms");
    expect(packetBytes(MODE_2400EC, false, true) == 53 && packetBytes(MODE_2400EC, true, false) == 53, "2400 EC packets are 53 bytes whatever the flags");
    expect(fitsRealTime(7, RATE_2400EC) && !fitsRealTime(8, RATE_2400EC) && !fitsRealTime(7, RATE_2400EC, true), "2400 EC fits at SF7 only, and has no backup copy");
    int sf = 8, r = RATE_2400EC; fixVoiceParams(sf, r); int sf7 = 7, r7 = RATE_2400EC; bool b7 = true; fixVoiceParams(sf7, r7, b7);
    expect(sf == 8 && r == 1600 && sf7 == 7 && r7 == RATE_2400EC && !b7, "SF8 + 2400 EC falls back to 1600; SF7 keeps it and drops the backup copy");
    bool heard[MAX_PACKETS]; for (int i = 0; i < MAX_PACKETS; i++) heard[i] = true; uint8_t b[96]; Result rr;
    int n = packResult(b, MODE_2400EC, 251, 251, -80, -90, 5, heard, "K6ATV-12345");
    expect(n <= 64 && unpackResult(b, n, rr) && rr.total == 251 && rr.got == 251, "a 30 s 2400 EC report (251 packets) fits in 64 bytes"); }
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
  b[0] = (uint8_t)((K_RESULT << 4) | MODE_2400); b[4] = 255; b[8] = 32; expect(!unpackResult(b, n, r), "a loss map longer than the packet is refused (the largest total is 255)");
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
  expect(fitsRealTime(7, 3200, true) && fitsRealTime(7, 2400, true) && fitsRealTime(7, 1600, true), "SF7: every rate fits with the backup copy, slow data and the end byte (149, 123, 103 ms)");
  expect(!fitsRealTime(8, 1600, true) && fitsRealTime(8, 1600, false), "SF8: 1600 fits only without the backup copy (185 ms with, 144 without)");
  expect(fitsRealTime(7, 3200) == fitsRealTime(7, 3200, false), "the default argument means no backup copy");
  { int sf = 8, rate = 1600; bool bk = true; expect(fixVoiceParams(sf, rate, bk) && !bk && sf == 8 && rate == 1600, "SF8 + 1600 + backup: the backup goes, the range setting stays");
    sf = 7; rate = 3200; bk = true; expect(!fixVoiceParams(sf, rate, bk) && bk && rate == 3200, "SF7 + 3200 + backup is left alone");
    sf = 8; rate = 3200; bk = true; expect(fixVoiceParams(sf, rate, bk) && !bk && rate == 1600 && sf == 8, "SF8 + 3200 + backup: backup off, then 1600 as before");
    sf = 9; rate = 1600; bk = false; expect(fixVoiceParams(sf, rate, bk) && sf == 8, "no backup asked: the old correction applies"); }
  // ---- slow data
  { char c[10]; uint8_t o[6];
    for (const char *call : {"K6ATV-10", "N0CALL", "W2HAB-11", "K6ATV-123", "A", "DL1ABC/P", "K6.ATV-9"}) { packCall(call, o); unpackCall(o, c); expect(strcmp(c, call) == 0, call); }
    packCall("k6atv-7", o); unpackCall(o, c); expect(strcmp(c, "K6ATV-7") == 0, "lower case becomes upper case");
    packCall("", o); unpackCall(o, c); expect(c[0] == 0 && o[0] == 0 && o[5] == 0, "an empty call sign is six zero bytes");
    packCall("K6ATV-1234567", o); unpackCall(o, c); expect(strcmp(c, "K6ATV-123") == 0, "cut at 9 characters");
    packCall(".........", o); uint64_t v = 0; for (int i = 5; i >= 0; i--) v = (v << 8) | o[i]; expect(v < (1ULL << 48) && v > 0, "the largest 9-character call sign fits 48 bits");
    expect(sameCall("K6ATV-7", "k6atv-7") && !sameCall("K6ATV-7", "K6ATV-8") && !sameCall("K6ATV", "K6ATV-7"), "call sign comparison"); }
  { const double pts[][2] = {{37.8816, -121.9142}, {-33.8688, 151.2093}, {0, 0}, {89.9999, 179.999}, {-89.99, -179.99}, {51.5, -0.12}};
    bool ok = true; uint8_t o[6]; for (auto &pt : pts) { double la, lo; packPos(true, pt[0], pt[1], o); ok = ok && unpackPos(o, la, lo) && fabs(la - pt[0]) < 2e-5 && fabs(lo - pt[1]) < 3e-5; }
    expect(ok, "position round trip within about 2 m");
    double la, lo; packPos(false, 0, 0, o); expect(!unpackPos(o, la, lo) && o[0] == 0xFF && o[5] == 0xFF, "no fix is six 0xFF bytes");
    packPos(true, 37.0, 190.0, o); unpackPos(o, la, lo); expect(fabs(lo + 170.0) < 3e-5, "a longitude past 180 wraps"); }
  { uint8_t o[2]; int r; float q; packReport(true, -97.4f, 6.5f, o); expect(unpackReport(o, r, q) && r == -97 && q == 6.5f, "report byte round trip");
    packReport(false, 0, 0, o); expect(!unpackReport(o, r, q), "not heard yet");
    packReport(true, -300, -50, o); expect(unpackReport(o, r, q) && r == -127 && q == -50.0f, "RSSI is clamped to -127");
    packReport(true, -50, 90, o); expect(unpackReport(o, r, q) && r == -50 && q == 63.5f, "SNR is clamped to the signed byte"); }
  { // a full cycle, the whole block through SlowRx
    uint8_t blk[SLOW_BLOCK], two[2]; slowBlock(blk, "K6ATV-7", "N0CALL", true, 37.8816, -121.9142, true, -97, 6.5f);
    SlowRx rx; rx.reset(); int got = 0; for (int sq = 0; sq < 10; sq++) { slowBytes(blk, sq, two); got |= rx.put(sq, two); }
    expect(got == 15 && rx.talkerOk && !strcmp(rx.talker, "K6ATV-7") && rx.listenerOk && !strcmp(rx.listener, "N0CALL") && rx.posOk && rx.posFix && fabs(rx.lat - 37.8816) < 2e-5 && fabs(rx.lon + 121.9142) < 3e-5 && rx.repOk && rx.repHeard && rx.rssi == -97 && rx.snr == 6.5f, "one cycle gives the call signs, position and report");
    expect(rx.talkerOk && rx.listenerOk, "calls complete");
    // call signs are complete after 0.5 s and 1.0 s: packets 0-2 and 3-5
    rx.reset(); int m = 0; for (int sq = 0; sq < 3; sq++) { slowBytes(blk, sq, two); m |= rx.put(sq, two); } expect(m == SlowRx::GOT_TALKER && rx.talkerOk && !rx.listenerOk, "talker's call sign after 3 packets (0.5 s)");
    for (int sq = 3; sq < 6; sq++) { slowBytes(blk, sq, two); m |= rx.put(sq, two); } expect((m & SlowRx::GOT_LISTENER) && rx.listenerOk && !rx.posOk, "listener's call sign after 6 packets (1.0 s)");
    // no fix: the position is complete but says so
    slowBlock(blk, "K6ATV-7", "N0CALL", false, 0, 0, false, 0, 0); rx.reset(); for (int sq = 0; sq < 10; sq++) { slowBytes(blk, sq, two); rx.put(sq, two); }
    expect(rx.posOk && !rx.posFix && rx.repOk && !rx.repHeard, "no fix and no report heard yet are carried as such");
    // lost packets: 4 and 7 lost in the first cycle, all arrive in the second
    slowBlock(blk, "K6ATV-7", "N0CALL", true, 37.5, -122.0, true, -90, 3); rx.reset();
    for (int sq = 0; sq < 20; sq++) { if (sq == 4 || sq == 7) continue; slowBytes(blk, sq, two); rx.put(sq, two); }
    expect(rx.talkerOk && rx.listenerOk && rx.posOk && fabs(rx.lat - 37.5) < 2e-5 && rx.repOk, "packets 4 and 7 lost in the first cycle: the gaps fill in the second");
    expect(rx.posUpdates == 1, "the position was complete once (first cycle lacked packet 7, the second was whole)");
    // a moving talker: lost packet 7 in cycle 0 and a different position in cycle 1 never gives a mixed position
    uint8_t b0[SLOW_BLOCK], b1[SLOW_BLOCK]; slowBlock(b0, "A", "B", true, 10.0, 20.0, false, 0, 0); slowBlock(b1, "A", "B", true, 10.0, 20.0001, false, 0, 0); b1[12] = 0xEE;
    rx.reset(); for (int sq = 0; sq < 10; sq++) { if (sq == 7) continue; slowBytes(b0, sq, two); rx.put(sq, two); }
    slowBytes(b1, 17, two); rx.put(17, two);
    expect(!rx.posOk, "position bytes from two different cycles are never put together");
    slowBytes(b1, 16, two); rx.put(16, two); slowBytes(b1, 18, two); rx.put(18, two); expect(rx.posOk, "...until one cycle is whole (here, cycle 1)");
    // late join: the receiver starts listening at packet 7
    slowBlock(blk, "K6ATV-7", "N0CALL", true, 12.5, 77.5, true, -80, 9); rx.reset(); int firstTalker = -1, firstPos = -1, firstListener = -1;
    for (int sq = 7; sq < 40; sq++) { slowBytes(blk, sq, two); int g = rx.put(sq, two); if ((g & 1) && firstTalker < 0) firstTalker = sq; if ((g & 2) && firstListener < 0) firstListener = sq; if ((g & 4) && firstPos < 0) firstPos = sq; }
    expect(firstTalker == 12 && firstListener == 15 && firstPos == 18, "late join at packet 7: talker after packet 12, listener after 15, position after 18 (at most one cycle and a half)");
    // a third station: its call sign replaces the talker, and the check against the partner says so
    uint8_t other[SLOW_BLOCK]; slowBlock(other, "W6XYZ", "N0CALL", true, 1, 2, false, 0, 0); rx.reset();
    for (int sq = 0; sq < 10; sq++) { slowBytes(blk, sq, two); rx.put(sq, two); } expect(sameCall(rx.talker, "K6ATV-7") && !sameCall(rx.talker, "W6XYZ"), "the talker is the expected partner");
    for (int sq = 10; sq < 13; sq++) { slowBytes(other, sq, two); rx.put(sq, two); } expect(!sameCall(rx.talker, "K6ATV-7") && sameCall(rx.talker, "W6XYZ"), "a third station is noticed after three packets"); }
  { // the end byte
    uint8_t p[100]; memset(p, 0, sizeof p); int n = packetBytes(MODE_3200, false, true); expect(n == 3 + 64 + 2, "slow data packet length");
    p[n] = EOT_BYTE; expect(isLastPacket(p, n + 1, MODE_3200, false, true) && !isLastPacket(p, n, MODE_3200, false, true), "the last packet is one byte longer");
    p[n] = 0x05; expect(!isLastPacket(p, n + 1, MODE_3200, false, true), "a different last byte is not an end");
    n = packetBytes(MODE_3200, true, true); p[n] = EOT_BYTE; expect(n == 3 + 64 + 14 + 2 && isLastPacket(p, n + 1, MODE_3200, true, true), "with the backup copy as well"); }
  { // the tightest settings still keep up with real time with 2 slow bytes and the end byte
    expect(loraAirtimeMs(8, 125.0, packetBytes(MODE_1600, false, true) + 1) < 150.0 && loraAirtimeMs(7, 125.0, packetBytes(MODE_3200, true, true) + 1) < 150.0, "SF8 1600 and SF7 3200 + backup, both with slow data and the end byte, are under 150 ms");
    expect(fitsRealTime(8, 1600) && fitsRealTime(7, 3200, true) && !fitsRealTime(8, 2400), "fitsRealTime counts them"); }
  if (!fails) printf("all voicelink tests passed\n"); return fails ? 1 : 0;
}
