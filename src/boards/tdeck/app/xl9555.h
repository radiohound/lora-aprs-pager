// The T-Deck has no I/O expander: its parts are powered by one pin (boardPowerOn).
#pragma once
#include <Arduino.h>
class XL9555 {
public:
  bool begin(uint8_t = 0) { return true; }
  void output(uint8_t, bool) {}
  void input(uint8_t) {}
  bool read(uint8_t) { return false; }
};
