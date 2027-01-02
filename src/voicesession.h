// LoRa Voice (experimental): the voice part of a call, inside the application.
// Include after the board's speaker.h (SpkSend), RadioLib, codec2.h and voicelink.h. The application supplies what differs per device (VsHw) and
// calls vsRun() once the call is on the voice channel; vsRun() returns when the call is over. While it runs, other work waits: APRS is paused anyway.
// Sending: while push-to-talk is held, microphone blocks (16 kHz) are cut to 8 kHz, Codec2-encoded in 20 ms frames, and sent as one packet per 8
// frames (160 ms); the radio sends in the background while the next audio is encoded. Receiving: a short buffer, then live playback, silence for lost
// packets. After each transmission the receiver reports back (packets heard, signal, margin). Our call sign goes out first and last.
#pragma once
#include "psbss.h"
#include <esp_task_wdt.h>
#include "voicelink.h"
#include "voicefec.h"
#include "voicefill.h"
#include "pstable.h"

struct VsHw {
  bool (*micStart)();                                  // the microphone running
  void (*micStop)();
  bool (*micBlock)(int16_t *m256);                     // 256 mono samples at 16 kHz; false = no data
  bool (*speak)(bool (*next)(SpkSend &));              // a speaker session that calls next(send) until it returns false
  bool (*pttHeld)();                                   // push-to-talk is down (the app polls the keys)
  void (*service)();                                   // often: call timers, the screen, the watchdog, the end key
  bool (*sessionOn)();                                 // the call is still on
  bool (*endRequested)();                              // the user pressed the end key (the app then ends the call after we stopped)
  bool (*sendBlocking)(const uint8_t *d, int n);       // honours the no-transmit builds
  bool (*sendStart)(const uint8_t *d, int n);          // starts a send in the background; true = started
  void (*heard)();                                     // a packet from the peer arrived
  bool (*peerHeard)();                                 // the peer has been heard at least once in this call
  void (*bye)(const char *who);                        // the peer's goodbye
  bool (*myPos)(double *lat, double *lon) = nullptr;   // our position for the slow data, false = no usable fix (then the block says so)
};

// What the screen draws.
struct VsUi {
  int mode = 0;                                        // 0 listening, 1 talking, 2 hearing the other station, 3 busy
  uint32_t since = 0;
  int micPct = 0;                                      // microphone level now, 0 to 100
  float rssi = -130, snr = 0;                          // of the last packet heard
  int8_t trace[48]; int traceN = 0; bool traceMic = false;          // per packet: RSSI in dBm while hearing, microphone level in % while talking (traceMic)
  bool haveReport = false; vl::Result rep; float margin = 0; uint32_t repAt = 0;     // the other side's report of our last transmission
  int rxGot = 0, rxTotal = 0;                          // the transmission being received: packets so far, packets expected
  uint32_t talkedMs = 0;
  // slow data from the talker (see voicelink.h): filled in while receiving, for the screen
  char peerCall[12] = ""; bool peerCallOk = false; bool havePos = false; double peerLat = 0, peerLon = 0; uint32_t posAt = 0; bool haveSig = false; int sigRssi = 0; float sigSnr = 0;       // sig: how the talker heard OUR last transmission
  char listenCall[12] = ""; bool listenOk = false;    // the station the talker is talking TO (from the slow data)
  bool slowOn = false, sigKnown = false;               // the talker announced slow data; a report has arrived (haveSig false = 'not heard you yet')
  char thirdCall[12] = ""; uint32_t thirdAt = 0;       // another station was heard on the channel (not the partner), and when
  uint32_t dataVer = 0;                                // counts changes of the slow data, so the screen redraws its panel only when needed
  char note[40] = "";                                  // a short remark: "Channel busy", "No report: too far?"
  uint32_t noteUntil = 0;
};
static VsUi vsUi;

static VsHw vs;
static SX1262 *vsR = nullptr;
static volatile bool vsFlag = false;
static volatile uint32_t vsIsrAt = 0;
static void IRAM_ATTR vsIsr() { vsIsrAt = millis(); vsFlag = true; }
static char vsMe[12] = "", vsPeer[12] = "";
static int vsMode = vl::MODE_2400, vsSf = 7, vsDbm = 10;
static float vsTxGain = 1.2f;

static void vsNote(const char *t) { strncpy(vsUi.note, t, sizeof vsUi.note - 1); vsUi.note[sizeof vsUi.note - 1] = 0; vsUi.noteUntil = millis() + 3000; if (!vsUi.noteUntil) vsUi.noteUntil = 1; }
static void vsTrace(int v) { if (vsUi.traceN < 48) vsUi.trace[vsUi.traceN++] = (int8_t)constrain(v, -128, 127); else { memmove(vsUi.trace, vsUi.trace + 1, 47); vsUi.trace[47] = (int8_t)constrain(v, -128, 127); } }
static void vsMode_(int m) { if (vsUi.mode != m) { vsUi.mode = m; vsUi.since = millis(); } }

// ---- filters (16 kHz <-> 8 kHz), streaming: windowed sinc, 31 taps, 3.6 kHz
static float vsH[31]; static int16_t vsDecHist[31], vsUpHist[31]; static int vsDecPhase = 0;
static void vsFirInit() {
  const float fc = 3600.0f / 16000.0f; float sum = 0;
  for (int k = 0; k < 31; k++) { float x = k - 15; float h = x == 0 ? 2 * fc : sinf(6.2831853f * fc * x) / (3.14159265f * x); h *= 0.54f - 0.46f * cosf(6.2831853f * k / 30); vsH[k] = h; sum += h; }
  for (int k = 0; k < 31; k++) vsH[k] /= sum;
}
static int vsDecimate(const int16_t *in, int n, int16_t *out) {
  int o = 0;
  for (int i = 0; i < n; i++) {
    memmove(vsDecHist, vsDecHist + 1, 30 * 2); vsDecHist[30] = in[i];
    if (vsDecPhase++ & 1) { float a = 0; for (int k = 0; k < 31; k++) a += vsH[k] * vsDecHist[30 - k]; out[o++] = (int16_t)constrain((int)(a * vsTxGain), -32768, 32767); }
  }
  return o;
}
static void vsUpsample(const int16_t *in, int n, int16_t *out) {
  for (int i = 0; i < n; i++) for (int ph = 0; ph < 2; ph++) {
    memmove(vsUpHist, vsUpHist + 1, 30 * 2); vsUpHist[30] = ph ? 0 : in[i];
    float a = 0; for (int k = 0; k < 31; k++) a += vsH[k] * vsUpHist[30 - k];
    out[2 * i + ph] = (int16_t)constrain((int)(2 * a), -32768, 32767);
  }
}

