// The T-Beam 1W's radio: SX1262 behind a 1 W amplifier. It listens; radioSend() is the only thing here that transmits.
// Pins from LilyGo's utilities.h. GPIO40 powers the module; GPIO21 high switches the receive amplifier (LNA) on; the chip's
// DIO2 switches the transmit amplifier. Oscillator 1.8 V and boosted gain as CA2RXU's firmware sets them.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include "../lacfrx.h"
#include "../loraparams.h"
#include "../rxduty.h"
#include "../settings_core.h"

static const int PIN_RADIO_LDO = 40, PIN_RADIO_LNA = 21, PIN_RADIO_CS = 15, PIN_RADIO_RST = 3, PIN_RADIO_DIO1 = 1, PIN_RADIO_BUSY = 38;
static const int PIN_SPI_SCK = 13, PIN_SPI_MISO = 12, PIN_SPI_MOSI = 11, PIN_SD_CS = 10;

static SX1262 radio = new Module(PIN_RADIO_CS, PIN_RADIO_DIO1, PIN_RADIO_RST, PIN_RADIO_BUSY);
static volatile bool rxFlag = false;
static void IRAM_ATTR onRx() { rxFlag = true; }

// Listening. With rxNap (Power saving, screen off) the radio naps between checks when the preamble lasts long enough (rxduty.h): at
// SF12 yes, at SF7 never, so it then listens all the time. The pager's figures: an 8-symbol preamble, 3 symbols needed to lock on.
static bool rxNap = false;
static int rxSf = 12; static float rxBw = 125;
static int radioRx() {
  const RxDutyPlan p = rxDutyPlan(rxSf, rxBw, loraPreamble(rxSf), RXD_MIN_SYMBOLS, 5000);
  return rxNap && p.usable ? radio.startReceiveDutyCycle(p.wakeUs, p.sleepUs) : radio.startReceive();
}
// Returns RadioLib's error code, 0 = listening.
static int radioListen(const PagerSettings &s) {
  pinMode(PIN_SD_CS, OUTPUT); digitalWrite(PIN_SD_CS, HIGH);                  // the card shares the bus
  pinMode(PIN_RADIO_LDO, OUTPUT); digitalWrite(PIN_RADIO_LDO, HIGH); delay(50);
  SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_RADIO_CS);
  int st = radio.begin((float)s.freqMHz, s.bwKHz, s.sf, 5, 0x12, 10, loraPreamble(s.sf), 1.8f);
  if (st == RADIOLIB_ERR_NONE) st = radio.setDio2AsRfSwitch(true);
  if (st != RADIOLIB_ERR_NONE) return st;
  radio.setRfSwitchPins(PIN_RADIO_LNA, RADIOLIB_NC);
  radio.setRxBoostedGainMode(true);
  radio.setPacketReceivedAction(onRx);
  rxSf = s.sf; rxBw = s.bwKHz;
  return radioRx();
}

// A change of channel while running: the same settings radio.begin was given, then listen again. 0 = done.
static int radioRetune(const PagerSettings &s) {
  int st = radio.standby();
  if (st == 0) st = radio.setSpreadingFactor(s.sf);
  if (st == 0) st = radio.setBandwidth(s.bwKHz);
  if (st == 0) st = radio.setFrequency((float)s.freqMHz);
  if (st == 0) st = radio.setPreambleLength(loraPreamble(s.sf));
  rxFlag = false; rxSf = s.sf; rxBw = s.bwKHz;
  return st == 0 ? radioRx() : st;
}

static const int RADIO_BUSY = 1;                        // radioSend: the channel never came free
static const int RADIO_CHIP_MOST = 17;                  // never drive the amplifier harder than "High" (about 30 dBm out)

// Sends one packet, after listening for another LoRa signal first, then listens again. chipDbm: the radio chip's setting
// (POWER_CHIP_DBM). Returns 0 = sent, RADIO_BUSY, or a RadioLib error. Takes a few seconds at SF12.
static int radioSend(const uint8_t *d, size_t n, int chipDbm, int maxTries = 5) {
  int st = RADIO_BUSY;
  for (int tries = 0; tries < maxTries && st == RADIO_BUSY; tries++) {
    if (tries) delay(500 + esp_random() % 1000);
    if (radio.scanChannel() == RADIOLIB_CHANNEL_FREE) st = 0;
  }
  if (st == 0) st = radio.setOutputPower(chipDbm < RADIO_CHIP_MOST ? chipDbm : RADIO_CHIP_MOST);
  if (st == 0) st = radio.setCurrentLimit(140);
  if (st == 0) st = radio.setPaRampTime(RADIOLIB_SX126X_PA_RAMP_800U);          // LilyGo: give the amplifier over 800 us
  if (st == 0) st = radio.transmit((uint8_t *)d, n);                            // switches the antenna and the LNA (GPIO21) itself
  rxFlag = false;                                                               // the scan and the send raised the same line
  radioRx();
  return st;
}

static lacfrx::Sender lacfTx;                            // our own packets as LACF when that is switched on (lacfrx.h)
// One of our own 3C FF 01 packets, as radioSend.
static int radioSendAprs(const uint8_t *d, size_t n, int chipDbm, int maxTries = 5) {
  static uint8_t out[256]; const size_t l = lacfTx.wrap(d, n, out, sizeof out, millis());
  const int st = l ? radioSend(out, l, chipDbm, maxTries) : radioSend(d, n, chipDbm, maxTries);
  if (st == 0) lacfTx.sent(millis());
  return st;
}
