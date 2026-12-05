// The battery charger (BQ25896) starts with its own defaults: a fast charge current of 2048 mA, far more than half the pager's 1500 mAh
// battery, and a 40 s watchdog that puts the defaults back unless the processor keeps answering it. LilyGO's pager code sets 704 mA. So the
// pager turns the watchdog off (REG07 bits 5:4) and sets the current (REG04 bits 6:0, 64 mA steps), and looks again now and then. The
// charge voltage is left at the chip's 4.208 V. Plain C++, tested in test/host/test_chargercfg.cpp.
#pragma once
#include <stdint.h>

static const int CHARGE_MA = 704;                                   // LilyGO's figure for this pager (a little under half the capacity)
static const uint8_t CHG_REG_CURRENT = 0x04, CHG_REG_TIMER = 0x07;
inline uint8_t chargerWantTimer(uint8_t reg07) { return (uint8_t)(reg07 & ~0x30); }                          // watchdog off, the rest kept
inline uint8_t chargerWantCurrent(uint8_t reg04) { return (uint8_t)((reg04 & 0x80) | (CHARGE_MA / 64)); }     // bit 7 kept
inline int chargerCurrentMa(uint8_t reg04) { return (reg04 & 0x7F) * 64; }
// `read(reg, value)` and `write(reg, value)` return true when the chip answered. The watchdog is dealt with first, so that it cannot put the
// current back. Nothing is written when a register cannot be read. Returns true when both are as wanted afterwards; *wrote counts writes.
template <class Read, class Write> inline bool chargerApply(Read read, Write write, int *wrote = nullptr) {
  uint8_t t, c;
  if (!read(CHG_REG_TIMER, t)) return false;
  if (t != chargerWantTimer(t)) { if (!write(CHG_REG_TIMER, chargerWantTimer(t))) return false; if (wrote) (*wrote)++; }
  if (!read(CHG_REG_CURRENT, c)) return false;
  if (c != chargerWantCurrent(c)) { if (!write(CHG_REG_CURRENT, chargerWantCurrent(c))) return false; if (wrote) (*wrote)++; }
  return read(CHG_REG_TIMER, t) && read(CHG_REG_CURRENT, c) && t == chargerWantTimer(t) && c == chargerWantCurrent(c);
}
