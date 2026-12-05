// The T-Deck has no clock chip the application uses (the time comes from the GPS) and no fuel gauge: the battery figure is estimated from its
// voltage (../battery.h). usbPresent() still answers yes always, so there is no light sleep, no power off and no low battery warning or
// switch-off on an estimate that has not been checked.
#pragma once
#include <Arduino.h>
#include "pins.h"
#include "../../../app/gaugefix.h"
#include "../battery.h"
static bool boardRtcRead(uint32_t &) { return false; }
static void boardRtcWrite(uint32_t) {}
static TDeckBattery tdBat;
static int tdBatteryPin() { uint32_t s = 0; for (int i = 0; i < 16; i++) s += analogReadMilliVolts(PIN_BATTERY); return (int)(s / 16) * 2; }
// The application reads the percentage first, then the voltage and the charging state: the pin is sampled here.
static bool boardBatteryPercent(int &pct) { tdBat.feed(tdBatteryPin()); if (tdBat.pct < 0) return false; pct = tdBat.pct; return true; }
static int boardBatteryMillivolts() { return tdBat.mv; }
static bool boardBatteryMilliamps(int &) { return false; }
static void boardGaugeDump() { Serial.printf("battery pin: %d mV; estimate %d%% from %d mV%s\n", tdBatteryPin(), tdBat.pct, tdBat.mv, tdBat.usb ? ", on USB" : ""); }
static bool boardCharging(bool &charging) { charging = tdBat.usb; return true; }      // the bolt: USB is there (whether it charges is not known)
static bool usbPresent() { return true; }
static bool boardMayLightSleep() { return false; }
static int boardBatteryDisconnect() { return -1; }
static void boardBatteryReconnect(int) {}
static bool boardChargerApply(int &writes) { writes = 0; return false; }
static void boardBatteryTempC10(int &) {}
// The pager's fuel gauge shares its I2C address (0x55) with the T-Deck's keyboard, so the code that writes to the gauge (app/gaugefix.cpp) is
// not part of the T-Deck build at all.
GaugeFix gaugeCapacityCheck() { return GaugeFix(); }
