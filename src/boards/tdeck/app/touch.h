// The T-Deck's touch controller (Goodix GT911, on the keyboard's I2C bus). The application leaves it asleep (board.h: boardTouchSleep) and wakes it
// only where touch is used. Its points are given in its own units (portrait, 240 x 320); touchmath.h turns them into screen pixels.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "pins.h"
#include "touchmath.h"
#include "touchgesture.h"

static uint8_t gtAddr = 0;
static bool gtRead(uint16_t reg, uint8_t *b, size_t n) {
  Wire.beginTransmission(gtAddr); Wire.write((uint8_t)(reg >> 8)); Wire.write((uint8_t)reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((int)gtAddr, (int)n) != (int)n) return false;
  for (size_t i = 0; i < n; i++) b[i] = Wire.read();
  return true;
}
static bool gtWrite(uint16_t reg, uint8_t v) { Wire.beginTransmission(gtAddr); Wire.write((uint8_t)(reg >> 8)); Wire.write((uint8_t)reg); Wire.write(v); return Wire.endTransmission() == 0; }
// Wake it (the application's sleep leaves its interrupt line held low: a few ms high wakes it) and find where it answers. False: it did not.
static bool touchWake() {
  pinMode(PIN_TOUCH_INT, OUTPUT); digitalWrite(PIN_TOUCH_INT, HIGH); delay(8); pinMode(PIN_TOUCH_INT, INPUT); delay(80);
  for (uint8_t a : {0x5D, 0x14}) { Wire.beginTransmission(a); if (Wire.endTransmission() == 0) { gtAddr = a; return true; } }
  return false;
}
// Call often while it is awake. 0: nobody is touching. 1: a finger is down (raw is where). 2: a touch has just ended (raw is the mean of where it was).
// The first point of a touch starts at register 0x814F: track number, x (2 bytes), y (2 bytes), size.
static int touchPoll(TmPt &raw) {
  static bool in = false; static uint32_t lastReport = 0; static float sx = 0, sy = 0; static int n = 0;
  uint8_t st = 0;
  if (gtRead(0x814E, &st, 1) && (st & 0x80)) {
    int cnt = st & 0x0F; uint8_t b[8] = {0};
    if (cnt > 0 && cnt <= 5 && gtRead(0x814F, b, 8)) {
      float x = b[1] | (b[2] << 8), y = b[3] | (b[4] << 8);
      if (!in) { in = true; sx = sy = 0; n = 0; }
      sx += x; sy += y; n++; lastReport = millis(); gtWrite(0x814E, 0); raw = {x, y}; return 1;
    }
    gtWrite(0x814E, 0);
    if (in) { in = false; raw = {sx / n, sy / n}; return 2; }
    return 0;
  }
  if (in && millis() - lastReport > 90) { in = false; raw = {sx / n, sy / n}; return 2; }
  return in ? 1 : 0;
}
// For the gestures (touchgesture.h): what the controller reports now. -1: nothing new. 0: nobody is touching. 1 or 2: that many fingers (2 = two or more);
// a and b are where the first two are, in the controller's units. Each point is 8 bytes (track number, x, y, size) from register 0x814F.
static int touchReport(TgPt &a, TgPt &b) {
  uint8_t st = 0;
  if (!gtRead(0x814E, &st, 1) || !(st & 0x80)) return -1;
  int cnt = st & 0x0F; uint8_t p[16] = {0};
  bool ok = cnt >= 1 && cnt <= 5 && gtRead(0x814F, p, cnt >= 2 ? 16 : 8);
  gtWrite(0x814E, 0);
  if (!ok) return cnt == 0 ? 0 : -1;
  a = {(float)(p[1] | (p[2] << 8)), (float)(p[3] | (p[4] << 8))};
  if (cnt >= 2) { b = {(float)(p[9] | (p[10] << 8)), (float)(p[11] | (p[12] << 8))}; return 2; }
  return 1;
}
