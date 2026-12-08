// The T-Deck's wiring as the application uses it (the pager's version is boards/tpager/board.h).
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <Wire.h>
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

// Switched off and on again quickly, the T-Deck can start with an SD card that will not answer: a card keeps its state until its supply has
// really gone. Only then is the switched supply taken away and given back, with the lines into it low so that nothing is fed through them.
// Not at every start: the supply's switch turns on hard, and switching it on after it had drained browned the processor out once.
static const uint32_t POWER_OFF_FIRST_MS = 600;
static void boardPartsOn() {
  pinMode(PIN_POWERON, OUTPUT); digitalWrite(PIN_POWERON, HIGH);
  for (uint8_t p : {PIN_LORA_CS, PIN_SD_CS, PIN_DISP_CS}) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  delay(500);                                          // the keyboard needs this long before it answers
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
}
static bool boardPowerOn(XL9555 &) {
  boardPartsOn();
  bool card = SD.begin(PIN_SD_CS, SPI, 4000000, "/sd", 8); SD.end();       // a look at the card, before anything else uses the bus
  if (!card) {                                          // none fitted looks the same, and costs a second at the start
    SPI.end();
    digitalWrite(PIN_POWERON, LOW);
    for (uint8_t p : {PIN_LORA_CS, PIN_SD_CS, PIN_DISP_CS, PIN_SCK, PIN_MOSI, PIN_MISO}) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
    delay(POWER_OFF_FIRST_MS);
    pinMode(PIN_MISO, INPUT);
    boardPartsOn();
  }
  return true;
}
// The touch controller (Goodix GT911, on the keyboard's I2C bus, which the caller has started) scans on its own although the application does
// not use touch: it is put to sleep. It sleeps on command 5 in register 0x8040 with its interrupt line held low; to use touch later, that line
// is driven high for a few milliseconds to wake it. It answers at one of two addresses.
static uint8_t boardTouchAt = 0; static bool boardTouchSlept = false;      // where it answered (0: nowhere), and whether it took the command
static void boardTouchSleep() {
  for (int tries = 0; tries < 20 && !boardTouchAt; tries++) {         // it is not always ready right after the power is switched on (seen with Arduino-ESP32 3.x): ask again for up to 0.4 s
    for (uint8_t a : {0x5D, 0x14}) { Wire.beginTransmission(a); if (Wire.endTransmission() == 0) { boardTouchAt = a; break; } }
    if (!boardTouchAt) delay(20);
  }
  if (!boardTouchAt) return;
  pinMode(PIN_TOUCH_INT, OUTPUT); digitalWrite(PIN_TOUCH_INT, LOW);
  Wire.beginTransmission(boardTouchAt); Wire.write(0x80); Wire.write(0x40); Wire.write(0x05);
  boardTouchSlept = Wire.endTransmission() == 0;
}
static bool boardSdMount() { return SD.begin(PIN_SD_CS, SPI, 20000000, "/sd", 8) || SD.begin(PIN_SD_CS, SPI, 4000000, "/sd", 8); }
static void boardSdSelectIdle() { pinMode(PIN_SD_CS, OUTPUT); digitalWrite(PIN_SD_CS, HIGH); }
static void boardSdPowerOn(XL9555 &) {}
static void boardSdPowerOff(XL9555 &) {}
static void boardGpsPowerCut(XL9555 &) {}              // the GPS supply cannot be switched on its own
static void boardGpsPowerRestore(XL9555 &) {}
static void boardBacklightReattach() {}
