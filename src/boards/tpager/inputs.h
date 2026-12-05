// Knob (quadrature on GPIO 40/41, press on GPIO 7) and the TCA8418 keyboard (I2C 0x34), polled.
// Bring-up only: it reports raw knob steps and raw key codes so we can see what the hardware sends.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "pins.h"

class Knob {
public:
  int32_t pos = 0;          // +1 per detent step in one direction, -1 in the other (direction unverified)
  bool pressed = false;
  void begin() {
    pinMode(PIN_ROT_A, INPUT_PULLUP); pinMode(PIN_ROT_B, INPUT_PULLUP); pinMode(PIN_ROT_PRESS, INPUT_PULLUP);
    _last = state();
  }
  // returns -1, 0, +1 for this call
  int poll() {
    pressed = digitalRead(PIN_ROT_PRESS) == LOW;
    uint8_t s = state();
    if (s == _last) return 0;
    // Gray-code transition table: index = (last<<2)|now, value = step
    static const int8_t T[16] = {0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0};
    _acc += T[(_last << 2) | s];
    _last = s;
    if (_acc >= 4)  { _acc = 0; pos++; return 1; }    // one detent = 4 quarter steps
    if (_acc <= -4) { _acc = 0; pos--; return -1; }
    return 0;
  }
private:
  uint8_t _last = 0; int8_t _acc = 0;
  static uint8_t state() { return (digitalRead(PIN_ROT_A) << 1) | digitalRead(PIN_ROT_B); }
};

// TCA8418: 4 rows x 10 columns assumed (rows R0-R3, columns C0-C9). Event byte: bit7 = press, bits 0-6 = key number.
class Keys {
public:
  bool begin() {
    Wire.beginTransmission(ADDR_TCA8418);
    if (Wire.endTransmission() != 0) return false;
    wr(0x1D, 0x0F);   // KP_GPIO1: rows 0-3 are keypad rows
    wr(0x1E, 0xFF);   // KP_GPIO2: columns 0-7
    wr(0x1F, 0x03);   // KP_GPIO3: columns 8-9
    wr(0x01, 0x11);   // CFG: key event interrupt enable + overflow mode
    wr(0x02, 0xFF);   // clear interrupt flags
    return _ok = true;
  }
  bool ok() const { return _ok; }
  // Is the chip still set up the way begin() left it? A power glitch or a strong radio burst next to it can reset its registers, after
  // which it keeps answering on I2C but reports no keys.
  bool configured() {
    if (!_ok) return false;
    Wire.beginTransmission(ADDR_TCA8418); if (Wire.endTransmission() != 0) return false;
    return (rd(0x01) & 0x11) == 0x11 && rd(0x1D) == 0x0F && rd(0x1E) == 0xFF && rd(0x1F) == 0x03;
  }
  // Returns key event (bit7 = press, 0-6 = key number), or 0 when none waiting.
  uint8_t poll() {
    if (!_ok) return 0;
    uint8_t cnt = rd(0x03) & 0x0F;
    if (!cnt) return 0;
    uint8_t e = rd(0x04);
    wr(0x02, 0xFF);
    return enterOnce(e);
  }
  // The Enter key arrives as raw 98, as matrix key 20, or as both at once, depending on the keyboard: all three count as ONE Enter (98). The
  // second contact of one press (within 200 ms, down or up) is dropped.
  uint8_t enterOnce(uint8_t e) {
    uint8_t raw = e & 0x7F; if (raw != 20 && raw != 98) return e;
    bool down = (e & 0x80) != 0; uint32_t now = millis(); uint32_t &at = down ? _enterDownAt : _enterUpAt; uint8_t &by = down ? _enterDownBy : _enterUpBy;
    if (at && (uint32_t)(now - at) < 200 && by != raw) { at = 0; return 0; }          // the other contact of the same press
    at = now; by = raw; return (e & 0x80) | 98;
  }
private:
  bool _ok = false;
  uint32_t _enterDownAt = 0, _enterUpAt = 0; uint8_t _enterDownBy = 0, _enterUpBy = 0;
  static void wr(uint8_t r, uint8_t v) { Wire.beginTransmission(ADDR_TCA8418); Wire.write(r); Wire.write(v); Wire.endTransmission(); }
  static uint8_t rd(uint8_t r) {
    Wire.beginTransmission(ADDR_TCA8418); Wire.write(r); Wire.endTransmission(false);
    Wire.requestFrom((uint8_t)ADDR_TCA8418, (uint8_t)1);
    return Wire.available() ? Wire.read() : 0;
  }
};