// ---- receiving
struct VsSlot { volatile bool got; uint8_t d[64]; volatile bool gotBk; uint8_t bk[vl::BACKUP_BYTES]; };      // bk: the PREVIOUS packet's speech in 700C, if the sender sends backups
static VsSlot *vsSlots = nullptr; static float *vsRssi = nullptr, *vsSnr = nullptr;
static bool vsReceiving = false;
static volatile bool vsEnd = false, vsPlayDone = false;                 // (volatile: with VS_SPLIT_AUDIO the radio side writes them and the playback task reads them)
static volatile int vsMax = -1, vsTotal = -1;
static uint8_t vsPkSt[vl::MAX_PACKETS];                                  // 2400 EC recording: how each packet was taken in: 0 not at all, 1 good CRC, 2 damaged and repaired
static volatile int vsRepaired = 0;      // packets filled in from the backup copy (700C) during this transmission
// Concealment (OFF by default: Walter chose silent gaps after listening; serial 'c' turns it on to compare): a lost packet (with no backup copy to fill it) repeats the last frame that was heard, fading to nothing over the 160 ms; a second lost packet in a row is silence.
static bool vsDump = true;                                              // serial 'k': after each heard transmission print the speech bytes of every packet, to make a recording on a computer
static bool vsConceal = false; static int vsDropEvery = 0;               // vsDropEvery: test only (serial 'd'): ignore every Nth voice packet when receiving, to hear a lossy link
static bool vsCq = false;                                                   // a CQ on the voice channel: hears anyone like the monitor, and may talk
static bool vsMonitor = false;                                              // monitoring: any station's calls are heard and played, nothing is ever sent
struct VsHeard { char from[12]; char to[12]; uint32_t at; bool toMe; const char *kind; };
static VsHeard vsHeardList[6]; static int vsHeardN = 0;                    // the last stations heard while monitoring, newest first
static void vsHeardAdd(const char *from, const char *to, bool toMe, const char *kind) {
  for (int i = 5; i > 0; i--) vsHeardList[i] = vsHeardList[i - 1];
  strncpy(vsHeardList[0].from, from, 11); vsHeardList[0].from[11] = 0; strncpy(vsHeardList[0].to, to, 11); vsHeardList[0].to[11] = 0; vsHeardList[0].at = millis(); vsHeardList[0].toMe = toMe; vsHeardList[0].kind = kind; if (vsHeardN < 6) vsHeardN++;
}
static bool vsRxSlow = false; static vl::SlowRx vsSlowRx; static int vsThirdDropped = 0;                  // slow data announced in the CFG packet; the bytes collected; packets ignored as another station's
static bool vsHaveRx = false; static float vsRxRssiLast = 0, vsRxSnrLast = 0;                                // how WE heard the other side's last transmission (goes into our slow data)
static uint8_t vsLastFrame[8]; static bool vsHaveLast = false; static int vsLostRun = 0; static volatile int vsConcealed = 0;
static volatile int vsDamaged = 0, vsHeaderBad = 0; static float vsDmgSnrSum = 0, vsDmgRssiSum = 0;      // packets that arrived with a bad CRC (right length: damaged; any other length: header errors); not played, only counted. Step 1 of the loss-protection plan
// 2400 EC (voicefec.h): the frames of the transmission by number (frame f is block f/6, number f%6 in it), kept in PSRAM, and whether each one is there:
// 0 missing, 1 heard in a packet whose CRC was good, 2 repaired from a damaged packet. Playback reads frames, not packets.
static vfill::EcRx vsEc;
static int vsPlayIdx = 0, vsRxMode = vl::MODE_2400; static bool vsRxBackup = false, vsBackup = false;
static CODEC2 *vsDec7 = nullptr;                    // 700C decoder for filling a lost packet from the next one's backup copy
static volatile uint32_t vsLastPkt = 0; static uint32_t vsFirstPkt = 0;
static CODEC2 *vsDec = nullptr;
static int16_t (*vsRingP)[8192] = nullptr;
#define vsRing (*vsRingP)   // playback ring, in PSRAM (pstable.h, psTablesInit): 16 KB less internal RAM
static int vsRingN = 0, vsRingPos = 0;

