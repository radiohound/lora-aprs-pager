// Stage 1: the T-Deck has no clock chip the application uses (the time comes from the GPS), no fuel gauge, and no known way to see USB.
// So the battery shows as unknown, and the application behaves as if USB is connected: no light sleep, no power off.
#pragma once
#include <Arduino.h>
#include "pins.h"
static bool boardRtcRead(uint32_t &) { return false; }
static void boardRtcWrite(uint32_t) {}
static bool boardBatteryPercent(int &) { return false; }
static int boardBatteryMillivolts() { return 0; }       // 0 = no reading, so no low battery warnings from an unsure number
static bool boardBatteryMilliamps(int &) { return false; }
static void boardGaugeDump() { Serial.printf("battery pin: %d mV\n", (int)analogReadMilliVolts(PIN_BATTERY) * 2); }
static bool boardCharging(bool &) { return false; }
static bool usbPresent() { return true; }
static bool boardMayLightSleep() { return false; }
static int boardBatteryDisconnect() { return -1; }
static void boardBatteryReconnect(int) {}
