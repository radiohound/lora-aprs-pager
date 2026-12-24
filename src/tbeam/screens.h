// Draws one screen into any Adafruit_GFX surface. Position, time, satellites and call sign are real; stations and messages are
// made up until there is a radio (their headers say DEMO).
#pragma once
#include <Adafruit_GFX.h>
#include <Fonts/TomThumb.h>
#include <string.h>
#include <stdio.h>
#include "menu.h"
#include "config.h"
#include "../geo.h"

// What the screens show that is not part of the menu.
struct View {
  const char *call = "N0CALL";
  bool fix = false, everFix = false, haveAlt = false;
  double lat = 0, lon = 0, altM = 0, kmh = 0, courseDeg = -1;
  uint32_t fixAgeS = 0;
  char clock[6] = "";                      // local time "14:32", empty until the GPS has given it
  int used = 0, inView = 0;                // satellites in the fix, and listed by the receiver
  int bars = 0;                            // the 14 strongest satellites, grouped by constellation, by number within a group
  char sys[14] = {}; uint8_t id[14] = {}, cno[14] = {}; bool inFix[14] = {};
};

static const char *const REPLIES[REPLY_N] = {"OK", "On my way", "73"};
static const char *const MSG_FROM[MSG_N] = {"N0CALL-9", "N0CALL-1"};
static const char *const MSG_AGE[MSG_N] = {"2m", "1h"};
static const char *const MSG_TEXT[MSG_N] = {"Where are you?", "Net at 7 tonight"};

static void putAt(Adafruit_GFX &g, int x, int y, const char *s, int size = 1, uint16_t col = 1) {
  g.setTextSize(size); g.setTextColor(col); g.setCursor(x, y); g.print(s);
}
static void header(Adafruit_GFX &g, const char *title, const char *right = "") {
  g.fillRect(0, 0, 128, 12, 1);
  putAt(g, 2, 2, title, 1, 0);
  putAt(g, 127 - 6 * (int)strlen(right), 2, right, 1, 0);
}
static void rows(Adafruit_GFX &g, const char *a, const char *b = "", const char *c = "", const char *d = "") {
  const char *r[4] = {a, b, c, d};
  for (int i = 0; i < 4; i++) putAt(g, 2, 16 + i * 12, r[i]);
}
// One large item, its position in the header and as dots. "\n" splits it into two lines.
static void card(Adafruit_GFX &g, const char *title, const char *text, int i, int n) {
  char pos[8]; snprintf(pos, sizeof pos, "%d/%d", i + 1, n); header(g, title, pos);
  const char *nl = strchr(text, '\n');
  char a[24] = {0}; strncpy(a, text, nl ? (size_t)(nl - text) : sizeof a - 1);
  auto centre = [&](const char *s, int y) { int sz = strlen(s) * 12 <= 128 ? 2 : 1; putAt(g, (128 - 6 * sz * (int)strlen(s)) / 2, y, s, sz); };
  if (nl) { centre(a, 18); centre(nl + 1, 37); } else centre(a, 27);
  for (int k = 0, x = 2; k < n; k++) { if (k == i) g.fillRect(x + k * 7, 58, 4, 4, 1); else g.drawRect(x + k * 7, 58, 4, 4, 1); }
  putAt(g, 73, 56, "HOLD back");
}
static const char *valueText(int set, int v) {
  static const char *const RATE[] = {"1 min", "2 min", "5 min", "10 min", "Smart"}, *const PWR[] = {"Low", "Medium", "High"},
                    *const DISP[] = {"Always on", "30 sec", "1 min", "5 min"}, *const SAVE[] = {"Off", "On"};
  return set == SET_RATE ? RATE[v] : set == SET_POWER ? PWR[v] : set == SET_DISPLAY ? DISP[v] : SAVE[v];
}

// One bar per satellite: height = signal strength, solid = used in the fix. Dotted lines at 30 and 40 dB-Hz.
// Numbers alternate between two rows so that neighbours cannot run together; one letter under each constellation.
static void satBars(Adafruit_GFX &g, const View &v) {
  const int base = 42, tall = 30, full = 50;                  // baseline, height in pixels of a 50 dB-Hz bar
  for (int db = 30; db <= 40; db += 10) for (int x = 0; x < 128; x += 4) g.drawPixel(x, base - db * tall / full, 1);
  int x = 1, start = 1, inGroup = 0;
  for (int k = 0; k < v.bars; k++) {
    int h = v.cno[k] * tall / full; if (h > tall) h = tall; if (h < 2) h = 2;
    g.fillRect(x, base - h + 1, 7, h, 0);
    if (v.inFix[k]) g.fillRect(x, base - h + 1, 7, h, 1); else g.drawRect(x, base - h + 1, 7, h, 1);
    char n[4]; snprintf(n, sizeof n, "%u", (unsigned)v.id[k]);
    g.setFont(&TomThumb); g.setTextSize(1); g.setTextColor(1);
    g.setCursor(x + (v.id[k] < 10 ? 2 : 0), inGroup % 2 ? 55 : 49); g.print(n);
    g.setFont();
    x += 8; inGroup++;
    if (k + 1 == v.bars || v.sys[k + 1] != v.sys[k]) {        // the group ends here
      g.drawFastHLine(start, 56, x - 1 - start, 1);
      const char l[2] = {v.sys[k], 0};
      putAt(g, start + (x - 1 - start - 5) / 2, 57, l);
      x += 3; start = x; inGroup = 0;
    }
  }
}

