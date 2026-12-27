// Power saving for the GPS: while the screen is off and the unit is standing still, the receiver is switched off and woken every few
// minutes for a fix (the pager's rules, gpsduty.h). Moving, or with the screen on, it stays on. Included once, from main.cpp.
#pragma once
#include "../gpsduty.h"

static const uint32_t GPS_CHECK_MS = 60000;            // while on and the screen off: is it still in the same place?
static const uint32_t GPS_SEARCH_MS = 90000;           // a wake-up with no fix gives up after this
static GpsAdaptive gpsStill;
static bool gpsAsleep = false;
static uint32_t gpsSleptAt = 0, gpsSleepMs = 0, gpsCheckAt = 0, gpsWokeAt = 0, gpsSleeps = 0, gpsRefixMs = 0;
static bool gpsRefixing = false;

static void gpsSleep(uint32_t ms) {
  Serial1.end(); pinMode(PIN_GPS_RX, INPUT_PULLDOWN); pinMode(PIN_GPS_TX, OUTPUT); digitalWrite(PIN_GPS_TX, LOW);   // nothing feeds the unpowered module
  digitalWrite(PIN_GPS_EN, LOW);
  fixGate.restarted();                                                  // off on purpose: not a lost fix
  gpsAsleep = true; gpsSleptAt = millis(); gpsSleepMs = ms; gpsSleeps++;
  Serial.printf("gps: off for %lu s\n", (unsigned long)(ms / 1000));
}
static void gpsWakeUp() {
  digitalWrite(PIN_GPS_EN, HIGH);
  Serial1.begin(9600, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
  gpsAsleep = false; gpsWokeAt = millis(); gpsRefixing = true; sats = GsvTable();       // the module starts again: ask for its lists again
  Serial.println("gps: on");
}
// Every pass. allowed: Power saving on and the screen off.
static void gpsSaveTick(bool allowed) {
  const uint32_t now = millis();
  if (gpsRefixing && !gpsAsleep && everFix && (int32_t)(fixAt - gpsWokeAt) > 0) {
    gpsRefixing = false; gpsRefixMs = fixAt - gpsWokeAt; Serial.printf("gps: fix again %lu ms after switching on\n", (unsigned long)gpsRefixMs);
  }
  if (gpsAsleep) { if (!allowed || now - gpsSleptAt >= gpsSleepMs) { gpsWakeUp(); gpsCheckAt = millis(); } return; }
  if (!allowed) { gpsStill.still = 0; gpsCheckAt = now; return; }
  const bool fresh = everFix && now - fixAt < 5000;
  if (gpsRefixing && now - gpsWokeAt < GPS_SEARCH_MS) return;            // just woken: wait for the fix
  if (!gpsRefixing && now - gpsCheckAt < GPS_CHECK_MS && now - gpsWokeAt > 15000) return;
  if (!gpsRefixing && now - gpsWokeAt <= 15000) return;                 // give a fresh fix a moment to settle
  if (!everFix) return;                                                 // never had one: keep searching
  gpsCheckAt = now; gpsRefixing = false;
  const uint32_t next = gpsAdaptiveNext(gpsStill, fresh, lastLat, lastLon, S.gpsMoveSec, S.gpsStillMin, GPS_HOLD_S);
  if (gpsStill.still >= gpsStill.need) gpsSleep(next);     // parked: off between checks, even when they are only a minute apart
}
