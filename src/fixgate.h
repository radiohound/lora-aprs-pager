// Which GPS positions are believed. A receiver with a weak signal (indoors, reflections) can call a position valid that is kilometres off,
// above all just after it finds a fix again; on one afternoon two beacons went out 8 and 9 km wrong, each within seconds of the fix
// returning, and later the position of a pager on a desk drifted away smoothly, "3D, HDOP 1.3", 1000 m below sea level, with all but one
// satellite weaker than 20 dB-Hz. (HDOP only says how the satellites are spread, not how well they are heard.) Four checks:
//  * SIGNAL: at least 4 satellites at 20 dB-Hz or more, now or within the last 5 s (our own transmissions deafen the GPS for a moment).
//    A report that fails counts as no fix.
//  * ALTITUDE: below -500 m counts as no fix (the lowest ground is about -430 m); a change faster than flight is treated as a jump.
//  * a JUMP further than could have been travelled since the last trusted position is held back until the readings have agreed with each
//    other for 30 s. While held, the pager behaves as if it had no fix: the map shows the last position in grey, nothing is sent.
//  * after an unexpected LOSS of more than 10 s (and at start-up) no beacon goes out until the fix has been steady for 10 s. The map shows
//    it at once. Switching the GPS off on purpose is not a loss.
// A wrong position that is near enough, or stays put long enough, still gets through. Plain C++, tested in test/host/test_fixgate.cpp.
#pragma once
#include <math.h>
#include <stdint.h>
#include "headingup.h"                    // huMetres

static const double FG_JUMP_BASE_M = 500;          // always allowed
static const double FG_JUMP_MIN_KMH = 50;          // plus the way covered at this speed, or 1.5 x the speed at the last trusted position,
static const double FG_JUMP_FACTOR = 1.5;
static const uint32_t FG_JUMP_MOST_MS = 120000;    // over the time since then, but no more than this
static const uint32_t FG_CONFIRM_MS = 30000;       // a jump is believed after agreeing readings for this long
static const int FG_STRONG_CNO = 20;               // a satellite this strong (dB-Hz) counts,
static const int FG_STRONG_SATS = 4;               // this many are wanted,
static const uint32_t FG_WEAK_GRACE_MS = 5000;     // and a shorter lapse is let pass
static const double FG_ALT_FLOOR_M = -500;
static const double FG_ALT_BASE_M = 500, FG_ALT_MS = 100;   // an altitude change of more than this much, plus this per second, is a jump
static const uint32_t FG_LONG_LOSS_MS = 10000;     // a loss longer than this,
static const uint32_t FG_SETTLE_MS = 10000;        // wants this long a steady fix before a beacon
static const uint32_t FG_GAP_MS = 5000;            // readings further apart than this do not follow on (more than the longest transmission)
static const double FG_SAME_M = 50;                // readings agree: this far apart, plus what their speed explains
static const int FG_LOG_N = 96;
static const char FG_LOG_REGAIN = 'R';             // a fix again after a long loss (secs: how long it was lost)
static const char FG_LOG_STEADY = 'S';             // steady: beacons allowed again (secs: how long that took)
static const char FG_LOG_JUMP = 'J';               // a jump held back
static const char FG_LOG_ACCEPT = 'A';             // a jump believed after agreeing for 30 s
static const char FG_LOG_DROP = 'X';               // a held jump went away
static const char FG_LOG_WEAK = 'W';               // too few strong satellites: positions not used
static const char FG_LOG_ALT = 'H';                // an impossible altitude: positions not used
static const char FG_LOG_GOOD = 'G';               // usable again after W or H (secs: how long it was not)
// No positions: the time, satellites, HDOP x 10, the distance from the last trusted position (-1 = none) and a duration.
struct FgLog { uint32_t utc; char what; uint8_t sats; uint16_t hdop10, secs; int32_t metres; int8_t strong; };   // strong: -1 = unknown

struct FixGate {
  bool ref = false; double refLat = 0, refLon = 0, refKmh = 0; uint32_t refAt = 0;   // the last trusted position
  bool prev = false; double prevLat = 0, prevLon = 0, prevKmh = 0; uint32_t prevAt = 0;   // the reading before, if it was valid
  uint32_t runAt = 0;                       // the readings have agreed with each other since then
  bool lost = false; uint32_t lostAt = 0;   // an unexpected loss is going on
  bool settling = true; uint32_t settleFrom = 0; bool settleStarted = false;
  bool held = false; uint32_t heldRefMs = 0;          // a jump is being held back; heldRefMs: the time allowed for when it began
  bool accepted = false;
  bool strongSeen = false; uint32_t strongAt = 0;      // the last time the signals were good enough
  char bad = 0; uint32_t badFrom = 0;                  // FG_LOG_WEAK or FG_LOG_ALT while a "valid" fix is not being used
  bool haveRefAlt = false; double refAlt = 0;
  int strongNow = -1; uint32_t good = 0, weakSkipped = 0, altSkipped = 0;   // counts of "valid" reports used and not used
  FgLog log[FG_LOG_N]; uint32_t logN = 0, jumps = 0;

