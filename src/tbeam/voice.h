// The voice modem's radio side (voicemodem.h has the rules and the Bluetooth framing). While it is on, the radio is on the voice
// channel: no APRS is heard or sent. Included once, from main.cpp, before tnc.h.
#pragma once
#include "radio.h"
#include "fan.h"
#include "voicemodem.h"

static bool voiceOn = false;
static uint32_t voiceAt = 0;                 // when the phone last said "on"
static int voicePower = 0;                   // 0 Low, 1 Medium, 2 High
static int voiceSf = vm::SF;
static double voiceMHz = vm::FREQ_MHZ;       // saved; the phone may change it
static vm::Gate voiceGate; static vm::Queue voiceQ;
static uint32_t voiceSent = 0, voiceHeard = 0, voiceRefused = 0;

static void voiceRadio() {
  radio.standby();
  radio.setSpreadingFactor(voiceSf); radio.setBandwidth(125.0f); radio.setFrequency((float)voiceMHz); radio.setPreambleLength(8);
  rxFlag = false; rxSf = voiceSf; rxBw = 125.0f;
  radioRx();
}
static void voiceStart(int sf) {
  if (voiceOn && sf == voiceSf) return;
  voiceOn = true; voiceSf = sf; voiceGate = vm::Gate(); voiceQ.clear(); voiceRadio(); Serial.printf("voice: on, SF%d\n", sf);
}
static void voiceStop(const PagerSettings &s) { if (voiceOn) { voiceOn = false; voiceQ.clear(); radioRetune(s); Serial.println("voice: off, back to APRS"); } }

// One packet per pass of the loop, without listening first: push-to-talk, and the phone does not let its user talk over someone.
static void voiceSend(const Thermal &t) {
  uint8_t p[vm::MAX_PACKET]; size_t n;
  if (!voiceOn || !voiceQ.pop(p, n)) return;
  int st = radio.setOutputPower(POWER_CHIP_DBM[thermalLevel(t, voicePower)] < RADIO_CHIP_MOST ? POWER_CHIP_DBM[thermalLevel(t, voicePower)] : RADIO_CHIP_MOST);
  if (st == 0) st = radio.setCurrentLimit(140);
  if (st == 0) st = radio.setPaRampTime(RADIOLIB_SX126X_PA_RAMP_800U);
  if (st == 0) st = radio.transmit(p, n);
  rxFlag = false;
  radioRx();
  if (st == 0) voiceSent++; else Serial.printf("voice: send error %d\n", st);
}