static void drawScreen(Adafruit_GFX &g, const Menu &m, const View &v) {
  g.fillScreen(0); g.setTextWrap(false);
  char buf[32], buf2[32];
  switch (m.sc) {
    case SC_HOME:
      header(g, v.call, v.clock[0] ? v.clock : "NO FIX");
      if (v.fix) {
        char loc[7]; locator(loc, v.lat, v.lon); snprintf(buf, sizeof buf, "%s  %d sat", loc, v.used);
        int n = snprintf(buf2, sizeof buf2, "%.0f km/h", v.kmh);
        if (v.kmh >= 3 && v.courseDeg >= 0) n += snprintf(buf2 + n, sizeof buf2 - n, "  %s", geoCompass(v.courseDeg));
        if (v.haveAlt) snprintf(buf2 + n, sizeof buf2 - n, "  %.0f m", v.altM);
      } else {
        snprintf(buf, sizeof buf, "%s", v.everFix ? "Fix lost" : "Searching for GPS");
        snprintf(buf2, sizeof buf2, "%d satellites seen", v.inView);
      }
      rows(g, buf, buf2, m.autoBeacon ? "Auto ON, no radio" : "Auto OFF, no radio", m.val[SET_BT] ? "BT on" : "BT off");
      break;
    case SC_MENU: { static const char *const T[TOP_N] = {"BEACON", "MESSAGES", "STATIONS", "GPS", "SETTINGS"}; card(g, "MENU", T[m.top], m.top, TOP_N); break; }
    case SC_BEACON: card(g, "BEACON", m.beacon == 0 ? "SEND NOW" : m.autoBeacon ? "AUTO: ON" : "AUTO: OFF", m.beacon, BEACON_N); break;
    case SC_MSGS:
      snprintf(buf, sizeof buf, "DEMO %d/%d", m.msg + 1, MSG_N); header(g, "MESSAGES", buf);
      for (int i = 0; i < MSG_N; i++) {
        snprintf(buf, sizeof buf, "%c%s  %s", i == m.msg ? '>' : ' ', MSG_FROM[i], MSG_AGE[i]); putAt(g, 2, 16 + i * 24, buf);
        putAt(g, 8, 28 + i * 24, MSG_TEXT[i]);
      }
      break;
    case SC_MSG: header(g, MSG_FROM[m.msg], MSG_AGE[m.msg]); rows(g, MSG_TEXT[m.msg], "", "", "SEL reply  HOLD back"); break;
    case SC_POPUP:
      header(g, "MESSAGE", MSG_FROM[0]); putAt(g, 4, 14, "Where are", 2); putAt(g, 4, 33, "you?", 2); putAt(g, 2, 54, "SEL reply  BOOT close");
      break;
    case SC_REPLY: card(g, "REPLY", m.reply == 1 ? "On my\nway" : REPLIES[m.reply], m.reply, REPLY_N); break;
    case SC_CONFIRM:
      header(g, "SEND?"); snprintf(buf, sizeof buf, "To: %s", MSG_FROM[m.msg]);
      rows(g, buf, REPLIES[m.reply], "", "SEL send   HOLD back");
      break;
    case SC_STATIONS:
      header(g, m.page ? "NEWEST" : "NEAREST", m.page ? "DEMO 2/2" : "DEMO 1/2");
      if (m.page) rows(g, "N0CALL-3    1 min", "N0CALL-9    2 min", "N0CALL-1   60 min");
      else rows(g, "N0CALL-9    4km NE", "N0CALL-1   11km S", "N0CALL-3   23km W");
      break;
    case SC_GPS:
      if (!m.page) {
        header(g, "POSITION", "1/2");
        if (!v.everFix) rows(g, "No fix yet", "Needs a view of", "the sky");
        else {
          snprintf(buf, sizeof buf, "%.4f %c", v.lat < 0 ? -v.lat : v.lat, v.lat < 0 ? 'S' : 'N');
          snprintf(buf2, sizeof buf2, "%.4f %c", v.lon < 0 ? -v.lon : v.lon, v.lon < 0 ? 'W' : 'E');
          char alt[24] = "Alt -", age[24];
          if (v.haveAlt) snprintf(alt, sizeof alt, "Alt %.0f m", v.altM);
          snprintf(age, sizeof age, "Fix %lu sec ago", (unsigned long)v.fixAgeS);
          rows(g, buf, buf2, alt, age);
        }
      } else {
        snprintf(buf, sizeof buf, "SATS %d/%d", v.used, v.inView); header(g, buf, "2/2");
        satBars(g, v);
      }
      break;
    case SC_SETTINGS: {
      static const char *const T[SET_N] = {"BLUETOOTH", "BEACON\nRATE", "TX POWER", "DISPLAY", "POWER\nSAVING", "PHONE\nSETUP", "POWER OFF"};
      card(g, "SETTINGS", m.set == SET_BT ? (m.val[SET_BT] ? "BLUETOOTH\nON" : "BLUETOOTH\nOFF") : T[m.set], m.set, SET_N);
      break;
    }
    case SC_VALUE: {
      static const char *const T[SET_N] = {"", "BEACON RATE", "TX POWER", "DISPLAY", "POWER SAVING", "", ""};
      card(g, T[m.set], valueText(m.set, m.pick), m.pick, VAL_N[m.set]);
      break;
    }
    case SC_PHONE: header(g, "PHONE SETUP"); rows(g, "Not in this build.", "A QR code to join", "the radio goes here.", "HOLD back"); break;
    case SC_POWEROFF: header(g, "POWER OFF?"); rows(g, "", "Turn the radio off?", "", "SEL yes    HOLD no"); break;
    case SC_TOAST:
      header(g, m.toast == T_BEACON ? "BEACON" : m.toast == T_REPLY ? "REPLY" : "POWER OFF");
      if (m.toast == T_POWEROFF) rows(g, "", "Not in this build.", "Use the switch.");
      else rows(g, "", "NOT SENT", "", "Transmit is disabled");
      break;
  }
}
