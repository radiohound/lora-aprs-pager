// Turn beacons with the screen off (pager): the GPS sleeps between fixes, so the gyro watches for turns meanwhile. A turn of turn-beacon size that
// has settled wakes the GPS early and keeps it awake until the GPS course has confirmed it or not; the gyro alone never sends anything. Only while
// moving: parked, the gyro is off (about 1.5 mA, docs/low-power.md) and the motion sensor wakes the GPS as before. Rules in src/gyrohead.h.
// Included once, from app.cpp, after the GPS sleep state. In the log (PW): 'G' the gyro woke it (degrees turned), 'X' no beacon came of it
// (1 = no fix in time, 0 = the GPS course showed no turn).
#pragma once

static bool turnsWanted() {
#ifdef BOARD_TDECK
  return false;                                              // no motion sensor
#else
  return aGps && autoBeacon && S.smartBeacon && !demoMode && gpsEverFix && gpsAd.still < gpsAd.need;     // aGps: screen off and GPS sleep on
#endif
}
static void turnWakeTick() {                                 // every pass
  if (!turnsWanted() || !gyroOn) { gyroW.active = false; return; }
  const uint32_t now = millis();
  if (!gyroW.active) {
    if (!gyroWakeWanted(gyroW, gyroH, smartKmh, beacon.hasSent(), beacon.lastSentAgeMs(now), now)) return;
    gyroWakeStart(gyroW, gyroH, now);
    if (turnW.ref < 0 && gyroH.cal) turnW.ref = huWrap(gyroH.base + gyroH.offset);     // what the GPS course is to be compared with
    blogBeacon('G', (int)fabs(gyroW.turned));
    if (gpsSleeping) { gpsMisses = 0; gpsWake(); }
  } else {
    const bool fresh = !gpsSleeping && gps.fix.valid && gps.fix.epoch != gpsEpochAtOn;
    const GyroWakeStep s = gyroWakeStep(gyroW, fresh, turnW.pending, now);
    if (s != GW_HOLD) { blogBeacon('X', s == GW_TIMEOUT); gyroWakeEnd(gyroW, gyroH, now); }
  }
}
