// T-Deck start-up power, SD card and battery voltage.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include "pins.h"

// Switch the board's parts on, set every chip-select idle and start the SPI bus. Call before the screen, keyboard and SD card.
static void boardPowerOn() {
  pinMode(PIN_POWERON, OUTPUT); digitalWrite(PIN_POWERON, HIGH);
  for (uint8_t p : {PIN_LORA_CS, PIN_SD_CS, PIN_DISP_CS}) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  delay(500);                         // the other firmware waits this long before using I2C
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
}
// Never formats the card.
static bool boardSdMount() { return SD.begin(PIN_SD_CS, SPI, 20000000, "/sd", 8) || SD.begin(PIN_SD_CS, SPI, 4000000, "/sd", 8); }
static int boardBatteryMillivolts() { uint32_t s = 0; for (int i = 0; i < 16; i++) s += analogReadMilliVolts(PIN_BATTERY); return (int)(s / 16) * 2; }
