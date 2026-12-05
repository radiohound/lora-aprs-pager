// The pager's battery, charger and real-time clock chips: BQ27220 fuel gauge, BQ25896 charger, PCF85063 clock (all on I2C).
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "../../clock.h"
#include "../../chargercfg.h"
#include "pins.h"

static int i2cRead(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(addr); Wire.write(reg); if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom(addr, n) != n) return -1;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return 0;
}

// ---- Real-time clock: seconds, minutes, hours, days, weekday, months, years (BCD); bit 7 of seconds = the clock stopped
static bool boardRtcRead(uint32_t &epoch) {              // false: no answer, the clock stopped, or the date makes no sense
  uint8_t r[7]; if (i2cRead(ADDR_PCF85063, 0x04, r, 7) != 0 || (r[0] & 0x80)) return false;
  int y = 2000 + clockFromBcd(r[6]), mo = clockFromBcd(r[5] & 0x1F), d = clockFromBcd(r[3] & 0x3F);
  if (y < 2024 || mo < 1 || mo > 12 || d < 1 || d > 31) return false;
  epoch = (uint32_t)(clockDays(y, mo, d) * 86400 + clockFromBcd(r[2] & 0x3F) * 3600 + clockFromBcd(r[1] & 0x7F) * 60 + clockFromBcd(r[0] & 0x7F));
  return true;
}
static void boardRtcWrite(uint32_t utc) {
  LocalTime t = clockBreak(utc);
  Wire.beginTransmission(ADDR_PCF85063); Wire.write(0x04);
  Wire.write(clockToBcd(t.sec)); Wire.write(clockToBcd(t.min)); Wire.write(clockToBcd(t.hour)); Wire.write(clockToBcd(t.day));
  Wire.write((uint8_t)t.wday); Wire.write(clockToBcd(t.month)); Wire.write(clockToBcd(t.year % 100)); Wire.endTransmission();
}

// ---- Fuel gauge
static bool gaugeRead16(uint8_t reg, int &v) { uint8_t b[2]; if (i2cRead(ADDR_BQ27220, reg, b, 2) != 0) return false; v = b[0] | (b[1] << 8); return true; }
static bool boardBatteryPercent(int &pct) { int v; if (!gaugeRead16(0x2C, v)) return false; pct = v > 100 ? 100 : v; return true; }
static int boardBatteryMillivolts() { int v; return gaugeRead16(0x08, v) ? v : 0; }                     // 0 = no answer
static bool boardBatteryMilliamps(int &ma) { int v; if (!gaugeRead16(0x0C, v)) return false; ma = (int16_t)v; return true; }   // negative = the battery is giving power
static void boardBatteryTempC10(int &tenths) { int v; if (gaugeRead16(0x06, v)) tenths = v - 2731; }   // the gauge reports tenths of a kelvin
static void boardGaugeDump() {                           // serial command B
  for (uint8_t reg : {0x04, 0x06, 0x0B, 0x0C}) { uint8_t v; if (i2cRead(ADDR_BQ25896, reg, &v, 1) == 0) Serial.printf("charger reg 0x%02X = 0x%02X\n", reg, v); }
  auto w = [](uint8_t r, const char *n, bool sgn) { int v; if (gaugeRead16(r, v)) Serial.printf("gauge %s = %d\n", n, sgn ? (int)(int16_t)v : v); else Serial.printf("gauge %s = no answer\n", n); };
  w(0x3C, "design capacity mAh", false); w(0x08, "voltage mV", false); w(0x2C, "charge %", false); w(0x0C, "current 0x0C mA", true); w(0x14, "avg current 0x14 mA", true); w(0x0A, "flags", false); w(0x12, "full capacity mAh", false); w(0x10, "remaining mAh", false); w(0x16, "time to empty min", false);
}

// ---- Charger
static int bqRead(uint8_t reg) {
  Wire.beginTransmission(ADDR_BQ25896); Wire.write(reg); if (Wire.endTransmission(false) != 0) return -1;
  Wire.requestFrom((uint8_t)ADDR_BQ25896, (uint8_t)1); return Wire.available() ? Wire.read() : -1;
}
static bool bqWrite(uint8_t reg, uint8_t v) { Wire.beginTransmission(ADDR_BQ25896); Wire.write(reg); Wire.write(v); return Wire.endTransmission() == 0; }
// Sets the charger as wanted (chargercfg.h) and puts it back if anything has changed it; writes = registers written now.
static bool boardChargerApply(int &writes) {
  return chargerApply([](uint8_t reg, uint8_t &v) { return i2cRead(ADDR_BQ25896, reg, &v, 1) == 0; }, [](uint8_t reg, uint8_t v) { return bqWrite(reg, v); }, &writes);
}
// 1 = pre-charge, 2 = fast charge, 3 = charge done (still on USB: the bolt stays, as on a phone). false: the charger did not answer.
static bool boardCharging(bool &charging) { uint8_t st; if (i2cRead(ADDR_BQ25896, 0x0B, &st, 1) != 0) return false; charging = ((st >> 3) & 3) >= 1; return true; }
static bool usbPresent() {                              // register 0B bits 7..5: 0 = no input, 1..6 = a USB or adapter input, 7 = on-the-go (we supply)
  int v = bqRead(0x0B); if (v < 0) return true;         // cannot tell: act as if USB is there and refuse
  int st = (v >> 5) & 7; return st >= 1 && st <= 6;
}
static bool boardMayLightSleep() { uint8_t st = 0; return i2cRead(ADDR_BQ25896, 0x0B, &st, 1) == 0 && (st >> 5) == 0; }   // not with the charger unreadable or power on VBUS
// The charger can disconnect the battery ("ship mode": register 09, bit 5, BATFET_DIS), which cuts all power. It does not work while USB is
// connected (the chip's own rule), and the pager comes back with the POWER button or by plugging in USB. Returns what boardBatteryReconnect needs.
static int boardBatteryDisconnect() { int v = bqRead(0x09); if (v >= 0) bqWrite(0x09, (uint8_t)(v | 0x20)); return v; }
static void boardBatteryReconnect(int saved) { if (saved >= 0) bqWrite(0x09, (uint8_t)(saved & ~0x20)); }
