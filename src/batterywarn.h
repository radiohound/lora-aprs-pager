// When to warn that the battery is getting low, and when to switch the pager off before it runs out. Plain C++, tested in
// test/host/test_batterywarn.cpp.
// The fuel gauge's percentage cannot be fully trusted yet (it reports a capacity of 3000 mAh; the battery is sold as 1500), so the voltage is
// watched too: a warning comes from whichever gets there first, and the pager switches itself off on VOLTAGE ONLY.
#pragma once
#include <stdint.h>

// The voltages are first choices for a one-cell lithium battery under a light load. THEY HAVE NOT BEEN CHECKED on this battery.
static const int BATW_LOW_PCT = 20, BATW_VERY_PCT = 10;
static const int BATW_LOW_MV = 3600, BATW_VERY_MV = 3500, BATW_EMPTY_MV = 3300;
// A level counts only after this many readings in a row (one every 5 s): a transmission pulls the voltage down for a few seconds.
static const int BATW_IN_A_ROW = 4;

enum BatteryEvent : uint8_t { BATW_NONE, BATW_LOW, BATW_VERY_LOW, BATW_EMPTY };

struct BatteryWatch {
  uint8_t told = 0;                       // the highest warning given since the pager was last on external power: 0 none, 1 low, 2 very low
  int low = 0, very = 0, empty = 0;       // readings in a row at or below each level
  void reset() { told = 0; low = very = empty = 0; }
  // One reading. pct < 0 or mv outside a battery's range = that value was not read, and is not used. `external`: USB or a charger is there.
  // Returns what to announce now. BATW_EMPTY is returned each time the count is reached again, so a switch-off that failed is tried again.
  BatteryEvent feed(int pct, int mv, bool external) {
    if (external) { reset(); return BATW_NONE; }
    bool haveV = mv >= 2500 && mv <= 4600, haveP = pct >= 0 && pct <= 100;
    if (!haveV && !haveP) return BATW_NONE;                                 // nothing to go by: the counts stay as they were
    bool isEmpty = haveV && mv <= BATW_EMPTY_MV;
    bool isVery = isEmpty || (haveV && mv <= BATW_VERY_MV) || (haveP && pct <= BATW_VERY_PCT);
    bool isLow = isVery || (haveV && mv <= BATW_LOW_MV) || (haveP && pct <= BATW_LOW_PCT);
    low = isLow ? low + 1 : 0; very = isVery ? very + 1 : 0;
    if (haveV) empty = isEmpty ? empty + 1 : 0;
    if (empty >= BATW_IN_A_ROW) { empty = 0; told = 2; return BATW_EMPTY; }
    if (very >= BATW_IN_A_ROW && told < 2) { told = 2; return BATW_VERY_LOW; }
    if (low >= BATW_IN_A_ROW && told < 1) { told = 1; return BATW_LOW; }
    return BATW_NONE;
  }
};

// The countdown after the last warning. It ends one of two ways: external power arrives (stay on), or the time is up (switch off).
enum BatteryOffStep : uint8_t { BATOFF_IDLE, BATOFF_COUNTING, BATOFF_CANCELLED, BATOFF_NOW };
struct BatteryOff {
  static const uint32_t AFTER_MS = 30000;
  uint32_t at = 0;                        // when to switch off, in millis(); 0 = not counting
  void start(uint32_t now) { at = (now + AFTER_MS) | 1; }
  bool counting() const { return at != 0; }
  int secondsLeft(uint32_t now) const { int32_t ms = (int32_t)(at - now); return !at || ms <= 0 ? 0 : (ms + 999) / 1000; }
  // CANCELLED and NOW are each answered once, and the countdown is over.
  BatteryOffStep step(uint32_t now, bool external) {
    if (!at) return BATOFF_IDLE;
    if (external) { at = 0; return BATOFF_CANCELLED; }
    if ((int32_t)(now - at) >= 0) { at = 0; return BATOFF_NOW; }
    return BATOFF_COUNTING;
  }
};
