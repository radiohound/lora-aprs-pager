// The gyro, for the direction arrow while the screen is on (headingup.h, after a stop), and with the screen off only while turnwake.h wants it
// (moving, turn beacons on). Measured in a sleep test: about 1.5 mA (docs/low-power.md).
#pragma once
#include "../gyroturn.h"
#include "../gyrohead.h"
#include "../motionrec.h"
#include "../pstable.h"

static const uint8_t GYRO_ID = 37;                    // game rotation vector
static const float GYRO_HZ = 25;
static GyroTurn gyroT; static bool gyroOn = false, gyroMissing = false;
static GyroHead gyroH; static GyroWake gyroW;               // turns while the GPS sleeps (turnwake.h)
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
  gyroSample(gyroH, v[0], v[1], v[2], v[3], millis());
}
// Every pass. screen: the screen is on; turns: watch for turns with it off.
static void gyroTick(bool screen, bool turns) {
  if (millis() < 3000 || gyroMissing) return;
  const bool want = screen || turns;
  if (want != gyroOn) {
    static bool hooked = false, tried = false;
    if (want && !motionOk) { if (!tried) { tried = true; motionBegin(); } if (!motionOk) { gyroMissing = true; return; } }   // also with the motion wake off
    if (want && !hooked) { hooked = true; motionChip.onResultEvent(GYRO_ID, gyroOnData); motionChip.onResultEvent(LACC_ID, laccOnData); }
    if (!motionChip.configure(GYRO_ID, want ? GYRO_HZ : 0, 0)) { if (want) gyroMissing = true; return; }
    gyroOn = want; if (!want) gyroTurnStopped(gyroT); else { gyroH = GyroHead(); gyroW = GyroWake(); }       // a new run: nothing to compare with yet
  }
  if (screen != laccOn && (screen ? gyroOn : true)) laccOn = motionChip.configure(LACC_ID, screen ? GYRO_HZ : 0, 0) && screen;   // for the motion record: screen on only
  static uint32_t readAt = 0;
  if (gyroOn && millis() - readAt >= 100) { readAt = millis(); motionChip.update(); if (motionRearmSig) { motionRearmSig = false; motionChip.configure(MOT_ID[MOT_SIG], 1, 0); } }
}
