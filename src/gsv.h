// How strong are the satellites the GPS hears? Reads the NMEA "satellites in view" sentences ($..GSV), which carry each satellite's number,
// elevation, direction and signal strength (C/N0, dB-Hz; empty = in view but not heard). They carry no position. Used by the signal test
// screen (src/app/gpsscreen.h). Plain C++, tested in test/host/test_gsv.cpp.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static const int GSV_MAX = 64;
static const uint32_t GSV_STALE_MS = 3500;               // a satellite not listed for this long is gone

struct GsvSat { char sys; uint8_t id; uint8_t cno; uint32_t at; bool used;     // sys: second letter of the talker (P GPS, L GLONASS, A Galileo, B BeiDou, Q QZSS)
               int16_t el, az;                                                // elevation 0..90 and direction 0..359 from north; -1 = not known yet
               uint32_t inFixAt; bool inFix; };                              // listed by the last $..GSA sentences as part of the position fix
struct GsvTable { GsvSat s[GSV_MAX] = {}; unsigned long sentences = 0; int fixMode = 0; uint32_t fixModeAt = 0; };    // fixMode from GSA: 2 = 2D, 3 = 3D

// One complete line without the line end, its checksum already checked. Returns true if it was a GSV sentence.
inline bool gsvFeedLine(GsvTable &t, const char *line, uint32_t now) {
  if (line[0] != '$' || strlen(line) < 12 || strncmp(line + 3, "GSV,", 4) != 0) return false;
  const char *f[24]; int n = 0; const char *p = line;
  while (n < 24) { f[n++] = p; p = strpbrk(p, ",*"); if (!p || *p == '*') break; p++; }
  t.sentences++;
  // fields: 0 talker, 1 messages, 2 this one, 3 satellites in view, then groups of 4 (number, elevation, azimuth, C/N0); a lone last field is the signal id
  for (int i = 4; i + 3 < n; i += 4) {
    int id = atoi(f[i]); if (id <= 0 || id > 255) continue;
    int cno = atoi(f[i + 3]); if (cno < 0 || cno > 99) cno = 0;            // empty field = 0 = not heard
    char sys = line[2]; int slot = -1, freeSlot = -1;
    for (int k = 0; k < GSV_MAX; k++) {
      bool live = t.s[k].used && (uint32_t)(now - t.s[k].at) <= GSV_STALE_MS;
      if (t.s[k].used && t.s[k].sys == sys && t.s[k].id == id) { slot = k; break; }
      if (!live && freeSlot < 0) freeSlot = k;
    }
    if (slot < 0) slot = freeSlot;
    if (slot < 0) continue;
    GsvSat &s = t.s[slot];
    bool newSat = !(s.used && s.sys == sys && s.id == id);
    if (newSat) { s.inFix = false; s.inFixAt = 0; }
    int el = *f[i + 1] >= '0' && *f[i + 1] <= '9' ? atoi(f[i + 1]) : -1, az = *f[i + 2] >= '0' && *f[i + 2] <= '9' ? atoi(f[i + 2]) : -1;
    s.el = (int16_t)(el > 90 ? -1 : el); s.az = (int16_t)(az > 359 ? -1 : az);
    bool sameTurn = s.used && s.sys == sys && s.id == id && (uint32_t)(now - s.at) < 500;   // a second signal of the same satellite: keep the stronger
    s.cno = (uint8_t)(sameTurn && s.cno > cno ? s.cno : cno);
    s.sys = sys; s.id = (uint8_t)id; s.at = now; s.used = true;
  }
  return true;
}

