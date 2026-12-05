// See gaugefix.h. The steps are the maker's: unseal, full access, enter configuration update, write each value to its place in data memory
// (address and data in one transfer, then checksum and length in one transfer), read it back, leave and re-initialise, seal again. The
// data memory addresses are those used by SensorLib's GaugeBQ27220.
#include <Arduino.h>
#include <Wire.h>
#include "gaugefix.h"
#include "../gaugecap.h"

namespace {
const uint8_t ADDR = 0x55;
const uint16_t DM_FULL_CHARGE = 0x929D, DM_DESIGN = 0x929F;
bool put(const uint8_t *b, size_t n) { Wire.beginTransmission(ADDR); Wire.write(b, n); bool ok = Wire.endTransmission() == 0; delay(10); return ok; }
bool get(uint8_t reg, uint8_t *b, int n) {
  Wire.beginTransmission(ADDR); Wire.write(reg); if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)ADDR, n) != n) return false;
  for (int i = 0; i < n; i++) b[i] = Wire.read();
  return true;
}
int word16(uint8_t reg) { uint8_t b[2]; return get(reg, b, 2) ? (b[0] | (b[1] << 8)) : -1; }
bool control(uint16_t sub) { uint8_t b[3] = {0x00, (uint8_t)sub, (uint8_t)(sub >> 8)}; return put(b, 3); }
int status() { return word16(0x3A); }                        // OperationStatus: bits 2:1 security (1 full, 2 unsealed, 3 sealed), bit 10 config update
bool waitConfig(bool on) { for (int i = 0; i < 30; i++) { int s = status(); if (s >= 0 && ((s & 0x0400) != 0) == on) return true; delay(100); } return false; }
int dmRead(uint16_t addr) {                                   // two bytes of data memory, high byte first
  uint8_t a[3] = {0x3E, (uint8_t)addr, (uint8_t)(addr >> 8)}; if (!put(a, 3)) return -1;
  uint8_t d[2]; return get(0x40, d, 2) ? ((d[0] << 8) | d[1]) : -1;
}
bool dmWrite(uint16_t addr, uint16_t v) {
  uint8_t a[5] = {0x3E, (uint8_t)addr, (uint8_t)(addr >> 8), (uint8_t)(v >> 8), (uint8_t)v};
  if (!put(a, 5)) return false;
  uint8_t sum = (uint8_t)(0xFF - (uint8_t)(a[1] + a[2] + a[3] + a[4]));
  uint8_t c[3] = {0x60, sum, 6};
  return put(c, 3);
}
}
GaugeFix gaugeCapacityCheck() {
  GaugeFix r; r.designBefore = word16(0x3C); r.fullBefore = word16(0x12); r.designAfter = r.designBefore; r.fullAfter = r.fullBefore;
  if (!gaugeNeedsCapacity(r.designBefore)) return r;
  r.tried = true;
  size_t n = 0; auto note = [&](const char *what, int v) { if (n < sizeof r.steps) n += snprintf(r.steps + n, sizeof r.steps - n, "%s=%X ", what, v); };
  int s0 = status(); note("start", s0);
  bool sealed = s0 >= 0 && ((s0 >> 1) & 3) == 3;
  if (sealed) { control(0x0414); control(0x3672); note("unsealed", status()); }
  if (((status() >> 1) & 3) != 1) { control(0xFFFF); control(0xFFFF); note("full", status()); }
  control(0x0090);
  bool in = waitConfig(true); note(in ? "cfg" : "NOcfg", status());
  if (in) {
    note("oldD", dmRead(DM_DESIGN)); note("oldF", dmRead(DM_FULL_CHARGE));
    dmWrite(DM_DESIGN, BATTERY_MAH); note("newD", dmRead(DM_DESIGN));
    dmWrite(DM_FULL_CHARGE, BATTERY_MAH); note("newF", dmRead(DM_FULL_CHARGE));
    control(0x0091); note(waitConfig(false) ? "left" : "NOTleft", status());
  }
  if (sealed) { control(0x0030); note("sealed", status()); }
  for (int i = 0; i < 20 && word16(0x3C) != BATTERY_MAH; i++) delay(100);            // the gauge is re-initialising
  r.designAfter = word16(0x3C); r.fullAfter = word16(0x12); r.ok = r.designAfter == BATTERY_MAH;
  return r;
}
