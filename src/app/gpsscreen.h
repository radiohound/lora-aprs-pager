// The GPS screen (G key, or "GPS satellites" in the menu): a sky map of the satellites, their signal strengths, and what the GPS knows:
// fix, position, altitude, speed. The satellite data comes from the GPS's own GSV and GSA sentences (src/gsv.h). Nothing is transmitted.
#pragma once
#include "../psbss.h"
#include <algorithm>

static GsvTable *satTableP; static PsClaim satTableClaim([] { satTableP = psNew<GsvTable>(); });
#define satTable (*satTableP)
static char satLine[120]; static int satLineN = 0;
static bool gpsScreen = false;
static uint32_t gpsLostAt = 0;                                           // since when there has been no fix (start-up counts)

static int gpsStrongSats() { return gsvStrongCount(satTable, FG_STRONG_CNO, millis()); }
static void satFeed(char c) {                                            // every character from the GPS
  if (c == '\r') return;
  if (c != '\n') { if (satLineN < (int)sizeof satLine - 1) satLine[satLineN++] = c; return; }
  satLine[satLineN] = 0; satLineN = 0;
  if (NmeaParser::checksumOk(satLine) && !gsvFeedLine(satTable, satLine, millis())) gsaFeedLine(satTable, satLine, millis());
}
static void gpsScreenOpen(bool on) { gpsScreen = on; dirty = true; }
static void gpsScreenTick() {                                            // redraw once a second while it is open
  static uint32_t at = 0; static bool had = false; uint32_t now = millis();
  if (had && !gps.fix.valid) gpsLostAt = now;
  had = gps.fix.valid;
  if (gpsScreen && now - at >= 1000) { at = now; dirty = true; }
}

