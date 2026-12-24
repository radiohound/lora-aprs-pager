// What the T-Beam's menu choices mean in the shared settings (settings_core.h). Plain C++, tested in test/host.
#pragma once
#include <stdio.h>
#include "../settings_core.h"
#include "menu.h"

static const int RATE_SEC[4] = {60, 120, 300, 600};       // then "Smart"
static const int DISPLAY_SEC[4] = {0, 30, 60, 300};       // 0 = always on
// PROVISIONAL, what the radio chip would be given for Low/Medium/High. The 1W amplifier's real output must be measured
// or taken from LilyGo's figures before the first transmission.
static const int POWER_DBM[3] = {5, 12, 20};

inline void menuFromSettings(Menu &m, const PagerSettings &s) {
  int rate = 4;
  if (!s.smartBeacon) { rate = 3; for (int i = 0; i < 4; i++) if (s.movingSec <= RATE_SEC[i]) { rate = i; break; } }
  int disp = 0;
  if (s.offSec > 0) { disp = 3; for (int i = 1; i < 4; i++) if (s.offSec <= DISPLAY_SEC[i]) { disp = i; break; } }
  m.val[SET_BT] = 0;                                        // never saved: off at every power-on, as on the pager
  m.val[SET_RATE] = rate;
  m.val[SET_POWER] = s.txDbm <= 8 ? 0 : s.txDbm < 18 ? 1 : 2;
  m.val[SET_DISPLAY] = disp;
  m.val[SET_SAVING] = s.gpsSleep ? 1 : 0;
  m.autoBeacon = s.autoAtBoot;
}

// Copies what was changed on the menu into the settings, and writes each changed one with put(key, text).
// A value the menu cannot show (set by a phone, say 90 seconds) is left alone until that item is changed.
template <class Put> void settingsFromMenu(PagerSettings &s, const Menu &before, const Menu &m, Put put) {
  char b[12];
  auto num = [&](const char *k, int v) { snprintf(b, sizeof b, "%d", v); put(k, b); };
  if (m.val[SET_RATE] != before.val[SET_RATE]) {
    s.smartBeacon = m.val[SET_RATE] == 4; num("smart", s.smartBeacon);
    if (!s.smartBeacon) { s.movingSec = RATE_SEC[m.val[SET_RATE]]; num("moving", s.movingSec); }
  }
  if (m.val[SET_POWER] != before.val[SET_POWER]) { s.txDbm = POWER_DBM[m.val[SET_POWER]]; num("txdbm", s.txDbm); }
  if (m.val[SET_DISPLAY] != before.val[SET_DISPLAY]) { s.offSec = DISPLAY_SEC[m.val[SET_DISPLAY]]; num("off", s.offSec); }
  if (m.val[SET_SAVING] != before.val[SET_SAVING]) { s.gpsSleep = m.val[SET_SAVING] == 1; num("gpssl", s.gpsSleep); }
  if (m.autoBeacon != before.autoBeacon) { s.autoAtBoot = m.autoBeacon; num("auto", s.autoAtBoot); }
}

// Six-character Maidenhead locator. `out` needs 7 bytes.
inline void locator(char *out, double lat, double lon) {
  double x = lon + 180.0, y = lat + 90.0;
  if (x < 0) x = 0; if (x >= 360) x = 359.999999; if (y < 0) y = 0; if (y >= 180) y = 179.999999;
  out[0] = 'A' + (int)(x / 20); out[1] = 'A' + (int)(y / 10);
  out[2] = '0' + (int)(x / 2) % 10; out[3] = '0' + (int)y % 10;
  out[4] = 'a' + (int)(x * 12) % 24; out[5] = 'a' + (int)(y * 24) % 24; out[6] = 0;
}
