// Voice for the phone: the phone does microphone, codec and speaker; the T3 moves voice packets between Bluetooth and the voice
// channel (../tbeam/voicemodem.h has the rules, shared with the T-Beam). While it is on, no APRS is heard or sent.
#pragma once
#include "radio.h"
#include "link.h"
#include "screens.h"
#include "../tbeam/voicemodem.h"

// The phone chooses; it starts at 17 dBm. 20 is there for those who want it, but the chip's data sheet rates it for 1% of the
// time only, and long talking is more than that.
static const int VOICE_DBM[4] = {10, 14, 17, 20};
static bool voiceOn = false;
static uint32_t voiceAt = 0, voiceShown = 0;            // when the phone last said "on"; when the screen last showed voice
static int voicePower = 0, voiceSf = vm::SF;
static double voiceMHz = vm::FREQ_MHZ;                  // saved; the phone may change it
static vm::Gate voiceGate; static vm::Queue voiceQ;
static char voiceFrom[10] = "";
static uint32_t voiceSent = 0, voiceHeard = 0;

static void voiceRadio() {
  radio.standby();
  radio.setSpreadingFactor(voiceSf); radio.setBandwidth(125.0f); radio.setFrequency((float)voiceMHz); radio.setPreambleLength(8);
  rxFlag = false; radio.startReceive();
}
static void voiceStart(int sf) {
  if (voiceOn && sf == voiceSf) return;
  voiceOn = true; voiceSf = sf; voiceGate = vm::Gate(); voiceQ.clear(); voiceFrom[0] = 0; voiceRadio(); Serial.printf("voice: on, SF%d\n", sf);
}
static void voiceStop(const PagerSettings &s) {
  if (!voiceOn) return;
  voiceOn = false; voiceQ.clear(); radio.standby(); radioListen(s); Serial.println("voice: off, back to APRS");
}
// The screen, at most twice a second: drawing takes the processor from the radio for a moment.
static bool voiceShow() { if (millis() - voiceShown < 500) return false; voiceShown = millis(); return true; }

// A 'V' or 'T' from the phone.
static void voicePhone(const uint8_t *p, size_t l, const PagerSettings &s, bool radioOk) {
  if (l >= 3 && p[0] == 'V') {
    vm::Why why = vm::OK;
    if (!radioOk) why = vm::NO_RADIO;
    else if (!strcmp(s.call, "N0CALL")) why = vm::NO_CALL;
    else if (s.bleTx == ax::TX_OFF) why = vm::TX_OFF;
    if (p[1] && why == vm::OK) { voiceAt = millis(); voicePower = p[2] <= 3 ? p[2] : 2; voiceStart(l >= 4 && p[3] == 8 ? 8 : vm::SF); }
    else voiceStop(s);
    std::string r; r += (char)voiceOn; r += (char)why; r += s.call;             // the phone's call sign must match this one
    bleTell('S', r);
  } else if (l > 1 && p[0] == 'T' && voiceOn) {
    if (voiceGate.allow(p + 1, l - 1, s.call, millis())) voiceQ.push(p + 1, l - 1);
  }
}
// A packet heard on the voice channel, for the phone.
static void voicePacket(const uint8_t *d, size_t n, float rssi, float snr, bool damaged) {
  voiceHeard++;
  if (n >= 7 && n <= 15 && (d[0] >> 4) == 1) { const size_t c = n - 6 > 9 ? 9 : n - 6; memcpy(voiceFrom, d + 6, c); voiceFrom[c] = 0; voiceShown = 0; }
  if (bleListening() && n <= vm::MAX_PACKET) {
    std::string r; r += (char)(int8_t)(rssi < -127 ? -127 : rssi > 0 ? 0 : rssi); r += (char)(int8_t)(snr * 4); r.append((const char *)d, n);
    bleTell(damaged ? 'D' : 'R', r);
  }
  if (voiceShow()) showVoice(voiceFrom[0] ? voiceFrom : "VOICE", voiceMHz, rssi);
}
// One packet per pass of the loop, without listening first: push-to-talk, and the phone does not let its user talk over someone.
static void voiceTick(const PagerSettings &s) {
  if (voiceOn && (!blePhone() || millis() - voiceAt > vm::KEEPALIVE_MS)) voiceStop(s);
  uint8_t p[vm::MAX_PACKET]; size_t n;
  if (!voiceOn || !voiceQ.pop(p, n)) return;
  if (voiceShow()) showSending(voiceMHz);
  int st = radio.setOutputPower(VOICE_DBM[voicePower]);
  if (st == 0) st = radio.setCurrentLimit(VOICE_DBM[voicePower] > 17 ? 140 : 100);
  if (st == 0) st = radio.transmit(p, n);
  rxFlag = false; radio.startReceive();
  if (st == 0) voiceSent++; else Serial.printf("voice: send error %d\n", st);
}