// the colour of a satellite system, for the numbers under the bars and the legend (not the signal colours: red, yellow, green)
static uint16_t sysInk(char letter) { return letter == 'G' ? TFT_WHITE : letter == 'E' ? TFT_CYAN : letter == 'C' ? 0xF81F : letter == 'R' ? 0xFC60 : 0x8410; }
static uint16_t satColour(uint8_t cno) { return cno == 0 ? 0x8410 : cno < 25 ? TFT_RED : cno < 35 ? TFT_YELLOW : TFT_GREEN; }
static void drawGpsScreen(lgfx::LovyanGFX &D) {
  uint32_t now = millis(); GsvSummary sum = gsvSummary(satTable, now);
  D.fillRect(0, 0, SCREEN_W, SCREEN_H, TFT_BLACK); D.setTextSize(1);       // black throughout: the sky map's labels are shaded on it
  // ---- sky map: north up, the horizon on the rim, straight overhead in the middle ----
  const int cx = SCREEN_NARROW ? 72 : 109, cy = SCREEN_NARROW ? 78 : 111, R = SCREEN_NARROW ? 62 : 98;
  D.drawCircle(cx, cy, R, 0xC618); D.drawCircle(cx, cy, R * 2 / 3, 0x4208); D.drawCircle(cx, cy, R / 3, 0x4208);     // horizon, 30 and 60 degrees up
  D.drawFastHLine(cx - R, cy, 2 * R + 1, 0x4208); D.drawFastVLine(cx, cy - R, 2 * R + 1, 0x4208);
  D.setTextColor(TFT_WHITE, TFT_BLACK);
  D.setCursor(cx - 2, cy - R - 10); D.print("N"); D.setCursor(cx - 2, cy + R + 3); D.print("S"); D.setCursor(cx + R + 3, cy - 3); D.print("E"); D.setCursor(cx - R - 9, cy - 3); D.print("W");
  for (int pass = 0; pass < 2; pass++) for (int k = 0; k < GSV_MAX; k++) {               // not heard first, so heard ones lie on top
    const GsvSat &s = satTable.s[k]; int x, y;
    if (!gsvLive(s, now) || (s.cno ? 1 : 0) != pass || !gsvSkyXY(s, cx, cy, R, x, y)) continue;
    if (gsvInFix(s, now)) D.fillCircle(x, y, 4, satColour(s.cno)); else { D.fillCircle(x, y, 4, TFT_BLACK); D.drawCircle(x, y, 4, satColour(s.cno)); }
    char lab[6]; snprintf(lab, sizeof lab, "%c%02d", gsvLetter(s.sys), s.id);
    D.setTextColor(s.cno ? TFT_WHITE : 0x8410); D.setCursor(x > cx + R - 24 ? x - 23 : x + 6, y - 3); D.print(lab);
  }
#if SCREEN_NARROW
  {
    const int X = 150, W = SCREEN_W - X - 3; char t[48];
    uint16_t bar = NC_AMBER;
    if (gps.fix.valid) { bar = NC_GREEN; snprintf(t, sizeof t, "%s", gsvFixMode(satTable, now) == 3 ? "3D fix" : gsvFixMode(satTable, now) == 2 ? "2D fix" : "Fix"); }
    else if (fixGate.bad) snprintf(t, sizeof t, "Untrusted fix");
    else if (fixGate.held) snprintf(t, sizeof t, "Checking a jump");
    else { uint32_t s = (now - gpsLostAt) / 1000; snprintf(t, sizeof t, "Searching %lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60)); }
    D.fillRoundRect(X, 2, W, 23, 7, bar); ncMiddle(D, smooth15b(), X + W / 2, 5, TFT_WHITE, bar, t);
    snprintf(t, sizeof t, "%d in view \xC2\xB7 %d heard", sum.inView, sum.heard); ncText(D, smooth11(), X + 4, 29, TFT_WHITE, TFT_BLACK, t);
    if (!gps.fix.valid && fixGate.bad) { if (fixGate.bad == FG_LOG_ALT) snprintf(t, sizeof t, "Impossible altitude"); else snprintf(t, sizeof t, "Weak: %d strong, %d needed", fixGate.strongNow < 0 ? 0 : fixGate.strongNow, FG_STRONG_SATS); ncText(D, smooth11(), X + 4, 43, NC_NOTE, TFT_BLACK, t); }
    else if (gps.fix.valid) { int used = gsvUsedCount(satTable, now); int n = snprintf(t, sizeof t, "%d used", used ? used : gps.fix.sats); if (gps.fix.hdop > 0) { n += snprintf(t + n, sizeof t - n, " \xC2\xB7 HDOP %.1f", gps.fix.hdop); const int bare = n; snprintf(t + n, sizeof t - n, " %s", gsvDopWord(gps.fix.hdop)); if (ncWidth(D, smooth11(), t) > W - 6) t[bare] = 0; } ncText(D, smooth11(), X + 4, 43, TFT_WHITE, TFT_BLACK, t); }      // the word only if it fits
    if (gpsEverFix) {
      const uint16_t ink = gps.fix.valid ? (uint16_t)TFT_WHITE : NC_SOFT;                // without a fix the last known position, softer
      D.fillRoundRect(X, 58, W, 79, 8, NC_CARD);
      snprintf(t, sizeof t, "%.5f %c", fabs(gps.fix.lat), gps.fix.lat >= 0 ? 'N' : 'S'); ncText(D, smooth15b(), X + 7, 61, ink, NC_CARD, t);
      snprintf(t, sizeof t, "%.5f %c", fabs(gps.fix.lon), gps.fix.lon >= 0 ? 'E' : 'W'); ncText(D, smooth15b(), X + 7, 79, ink, NC_CARD, t);
      if (!gps.fix.valid) ncText(D, smooth10(), X + 7, 99, NC_DIM, NC_CARD, "last known position");
      else {
        if (gps.fix.haveAlt) { snprintf(t, sizeof t, "Altitude %.0f m \xC2\xB7 %.0f ft", gps.fix.altM, gps.fix.altM * 3.28084); ncText(D, smooth10(), X + 7, 99, ink, NC_CARD, t); }
        snprintf(t, sizeof t, "Speed %.0f km/h \xC2\xB7 %.0f mph", gps.fix.speedKmh, gps.fix.speedKmh * 0.621371); ncText(D, smooth10(), X + 7, 111, ink, NC_CARD, t);
        if (gps.fix.speedKmh >= HU_MIN_KMH && gps.fix.courseDeg >= 0) snprintf(t, sizeof t, "Course %.0f\xC2\xB0 %s", gps.fix.courseDeg, geoCompass(gps.fix.courseDeg)); else snprintf(t, sizeof t, "Course - (not moving)");
        ncText(D, smooth10(), X + 7, 123, ink, NC_CARD, t);
      }
    }
    ncRight(D, smooth10(), SCREEN_W - 4, 140, NC_DIM, TFT_BLACK, "G: close");
  }
#else
  // ---- fix, position, altitude, speed ----
  const int X = SCREEN_NARROW ? 146 : 228;
  D.setTextSize(2); D.setCursor(X, 2);
  if (gps.fix.valid) { D.setTextColor(TFT_GREEN, TFT_BLACK); D.print(gsvFixMode(satTable, now) == 3 ? "3D FIX" : gsvFixMode(satTable, now) == 2 ? "2D FIX" : "FIX"); }
  else if (fixGate.bad) { D.setTextColor(TFT_YELLOW, TFT_BLACK); D.print("UNTRUSTED FIX"); }       // the receiver says it has one; we do not use it
  else if (fixGate.held) { D.setTextColor(TFT_YELLOW, TFT_BLACK); D.print("CHECKING JUMP"); }
  else { uint32_t s = (now - gpsLostAt) / 1000; D.setTextColor(TFT_YELLOW, TFT_BLACK); D.printf("SEARCHING %lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60)); }
  D.setTextSize(1); D.setTextColor(0x8410, TFT_BLACK); D.setCursor(SCREEN_W - 6 * 8 - 3, SCREEN_NARROW ? 130 : 3); D.print("G: close");
  D.setTextColor(TFT_WHITE, TFT_BLACK); D.setCursor(X, 21); D.printf(SCREEN_NARROW ? "Sats: %d in view, %d heard" : "Satellites: %d in view, %d heard", sum.inView, sum.heard);
  D.setCursor(X, 31);
  if (!gps.fix.valid && fixGate.bad) { D.setTextColor(TFT_YELLOW, TFT_BLACK); if (fixGate.bad == FG_LOG_ALT) D.print("impossible altitude"); else D.printf(SCREEN_NARROW ? "weak: %d strong, %d needed" : "weak signals: %d strong, %d needed", fixGate.strongNow < 0 ? 0 : fixGate.strongNow, FG_STRONG_SATS); D.setTextColor(TFT_WHITE, TFT_BLACK); }
  if (gps.fix.valid) { int used = gsvUsedCount(satTable, now); D.printf("%d used", used ? used : gps.fix.sats); if (gps.fix.hdop > 0) D.printf(SCREEN_NARROW ? "  HDOP %.1f %s" : "   HDOP %.1f (%s)", gps.fix.hdop, gsvDopWord(gps.fix.hdop)); }
  if (gpsEverFix) {
    uint16_t ink = gps.fix.valid ? TFT_WHITE : 0x8410;                                  // without a fix the last known position, in grey
    D.setTextSize(2); D.setTextColor(ink, TFT_BLACK);
    D.setCursor(X, 43); D.printf("%.5f %c", fabs(gps.fix.lat), gps.fix.lat >= 0 ? 'N' : 'S');
    D.setCursor(X, 61); D.printf("%.5f %c", fabs(gps.fix.lon), gps.fix.lon >= 0 ? 'E' : 'W');
    D.setTextSize(1); D.setTextColor(ink, TFT_BLACK);
    D.setCursor(X, 81);
    if (!gps.fix.valid) D.print("last known position");
    else if (gps.fix.haveAlt) D.printf("Altitude  %.0f m   %.0f ft", gps.fix.altM, gps.fix.altM * 3.28084);
    if (gps.fix.valid) {
      D.setCursor(X, 91); D.printf("Speed     %.0f km/h   %.0f mph", gps.fix.speedKmh, gps.fix.speedKmh * 0.621371);
      D.setCursor(X, 101); if (gps.fix.speedKmh >= HU_MIN_KMH && gps.fix.courseDeg >= 0) D.printf("Course    %.0f deg  %s", gps.fix.courseDeg, geoCompass(gps.fix.courseDeg)); else D.print("Course    -  (not moving)");
    }
  }
#endif
  // ---- signal bars: up to 16 satellites heard, the strongest, shown in order of system and number. The scale is on the left of the bars
  // (text that runs past the right edge of the screen wraps round to the left), and 15 px a bar keeps the two-digit numbers apart ----
  #if SCREEN_NARROW
  const int SX = 40;
#else
  const int SX = X;
#endif
  const int BASE = SCREEN_NARROW ? 213 : 199, H = SCREEN_NARROW ? 48 : 74, W = 15, NB = 16, BX = SX + 14;     // SX: where the scale begins
  int idx[GSV_MAX], n = 0;
  for (int k = 0; k < GSV_MAX; k++) if (gsvLive(satTable.s[k], now) && satTable.s[k].cno) idx[n++] = k;
  std::sort(idx, idx + n, [](int a, int b) { return satTable.s[a].cno > satTable.s[b].cno; });
  if (n > NB) n = NB;
  std::sort(idx, idx + n, [](int a, int b) { const GsvSat &p = satTable.s[a], &q = satTable.s[b]; return p.sys != q.sys ? gsvLetter(p.sys) < gsvLetter(q.sys) : p.id < q.id; });
  D.setTextSize(1);
  for (int db = 20; db <= 40; db += 10) { int y = BASE - db * H / 55; for (int x = BX; x < BX + NB * W; x += 4) D.drawPixel(x, y, 0x8410); D.setTextColor(0x8410); D.setCursor(SX, y - 3); D.print(db); }
  D.drawFastHLine(BX, BASE + 1, NB * W, 0xC618);
  for (int i = 0; i < n; i++) {
    const GsvSat &s = satTable.s[idx[i]]; int x = BX + i * W, h = (s.cno > 55 ? 55 : s.cno) * H / 55;
    if (SCREEN_NARROW) { const int r = h > 6 ? 3 : 0; if (gsvInFix(s, now)) D.fillRoundRect(x + 1, BASE - h, W - 2, h, r, satColour(s.cno)); else D.drawRoundRect(x + 1, BASE - h, W - 2, h, r, satColour(s.cno)); }
    else if (gsvInFix(s, now)) D.fillRect(x + 1, BASE - h, W - 2, h, satColour(s.cno)); else D.drawRect(x + 1, BASE - h, W - 2, h, satColour(s.cno));
    D.setTextColor(sysInk(gsvLetter(s.sys))); D.setCursor(x + 1, BASE + 4); D.printf("%02d", s.id % 100);       // x + 1: the 16th number then ends exactly at the edge
  }
  { static const char *const LEG[4] = {"G GPS", "E Galileo", "C BeiDou", "R GLONASS"};           // J = QZSS (grey), rarely seen outside Asia
#if SCREEN_NARROW
    ncText(D, smooth10(), 4, 150, NC_DIM, TFT_BLACK, "signal, dB-Hz \xC2\xB7 filled = in use");
    int x = SX; for (int i = 0; i < 4; i++) x += ncText(D, smooth10(), x, SCREEN_H - 12, sysInk(LEG[i][0]), TFT_BLACK, LEG[i]) + 14; }
#else
    D.setTextColor(0x8410, TFT_BLACK); D.setCursor(SX, 113); D.print("signal, dB-Hz        filled = in use");
    int x = SX; for (int i = 0; i < 4; i++) { D.setTextColor(sysInk(LEG[i][0])); D.setCursor(x, SCREEN_H - 9); D.print(LEG[i]); x += 6 * (int)strlen(LEG[i]) + 12; } }
#endif
}
