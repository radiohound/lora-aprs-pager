#include "../../src/gpsduty.h"
#include <cstdio>
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { printf("FAIL: %s\n", what); fails++; } }
int main() {
  const int MV = 60, ST = 5; const uint32_t SHORT = 60000, LONG = 300000;
  GpsAdaptive a; double lat = 37.5, lon = -121.9;
  gpsAdaptiveReset(a, true, lat, lon);
  expect(gpsAdaptiveNext(a, true, lat, lon, MV, ST) == SHORT, "first still fix: still short (needs two)");
  expect(gpsAdaptiveNext(a, true, lat + 0.0001, lon, MV, ST) == LONG, "second fix about 11 m away: standing still, long interval");   // 0.0001 deg = 11 m
  expect(gpsAdaptiveNext(a, true, lat + 0.0001, lon, MV, ST) == LONG, "stays long while still");
  expect(gpsAdaptiveNext(a, true, lat + 0.01, lon, MV, ST) == SHORT, "a move of about 1.1 km brings the short interval back at once");
  expect(gpsAdaptiveNext(a, true, lat + 0.02, lon, MV, ST) == SHORT, "still moving: short");
  // no fix (indoors): counts as still
  gpsAdaptiveReset(a, false, 0, 0);
  expect(gpsAdaptiveNext(a, false, 0, 0, MV, ST) == SHORT, "one miss: short");
  expect(gpsAdaptiveNext(a, false, 0, 0, MV, ST) == LONG, "two misses in a row: long");
  expect(gpsAdaptiveNext(a, true, lat, lon, MV, ST) == SHORT, "a fix after misses has no previous position: treated as movement");
  // jitter: 30 m is still still, 60 m is a move
  gpsAdaptiveReset(a, true, lat, lon); gpsAdaptiveNext(a, true, lat + 0.0002, lon, MV, ST);   // 22 m
  expect(gpsAdaptiveNext(a, true, lat + 0.0004, lon, MV, ST) == LONG, "22 m steps are jitter, not movement");
  gpsAdaptiveReset(a, true, lat, lon);
  expect(gpsAdaptiveNext(a, true, lat + 0.0006, lon, MV, ST) == SHORT, "66 m is movement");
  // settings are used
  gpsAdaptiveReset(a, true, lat, lon); gpsAdaptiveNext(a, true, lat, lon, 30, 15);
  expect(gpsAdaptiveNext(a, true, lat, lon, 30, 15) == 15 * 60000UL, "still interval follows the setting");
  gpsAdaptiveReset(a, true, lat, lon);
  expect(gpsAdaptiveNext(a, true, lat + 0.01, lon, 30, 15) == 30000UL, "moving interval follows the setting");
  // motion sensor
  gpsAdaptiveReset(a, true, lat, lon); a.motionAware = false; a.motionWakeSeen = false;
  gpsAdaptiveNext(a, true, lat, lon, MV, ST); gpsAdaptiveNext(a, true, lat, lon, MV, ST);   // now in the long sleep
  expect(!gpsAdaptiveOnMotion(a, 1000), "without a motion sensor a movement does nothing");
  a.motionAware = true;
  expect(gpsAdaptiveOnMotion(a, 1000), "movement during the long sleep wakes the GPS now");
  expect(a.still == 0, "and the short interval applies again");
  expect(!gpsAdaptiveOnMotion(a, 2000), "movement while already in the short interval: nothing to wake");
  gpsAdaptiveNext(a, true, lat, lon, MV, ST); expect(gpsAdaptiveNext(a, true, lat, lon, MV, ST) == LONG, "two still wake-ups later: long again");
  expect(!gpsAdaptiveOnMotion(a, 30000), "a second movement wake within a minute is held back (vibration)");
  expect(a.still >= 2, "and the long sleep goes on");
  expect(gpsAdaptiveOnMotion(a, 61001 + 1000), "a minute later it wakes again");
  // the hold: a stop light must not start the long sleep (GPS_HOLD_S = 240 s)
  expect(gpsStillNeeded(60, 240) == 4 && gpsStillNeeded(30, 240) == 8 && gpsStillNeeded(120, 240) == 2 && gpsStillNeeded(300, 240) == 2, "fixes needed: 4 at 60 s, 8 at 30 s, never fewer than 2");
  expect(gpsStillNeeded(60, 0) == 2, "no hold: two, as before");
  { GpsAdaptive a; bool on = true; double lat = 37.0;                                    // T-Deck: on while moving, a check a minute
    for (int k = 0; k < 6; k++) { lat += 0.01; on = on && gpsStayOn(a, lat, -121.0, 60, 1, 240); }
    expect(on && a.still == 0, "stays on while moving");
    int held = 0; while (held < 10 && gpsStayOn(a, lat, -121.0, 60, 1, 240)) held++;
    expect(held == 3 && a.still == 3, "three checks in one place still held, the fourth sleeps it");
    gpsAdaptiveNext(a, true, lat, -121.0, 60, 1, 240); expect(a.still == 4 && !gpsStayOn(a, lat, -121.0, 60, 1, 240), "parked stays asleep between checks");
    expect(gpsStayOn(a, lat + 0.01, -121.0, 60, 1, 240) && a.still == 0, "driving off keeps it on at the first check"); }
  { GpsAdaptive h; gpsAdaptiveReset(h, true, lat, lon);
    bool shortUntil3 = true; for (int i = 0; i < 3; i++) if (gpsAdaptiveNext(h, true, lat, lon, MV, ST, GPS_HOLD_S) != SHORT) shortUntil3 = false;
    expect(shortUntil3, "stopped 3 minutes (3 still wake-ups at 60 s): still the short interval");
    expect(gpsAdaptiveNext(h, true, lat, lon, MV, ST, GPS_HOLD_S) == LONG, "the 4th still wake-up (4 minutes): the long sleep starts");
    gpsAdaptiveReset(h, true, lat, lon); gpsAdaptiveNext(h, true, lat, lon, MV, ST, GPS_HOLD_S); gpsAdaptiveNext(h, true, lat, lon, MV, ST, GPS_HOLD_S);
    expect(gpsAdaptiveNext(h, true, lat + 0.01, lon, MV, ST, GPS_HOLD_S) == SHORT && h.still == 0, "moving again after 2 minutes: the count starts over");
    gpsAdaptiveReset(h, true, lat, lon); bool s30 = true; for (int i = 0; i < 7; i++) if (gpsAdaptiveNext(h, true, lat, lon, 30, ST, GPS_HOLD_S) != 30000UL) s30 = false;
    expect(s30 && gpsAdaptiveNext(h, true, lat, lon, 30, ST, GPS_HOLD_S) == LONG, "30 s moving interval: 8 wake-ups cover the 4 minutes");
    // the motion sensor path uses the same threshold
    h.motionAware = true; h.motionWakeSeen = false; gpsAdaptiveReset(h, true, lat, lon); for (int i = 0; i < 4; i++) gpsAdaptiveNext(h, true, lat, lon, MV, ST, GPS_HOLD_S);
    expect(gpsAdaptiveOnMotion(h, 1000), "motion during the long sleep (after the hold) wakes the GPS");
    gpsAdaptiveReset(h, true, lat, lon); for (int i = 0; i < 3; i++) gpsAdaptiveNext(h, true, lat, lon, MV, ST, GPS_HOLD_S);
    expect(!gpsAdaptiveOnMotion(h, 100000), "motion during the hold: nothing to wake (already on the short interval)"); }
  // search limits and retry pauses
  expect(gpsAwakeLimit(false, 0) == 300000UL && gpsAwakeLimit(false, 9) == 300000UL, "no fix since start-up: 5 minute searches");
  expect(gpsAwakeLimit(true, 0) == 30000UL, "had a fix: 30 s");
  expect(gpsAwakeLimit(true, 1) == 90000UL, "after one miss: 90 s");
  expect(gpsAwakeLimit(true, 2) == 180000UL && gpsAwakeLimit(true, 8) == 180000UL, "after two or more: 3 minutes");
  expect(gpsMissSleep(false, 1, 5) == 60000UL && gpsMissSleep(false, 2, 5) == 60000UL, "two quick retries");
  expect(gpsMissSleep(false, 3, 5) == 300000UL && gpsMissSleep(false, 20, 5) == 300000UL, "never had a fix: then every 5 minutes");
  expect(gpsMissSleep(true, 4, 5) == 300000UL, "had a fix: 5 minutes");
  expect(gpsMissSleep(true, 5, 5) == 900000UL, "five misses: 15 minutes");
  expect(gpsMissSleep(true, 5, 30) == 1800000UL, "a longer still setting is respected");
  // waking again when the receiver stays silent
  expect(gpsRewakeStep(1000, 0, 0) == GPS_WAIT, "give it 1.5 s first");
  expect(gpsRewakeStep(1500, 0, 0) == GPS_SEND_AGAIN && gpsRewakeStep(1500, 0, 1) == GPS_SEND_AGAIN, "first two retries: send again");
  expect(gpsRewakeStep(1500, 0, 2) == GPS_REOPEN_AND_SEND, "third retry reopens the port");
  expect(gpsRewakeStep(60000, 500, 0) == GPS_WAIT, "data is arriving: leave it alone");
  expect(gpsRewakeStep(1500, 5, 0) == GPS_SEND_AGAIN, "a few noise characters are not an answer");
  expect(gpsRewakeStep(4999, 0, 5) == GPS_WAIT && gpsRewakeStep(5000, 0, 5) == GPS_REOPEN_AND_SEND, "after five quick retries: every 5 s");
  // GPS wander: with the sensor quiet, small "moves" are not believed
  { GpsAdaptive w; w.motionAware = true;
    gpsAdaptiveReset(w, true, lat, lon); gpsAdaptiveNext(w, true, lat, lon, MV, ST); expect(gpsAdaptiveNext(w, true, lat, lon, MV, ST) == LONG, "quiet and still: long");
    expect(gpsAdaptiveNext(w, true, lat + 0.00036, lon, MV, ST) == LONG, "40 m jump, sensor quiet: wander, stays long");
    expect(gpsAdaptiveNext(w, true, lat - 0.00008, lon, MV, ST) == LONG, "49 m back, sensor quiet: still long");
    expect(gpsAdaptiveNext(w, true, lat + 0.0018, lon, MV, ST) == SHORT, "about 200 m with a quiet sensor: believed (a smooth ride)");
    gpsAdaptiveNext(w, true, lat + 0.0018, lon, MV, ST); gpsAdaptiveNext(w, true, lat + 0.0018, lon, MV, ST);
    gpsAdaptiveOnMotion(w, 500000); expect(gpsAdaptiveNext(w, true, lat + 0.0023, lon, MV, ST) == SHORT, "56 m with the sensor reporting: movement");
    gpsAdaptiveNext(w, true, lat + 0.0023, lon, MV, ST); gpsAdaptiveNext(w, true, lat + 0.0023, lon, MV, ST);
    expect(gpsAdaptiveNext(w, true, lat + 0.0028, lon, MV, ST) == LONG, "the report counts for one check only"); }
  { GpsAdaptive w; gpsAdaptiveReset(w, true, lat, lon); gpsAdaptiveNext(w, true, lat, lon, MV, ST); gpsAdaptiveNext(w, true, lat, lon, MV, ST);
    expect(gpsAdaptiveNext(w, true, lat + 0.00054, lon, MV, ST) == SHORT, "without the sensor 60 m is movement, as before"); }
  if (!fails) printf("gpsduty: all ok\n");
  return fails ? 1 : 0;
}
