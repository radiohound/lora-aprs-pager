// The T-Deck's wiring as the application uses it (the pager's version is boards/tpager/board.h).
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <RadioLib.h>
#include "pins.h"
#include "xl9555.h"

// The card is never switched off here; these are the pager's names for its shared-bus workaround, which the T-Deck does not use.
static bool sdUnpowered = false;
static const uint32_t SD_SETTLE_US = 0;
static uint32_t sdSettleUs = SD_SETTLE_US;
static bool sdParkLines = false;
static void busPark(bool) {}

// ---- Radio (the settings the CA2RXU firmware uses on this board)
static const float BOARD_TCXO_VOLTS = 1.6f;
static SX1262 *boardNewRadio() { return new SX1262(new Module(PIN_LORA_CS, PIN_LORA_IRQ, PIN_LORA_RST, PIN_LORA_BUSY)); }
static void boardRadioReset() { pinMode(PIN_LORA_RST, OUTPUT); digitalWrite(PIN_LORA_RST, LOW); delay(10); digitalWrite(PIN_LORA_RST, HIGH); delay(50); }
static void boardRadioAfterBegin(SX1262 &radio) { radio.setCurrentLimit(140.0); radio.setRxBoostedGainMode(true); }   // 140 mA: the default limit is too low for full transmit power

// First everything on the switched supply is held off, with the lines into it low so that nothing is fed through them: switched off and on again
// quickly, the T-Deck started with an SD card that would not open, and a card keeps its state until its supply has really gone.
static const uint32_t POWER_OFF_FIRST_MS = 600;
static bool boardPowerOn(XL9555 &) {
  pinMode(PIN_POWERON, OUTPUT); digitalWrite(PIN_POWERON, LOW);
  for (uint8_t p : {PIN_LORA_CS, PIN_SD_CS, PIN_DISP_CS, PIN_SCK, PIN_MOSI, PIN_MISO}) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  delay(POWER_OFF_FIRST_MS);
  pinMode(PIN_MISO, INPUT);
  digitalWrite(PIN_POWERON, HIGH);
  for (uint8_t p : {PIN_LORA_CS, PIN_SD_CS, PIN_DISP_CS}) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  delay(500);                                          // the keyboard needs this long before it answers
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
  return true;
}
static bool boardSdMount() { return SD.begin(PIN_SD_CS, SPI, 20000000, "/sd", 8) || SD.begin(PIN_SD_CS, SPI, 4000000, "/sd", 8); }
static void boardSdSelectIdle() { pinMode(PIN_SD_CS, OUTPUT); digitalWrite(PIN_SD_CS, HIGH); }
static void boardSdPowerOn(XL9555 &) {}
static void boardSdPowerOff(XL9555 &) {}
static void boardGpsPowerCut(XL9555 &) {}              // the GPS supply cannot be switched on its own
static void boardGpsPowerRestore(XL9555 &) {}
static void boardBacklightReattach() {}
