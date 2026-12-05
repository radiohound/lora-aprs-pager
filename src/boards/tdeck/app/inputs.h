// The T-Deck's keyboard as the application's keys (typed characters turned into pager key presses, ../typedkeys.h), and its trackball.
#pragma once
#include "pins.h"
#include "../inputs.h"
#include "../ballsteps.h"
#include "../typedkeys.h"
class Keys {
public:
  bool begin() { return _kb.ok() || _kb.begin(); }
  bool ok() const { return _kb.ok(); }
  bool queued() const { return _at < _n; }            // events of a typed character still to be handed out
  bool configured() { return true; }                  // the keyboard has its own controller: nothing to set up again
  uint8_t poll() {                                    // one event a call (bit 7 = pressed), 0 = none
    if (_at == _n) { _at = 0; _n = typedKeys(_kb.poll(), _q); }
    return _at < _n ? _q[_at++] : 0;
  }
private:
  TDeckKeys _kb; uint8_t _q[TYPED_MOST]; int _at = 0, _n = 0;
};