static void vsRxReset() {
  vsEc.reset();
  vsDamaged = 0; vsHeaderBad = 0; vsDmgSnrSum = vsDmgRssiSum = 0;
  memset(vsSlots, 0, sizeof(VsSlot) * vl::MAX_PACKETS); memset(vsPkSt, 0, sizeof vsPkSt); vsMax = -1; vsTotal = -1; vsPlayIdx = 0; vsEnd = false; vsPlayDone = false; vsRingN = vsRingPos = 0; vsRepaired = 0; vsConcealed = 0; vsHaveLast = false; vsLostRun = 0; vsSlowRx.reset(); vsThirdDropped = 0; vsUi.peerCallOk = false; vsUi.listenOk = false; vsUi.havePos = false; vsUi.haveSig = false; vsUi.sigKnown = false; vsUi.thirdAt = 0; vsUi.slowOn = false; vsUi.dataVer++;
  memset(vsUpHist, 0, sizeof vsUpHist); vsUi.rxGot = vsUi.rxTotal = 0; vsUi.traceN = 0; vsUi.traceMic = false;
}
// The slow data bytes (call sign, position, report) of a good packet; false = they say the packet is from another station: ignore it.
static bool vsSlowIn(uint16_t seq, const uint8_t *two, uint32_t now) {
      const int got = vsSlowRx.put(seq, two);
      if (vsSlowRx.talkerOk && vsPeer[0] && !vl::sameCall(vsSlowRx.talker, vsPeer)) { vsThirdDropped++; strncpy(vsUi.thirdCall, vsSlowRx.talker, 11); vsUi.thirdCall[11] = 0; vsUi.thirdAt = now ? now : 1; vsUi.dataVer++; if (vsThirdDropped == 1) Serial.printf("voice: packet %d says it is from %s, not %s: another station on the channel, ignored\n", (int)seq, vsSlowRx.talker, vsPeer); return false; }
      if (got & vl::SlowRx::GOT_TALKER) { strncpy(vsUi.peerCall, vsSlowRx.talker, 11); vsUi.peerCall[11] = 0; vsUi.peerCallOk = true; Serial.printf("voice: slow data: talker is %s (packet %d, %.1f s)\n", vsSlowRx.talker, (int)seq, (seq + 1) * vl::packetMs(vsRxMode) / 1000.0f); }
      if ((got & vl::SlowRx::GOT_LISTENER) && vsSlowRx.listenerOk) { strncpy(vsUi.listenCall, vsSlowRx.listener, 11); vsUi.listenCall[11] = 0; vsUi.listenOk = true; } if ((got & vl::SlowRx::GOT_LISTENER) && vsSlowRx.listenerOk) Serial.printf("voice: slow data: addressed to %s (packet %d)\n", vsSlowRx.listener, (int)seq);
      if (got & vl::SlowRx::GOT_POS) { vsUi.havePos = vsSlowRx.posFix; vsUi.peerLat = vsSlowRx.lat; vsUi.peerLon = vsSlowRx.lon; vsUi.posAt = now; if (vsSlowRx.posUpdates == 1) { if (vsSlowRx.posFix) Serial.printf("voice: slow data: talker's position %.5f, %.5f (packet %d, %.1f s)\n", vsSlowRx.lat, vsSlowRx.lon, (int)seq, (seq + 1) * vl::packetMs(vsRxMode) / 1000.0f); else Serial.printf("voice: slow data: talker has no position fix (packet %d)\n", (int)seq); } }
      if (got) vsUi.dataVer++;
      if (got & vl::SlowRx::GOT_REPORT) { vsUi.sigKnown = true; vsUi.haveSig = vsSlowRx.repHeard; vsUi.sigRssi = vsSlowRx.rssi; vsUi.sigSnr = vsSlowRx.snr; if (vsSlowRx.repHeard) Serial.printf("voice: slow data: the talker heard our last transmission at RSSI %d dBm, SNR %.1f dB\n", vsSlowRx.rssi, vsSlowRx.snr); else Serial.println("voice: slow data: the talker has not heard us yet"); }
  return true;
}
// 2400 EC: a voice packet, with a good CRC or a damaged one (then only if the Golay words say its header is believable).
static void vsHandleEc(const uint8_t *p, int len, float rssi, float snr, bool crcGood) {
  vf::Unpacked u; if (!vsEc.fr || !vf::unpackPacket(p, len, u) || !u.hdrOk) return;
  if ((u.hdrByte >> 4) != vl::K_VOICE || (u.hdrByte & 15) != vl::MODE_2400EC || u.seq >= vl::MAX_PACKETS) return;
  const int seq = u.seq; const uint32_t now = millis();
  if (!crcGood && (u.avgDist > 2.0f || seq > (vsMax < 0 ? 6 : vsMax + 4) || (seq > vsMax + 1 && u.hdrDist[0] + u.hdrDist[1] > 2))) return;                   // too damaged to believe, or a sequence number that cannot be right
  if (crcGood && vsDropEvery > 0 && seq % vsDropEvery == vsDropEvery - 1) { if (seq > vsMax) vsMax = seq; vsEc.maxSeq = vsMax; vsLastPkt = now; vs.heard(); return; }       // test: pretend this one was lost
  if (crcGood && vsRxSlow && !vsSlowIn(seq, u.slow, now)) return;                                       // slow data of a damaged packet is never used
  const int stored = vsEc.store(u, crcGood);
  if (crcGood) vsPkSt[seq] = 1; else if (stored > 0 && vsPkSt[seq] == 0) { vsPkSt[seq] = 2; vsRssi[seq] = rssi; vsSnr[seq] = snr; }
  if (crcGood) {
    for (int k = 0; k < vf::FRAMES_PER_PACKET; k++) memcpy(vsSlots[seq].d + k * 6, u.frame[k], 6);        // the frames in packet order (for the 'cap' dump)
    if (vl::isLastPacket(p, len, vl::MODE_2400EC, false, true) && !vsEnd) { vsEc.total = seq + 1; vsEc.ended = true; __sync_synchronize(); vsTotal = seq + 1; vsEnd = true; vsUi.rxTotal = vsTotal; Serial.printf("voice: the last packet (number %d) said so: end of the transmission\n", seq); }
    __sync_synchronize(); vsSlots[seq].got = true; vsRssi[seq] = rssi; vsSnr[seq] = snr;
    vsUi.rssi = rssi; vsUi.snr = snr; vsTrace((int)lroundf(rssi)); vsUi.rxGot++;
  } else if (stored > 0) { if (vsDump) Serial.printf("voice: damaged packet %d repaired: %d bits corrected in its words, %d frame(s) taken\n", seq, u.totalFixed, stored); }
  if (seq > vsMax) vsMax = seq; vsEc.maxSeq = vsMax; vsLastPkt = now; vsUi.rxTotal = vsMax + 1; vs.heard();
}
#ifdef NEURAL_VOICE
static void nrxStart(); static void nrxStop(); static bool nrxPacket(const uint8_t *p, int n, bool crcGood); static bool nrxBusy();   // app/neural/neural.h
static void nrxSignal(float rssi, float snr); static void nrxPoll(); static void ntxTransmit();
static bool vsNeural = false;                                             // which decoder is loaded: neural voice's, or Codec2's
static void vsFamily(bool neural);                                        // load the other one (there is no room for both)
#endif
static void vsHandle(const uint8_t *p, int len, float rssi, float snr) {
#ifdef NEURAL_VOICE
  // A monitor or a CQ plays whatever it hears: the opening packet of a transmission says which voice is coming, and comes well before the speech.
  if (vsMonitor && !vsReceiving && !nrxBusy() && len >= 6 && len < 20 && (p[0] >> 4) == vl::K_CFG && p[5] <= vl::MODE_NEURAL_EC && p[3] >= 5 && p[3] <= 12) {
    vsFamily(vl::isNeural(p[5]));
    if (vsNeural) { vsRxMode = p[5]; vsUi.dataVer++; }
  }
  if (vsNeural && nrxPacket(p, len, true)) {
    nrxSignal(rssi, snr);
    if ((p[0] >> 4) == 1 && len > 6) { const int cl = min(len - 6, 11); memcpy(vsUi.peerCall, p + 6, cl); vsUi.peerCall[cl] = 0; vsUi.peerCallOk = true; vsUi.dataVer++; }
    vsUi.rssi = rssi; vsUi.snr = snr; vs.heard(); return;
  }
  if (vsNeural && len >= 3 && (p[0] >> 4) >= vl::K_CFG && (p[0] >> 4) <= vl::K_END) return;     // Codec2 voice: not played in a neural session
#endif
  if (vsReceiving && vl::isEC(vsRxMode) && len >= vf::PACKET_BYTES) { vsHandleEc(p, len, rssi, snr, true); return; }       // 2400 EC voice packets have no plain header: anything this long during such a transmission is one
  if (!vsReceiving && (len == vf::PACKET_BYTES || len == vf::PACKET_BYTES + 1) && vsEc.fr) {
    // The opening packet of a 2400 EC transmission was missed: its voice packets say what they are, so start from one of the first of them
    // (not from a later one: that would be the tail of a transmission already dealt with).
    vf::Unpacked u;
    if (vf::unpackPacket(p, len, u) && u.hdrOk && (u.hdrByte >> 4) == vl::K_VOICE && (u.hdrByte & 15) == vl::MODE_2400EC && u.seq <= 16) {
      vsRxReset(); vsReceiving = true; vsRxMode = vl::MODE_2400EC; vsRxBackup = false; vsRxSlow = true; vsUi.slowOn = true; vsUi.dataVer++; vsFirstPkt = vsLastPkt = millis(); vs.heard(); vsMode_(2);
      Serial.printf("voice: the opening packet was missed: starting at packet %d\n", (int)u.seq);
      vsHandleEc(p, len, rssi, snr, true); return;
    }
  }
  vl::Kind k; int mode; uint16_t seq; if (!vl::getHeader(p, len, k, mode, seq)) return;
  const uint32_t now = millis();
  if (k == vl::K_HELLO) { char who[12]; if (vl::unpackHello(p, len, who) && !strcasecmp(who, vsPeer)) vs.heard(); return; }
  if (k == vl::K_BYE) { char who[12]; if (vl::unpackBye(p, len, who) && !strcasecmp(who, vsPeer)) { vs.heard(); vs.bye(who); } return; }
  if (k == vl::K_CFG && len >= 6 && len < 20 && p[5] <= vl::MODE_2400EC && p[3] >= 5 && p[3] <= 12 && !vsReceiving) {      // (length, mode and spreading factor must make sense: a monitor must not start on a stray voice packet)
    char who[12]; int cl = min(len - 6, 11); memcpy(who, p + 6, cl); who[cl] = 0;
    if (!vsMonitor && strcasecmp(who, vsPeer) != 0) return;           // somebody else's call on the same channel (a monitor hears everyone's)
    vsRxReset(); vsReceiving = true; vsRxMode = p[5]; vsRxBackup = (p[4] & vl::CFG_BACKUP) != 0; vsRxSlow = (p[4] & vl::CFG_SLOW) != 0; vsUi.slowOn = vsRxSlow; vsUi.dataVer++; vsFirstPkt = vsLastPkt = now; vs.heard(); vsMode_(2); vsUi.rssi = rssi; vsUi.snr = snr;
    if (vsMonitor) { strncpy(vsUi.peerCall, who, 11); vsUi.peerCall[11] = 0; vsUi.peerCallOk = true; vsUi.dataVer++; Serial.printf("voice: monitor: %s is transmitting\n", who); }
  } else if (k == vl::K_VOICE && vsReceiving && seq < vl::MAX_PACKETS && len >= 3 + vl::payloadBytes(mode)) {
    if (vsDropEvery > 0 && seq % vsDropEvery == vsDropEvery - 1) { if ((int)seq > vsMax) vsMax = seq; vsLastPkt = now; vs.heard(); return; }       // test: pretend this one was lost (it still counts as the sequence moving on)
    const int bkOff = 3 + vl::payloadBytes(mode), slOff = bkOff + (vsRxBackup ? vl::BACKUP_BYTES : 0);
    const bool hasSlow = vsRxSlow && len >= slOff + vl::SLOW_BYTES;
    if (hasSlow && !vsSlowIn(seq, p + slOff, now)) return;
    memcpy(vsSlots[seq].d, p + 3, vl::payloadBytes(mode));
    if (vsRxBackup && len >= 3 + vl::payloadBytes(mode) + vl::BACKUP_BYTES) { memcpy(vsSlots[seq].bk, p + bkOff, vl::BACKUP_BYTES); vsSlots[seq].gotBk = true; }
    if (hasSlow && vl::isLastPacket(p, len, mode, vsRxBackup, true) && !vsEnd) { vsTotal = seq + 1; vsEnd = true; vsUi.rxTotal = vsTotal; Serial.printf("voice: the last packet (number %d) said so: end of the transmission\n", (int)seq); }       // no need to wait for the END packet or the silence timeout
    __sync_synchronize(); vsSlots[seq].got = true; vsRssi[seq] = rssi; vsSnr[seq] = snr; if ((int)seq > vsMax) vsMax = seq; vsLastPkt = now;
    vsUi.rssi = rssi; vsUi.snr = snr; vsTrace((int)lroundf(rssi)); vsUi.rxGot++; vsUi.rxTotal = vsMax + 1; vs.heard();
  } else if (k == vl::K_END && len >= 5 && vsReceiving) {
    { int tt = p[3] | (p[4] << 8); if (tt > vl::MAX_PACKETS) tt = vl::MAX_PACKETS; vsEc.total = tt; vsEc.ended = true; __sync_synchronize(); vsTotal = tt; } vsEnd = true; vsLastPkt = now; vsUi.rxTotal = vsTotal; vs.heard();
  }
}
static void vsPoll() {
  if (!vsFlag) return; vsFlag = false;
  uint8_t b[256]; int len = vsR->getPacketLength(); if (len > 255) len = 255;
  int st = vsR->readData(b, len); float rssi = vsR->getRSSI(), snr = vsR->getSNR();
#ifdef NEURAL_VOICE
  if (vsNeural && nrxBusy()) { const uint32_t late = millis() - vsIsrAt; if (st != RADIOLIB_ERR_NONE || late > 30) Serial.printf("diag: %s, %d bytes, picked up %lu ms late, %lu ms into the transmission, RSSI %.0f SNR %.1f\n", st == RADIOLIB_ERR_NONE ? "good" : "DAMAGED", len, (unsigned long)late, (unsigned long)(millis() - vsUi.since), rssi, snr); }
#endif
  // The radio is not restarted here: it stays in continuous receive after a packet (readData clears the interrupt). A restart took 6.5 ms, a gap in which the next packet (10 to 25 ms behind) was often lost.
  if (st == RADIOLIB_ERR_NONE) vsHandle(b, len, rssi, snr);
#ifdef NEURAL_VOICE
  else if (st == RADIOLIB_ERR_CRC_MISMATCH && vsNeural && nrxPacket(b, len, false)) { }   // damaged: the error correction may still save it
#endif
  else if (st == RADIOLIB_ERR_CRC_MISMATCH && vsReceiving) {                  // arrived, but damaged: counted, never played (the mode comes from the session, not from the damaged bytes)
    if (vl::isDamagedVoiceLen(len, vsRxMode, vsRxBackup, vsRxSlow)) {
      vsDamaged++; vsDmgSnrSum += snr; vsDmgRssiSum += rssi;
      if (vl::isEC(vsRxMode)) vsHandleEc(b, len, rssi, snr, false);            // 2400 EC: try to repair it
      if (vsDump) { Serial.printf("voice: damaged packet %d: %d bytes, RSSI %.0f SNR %.1f:", (int)vsDamaged, len, rssi, snr); for (int i = 0; i < len; i++) Serial.printf(" %02x", b[i]); Serial.println(); }
    } else { vsHeaderBad++; if (vsDump) Serial.printf("voice: bad CRC, %d bytes (not a voice packet length): header error %d, RSSI %.0f SNR %.1f\n", len, (int)vsHeaderBad, rssi, snr); }
  }
}
typedef int16_t VsPcm[vl::FRAMES * 160]; static VsPcm *vsPcmP; static PsClaim vsPcmClaim([] { vsPcmP = psArray<VsPcm>(); });
#define vsPcm (*vsPcmP)
 static int vsDecFrames = 0;      // the packet being decoded, one frame (7 ms) at a time so the radio is never left waiting long
