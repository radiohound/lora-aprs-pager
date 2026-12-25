// What the T-Beam's menu choices mean in the shared settings (settings_core.h). Plain C++, tested in test/host.
#pragma once
#include <stdio.h>
#include "../settings_core.h"
#include "menu.h"

static const int RATE_SEC[4] = {60, 120, 300, 600};       // then "Smart"
static const int DISPLAY_SEC[4] = {0, 30, 60, 300};       // 0 = always on
static const int BRIGHT_SET[3] = {255, 160, 10};          // High, Medium, Low, as the shared setting "bright" holds it
// Low, Medium, High: about 10, 22 and 30 dBm at the antenna (22: the most a board without an amplifier sends), given here as what the radio chip is set to (the module's
// amplifier adds the rest). From LilyGo's figures: -5 -> 10 dBm is measured; 9 -> 22 is read just beyond their 5 -> 18 and
// 17 -> 30 estimated from their 433.92 MHz maximum (22 -> 33.3 dBm). Not measured on this board.
static const int POWER_CHIP_DBM[3] = {-5, 9, 17};
static const int POWER_DEFAULT = 1;                       // Medium
// The pager's "txdbm" is a chip setting from 2 to 22, which cannot say "Low" here, so the T-Beam keeps its own level, "tbpwr".

inline void menuFromSettings(Menu &m, const PagerSettings &s, int power = POWER_DEFAULT, int bt = 0) {
  int rate = 4;
  if (!s.smartBeacon) { rate = 3; for (int i = 0; i < 4; i++) if (s.movingSec <= RATE_SEC[i]) { rate = i; break; } }
  int disp = 0;
  if (s.offSec > 0) { disp = 3; for (int i = 1; i < 4; i++) if (s.offSec <= DISPLAY_SEC[i]) { disp = i; break; } }
  m.sf = s.sf; const int bwi = loraBwIndex(s.bwKHz); m.bwi = bwi < 0 ? 2 : bwi; m.freq = (long)(s.freqMHz * 10000 + 0.5);
  m.val[SET_BT] = bt >= 0 && bt <= 2 ? bt : 0;               // saved: on again after a restart if it was left on
  m.val[SET_RATE] = rate;
  m.val[SET_POWER] = power >= 0 && power < 3 ? power : POWER_DEFAULT;
  m.val[SET_DISPLAY] = disp;
  m.val[SET_BRIGHT] = s.brightness <= 80 ? 2 : s.brightness <= 200 ? 1 : 0;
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
  if (m.sf != before.sf) { s.sf = m.sf; num("sf", s.sf); }
  if (m.bwi != before.bwi) { s.bwKHz = LORA_BW_LIST[m.bwi]; snprintf(b, sizeof b, "%g", (double)s.bwKHz); put("bw", b); }
  if (m.freq != before.freq) { s.freqMHz = m.freq / 10000.0; snprintf(b, sizeof b, "%.4f", s.freqMHz); put("freq", b); }
  if (m.val[SET_POWER] != before.val[SET_POWER]) num("tbpwr", m.val[SET_POWER]);
  if (m.val[SET_DISPLAY] != before.val[SET_DISPLAY]) { s.offSec = DISPLAY_SEC[m.val[SET_DISPLAY]]; num("off", s.offSec); }
  if (m.val[SET_BRIGHT] != before.val[SET_BRIGHT]) { s.brightness = BRIGHT_SET[m.val[SET_BRIGHT]]; num("bright", s.brightness); }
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
