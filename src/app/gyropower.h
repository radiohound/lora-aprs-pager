// MEASUREMENT BUILD ONLY (env:gyropower, -DGYRO_POWER): what does it cost to keep the gyro on while the pager sleeps? Runs once, 60 s after
// start-up, ONLY without USB power, for use with a power analyser on the battery connection. Nothing is transmitted during the test.
// Screen and SD card off, GPS power off, the radio receiving, the motion sensor's tilt and movement detectors on, processor at 40 MHz in
// light sleep: all the same throughout. Seven blocks of 3 minutes, gyro OFF, ON, OFF, ON, OFF, ON, OFF. "ON" is the way the gyro test build
// used it: the "game rotation vector" 25 times a second, its readings collected each time the processor wakes (about once a second), so
// what is measured is the chip AND the processor's extra work. A buzz marks every change. The backlight marks start and end (1 s on, 1 s
// off, three times). USB afterwards: Z prints what happened (readings received per block show that the gyro really ran).
// tools/analyze_gyropower.py reads the recording; keep its figures in step with the ones below.
#pragma once
#include <esp_sleep.h>

static const int GP_BLOCKS = 7;
static const uint32_t GP_BLOCK_S = 180;
static const float GP_RATE_HZ = 25;
static const uint8_t GP_SENSOR = 37;                       // game rotation vector

struct GpBlock { uint32_t ms, samples, packets, wakes; uint8_t on, switched; };
static GpBlock gpResult[GP_BLOCKS];
static volatile uint32_t gpSamples = 0;
static void gpOnReading(uint8_t, const uint8_t *, uint32_t, uint64_t *, void *) { gpSamples++; }

static void gpWait(uint32_t ms) { uint32_t t = millis(); while (millis() - t < ms) { delay(10); esp_task_wdt_reset(); } }
static void gpMarker() { for (int i = 0; i < 3; i++) { tft.setBrightness(255); gpWait(1000); tft.setBrightness(0); gpWait(1000); } }

static void gpPrint() {
  static GpBlock r[GP_BLOCKS]; Preferences p; p.begin("pgr-gyrop", true); bool have = p.getBytes("res", r, sizeof r) == sizeof r; p.end();
  if (!have) { Serial.println("gyro power test: no results saved"); return; }
  for (int i = 0; i < GP_BLOCKS; i++) Serial.printf("  block %d  gyro %-3s %s  %lu s  readings %lu (%.1f a second)  packets %lu  timer wakes %lu\n", i + 1, r[i].on ? "ON" : "off",
      r[i].switched ? "" : "(SWITCH FAILED)", (unsigned long)(r[i].ms / 1000), (unsigned long)r[i].samples, r[i].ms ? r[i].samples * 1000.0 / r[i].ms : 0.0, (unsigned long)r[i].packets, (unsigned long)r[i].wakes);
}

static void gpRun() {
  if (!motionOk) motionBegin();                                        // also when the motion wake setting is off: the same in every block
  if (motionOk) motionChip.onResultEvent(GP_SENSOR, gpOnReading);
  S.gpsPowerOff = true;                                                // not saved
  lastActivity = millis() - 3600000UL; screenState = 2; powerApply(); tft.setBrightness(0);       // screen off: panel asleep, SD card off
  if (!gpsSleeping) gpsBackup(false);                                   // GPS supply off, and nothing in this test wakes it
  gpsAd.still = 0;                                                      // so that the movement line is not a wake source: the same in every block
  cpuSet(40);
  rxFlag = false; rxApply();
  gpMarker();
  uint32_t t0 = millis(), readAt = 0;
  for (int i = 0; i < GP_BLOCKS; i++) {
    uint32_t until = t0 + (uint32_t)(i + 1) * GP_BLOCK_S * 1000UL;
    bool on = i % 2 == 1;
    bool ok = motionOk && motionChip.configure(GP_SENSOR, on ? GP_RATE_HZ : 0, 0);
    haptic.play(H_MESSAGE);                                             // marks the change; the first 20 s of a block are not counted
    uint32_t start = millis(), s0 = gpSamples, w0 = plogTimerWakes, packets = 0;
    while ((int32_t)(millis() - until) < 0) {
      esp_task_wdt_reset();
      lightSleepOnce();
      motionPoll();                                                     // as the app does on every pass
      if (millis() - readAt >= 100) { readAt = millis(); if (motionOk) motionChip.update(); }       // as the gyro build did
      if (rxFlag || digitalRead(PIN_LORA_IRQ)) { packets++; rxFlag = false; rxApply(); }            // a packet: listen again, or sleep would end at once for ever after
      haptic.idle();
    }
    gpResult[i] = {millis() - start, gpSamples - s0, packets, (uint32_t)(plogTimerWakes - w0), (uint8_t)on, (uint8_t)ok};
  }
  if (motionOk) motionChip.configure(GP_SENSOR, 0, 0);
  gpMarker();
  { Preferences p; p.begin("pgr-gyrop", false); p.putBytes("res", gpResult, sizeof gpResult); p.end(); }
  haptic.play(H_MESSAGE);
}
static void gyroPowerTick() {
  static bool done = false;
  if (done || millis() < 60000UL) return;
  static uint32_t next = 0; if (millis() < next) return; next = millis() + 2000;
  if (usbPresent() || !radioOk) return;
  done = true;
  gpRun();
  screenTouch(); say("Gyro power test finished. Stop the recording."); dirty = true;
}