// A $..GSA sentence: the satellites used in the fix. Fields: mode, fix type, 12 satellite numbers, three precision figures, and (NMEA 4.11) the
// system: 1 GPS, 2 GLONASS, 3 Galileo, 4 BeiDou, 5 QZSS. Without it the talker says which system. Returns true if it was a GSA sentence.
inline bool gsaFeedLine(GsvTable &t, const char *line, uint32_t now) {
  if (line[0] != '$' || strlen(line) < 12 || strncmp(line + 3, "GSA,", 4) != 0) return false;
  const char *f[24]; int n = 0; const char *p = line;
  while (n < 24) { f[n++] = p; p = strpbrk(p, ",*"); if (!p || *p == '*') break; p++; }
  if (n < 15) return true;
  { int mode = atoi(f[2]); t.fixMode = mode == 2 || mode == 3 ? mode : 0; t.fixModeAt = now; }
  char sys = line[2];
  if (n >= 19) { static const char S[] = "?PLABQ"; int k = atoi(f[18]); if (k >= 1 && k <= 5) sys = S[k]; }
  for (int i = 3; i < 15; i++) {
    int id = atoi(f[i]); if (id <= 0) continue;
    for (int k = 0; k < GSV_MAX; k++) if (t.s[k].used && t.s[k].sys == sys && t.s[k].id == id) { t.s[k].inFix = true; t.s[k].inFixAt = now; }
  }
  return true;
}
inline bool gsvInFix(const GsvSat &s, uint32_t now) { return s.inFix && (uint32_t)(now - s.inFixAt) <= GSV_STALE_MS; }
inline bool gsvLive(const GsvSat &s, uint32_t now) { return s.used && (uint32_t)(now - s.at) <= GSV_STALE_MS; }

// Where a satellite goes on a round sky map: north at the top, the horizon on the rim (radius r), straight overhead in the middle.
inline bool gsvSkyXY(const GsvSat &s, int cx, int cy, int r, int &x, int &y) {
  if (s.el < 0 || s.az < 0) return false;
  double d = r * (90.0 - s.el) / 90.0, a = s.az * 3.14159265358979323846 / 180.0;
  x = cx + (int)lround(d * sin(a)); y = cy - (int)lround(d * cos(a));
  return true;
}

inline int gsvFixMode(const GsvTable &t, uint32_t now) { return t.fixMode && (uint32_t)(now - t.fixModeAt) <= GSV_STALE_MS ? t.fixMode : 0; }
// The letter shown for a satellite system: G GPS, R GLONASS, E Galileo, C BeiDou, J QZSS (the letters most receivers use).
inline char gsvLetter(char sys) { return sys == 'P' ? 'G' : sys == 'L' ? 'R' : sys == 'A' ? 'E' : sys == 'B' ? 'C' : sys == 'Q' ? 'J' : '?'; }
// HDOP says how well the satellites in use are spread across the sky (smaller is better). It is not a distance.
inline const char *gsvDopWord(double h) { return h <= 2.0 ? "very good" : h <= 5.0 ? "good" : h <= 10.0 ? "fair" : "poor"; }

// How many satellites are heard at `cno` dB-Hz or more; -1 = the receiver has sent no signal list yet, so nothing can be said.
inline int gsvStrongCount(const GsvTable &t, int cno, uint32_t now) {
  if (!t.sentences) return -1;
  int n = 0;
  for (int k = 0; k < GSV_MAX; k++) if (gsvLive(t.s[k], now) && t.s[k].cno >= cno) n++;
  return n;
}

// How many satellites are used in the fix, counted from the GSA lists. (The position sentence's own count stops at 12.)
inline int gsvUsedCount(const GsvTable &t, uint32_t now) {
  int n = 0;
  for (int k = 0; k < GSV_MAX; k++) if (gsvLive(t.s[k], now) && gsvInFix(t.s[k], now)) n++;
  return n;
}

struct GsvSummary { int inView = 0, heard = 0, strong = 0; double top4 = 0; int n = 0; GsvSat best[8] = {}; };   // strong: 30 dB-Hz or more
inline GsvSummary gsvSummary(const GsvTable &t, uint32_t now) {
  GsvSummary r;
  for (int k = 0; k < GSV_MAX; k++) {
    const GsvSat &s = t.s[k];
    if (!s.used || (uint32_t)(now - s.at) > GSV_STALE_MS) continue;
    r.inView++; if (s.cno) r.heard++; if (s.cno >= 30) r.strong++;
    if (!s.cno) continue;
    int i = r.n < 8 ? r.n++ : 7;
    if (i == 7 && r.n == 8 && r.best[7].cno >= s.cno && r.best[7].used) continue;
    while (i > 0 && r.best[i - 1].cno < s.cno) { r.best[i] = r.best[i - 1]; i--; }
    r.best[i] = s;
  }
  if (r.n) { int m = r.n < 4 ? r.n : 4; double sum = 0; for (int i = 0; i < m; i++) sum += r.best[i].cno; r.top4 = sum / 4.0; }   // fewer than 4 heard counts as zeros
  return r;
}