// 2400 EC playback: blocks of 6 frames (120 ms). Block b is played once packet b+1 has been passed (it carries b's odd frames); a frame that never arrived is guessed
// from its neighbours (voicefill.h): one lost frame is filled from both sides, two get a quiet repeat, three or more are silence.
static bool vsFeedEc() {
  if (vsRingN - vsRingPos >= 4096) return true;
  if (vsRingPos > 0 && vsRingN + 2560 > (int)(sizeof vsRing / 2)) { memmove(vsRing, vsRing + vsRingPos, (vsRingN - vsRingPos) * 2); vsRingN -= vsRingPos; vsRingPos = 0; }
  if (vsEnd && vsPlayIdx >= vsTotal - 1) { vsPlayDone = true; return false; }
  if (vsPlayIdx + 1 <= vsMax || vsEnd) {
    int16_t *o = vsPcm + vsDecFrames * 160; vsEc.play(vsPlayIdx * 6 + vsDecFrames, o, [&](const uint8_t *fr) { codec2_decode(vsDec, o, (unsigned char *)fr); });
    if (++vsDecFrames < 6) return true;
    vsDecFrames = 0; vsUpsample(vsPcm, 6 * 160, vsRing + vsRingN); vsRingN += 1920; vsPlayIdx++; return true;
  }
  if (millis() - vsLastPkt > 1500) {                                                                 // nothing more is coming (the last packet and END were lost): play the block that was still waiting for its odd frames
    if (vsPlayIdx <= vsMax && vsPlayIdx * 6 < vl::MAX_PACKETS * 6) {
      vsEc.maxSeq = vsMax + 1;                                                                        // so its odd frames count as lost, not as 'not yet known'
      int16_t *o = vsPcm + vsDecFrames * 160; vsEc.play(vsPlayIdx * 6 + vsDecFrames, o, [&](const uint8_t *fr) { codec2_decode(vsDec, o, (unsigned char *)fr); });
      if (++vsDecFrames < 6) return true;
      vsDecFrames = 0; vsUpsample(vsPcm, 6 * 160, vsRing + vsRingN); vsRingN += 1920; vsPlayIdx++; return true;
    }
    vsPlayDone = true; return false;
  }
  return false;
}
static bool vsFeed() {                                                // decodes packet vsPlayIdx (or silence for a lost one) into the ring, 16 kHz
  if (vl::isEC(vsRxMode)) return vsFeedEc();
  if (vsRingN - vsRingPos >= 4096) return true;                       // decode ahead: a packet takes eight steps, and the speaker takes 256 samples a step
  if (vsRingPos > 0 && vsRingN + 2560 > (int)(sizeof vsRing / 2)) { memmove(vsRing, vsRing + vsRingPos, (vsRingN - vsRingPos) * 2); vsRingN -= vsRingPos; vsRingPos = 0; }
  if (vsEnd && vsPlayIdx >= vsTotal) { vsPlayDone = true; return false; }
  if (vsPlayIdx <= vsMax) {
    if (vsSlots[vsPlayIdx].got) {
      __sync_synchronize();
      const int bpf = vl::frameBytes(vsRxMode);
      const int fs = vl::frameSamples(vsRxMode);
      codec2_decode(vsDec, vsPcm + vsDecFrames * fs, vsSlots[vsPlayIdx].d + vsDecFrames * bpf);
      if (vsDecFrames + 1 == vl::framesPer(vsRxMode)) { memcpy(vsLastFrame, vsSlots[vsPlayIdx].d + vsDecFrames * bpf, bpf); vsHaveLast = true; }       // keep the last frame, to repeat it if the next packet is lost
      if (++vsDecFrames < vl::framesPer(vsRxMode)) return true;                    // the rest next time
      vsDecFrames = 0; vsLostRun = 0; vsUpsample(vsPcm, vl::FRAMES * 160, vsRing + vsRingN);
    } else if (vsRxBackup && vsDec7 && vsPlayIdx + 1 <= vsMax && vsPlayIdx + 1 < vl::MAX_PACKETS && vsSlots[vsPlayIdx + 1].gotBk) {      // lost, but the next packet carries it again (700C)
      uint8_t f[16]; vl::unpack700c(vsSlots[vsPlayIdx + 1].bk, f);
      codec2_decode(vsDec7, vsPcm + vsDecFrames * 320, f + vsDecFrames * 4);
      if (++vsDecFrames < 4) return true;                                       // four frames of 40 ms, one step each
      vsDecFrames = 0; vsRepaired++; vsHaveLast = false; vsLostRun = 0; vsUpsample(vsPcm, vl::FRAMES * 160, vsRing + vsRingN);
    } else if (vsConceal && vsHaveLast && vsLostRun == 0) {                    // lost: say the last frame again, fading out over this packet
      const int bpf = vl::frameBytes(vsRxMode), fs = vl::frameSamples(vsRxMode), fpp = vl::framesPer(vsRxMode);
      codec2_decode(vsDec, vsPcm + vsDecFrames * fs, vsLastFrame);
      const float g0 = 0.7f * (1.0f - (float)vsDecFrames / fpp), g1 = 0.7f * (1.0f - (float)(vsDecFrames + 1) / fpp);
      for (int i = 0; i < fs; i++) vsPcm[vsDecFrames * fs + i] = (int16_t)(vsPcm[vsDecFrames * fs + i] * (g0 + (g1 - g0) * i / fs));
      (void)bpf; if (++vsDecFrames < fpp) return true;
      vsDecFrames = 0; vsConcealed++; vsLostRun++; vsUpsample(vsPcm, vl::FRAMES * 160, vsRing + vsRingN);
    } else { memset(vsRing + vsRingN, 0, 2560 * 2); vsLostRun++; }
    vsRingN += 2560; vsPlayIdx++; return true;
  }
  if (millis() - vsLastPkt > 1500) { vsPlayDone = true; return false; }
  return false;
}
static bool vsPlayNext(SpkSend &send) {
  vs.service(); vsPoll();
  if (!vs.sessionOn() || vs.endRequested()) return false;
  vsFeed();
  const int avail = vsRingN - vsRingPos;
  if (avail >= 256) { send(vsRing + vsRingPos, 256); vsRingPos += 256; return true; }
  if (vsPlayDone) { if (avail > 0) { send(vsRing + vsRingPos, avail); vsRingPos = vsRingN; return true; } return false; }
  send(nullptr, 256); return true;
}
#ifdef VS_SPLIT_AUDIO
// Playback on the other core: decoding and the speaker run in their own task (core 0) while this core keeps the radio, the keys and the screen.
// A slow redraw or a key poll can then never make the radio miss a packet, and a decode can never hold up the radio.
static volatile bool vsPlayStop = false, vsPlayFinished = true; static TaskHandle_t vsTask = nullptr; static SemaphoreHandle_t vsGo = nullptr;
static bool vsTaskNext(SpkSend &send) {
  send.feedDog = false;                                               // this runs on the vsplay task, which the watchdog does not watch (feeding it from here logs an error every step)
  if (vsPlayStop) return false;
  vsFeed();
  const int avail = vsRingN - vsRingPos;
  if (avail >= 256) { send(vsRing + vsRingPos, 256); vsRingPos += 256; return true; }
  if (vsPlayDone) { if (avail > 0) { send(vsRing + vsRingPos, avail); vsRingPos = vsRingN; return true; } return false; }
  send(nullptr, 256); return true;
}
static void vsPlayTaskFn(void *) {
  for (;;) {
    xSemaphoreTake(vsGo, portMAX_DELAY);
    for (int i = 0; i < 60 && vsRingN - vsRingPos < 3072 && !vsPlayDone && !vsPlayStop; i++) if (!vsFeed()) vTaskDelay(2);       // prime the buffer
    vs.speak(vsTaskNext);
    vsPlayFinished = true;
  }
}
static void vsPlayStart() {                           // Codec2's playback task
  if (vsTask) return;
  vsGo = xSemaphoreCreateBinary(); vsPlayFinished = true; const BaseType_t ok = xTaskCreatePinnedToCore(vsPlayTaskFn, "vsplay", 32 * 1024, nullptr, 3, &vsTask, 0);
  Serial.printf("voice: playback task %s (largest free internal block %u KB, free internal %u KB)\n", ok == pdPASS ? "started" : "COULD NOT BE STARTED: no sound", (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024), (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
  if (ok != pdPASS) { vsTask = nullptr; vSemaphoreDelete(vsGo); vsGo = nullptr; }
}
static void vsPlayEnd() {                             // the task is idle between transmissions: free its stack
  if (!vsTask) return;
  vsPlayStop = true; while (!vsPlayFinished) delay(2); vTaskDelete(vsTask); vsTask = nullptr; vSemaphoreDelete(vsGo); vsGo = nullptr;
}
#ifdef NEURAL_VOICE
static void vsFamily(bool neural) {
  if (neural == vsNeural) return;
  const uint32_t t0 = millis();
  if (neural) { vsPlayEnd(); vsNeural = true; nrxStart(); }
  else { nrxStop(); vsNeural = false; vsPlayStart(); }
  Serial.printf("voice: now playing %s voice (changed in %lu ms)\n", neural ? "neural" : "Codec2", (unsigned long)(millis() - t0));
}
#endif
#endif
static void vsSendReport(int got, int n, float rs, float rmin, float ss) {
  bool heard[vl::MAX_PACKETS]; for (int i = 0; i < n && i < vl::MAX_PACKETS; i++) heard[i] = vsSlots[i].got;
  uint8_t r[64]; const int m = vl::packResult(r, vsRxMode, got, n, got ? rs / got : 0, rmin, got ? ss / got : 0, heard, vsMe);
  delay(80); vsR->setOutputPower(10); vs.sendBlocking(r, m); vsR->setOutputPower(vsDbm); vsFlag = false;
}
static void vsReceiveSession() {
  vsDec = codec2_create(vsRxMode == vl::MODE_3200 ? CODEC2_MODE_3200 : vsRxMode == vl::MODE_1600 ? CODEC2_MODE_1600 : vsRxMode == vl::MODE_1200 ? CODEC2_MODE_1200 : CODEC2_MODE_2400);
  vsDec7 = vsRxBackup ? codec2_create(CODEC2_MODE_700C) : nullptr;
  vsPlayDone = false; vsRingN = vsRingPos = 0; vsDecFrames = 0; const uint32_t p0 = millis();
#ifdef VS_SPLIT_AUDIO
  if (vsDec && vsTask) {
    vsPlayStop = false; vsPlayFinished = false; xSemaphoreGive(vsGo);
    Serial.printf("voice: playing a transmission: %d packets so far (max %d), mode %d, backup %d, slow %d\n", (int)vsUi.rxGot, (int)vsMax, vsRxMode, (int)vsRxBackup, (int)vsRxSlow);
    uint32_t dgAt = millis();
    while (!vsPlayFinished) { vs.service(); vsPoll(); if (!vs.sessionOn() || vs.endRequested()) vsPlayStop = true; delay(1);
      if (millis() - dgAt >= 2000) { dgAt = millis(); Serial.printf("voice: playing: packet %d of max %d (total %d), ring %d/%d, decoding frame %d, done %d, end %d, stop %d, got %d\n", vsPlayIdx, (int)vsMax, (int)vsTotal, vsRingPos, vsRingN, vsDecFrames, (int)vsPlayDone, (int)vsEnd, (int)vsPlayStop, (int)vsUi.rxGot); } }     // this core: radio, keys, screen
  }
#else
  if (vsDec) { for (int i = 0; i < 40 && vsRingN - vsRingPos < 3072 && !vsPlayDone; i++) { vsPoll(); vsFeed(); }          // prime the buffer so the first sounds do not stutter
               vs.speak(vsPlayNext); }
#endif
  if (vsDec) { codec2_destroy(vsDec); vsDec = nullptr; }
  if (vsDec7) { codec2_destroy(vsDec7); vsDec7 = nullptr; }
  const int n = vsTotal > 0 ? vsTotal : vsMax + 1;
  int got = 0; float rs = 0, ss = 0, rmin = 0;
  for (int i = 0; i < n && i < vl::MAX_PACKETS; i++) if (vsSlots[i].got) { if (!got || vsRssi[i] < rmin) rmin = vsRssi[i]; got++; rs += vsRssi[i]; ss += vsSnr[i]; }
  vsReceiving = false; vsMode_(0);
  if (got > 0) { vsHaveRx = true; vsRxRssiLast = rs / got; vsRxSnrLast = ss / got; }                  // goes into our own slow data
  if (vsMonitor && vsUi.peerCallOk) { const bool toMe = vsUi.listenOk && vl::sameCall(vsUi.listenCall, vsMe); vsHeardAdd(vsUi.peerCall, vsUi.listenOk ? vsUi.listenCall : "", toMe, vsRxMode == vl::MODE_2400EC ? "Codec2 2400 EC" : vsRxMode == vl::MODE_3200 ? "Codec2 3200" : vsRxMode == vl::MODE_1600 ? "Codec2 1600" : vsRxMode == vl::MODE_1200 ? "Codec2 1200" : "Codec2 2400"); Serial.printf("voice: monitor: heard %s to %s%s, %d of %d packets\n", vsUi.peerCall, vsUi.listenOk ? vsUi.listenCall : "(unknown)", toMe ? " (to us)" : "", got, n); }
  if (vsDump && got > 0) {                                                                              // the speech as it arrived, for a computer to decode: 'voice: cap begin', one line per packet ('-' = lost), 'voice: cap end'
    const int pb = vl::payloadBytes(vsRxMode), bpf = vl::frameBytes(vsRxMode), fpp = vl::framesPer(vsRxMode);
    Serial.printf("voice: cap begin mode %d rate %d packetBytes %d frameBytes %d framesPerPacket %d packets %d from %s\n", vsRxMode, vl::modeRate(vsRxMode), pb, bpf, fpp, n, vsMonitor || !vsPeer[0] ? vsUi.peerCall : vsPeer);
    for (int i = 0; i < n && i < vl::MAX_PACKETS; i++) {
      char line[200]; int o = snprintf(line, sizeof line, "voice: cap %d ", i);
      if (vsSlots[i].got) { for (int b = 0; b < pb && o < (int)sizeof line - 3; b++) o += snprintf(line + o, sizeof line - o, "%02x", vsSlots[i].d[b]); } else { line[o++] = '-'; line[o] = 0; }
      Serial.println(line); if (!(i % 8)) Serial.flush();
    }
    Serial.println("voice: cap end");
  }
  if (vsDump && got > 0 && vl::isEC(vsRxMode)) {                                                      // 2400 EC recording for a computer: per packet how it came in and the signal, per block the frames as the receiver holds them (ok: 0 missing, 1 clean, 2 repaired)
    Serial.printf("voice: ecrec begin packets %d from %s at %lu ms\n", n, vsMonitor || !vsPeer[0] ? vsUi.peerCall : vsPeer, (unsigned long)millis());
    for (int i = 0; i < n && i < vl::MAX_PACKETS; i++) { if (vsPkSt[i]) Serial.printf("voice: ecrec pk %d %d %.0f %.1f\n", i, (int)vsPkSt[i], vsRssi[i], vsSnr[i]); else Serial.printf("voice: ecrec pk %d 0\n", i); }
    for (int b = 0; b + 1 < n && b < vl::MAX_PACKETS; b++) { char line[160]; int o = snprintf(line, sizeof line, "voice: ecrec blk %d ", b); for (int k = 0; k < 6; k++) o += snprintf(line + o, sizeof line - o, "%d", (int)vsEc.ok[b * 6 + k]); line[o++] = ' '; for (int k = 0; k < 6; k++) for (int j = 0; j < 6; j++) o += snprintf(line + o, sizeof line - o, "%02x", vsEc.fr[b * 6 + k][j]); Serial.println(line); if (!(b % 8)) Serial.flush(); }
    Serial.println("voice: ecrec end");
  }
  const bool report = !vsMonitor && n > 0 && vs.sessionOn() && !vs.endRequested();
  Serial.printf("voice: heard a transmission: got %d of %d packets, damaged %d, missing %d, header errors %d, total %s; RSSI avg %.0f worst %.0f; played for %lu ms; backup copy %s, %d lost packet(s) filled in from it; %d lost packet(s) concealed by repeating the last sound (%s)%s; slow data %s%s%s, %d position update(s), %d packet(s) ignored as another station's; %s\n", got, n, (int)vsDamaged, vl::missingPackets(n, got, vsDamaged), (int)vsHeaderBad, vsEnd ? "known" : "NOT known (the end was lost: more may be missing)", got ? rs / got : 0, rmin, (unsigned long)(millis() - p0), vsRxBackup ? "sent" : "not sent", (int)vsRepaired, (int)vsConcealed, vsConceal ? "on" : "off", vsDropEvery ? " [test: dropping packets on purpose]" : "", vsRxSlow ? "announced" : "not announced", vsSlowRx.talkerOk ? ", talker " : "", vsSlowRx.talkerOk ? vsSlowRx.talker : "", vsSlowRx.posUpdates, vsThirdDropped, report ? "sending the report" : "no report");
  if (vl::isEC(vsRxMode)) { int c1 = 0, c2 = 0; for (int f = 0; f < 6 * (n > 0 ? n - 1 : 0) && f < vl::MAX_PACKETS * 6; f++) { if (vsEc.ok[f] == 1) c1++; else if (vsEc.ok[f] == 2) c2++; }
    Serial.printf("voice: 2400 EC: %d of %d damaged packet(s) repaired (%d frames taken from them); frames: %d heard clean, %d repaired, %d guessed, %d silent\n", vsEc.fixedPk, (int)vsDamaged, vsEc.fixedFr, c1, c2, vsEc.guessed, vsEc.silent); }
  if (report) vsSendReport(got, n, rs, rmin, ss);
  vsR->startReceive();
}

// ---- sending
static bool vsWaitTx(uint32_t ms) {
  const uint32_t until = millis() + ms;
  while (!vsFlag) { if ((int32_t)(millis() - until) >= 0) return false; delay(1); }
  vsFlag = false; vsR->finishTransmit(); return true;
}
static void vsShowReport(const uint8_t *rb, int rl) {
  vl::Result r; if (!vl::unpackResult(rb, rl, r)) return;
  vsUi.rep = r; vsUi.haveReport = true; vsUi.repAt = millis();
  vsUi.margin = r.snr < 10.0f ? r.snr - vl::snrLimit(vsSf) : (r.rssiMin - vl::sensitivity(vsSf));       // the SNR reading stops at about +12 dB: then the worst RSSI
  Serial.printf("voice: report from %s: heard %d of %d, RSSI avg %d worst %d, SNR %.1f, margin %+.1f dB\n", r.call, r.got, r.total, r.rssiAvg, r.rssiMin, r.snr, vsUi.margin);
}
// Bench check, no radio and no microphone (serial command 'b'): the same made-up speech-like signal is encoded without and with the backup (700C) encoder running beside the main one,
// the way the sender does it. The main speech bytes must be identical both ways; the 700C packing must survive pack/unpack; the encode times show the headroom against 160 ms.
static void vsBench() {
  const int P = 12, PKS = 1280;                                    // 12 packets of 160 ms at 8 kHz
  struct BenchMem { int16_t sig[1280 * 12], dec[320]; uint8_t A[12][64], B[12][64], S7[12][16], U7[16]; };       // in PSRAM: as static arrays these 32 KB used up the internal memory the playback task's stack needs
  BenchMem *bm = (BenchMem *)ps_calloc(1, sizeof(BenchMem)); if (!bm) { Serial.println("voice bench: out of memory"); return; }
  int16_t *sig = bm->sig, *dec = bm->dec; auto &A = bm->A; auto &B = bm->B; auto &S7 = bm->S7; auto &U7 = bm->U7;
  float ph = 0; uint32_t seed = 12345;
  for (int i = 0; i < P * PKS; i++) {
    const float t = i / 8000.0f, f0 = 120.0f + 40.0f * sinf(6.2832f * 0.7f * t), env = 0.5f + 0.5f * sinf(6.2832f * 3.0f * t);
    ph += 6.2832f * f0 / 8000.0f; if (ph > 6.2832f) ph -= 6.2832f;
    float v = 0; for (int h = 1; h <= 12; h++) v += sinf(h * ph) / h;
    seed = seed * 1664525u + 1013904223u; const float nz = ((int)(seed >> 16) - 32768) / 32768.0f;
    sig[i] = (int16_t)(6000.0f * env * v + 300.0f * nz);
  }
  Serial.printf("voice bench (cpu %d MHz, free heap %u KB): made-up speech, %d packets of 160 ms\n", (int)getCpuFrequencyMhz(), (unsigned)(ESP.getFreeHeap() / 1024), P);
  const int modes[3] = { vl::MODE_3200, vl::MODE_2400, vl::MODE_1600 };
  for (int mi = 0; mi < 3; mi++) {
    const int mode = modes[mi], bpf = vl::frameBytes(mode), fsm = vl::frameSamples(mode), fpp = vl::framesPer(mode);
    const int cm = mode == vl::MODE_3200 ? CODEC2_MODE_3200 : mode == vl::MODE_1600 ? CODEC2_MODE_1600 : CODEC2_MODE_2400;
    CODEC2 *a = codec2_create(cm), *b = codec2_create(cm), *c7 = codec2_create(CODEC2_MODE_700C), *da = codec2_create(cm), *d7 = codec2_create(CODEC2_MODE_700C);
    if (!a || !b || !c7 || !da || !d7) { Serial.println("voice bench: out of memory"); if (a) codec2_destroy(a); if (b) codec2_destroy(b); if (c7) codec2_destroy(c7); if (da) codec2_destroy(da); if (d7) codec2_destroy(d7); free(bm); return; }
    for (int p = 0; p < P; p++) for (int f = 0; f < fpp; f++) codec2_encode(a, A[p] + f * bpf, sig + p * PKS + f * fsm);          // main encoder alone
    uint32_t mainSum = 0, mainMax = 0, sevSum = 0, sevMax = 0, pkMax = 0, pkSum = 0;
    for (int p = 0; p < P; p++) {                                                                                                // main encoder with the 700C encoder beside it
      uint32_t pk = 0;
      for (int c = 0; c < 4; c++) {
        uint32_t t = micros(); codec2_encode(c7, S7[p] + c * 4, sig + p * PKS + c * 320); t = micros() - t; sevSum += t; if (t > sevMax) sevMax = t; pk += t;
        for (int f = 0; f < 320 / fsm; f++) { t = micros(); codec2_encode(b, B[p] + (c * (320 / fsm) + f) * bpf, sig + p * PKS + c * 320 + f * fsm); t = micros() - t; mainSum += t; if (t > mainMax) mainMax = t; pk += t; }
      }
      pkSum += pk; if (pk > pkMax) pkMax = pk;
    }
    int diff = 0, firstP = -1; for (int p = 0; p < P; p++) if (memcmp(A[p], B[p], fpp * bpf)) { diff++; if (firstP < 0) firstP = p; }
    int bad = 0; uint8_t pk14[vl::BACKUP_BYTES];
    for (int p = 0; p < P; p++) { vl::pack700c(S7[p], pk14); vl::unpack700c(pk14, U7); for (int f = 0; f < 4; f++) { for (int k = 0; k < 3; k++) if (U7[f * 4 + k] != S7[p][f * 4 + k]) bad++; if ((U7[f * 4 + 3] & 0xF0) != (S7[p][f * 4 + 3] & 0xF0)) bad++; } }
    double eS = 0, eM = 0, e7 = 0;                                                                                               // levels after decoding, against the source
    for (int p = 0; p < P; p++) {
      for (int f = 0; f < fpp; f++) { codec2_decode(da, dec, B[p] + f * bpf); for (int i = 0; i < fsm; i++) eM += (double)dec[i] * dec[i]; }
      for (int c = 0; c < 4; c++) { codec2_decode(d7, dec, S7[p] + c * 4); for (int i = 0; i < 320; i++) e7 += (double)dec[i] * dec[i]; }
      for (int i = 0; i < PKS; i++) eS += (double)sig[p * PKS + i] * sig[p * PKS + i];
    }
    Serial.printf("voice bench %d bit/s: main bytes with the 700C encoder beside it %s (%d of %d packets differ%s); 700C pack/unpack %s; per packet (160 ms): main %lu us avg, 700C %lu us avg, together %lu us avg and %lu us worst; one main frame worst %lu us, one 700C frame worst %lu us; decoded level against the source: main %.2f, 700C %.2f\n",
                  vl::modeRate(mode), diff ? "DIFFER" : "identical", diff, P, firstP >= 0 ? ", first at packet " : "", bad ? "BROKEN" : "ok",
                  (unsigned long)(mainSum / P), (unsigned long)(sevSum / P), (unsigned long)(pkSum / P), (unsigned long)pkMax, (unsigned long)mainMax, (unsigned long)sevMax, sqrt(eM / eS), sqrt(e7 / eS));
    codec2_destroy(a); codec2_destroy(b); codec2_destroy(c7); codec2_destroy(da); codec2_destroy(d7);
  }
  free(bm); Serial.println("voice bench end");
}
static void vsAwaitReport() {
  if (vsCq) { vsMode_(0); vsFlag = false; vsR->startReceive(); return; }      // nobody in particular to report back
  vsMode_(0); vsFlag = false; vsR->startReceive();
  if (!vs.sessionOn() || vs.endRequested()) return;
  bool got = false; const uint32_t until = millis() + 3500;                   // the other side's report
  while (!got && (int32_t)(millis() - until) < 0 && vs.sessionOn() && !vs.endRequested()) {
    vs.service();
    if (!vsFlag) { delay(2); continue; }
    vsFlag = false; uint8_t rb[96]; int rl = vsR->getPacketLength(); if (rl > 95) rl = 95;
    if (vsR->readData(rb, rl) == RADIOLIB_ERR_NONE) {
      vl::Kind kk; int md; uint16_t sq; const bool plain = rl < vf::PACKET_BYTES && vl::getHeader(rb, rl, kk, md, sq);       // (a 2400 EC packet has no plain header)
      if (plain && kk == vl::K_RESULT && rl >= 9) { vs.heard(); vsShowReport(rb, rl); got = true; }
      else if (plain && kk == vl::K_BYE) { char who[12]; if (vl::unpackBye(rb, rl, who) && !strcasecmp(who, vsPeer)) { vs.heard(); vs.bye(who); } }
      else { vsHandle(rb, rl, vsR->getRSSI(), vsR->getSNR()); if (vsReceiving
#ifdef NEURAL_VOICE
          || (vsNeural && nrxBusy())
#endif
          ) { Serial.println("voice: the other side talks instead of reporting"); vsR->startReceive(); return; } }      // (a phone sends no report)
    }
    vsR->startReceive();
  }
  if (!got) vsNote("No report: too far?");
}
static void vsTransmit() {
  vsR->standby();
  if (vsR->scanChannel() == RADIOLIB_LORA_DETECTED) { vsNote("Channel busy"); vsR->startReceive(); return; }
  vsFlag = false;
  const int mode = vsMode, bpf = vl::frameBytes(mode), fpp = vl::framesPer(mode), fsm = vl::frameSamples(mode), MAXPK = vl::isEC(mode) ? 250 : 187;           // 187 packets of 160 ms: 30 s at most
  CODEC2 *c700 = (vsBackup && !vl::isEC(mode)) ? codec2_create(CODEC2_MODE_700C) : nullptr; const bool bk = c700 != nullptr;     // the backup copy (700C encoder) if it is on and could be made
  uint8_t cfg[20]; int n = vl::putHeader(cfg, vl::K_CFG, mode, 0); cfg[n++] = (uint8_t)vsSf; cfg[n++] = (uint8_t)((bk ? vl::CFG_BACKUP : 0) | vl::CFG_SLOW); cfg[n++] = (uint8_t)mode;
  const int cl = min<int>(strlen(vsMe), 9); memcpy(cfg + n, vsMe, cl); n += cl;
  if (!vs.sendBlocking(cfg, n)) { vsNote("Not sent"); if (c700) codec2_destroy(c700); vsR->startReceive(); return; }
  if (!vs.micStart()) { Serial.println("voice: microphone failed to start"); vsNote("Microphone failed"); if (c700) codec2_destroy(c700); vsR->startReceive(); return; }
  vsFlag = false;
  CODEC2 *c = codec2_create(mode == vl::MODE_3200 ? CODEC2_MODE_3200 : mode == vl::MODE_1600 ? CODEC2_MODE_1600 : mode == vl::MODE_1200 ? CODEC2_MODE_1200 : CODEC2_MODE_2400);
  vsMode_(1); vsUi.traceN = 0; vsUi.traceMic = true; vsUi.haveReport = false;
  memset(vsDecHist, 0, sizeof vsDecHist); vsDecPhase = 0;
  static int16_t (&acc)[1024] = *psArray<int16_t[1024]>(), (&acc2)[2048] = *psArray<int16_t[2048]>(); /* claimed at the first use */ int accN = 0, acc2N = 0; static uint8_t pk[96]; int frames = 0, seq = 0; bool busy = false;
  uint8_t ecCur[6][6] = {{0}}, ecPrev[6][6] = {{0}};                       // 2400 EC: the frames of this block and of the one before (the odd ones of that go out in this packet)
  uint8_t cur700[16] = {0}, prev700[16] = {0}; int f700 = 0;                 // the 700C frames of this packet's speech, and of the previous packet's
  int16_t blk[256], dec8[256]; const uint32_t t0 = millis(); long peak = 0, blockPeak = 0; int blocks = 0;
  uint32_t wMax = 0, e3Max = 0, e7Max = 0, fMax = 0; int over = 0, late = 0; long lateMax = 0, firstOff = -1000000;        // timing: the work per 16 ms microphone block, one encode, preparing one packet, packets prepared late
  uint8_t slowBlk[vl::SLOW_BLOCK];                                                                         // slow data: the 20-byte block, two bytes in every packet (position refreshed every 10 packets)
  auto mkBlock = [&]() { double la = 0, lo = 0; const bool fix = vs.myPos && vs.myPos(&la, &lo); vl::slowBlock(slowBlk, vsMe, vsPeer, fix, la, lo, vsHaveRx, vsRxRssiLast, vsRxSnrLast); };
  mkBlock();
  auto flush = [&](bool last = false) {
    const uint32_t f0 = micros(); const long off = (long)(millis() - t0) - (long)(seq + 1) * vl::packetMs(mode);     // how far past the moment this packet's speech was complete
    if (firstOff == -1000000) firstOff = off; const long lt = off - firstOff; if (lt > 40) late++; if (lt > lateMax) lateMax = lt;
    if (busy && !vsWaitTx(400)) busy = false;
    if (vl::isEC(mode)) {
      uint8_t fr6[6][6], two[2]; for (int k = 0; k < 6; k++) memcpy(fr6[k], (k % 2 == 0) ? ecCur[k] : ecPrev[k], 6);
      if (seq % vl::SLOW_CYCLE == 0) mkBlock();
      vl::slowBytes(slowBlk, seq, two); vf::packPacket(pk, (uint8_t)((vl::K_VOICE << 4) | mode), (uint16_t)seq, two, fr6); int el = vf::PACKET_BYTES;
      if (last) pk[el++] = vl::EOT_BYTE;
      if (seq == 0) { vf::Unpacked uu; if (!vf::unpackPacket(pk, el, uu) || !uu.hdrOk || uu.seq != 0) Serial.println("voice: 2400 EC: packing check FAILED (compiler problem?)"); }          // the device compiler once packed garbage that the computer tests did not show
      if (vs.sendStart(pk, el)) busy = true; else Serial.printf("voice: ec send of packet %d NOT started\n", seq);
      memcpy(ecPrev, ecCur, sizeof ecPrev); memset(ecCur, 0, sizeof ecCur);
      seq++; frames = 0; const uint32_t fd2 = micros() - f0; if (fd2 > fMax) fMax = fd2; return;
    }
    vl::putHeader(pk, vl::K_VOICE, mode, (uint16_t)seq);
    int plen = 3 + fpp * bpf;
    if (bk) {
      int16_t z[320] = {0}; while (f700 < 4) { codec2_encode(c700, cur700 + f700 * 4, z); f700++; }          // a short last packet: the rest is silence
      vl::pack700c(prev700, pk + plen); plen += vl::BACKUP_BYTES;                                           // the PREVIOUS packet's speech goes in this one
      memcpy(prev700, cur700, 16); f700 = 0;
    }
    if (seq % vl::SLOW_CYCLE == 0) mkBlock();
    vl::slowBytes(slowBlk, seq, pk + plen); plen += vl::SLOW_BYTES;                                            // the slow data bytes for this place in the cycle
    if (last) pk[plen++] = vl::EOT_BYTE;                                                                  // the last packet is one byte longer
    if (vs.sendStart(pk, plen)) busy = true;
    seq++; frames = 0; const uint32_t fd = micros() - f0; if (fd > fMax) fMax = fd;
  };
  while (vs.pttHeld() && vs.sessionOn() && !vs.endRequested() && seq < MAXPK) {
    if (!vs.micBlock(blk)) break;
    const uint32_t tb = micros();
    const int d = vsDecimate(blk, 256, dec8);
    long bp = 0; for (int i = 0; i < d; i++) bp = max<long>(bp, labs(dec8[i])); peak = max(peak, bp); blockPeak = max(blockPeak, bp);
    vsUi.micPct = bp > 0 ? constrain((int)((20.0f * log10f(bp / 32768.0f) + 60.0f) * 100.0f / 60.0f), 0, 100) : 0;
    if (++blocks % 10 == 0) { vsTrace(blockPeak > 0 ? constrain((int)((20.0f * log10f(blockPeak / 32768.0f) + 60.0f) * 100.0f / 60.0f), 0, 100) : 0); blockPeak = 0; }
    memcpy(acc + accN, dec8, d * 2); accN += d;
    if (bk) { memcpy(acc2 + acc2N, dec8, d * 2); acc2N += d;
      while (acc2N >= 320 && f700 < 4) { const uint32_t e = micros(); codec2_encode(c700, cur700 + f700 * 4, acc2); const uint32_t ed = micros() - e; if (ed > e7Max) e7Max = ed; acc2N -= 320; memmove(acc2, acc2 + 320, acc2N * 2); f700++; } }       // the same speech again, 40 ms frames
    while (accN >= fsm) {
      const uint32_t e = micros(); codec2_encode(c, vl::isEC(mode) ? ecCur[frames] : pk + 3 + frames * bpf, acc); const uint32_t ed = micros() - e; if (ed > e3Max) e3Max = ed; accN -= fsm; memmove(acc, acc + fsm, accN * 2); frames++;
      if (frames == fpp) flush();
    }
    if (busy && vsFlag) { vsFlag = false; vsR->finishTransmit(); busy = false; }
    vsUi.talkedMs = millis() - t0; vs.service();
    const uint32_t wd = micros() - tb; if (wd > wMax) wMax = wd; if (wd > 16000) over++;
  }
  const uint32_t loopMs = millis() - t0;                                                                  // how long the microphone loop ran (the packet wait and the end packet come after)
  if (vl::isEC(mode)) {                                                                                    // 2400 EC: the unfinished block (padded with silence), then one more packet with the odd frames of the last block and the end byte
    if (frames > 0) { int16_t z[320] = {0}; while (frames < fpp) { codec2_encode(c, ecCur[frames], z); frames++; } flush(false); }
    if (seq > 0) flush(true);
  } else if (frames > 0 || seq > 0) { int16_t z[320] = {0}; while (frames < fpp) { codec2_encode(c, pk + 3 + frames * bpf, z); frames++; } flush(true); }       // the last packet (speech padded with silence) carries the end byte
  if (busy) vsWaitTx(400);
  codec2_destroy(c); if (c700) codec2_destroy(c700); vs.micStop();
  uint8_t end[20]; int m = vl::putHeader(end, vl::K_END, mode, 0); end[m++] = (uint8_t)seq; end[m++] = (uint8_t)(seq >> 8); memcpy(end + m, vsMe, cl); m += cl;
  vs.sendBlocking(end, m);
  Serial.printf("voice: sent %d packets (%.1f s) in %lu ms; microphone peak %ld; backup copy %s\n", seq, seq * vl::packetMs(mode) / 1000.0f, (unsigned long)(millis() - t0), peak, vsBackup ? "on" : "off");
  Serial.printf("voice: timing (cpu %d MHz): work per 16 ms microphone block, worst %lu us, over 16 ms %d times; one speech encode worst %lu us, one 700C encode worst %lu us; preparing a packet worst %lu us; packets more than 40 ms late %d (worst %ld ms); microphone blocks %d in %lu ms of microphone time (%lu ms of sound read; a shortfall would be sound lost)\n",
                (int)getCpuFrequencyMhz(), (unsigned long)wMax, over, (unsigned long)e3Max, (unsigned long)e7Max, (unsigned long)fMax, late, lateMax, blocks, (unsigned long)loopMs, (unsigned long)blocks * 16);
  vsAwaitReport();
}

// The session: until the call is over. `peer` and our call sign come from the call, mode/sf/dbm from its settings.
static void vsRun(SX1262 *radio, const VsHw &hw, const char *me, const char *peer, int mode, int sf, int dbm, float gain, bool backup = false, bool monitor = false) {
  vsMonitor = monitor; vsBackup = backup; vs = hw; vsR = radio; strncpy(vsMe, me, 11); vsMe[11] = 0; strncpy(vsPeer, peer, 11); vsPeer[11] = 0; vsMode = mode; vsSf = sf; vsDbm = dbm; vsTxGain = gain;
  if (!vsSlots) { vsEc.maxFrames = vl::MAX_PACKETS * 6; vsEc.fr = (uint8_t (*)[6])ps_calloc((size_t)vsEc.maxFrames, 6); vsEc.ok = (uint8_t *)ps_calloc((size_t)vsEc.maxFrames, 1); vsSlots = (VsSlot *)ps_calloc(vl::MAX_PACKETS, sizeof(VsSlot)); vsRssi = (float *)ps_calloc(vl::MAX_PACKETS, 4); vsSnr = (float *)ps_calloc(vl::MAX_PACKETS, 4); vsFirInit(); }
#ifdef VS_SPLIT_AUDIO
  if (!spkI2cLock) spkI2cLock = xSemaphoreCreateMutex();
#ifdef NEURAL_VOICE
  vsNeural = vl::isNeural(vsMode);       // the setting's kind to begin with; a monitor or CQ changes with what it hears
  if (vsNeural) nrxStart(); else
#endif
  vsPlayStart();
#endif
  vsUi = VsUi(); vsReceiving = false; vsFlag = false;
  vsR->setPacketReceivedAction(vsIsr); vsR->setPacketSentAction(vsIsr); vsR->startReceive();
  uint32_t helloAt = 0, helloGap = 0;
  while (vs.sessionOn() && !vs.endRequested()) {
#ifdef NEURAL_VOICE
    nrxPoll();
    if (vsNeural && nrxBusy()) { vs.pttHeld(); vsPoll(); delay(1); continue; }   // receiving neural voice: nothing but the radio and the keys (no screen)
#endif
    vs.service(); vsPoll();
    if (!vsMonitor && !vs.peerHeard() && !vsReceiving && millis() - helloAt >= helloGap) {                // say hello until the other station has been heard
      helloAt = millis(); helloGap = 1500 + (esp_random() % 1000);
      if (vsR->scanChannel() != RADIOLIB_LORA_DETECTED) { uint8_t h[16]; vs.sendBlocking(h, vl::packHello(h, vsMe)); vsFlag = false; }
      vsR->startReceive();
    }
    if (vsReceiving) {
      int ready = 0; for (int i = 0; i <= vsMax && i < 3; i++) if (vsSlots[i].got) ready++;
      if (ready >= 3 || vsEnd || (millis() - vsFirstPkt > 800 && ready >= 1)) vsReceiveSession();
      else if (millis() - vsLastPkt > 3000) { vsReceiving = false; vsMode_(0); vsR->startReceive(); }
    } else if ((!vsMonitor || vsCq) && vs.pttHeld()) {
#ifdef NEURAL_VOICE
      if (vsCq) vsFamily(vl::isNeural(vsMode));                                // talking is in the setting's voice, whatever was heard last
      if (vsNeural) ntxTransmit(); else
#endif
      vsTransmit();
    }
    delay(1);
  }
  vsR->standby();
#ifdef NEURAL_VOICE
  if (vsNeural) nrxStop();
#endif
#ifdef VS_SPLIT_AUDIO
  vsPlayEnd();
#endif
}
