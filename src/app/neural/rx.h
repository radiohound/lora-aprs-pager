// Receiving neural voice: packets (mode 5 plain, mode 6 error-corrected) are collected by frame number as they arrive, and handed to the
// library's two-core decoder in order, saying which frames were lost. The radio is read by loop() on core 1, so the decoder's heavy
// sound task is put on core 0.
#pragma once
#include <driver/i2s.h>
namespace nrx {
static const uint8_t PROT[vf::PROT_BITS] = NV_PROTECT_BITS;
static const int MAXF = 255 * 8, OUT = 160;
static uint8_t (*frame)[6] = nullptr;
static uint8_t *have = nullptr;                                   // 0: not heard; 1: heard; 2: from a damaged packet
static NvDecoderStream dec;
static volatile bool active = false, stop = false;                // a transmission is being received; loop() wants it over
static volatile bool ec = false, ended = false;
static volatile int maxSeq = -1, totalPackets = -1;
static volatile uint32_t startAt = 0, heardAt = 0;                // when to begin playing (0: not yet known)
static char who[12] = "";
static int nPlayed, nFilled, nFaded, nDamaged, nWaits, nGot, nGaps;
static uint32_t wrote; static float gain;
// For the report to the sender: which packets arrived, and how strongly.
static bool heardPkt[256]; static volatile bool reportDue = false;
static int sigN; static float rssiSum, rssiMin, snrSum;

static bool setup() {
  frame = (uint8_t (*)[6])ps_malloc(MAXF * 6); have = (uint8_t *)ps_malloc(MAXF);
  return frame && have;
}
static void begin(const char *call) {
  memset(have, 0, MAXF); ec = false; ended = false; stop = false; maxSeq = -1; totalPackets = -1; startAt = 0; heardAt = millis();
  strlcpy(who, call, sizeof who); nDamaged = 0; nGot = 0;
  memset(heardPkt, 0, sizeof heardPkt); sigN = 0; rssiSum = snrSum = 0; rssiMin = 0; reportDue = true;
  active = true;                                                   // the decode task takes it from here
}
static void put(int f, const uint8_t *b, int how) { if (f >= 0 && f < MAXF && (how == 1 || !have[f])) { memcpy(frame[f], b, 6); __sync_synchronize(); have[f] = how; } }
// A packet from the radio. Returns true if it was neural voice.
static bool packet(const uint8_t *p, int n, bool crcGood) {
  if (n < 3) return false;
  vf::Unpacked u;
  bool isEc = (n == vf::PACKET_BYTES || n == vf::PACKET_BYTES + 1) && vf::unpackPacket(p, n, u, PROT) && u.hdrOk && u.hdrByte == 0x26 && u.seq < vf::MAX_PACKETS;
  const int kind = p[0] >> 4, mode = p[0] & 15;
  if (!isEc && !crcGood) return false;
  if (!isEc && kind == 1 && (mode == 5 || mode == 6) && n >= 6) {             // the call sign, ahead of the speech
    if (active) return true;
    char c[12] = ""; memcpy(c, p + 6, min(n - 6, 9));
    if (!vsMonitor && strcasecmp(c, vsPeer) != 0) return true;                // somebody else's call on the same channel
    begin(c); return true;
  }
  if (!isEc && kind == 3 && (mode == 5 || mode == 6)) {                       // the end, with the number of packets
    if (!active) return true;
    int total = p[1] | p[2] << 8; if (!total && n >= 5) total = p[3] | p[4] << 8;      // the Pi and the pager put it in bytes 3, 4
    totalPackets = total; ended = true; heardAt = millis(); return true;
  }
  if (isEc) {
    if (!crcGood && (u.avgDist > 2.0f || (int)u.seq > (maxSeq < 0 ? 6 : maxSeq + 4) || ((int)u.seq > maxSeq + 1 && u.hdrDist[0] + u.hdrDist[1] > 2))) return false;   // the Pi's rule for a damaged packet
    if (!active) begin("?");
    ec = true; nDamaged += !crcGood; nGot++; heardPkt[u.seq] = true;
    for (int k = 0; k < vf::FRAMES_PER_PACKET; k++) {
      const int block = (int)u.seq - (k & 1);
      if (block >= 0 && u.frameOk[k]) put(block * vf::FRAMES_PER_PACKET + k, u.frame[k], crcGood ? 1 : 2);
    }
    if ((int)u.seq > maxSeq) maxSeq = u.seq;
    if (!startAt && maxSeq >= 1) startAt = millis() + 600;            // a block is complete once the next packet is in; the rest is slack
  } else if (kind == 2 && mode == 5 && n >= 3 + 48) {
    const int seq = p[1] | p[2] << 8;
    if (seq >= 255) return false;
    if (!active) begin("?");
    for (int k = 0; k < 8; k++) put(seq * 8 + k, p + 3 + 6 * k, 1);
    nGot++; heardPkt[seq] = true;
    { static int ls = -1; static uint32_t lt = 0; const uint32_t at = millis(); Serial.printf("diag: packet %d after %d, %lu ms later\n", (int)seq, ls, (unsigned long)(at - lt)); ls = seq; lt = at; }
    if (seq > maxSeq) maxSeq = seq;
    if (!startAt) startAt = millis() + 600;
  } else return false;
  heardAt = millis();
  return true;
}
// Has the packet that carries frame f been passed, heard or lost?
static bool known(int f) {
  const int pkt = ec ? f / vf::FRAMES_PER_PACKET + (f & 1) : f / 8;
  return pkt <= maxSeq || ended;
}
static int count() { if (!ended || totalPackets < 0) return MAXF; return min(MAXF, ec ? max(totalPackets - 1, 0) * vf::FRAMES_PER_PACKET : totalPackets * 8); }

// 10 ms of sound from the decoder (on its own task): turned up but never past the limit, then to the speaker.
static void sound(const int16_t *pcm, int samples, void *) {
  static int16_t st[OUT]; static bool ok = true;
  int peak = 1; for (int i = 0; i < samples; i++) peak = max(peak, abs((int)pcm[i]));
  const float want = min(1.5f, 12000.f / peak);
  gain = want < gain ? want : gain + 0.05f * (want - gain);
  for (int i = 0; i < samples; i++) st[i] = (int16_t)constrain((int)(pcm[i] * gain), -32767, 32767);
  if (wrote && millis() - wrote > 105) nGaps++;                           // longer than the speaker's buffer holds: it ran dry
  ok = true; SpkSend send(ok); send.feedDog = false; send(st, samples); wrote = millis();
}
static bool startDecoder() {
  NvDecoderTasks t; t.soundCore = 0; t.condCore = 1; t.soundStack = 20 * 1024;
  return dec.begin(sound, nullptr, t);
}
// The whole of one transmission.
static void run() {
  nPlayed = nFilled = nFaded = nWaits = nGaps = 0; gain = 1.5f; wrote = 0;
  while (!stop && (!startAt || (int32_t)(millis() - startAt) < 0)) { if (ended || millis() - heardAt > 1500) break; vTaskDelay(pdMS_TO_TICKS(5)); }
  speakerOn();
  for (int f = 0; !stop && f < count();) {
    if (!have[f] && !known(f)) {                                   // its packet may still come
      if (millis() - heardAt > 1500) break;
      nWaits++; vTaskDelay(pdMS_TO_TICKS(5)); continue;
    }
    bool sent;
    if (have[f]) sent = dec.write(frame[f], 100);
    else {
      int ahead = 1;
      while (ahead <= NV_REACH && f + ahead < MAXF && known(f + ahead) && !have[f + ahead]) ahead++;
      const bool next = ahead <= NV_REACH && f + ahead < MAXF && known(f + ahead) && have[f + ahead];
      sent = next ? dec.writeToward(frame[f + ahead], ahead, 100) : dec.writeLost(100);
      if (sent) { if (next) nFilled++; else nFaded++; }
    }
    if (sent) { nPlayed++; f++; }
  }
  dec.flush();
  speakerOff();
  Serial.printf("received %s from %s: %d frames played (%.1f s), %d blended, %d with nothing after, %d damaged packets used; waited %d times; speaker ran dry %d times\n",
                ec ? "EC" : "plain", who, nPlayed, nPlayed * 0.02f, nFilled, nFaded, nDamaged, nWaits, nGaps);
  Serial.printf("packets: %d received of %d; free internal %u\n", nGot, totalPackets >= 0 ? totalPackets : maxSeq + 1, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
  dec.reset();
  active = false;
}
}  // namespace nrx
