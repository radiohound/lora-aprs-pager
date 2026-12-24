// The T-Beam 1W's radio, RECEIVE ONLY: SX1262 behind a 1 W amplifier. Nothing here transmits.
// Pins from LilyGo's utilities.h. GPIO40 powers the module; GPIO21 high switches the receive amplifier (LNA) on; the chip's
// DIO2 switches the transmit amplifier. Oscillator 1.8 V and boosted gain as CA2RXU's firmware sets them.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include "../loraparams.h"
#include "../settings_core.h"

static const int PIN_RADIO_LDO = 40, PIN_RADIO_LNA = 21, PIN_RADIO_CS = 15, PIN_RADIO_RST = 3, PIN_RADIO_DIO1 = 1, PIN_RADIO_BUSY = 38;
static const int PIN_SPI_SCK = 13, PIN_SPI_MISO = 12, PIN_SPI_MOSI = 11, PIN_SD_CS = 10;

static SX1262 radio = new Module(PIN_RADIO_CS, PIN_RADIO_DIO1, PIN_RADIO_RST, PIN_RADIO_BUSY);
static volatile bool rxFlag = false;
static void IRAM_ATTR onRx() { rxFlag = true; }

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
  return radio.startReceive();
}
