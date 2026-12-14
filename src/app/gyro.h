// The gyro, for the direction arrow: on only while the screen is on (the only time the arrow can be seen), off otherwise, so the pager uses
// no more with the screen off. Measured in a sleep test: about 1.5 mA (docs/low-power.md). Used by headingup.h after a stop.
#pragma once
#include "../gyroturn.h"
#include "../motionrec.h"
#include "../pstable.h"

static const uint8_t GYRO_ID = 37;                    // game rotation vector
static const float GYRO_HZ = 25;
static GyroTurn gyroT; static bool gyroOn = false, gyroMissing = false;
static const uint8_t LACC_ID = 31;                    // linear acceleration (gravity removed), for the motion record
static MotionStats motionStats; static MotionLog *motionLogP = nullptr;
#define motionLog (*motionLogP)               // the record is in PSRAM (pstable.h, psTablesInit): 11.5 KB less internal RAM
 static bool laccOn = false;
static void laccOnData(uint8_t, const uint8_t *d, uint32_t len, uint64_t *, void *) {
  if (len < 6 || !gyroOn) return;
  int16_t v[3]; for (int i = 0; i < 3; i++) v[i] = (int16_t)(d[2 * i] | (d[2 * i + 1] << 8));
  motionStats.sample(v[0], v[1], v[2]);
}
static void gyroOnData(uint8_t, const uint8_t *d, uint32_t len, uint64_t *, void *) {
  if (len < 8 || !gyroOn) return;
  int16_t v[4]; for (int i = 0; i < 4; i++) v[i] = (int16_t)(d[2 * i] | (d[2 * i + 1] << 8));
  gyroTurnSample(gyroT, v[0], v[1], v[2], v[3], millis());
}
// Every pass. want: the screen is on.
static void gyroTick(bool want) {
  if (millis() < 3000 || gyroMissing) return;
  if (want != gyroOn) {
    static bool hooked = false, tried = false;
    if (want && !motionOk) { if (!tried) { tried = true; motionBegin(); } if (!motionOk) { gyroMissing = true; return; } }   // also with the motion wake off
    if (want && !hooked) { hooked = true; motionChip.onResultEvent(GYRO_ID, gyroOnData); motionChip.onResultEvent(LACC_ID, laccOnData); }
    if (!motionChip.configure(GYRO_ID, want ? GYRO_HZ : 0, 0)) { if (want) gyroMissing = true; return; }
    laccOn = motionChip.configure(LACC_ID, want ? GYRO_HZ : 0, 0) && want;     // if it is not there, the record shows no readings
    gyroOn = want; if (!want) gyroTurnStopped(gyroT);
  }
  static uint32_t readAt = 0;
  if (gyroOn && millis() - readAt >= 100) { readAt = millis(); motionChip.update(); if (motionRearmSig) { motionRearmSig = false; motionChip.configure(MOT_ID[MOT_SIG], 1, 0); } }
}
