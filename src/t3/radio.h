// The T3 v1.6.1's radio: an SX1278. It listens; radioSend() is the only thing here that transmits.
// GPIO16 (the OLED reset on some LilyGO boards) is not touched: in the ESP32-PICO-D4 it belongs to the flash.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include "../lacfrx.h"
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

static const int RADIO_BUSY = 1;                        // radioSend: the channel never came free
// +20 dBm is allowed by the chip's data sheet only 1% of the time; 17 dBm has no such limit, so it is what this board starts with.
static const int T3_DEFAULT_DBM = 17;

// Sends one packet after listening for another LoRa signal first, then listens again. 0 = sent, RADIO_BUSY, or a RadioLib error.
static int radioSend(const uint8_t *d, size_t n, int dbm) {
  int st = radio.scanChannel() == RADIOLIB_CHANNEL_FREE ? 0 : RADIO_BUSY;
  if (st == 0) st = radio.setOutputPower(dbm < 2 ? 2 : dbm >= 20 ? 20 : dbm > 17 ? 17 : dbm);    // the chip has no 18 or 19
  if (st == 0) st = radio.setCurrentLimit(dbm > 17 ? 140 : 100);
  if (st == 0) st = radio.transmit((uint8_t *)d, n);
  rxFlag = false;
  radio.startReceive();
  return st;
}

static lacfrx::Sender lacfTx;                            // our own packets as LACF when that is switched on (lacfrx.h)
// One of our own 3C FF 01 packets. A repeat goes through radioSend as it is.
static int radioSendAprs(const uint8_t *d, size_t n, int dbm) {
  static uint8_t out[256]; const size_t l = lacfTx.wrap(d, n, out, sizeof out, millis());
  const int st = l ? radioSend(out, l, dbm) : radioSend(d, n, dbm);
  if (st == 0) lacfTx.sent(millis());
  return st;
}
