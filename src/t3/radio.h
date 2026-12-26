// The T3 v1.6.1's radio: an SX1278. Receiving only for now; there is nothing here that transmits.
// GPIO16 (the OLED reset on some LilyGO boards) is not touched: in the ESP32-PICO-D4 it belongs to the flash.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include "../loraparams.h"
#include "../settings_core.h"

static const int PIN_SPI_SCK = 5, PIN_SPI_MISO = 19, PIN_SPI_MOSI = 27;
static const int PIN_RADIO_CS = 18, PIN_RADIO_RST = 23, PIN_RADIO_DIO0 = 26, PIN_RADIO_DIO1 = 33;

static SX1278 radio = new Module(PIN_RADIO_CS, PIN_RADIO_DIO0, PIN_RADIO_RST, PIN_RADIO_DIO1);
static volatile bool rxFlag = false;
static void IRAM_ATTR onRx() { rxFlag = true; }

// Returns RadioLib's error code, 0 = listening.
static int radioListen(const PagerSettings &s) {
  SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_RADIO_CS);
  const int st = radio.begin((float)s.freqMHz, s.bwKHz, s.sf, 5, 0x12, 10, loraPreamble(s.sf), 0);
  if (st != RADIOLIB_ERR_NONE) return st;
  radio.setPacketReceivedAction(onRx);
  return radio.startReceive();
}
