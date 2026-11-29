// Which GPS positions are believed. A receiver with a weak signal (indoors, reflections) can call a position valid that is kilometres off,
// above all just after it finds a fix again; on one afternoon two beacons went out 8 and 9 km wrong, each within seconds of the fix
// returning, and later the position of a pager on a desk drifted away smoothly, "3D, HDOP 1.3", 1000 m below sea level, with all but one
// satellite weaker than 20 dB-Hz. (HDOP only says how the satellites are spread, not how well they are heard.) Four checks:
//  * SIGNAL: satellites at 20 dB-Hz or more, now or within the last 5 s (our own transmissions deafen the GPS for a moment): at least 6.
//    In CONFIRMED DRIVING 4 will do. Driving is confirmed by 30 km/h or more for 10 s with a steady course and positions that really cover
//    that distance (a drifting receiver reports speed too: 23 km/h was seen on a desk), and ends below 15 km/h for 10 s, or with 10 s
//    without a usable position, or when the GPS is switched off. A report that fails counts as no fix.
// If the altitude stays impossible for 60 reports with 6 or more strong satellites, the receiver is taken to be stuck and wantsReset() asks
// for it to be restarted, at most every 5, then 10, 20 and 30 minutes until a position is usable again.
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
static const int FG_STRONG_SATS = 6;               // this many are wanted,
static const int FG_DRIVE_SATS = 4;                // or this many in confirmed driving,
static const double FG_DRIVE_KMH = 30;             // which is this speed or more,
static const uint32_t FG_DRIVE_MS = 10000;         // for this long,
static const double FG_DRIVE_TURN = 30;            // the course changing no more than this from report to report,
static const double FG_DRIVE_LEAST = 0.6, FG_DRIVE_MOST = 1.4;   // and the distance between the ends this share of speed x time
static const double FG_DRIVE_END_KMH = 15;         // it ends below this speed
static const uint32_t FG_DRIVE_END_MS = 10000;     // for this long, or this long without a usable position
static const int FG_STUCK_REPORTS = 60;            // impossible altitudes with strong signals before a receiver restart
static const uint32_t FG_RESET_MS = 300000, FG_RESET_MOST_MS = 1800000;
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
static const char FG_LOG_DRIVE = 'D';              // driving confirmed: the signal rule is eased
static const char FG_LOG_STRICT = 'N';             // back to the strict rule
static const char FG_LOG_RESET = 'Z';              // the receiver was restarted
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
  bool strongSeen = false; uint32_t strongAt = 0;      // the last time the signals were good enough for the strict rule
  bool someSeen = false; uint32_t someAt = 0;          // and for the eased one
  bool driving = false; uint32_t usedAt = 0;           // confirmed driving; the last report that passed the eased rule while in it
  bool cand = false, slowing = false; uint32_t candAt = 0, candPrevAt = 0, slowAt = 0;     // driving being confirmed, or ending
  double candLat = 0, candLon = 0, candM = 0, candCourse = 0, candKmh = 0;
  int stuck = 0, streak = 0; uint32_t resets = 0, resetAt = 0;      // towards a receiver restart; streak: restarts since a usable position
  char bad = 0; uint32_t badFrom = 0;                  // FG_LOG_WEAK or FG_LOG_ALT while a "valid" fix is not being used
  bool haveRefAlt = false; double refAlt = 0;
  int strongNow = -1; uint32_t good = 0, weakSkipped = 0, altSkipped = 0;   // counts of "valid" reports used and not used
  FgLog log[FG_LOG_N]; uint32_t logN = 0, jumps = 0;

  void note(char what, uint32_t utc, int sats, double hdop, double metres, uint32_t ms) {
    log[logN++ % FG_LOG_N] = {utc, what, (uint8_t)(sats < 0 ? 0 : sats > 255 ? 255 : sats), (uint16_t)(hdop <= 0 ? 0 : hdop > 999 ? 9990 : lround(hdop * 10)),
                              (uint16_t)(ms / 1000 > 65535 ? 65535 : ms / 1000), (int32_t)(metres < 0 ? -1 : lround(metres)), (int8_t)(strongNow > 99 ? 99 : strongNow)};
  }
  void endDriving(uint32_t utc, int sats, double hdop) { if (driving) { driving = false; note(FG_LOG_STRICT, utc, sats, hdop, -1, 0); } slowing = cand = false; }
  // Is this the start, the continuation or the end of driving? For reports that pass the eased signal rule.
  void drive(double lat, double lon, double kmh, double course, uint32_t now, uint32_t utc, int sats, double hdop) {
    if (driving) {
      usedAt = now;
      if (kmh >= FG_DRIVE_END_KMH) { slowing = false; return; }
      if (!slowing) { slowing = true; slowAt = now; }
      else if ((uint32_t)(now - slowAt) >= FG_DRIVE_END_MS) endDriving(utc, sats, hdop);
      return;
    }
    if (kmh < FG_DRIVE_KMH || course < 0 || course > 360) { cand = false; return; }
    double dt = (uint32_t)(now - candPrevAt) / 1000.0;
    if (!cand || (uint32_t)(now - candPrevAt) > FG_GAP_MS || huDiff(course, candCourse) > FG_DRIVE_TURN) { cand = true; candAt = now; candLat = lat; candLon = lon; candM = 0; }
    else candM += (kmh + candKmh) / 2 / 3.6 * dt;
    candPrevAt = now; candCourse = course; candKmh = kmh;
    if ((uint32_t)(now - candAt) < FG_DRIVE_MS) return;
    double moved = huMetres(candLat, candLon, lat, lon);
    cand = false;                                       // either way: confirmed, or start again
    if (moved >= FG_DRIVE_LEAST * candM && moved <= FG_DRIVE_MOST * candM) { driving = true; slowing = false; usedAt = now; note(FG_LOG_DRIVE, utc, sats, hdop, -1, FG_DRIVE_MS); }
  }
  bool wantsReset(uint32_t now) const {
    if (stuck < FG_STUCK_REPORTS) return false;
    if (!streak) return true;
    uint32_t wait = FG_RESET_MS << (streak - 1 > 3 ? 3 : streak - 1);
    return (uint32_t)(now - resetAt) >= (wait > FG_RESET_MOST_MS ? FG_RESET_MOST_MS : wait);
  }
  void resetDone(uint32_t now, uint32_t utc) { note(FG_LOG_RESET, utc, 0, 0, -1, 0); resets++; if (streak < 100) streak++; resetAt = now; stuck = 0; restarted();
    settling = true; settleStarted = false; accepted = false; }           // a receiver starting from nothing: its first positions wait before a beacon

  // One position report. True: believe this position. strong: satellites at FG_STRONG_CNO or more (-1 = not known: not checked).
  bool feed(bool valid, double lat, double lon, double kmh, uint32_t now, uint32_t utc, int sats, double hdop, int strong = -1,
            bool haveAlt = false, double alt = 0, double course = -1) {
    strongNow = strong;
    if (strong < 0 || strong >= FG_STRONG_SATS) { strongSeen = true; strongAt = now; }
    if (strong < 0 || strong >= FG_DRIVE_SATS) { someSeen = true; someAt = now; }
    if (driving && (uint32_t)(now - usedAt) > FG_DRIVE_END_MS) endDriving(utc, sats, hdop);
    if (!valid) cand = false;
    if (valid) {
      char why = 0;
      if (haveAlt && alt < FG_ALT_FLOOR_M) { why = FG_LOG_ALT; cand = false; if (strong >= FG_STRONG_SATS && stuck < 30000) stuck++; }
      else if (!someSeen || (uint32_t)(now - someAt) > FG_WEAK_GRACE_MS) { why = FG_LOG_WEAK; cand = false; }
      else {
        drive(lat, lon, kmh, course, now, utc, sats, hdop);
        if (!driving && (!strongSeen || (uint32_t)(now - strongAt) > FG_WEAK_GRACE_MS)) why = FG_LOG_WEAK;
      }
      if (why) {
        if (why == FG_LOG_ALT) altSkipped++; else weakSkipped++;
        if (bad != why) { if (!bad) badFrom = now; bad = why; note(why, utc, sats, hdop, -1, 0); }
        valid = false;
      } else { good++; stuck = streak = 0; if (bad) { note(FG_LOG_GOOD, utc, sats, hdop, -1, now - badFrom); bad = 0; } }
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
  void restarted() { if (settling) accepted = false; prev = lost = held = false; strongSeen = someSeen = driving = cand = slowing = false; bad = 0; if (ref) settling = false; }
};
