// The T-Deck has no motion sensor: nothing is ever found.
#pragma once
#include <Arduino.h>
#include "pins.h"
#define PIN_MOTION_INT PIN_BALL_PRESS    // only read when a motion sensor was found
#define MOT_KINDS 5
static const uint8_t MOT_ID[MOT_KINDS] = {48, 55, 94, 77, 143};
static const char *const MOT_NAME[MOT_KINDS] = {"tilt", "significant", "steps", "motion detect", "any motion"};
#define MOT_SIG 1
struct NoMotionChip {
  template <class F> void onResultEvent(uint8_t, F) {}
  bool configure(uint8_t, float, uint32_t) { return false; }
  void update() {}
};
static NoMotionChip motionChip;
static bool motionOk = false;
static uint32_t motionCount[MOT_KINDS] = {0};
static bool motionAvail[MOT_KINDS] = {false};
static uint8_t motionNew = 0;
static bool motionRearmSig = false;
static bool motionBegin() { return false; }
static void motionPoll() {}
