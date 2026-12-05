// T-Deck keyboard (its own controller on I2C: it sends typed characters, not key presses and releases) and trackball.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "pins.h"

class TDeckKeys {
public:
  bool begin() {                      // the keyboard controller needs a moment after power-on, so try for a while
    for (int i = 0; i < 20 && !_ok; i++) { Wire.beginTransmission(ADDR_KEYBOARD); _ok = Wire.endTransmission() == 0; if (!_ok) delay(50); }
    return _ok;
  }
  bool ok() const { return _ok; }
  uint8_t poll() {                    // the next typed character, or 0
    // asked even if it did not answer at the start: our low-power keyboard firmware does not answer while it sleeps
    if (Wire.requestFrom((uint8_t)ADDR_KEYBOARD, (uint8_t)1) != 1) return 0;
    _ok = true;
    return Wire.read();
  }
private:
  bool _ok = false;
};

// The trackball's lines, counted by interrupt so no pulse is lost while the screen is being drawn. Both edges are counted: how many edges
// one "step" of the ball gives is not known yet.
enum BallDir : uint8_t { BALL_UP, BALL_DOWN, BALL_LEFT, BALL_RIGHT, BALL_DIRS };
static volatile uint32_t ballEdges[BALL_DIRS] = {0};
static void IRAM_ATTR ballIsr(void *dir) { ballEdges[(intptr_t)dir]++; }
static void ballBegin() {
  static const uint8_t PIN[BALL_DIRS] = {PIN_BALL_UP, PIN_BALL_DOWN, PIN_BALL_LEFT, PIN_BALL_RIGHT};
  for (int d = 0; d < BALL_DIRS; d++) { pinMode(PIN[d], INPUT_PULLUP); attachInterruptArg(PIN[d], ballIsr, (void *)(intptr_t)d, CHANGE); }
  pinMode(PIN_BALL_PRESS, INPUT_PULLUP);
}
static void ballStop() { for (uint8_t pin : {PIN_BALL_UP, PIN_BALL_DOWN, PIN_BALL_LEFT, PIN_BALL_RIGHT}) detachInterrupt(pin); }   // ballBegin starts them again
static bool ballPressed() { return digitalRead(PIN_BALL_PRESS) == LOW; }
