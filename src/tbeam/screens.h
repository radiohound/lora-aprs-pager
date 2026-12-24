// Draws one screen into any Adafruit_GFX surface. All station, position and message data here is made up.
#pragma once
#include <Adafruit_GFX.h>
#include <string.h>
#include <stdio.h>
#include "menu.h"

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

static void drawScreen(Adafruit_GFX &g, const Menu &m) {
  g.fillScreen(0); g.setTextWrap(false);
  char buf[32];
  switch (m.sc) {
    case SC_HOME:
      header(g, "N0CALL-7", "DEMO");
      rows(g, "CM97xx  9 sat", "34 km/h  NE  52 m", "Beacon 2 min ago", m.val[SET_BT] ? "BT on        1 new" : "BT off       1 new");
      break;
    case SC_MENU: { static const char *const T[TOP_N] = {"BEACON", "MESSAGES", "STATIONS", "GPS", "SETTINGS"}; card(g, "MENU", T[m.top], m.top, TOP_N); break; }
    case SC_BEACON: card(g, "BEACON", m.beacon == 0 ? "SEND NOW" : m.autoBeacon ? "AUTO: ON" : "AUTO: OFF", m.beacon, BEACON_N); break;
    case SC_MSGS:
      snprintf(buf, sizeof buf, "%d/%d", m.msg + 1, MSG_N); header(g, "MESSAGES", buf);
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
      header(g, m.page ? "NEWEST" : "NEAREST", m.page ? "2/2" : "1/2");
      if (m.page) rows(g, "N0CALL-3    1 min", "N0CALL-9    2 min", "N0CALL-1   60 min");
      else rows(g, "N0CALL-9    4km NE", "N0CALL-1   11km S", "N0CALL-3   23km W");
      break;
    case SC_GPS:
      if (!m.page) { header(g, "POSITION", "1/2"); rows(g, "37.0000 N", "122.0000 W", "Alt 52 m", "Fix 3 sec ago"); }
      else {
        header(g, "SATELLITES", "2/2"); putAt(g, 2, 16, "Used 9 of 14");
        static const uint8_t H[14] = {20, 26, 14, 30, 22, 9, 24, 17, 28, 6, 12, 19, 8, 23};
        for (int k = 0; k < 14; k++) { if (k == 5 || k == 9 || k == 12) g.drawRect(3 + k * 8, 62 - H[k], 6, H[k] + 1, 1); else g.fillRect(3 + k * 8, 62 - H[k], 6, H[k] + 1, 1); }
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