  void note(char what, uint32_t utc, int sats, double hdop, double metres, uint32_t ms) {
    log[logN++ % FG_LOG_N] = {utc, what, (uint8_t)(sats < 0 ? 0 : sats > 255 ? 255 : sats), (uint16_t)(hdop <= 0 ? 0 : hdop > 999 ? 9990 : lround(hdop * 10)),
                              (uint16_t)(ms / 1000 > 65535 ? 65535 : ms / 1000), (int32_t)(metres < 0 ? -1 : lround(metres)), (int8_t)(strongNow > 99 ? 99 : strongNow)};
  }
  // One position report. True: believe this position. strong: satellites at FG_STRONG_CNO or more (-1 = not known: not checked).
  bool feed(bool valid, double lat, double lon, double kmh, uint32_t now, uint32_t utc, int sats, double hdop, int strong = -1,
            bool haveAlt = false, double alt = 0) {
    strongNow = strong;
    if (strong < 0 || strong >= FG_STRONG_SATS) { strongSeen = true; strongAt = now; }
    if (valid) {
      char why = haveAlt && alt < FG_ALT_FLOOR_M ? FG_LOG_ALT : !strongSeen || (uint32_t)(now - strongAt) > FG_WEAK_GRACE_MS ? FG_LOG_WEAK : 0;
      if (why) {
        if (why == FG_LOG_ALT) altSkipped++; else weakSkipped++;
        if (bad != why) { if (!bad) badFrom = now; bad = why; note(why, utc, sats, hdop, -1, 0); }
        valid = false;
      } else { good++; if (bad) { note(FG_LOG_GOOD, utc, sats, hdop, -1, now - badFrom); bad = 0; } }
    }
    if (!valid) {
      if (prev) { lost = true; lostAt = now; }
      if (held) { held = false; note(FG_LOG_DROP, utc, sats, hdop, -1, 0); }
      prev = false; accepted = false; return false;
    }
    double apart = prev ? huMetres(prevLat, prevLon, lat, lon) : 0, dt = prev ? (uint32_t)(now - prevAt) / 1000.0 : 0;
    bool follows = prev && (uint32_t)(now - prevAt) <= FG_GAP_MS && apart <= FG_SAME_M + (kmh > prevKmh ? kmh : prevKmh) / 3.6 * dt * 1.5;
    if (!follows) runAt = now;
    double away = ref ? huMetres(refLat, refLon, lat, lon) : -1;
    if (lost) {
      lost = false;
      if ((uint32_t)(now - lostAt) > FG_LONG_LOSS_MS) {
        note(FG_LOG_REGAIN, utc, sats, hdop, away, now - lostAt);
        if (!settling) { settling = true; settleStarted = false; }
      }
    }
    if (settling && !settleStarted) { settleStarted = true; settleFrom = now; }
    prev = true; prevLat = lat; prevLon = lon; prevKmh = kmh; prevAt = now;
    if (ref) {
      uint32_t since = held ? heldRefMs : (uint32_t)(now - refAt);
      if (since > FG_JUMP_MOST_MS) since = FG_JUMP_MOST_MS;
      double v = refKmh * FG_JUMP_FACTOR; if (v < FG_JUMP_MIN_KMH) v = FG_JUMP_MIN_KMH;
      bool altJump = haveAlt && haveRefAlt && fabs(alt - refAlt) > FG_ALT_BASE_M + FG_ALT_MS * since / 1000.0;
      if (away > FG_JUMP_BASE_M + v / 3.6 * since / 1000.0 || altJump) {
        if (!held) { held = true; heldRefMs = since; runAt = now; jumps++; note(FG_LOG_JUMP, utc, sats, hdop, away, 0); }
        if ((uint32_t)(now - runAt) < FG_CONFIRM_MS) { accepted = false; return false; }
        held = false; settling = false; note(FG_LOG_ACCEPT, utc, sats, hdop, away, now - runAt);
      } else if (held) { held = false; runAt = now; note(FG_LOG_DROP, utc, sats, hdop, away, 0); }
    }
    if (settling && (uint32_t)(now - runAt) >= FG_SETTLE_MS) { settling = false; note(FG_LOG_STEADY, utc, sats, hdop, away, now - settleFrom); }
    if (!settling) { ref = true; refLat = lat; refLon = lon; refKmh = kmh; refAt = now; if (haveAlt) { haveRefAlt = true; refAlt = alt; } }
    accepted = true; return true;
  }
  bool beaconOk() const { return accepted && !settling; }
  // The GPS has just been switched off or put to sleep on purpose: what comes next is not "after a loss", and has no wait. Jumps are still
  // checked. A position that was trusted stays good for the beacons sent while the GPS sleeps; one that was not yet, does not.
  void restarted() { if (settling) accepted = false; prev = lost = held = false; strongSeen = false; bad = 0; if (ref) settling = false; }
};
