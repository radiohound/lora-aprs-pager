// The T-Deck has no vibration motor.
#pragma once
#include "xl9555.h"
#include "../../../buzzquiet.h"
#include "../../../hapticpower.h"
enum HapticKind : uint8_t { H_TICK, H_CLICK, H_MESSAGE, H_ACK, H_ERROR, H_KINDS };
class Haptic {
public:
  bool enabled = false;
  bool begin(XL9555 &) { return false; }
  bool ok() const { return false; }
  bool shaking(uint32_t) { return false; }
  void play(HapticKind, bool = false) {}
  void idle() {}
  void off() {}
};
