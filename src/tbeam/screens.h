// Draws one screen into any Adafruit_GFX surface. Position, time, satellites, call sign and stations are real; messages are
// made up (their headers say DEMO).
#pragma once
#include "battery.h"
#include "msgtext.h"
#include <Adafruit_GFX.h>
#include <Fonts/TomThumb.h>
#include <string.h>
#include <stdio.h>
#include "menu.h"
#include "config.h"
#include "../geo.h"
#include "../stations.h"

static const int STATIONS_N = 48;

// The packet last heard, for its card.
struct Heard { char call[10] = "", via[10] = "", text[44] = ""; float rssi = 0, snr = 0; bool hasPos = false, repeat = false; double lat = 0, lon = 0; };   // repeat: call repeated my own packet

// What the screens show that is not part of the menu.
struct MsgLine { char from[10] = "", age[8] = "", text[168] = ""; };

struct View {
  MsgLine cur, list[2];                     // the message in hand, and the two on the list's page
  int battPct = -1;                         // -1 = no battery (battery.h)
  const char *call = "N0CALL";
  bool radioOk = false;
  const Station *stations = nullptr;       // STATIONS_N entries
  uint32_t now = 0;                        // millis(), for how long ago a station was heard
  Heard heard;
  char tx1[22] = "", tx2[22] = "";          // what became of the last beacon
  bool sentAny = false; uint32_t sentAt = 0;   // when the last beacon went out, on the clock of "now"
  char apName[16] = "", apPass[12] = "";    // phone setup: its network, the code to join it, and how far the phone has got
  int qrSize = 0; uint32_t qr[31] = {};
  bool apOk = true, joined = false, saved = false;
  bool btPhone = false;                     // a phone is connected over Bluetooth
  uint32_t passkey = 0; int pairState = 0;  // 1 = type the passkey, 2 = paired, 3 = failed
  bool fix = false, everFix = false, haveAlt = false;
  double lat = 0, lon = 0, altM = 0, kmh = 0, courseDeg = -1;
  uint32_t fixAgeS = 0;
  char clock[6] = "";                      // local time "14:32", empty until the GPS has given it
  int used = 0, inView = 0;                // satellites in the fix, and listed by the receiver
  int bars = 0;                            // the 14 strongest satellites, grouped by constellation, by number within a group
  char sys[14] = {}; uint8_t id[14] = {}, cno[14] = {}; bool inFix[14] = {};
};

static const char *const REPLIES[REPLY_N] = {"OK", "On my way", "Running late", "73"};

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
  static const char *const RATE[] = {"1 min", "2 min", "5 min", "10 min", "Smart"}, *const PWR[] = {"Low\n10 dBm", "Medium\n22 dBm", "High\n30 dBm"},
                    *const DISP[] = {"Always on", "30 sec", "1 min", "5 min"}, *const SAVE[] = {"Off", "On"}, *const BRIGHT[] = {"High", "Medium", "Low"};
  static const char *const BT[] = {"Off", "On\nall heard", "On\nmy msgs"};
  return set == SET_BT ? BT[v] : set == SET_RATE ? RATE[v] : set == SET_POWER ? PWR[v] : set == SET_DISPLAY ? DISP[v] : set == SET_BRIGHT ? BRIGHT[v] : SAVE[v];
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

// "12s", "5m", "3h"
static void ageText(char *b, size_t n, uint32_t s) {
  if (s < 60) snprintf(b, n, "%lus", (unsigned long)s);
  else if (s < 3600) snprintf(b, n, "%lum", (unsigned long)(s / 60));
  else snprintf(b, n, "%luh", (unsigned long)(s / 3600));
}
// Station numbers, most recently heard first (byDistance: nearest first, only those with a position). Returns how many.
static int stationOrder(const View &v, int *order, bool byDistance) {
  int n = 0;
  auto key = [&](int k) { return byDistance ? geoDistKm(v.lat, v.lon, v.stations[k].lat, v.stations[k].lon) : (double)(uint32_t)(v.now - v.stations[k].heard); };
  for (int k = 0; v.stations && k < STATIONS_N; k++) {
    if (!v.stations[k].used || (byDistance && v.stations[k].noPos)) continue;
    int i = n++;
    while (i > 0 && key(order[i - 1]) > key(k)) { order[i] = order[i - 1]; i--; }
    order[i] = k;
  }
  return n;
}
// Four rows. "*" after a call: heard through a digipeater, so the signal figure is the digipeater's.
static void stationRows(Adafruit_GFX &g, const View &v, bool nearest) {
  int order[STATIONS_N]; const int n = stationOrder(v, order, nearest && v.everFix);
  if (!n) { rows(g, v.radioOk ? "Nothing heard yet" : "Radio not found"); return; }
  for (int i = 0; i < 4 && i < n; i++) {
    const Station &s = v.stations[order[i]];
    char call[12], line[32]; snprintf(call, sizeof call, "%s%s", s.call, s.via[0] ? "*" : "");
    if (nearest) {
      char d[10] = "-", dir[4] = "";
      if (v.everFix && !s.noPos) { geoFmtDist(d, sizeof d, geoDistKm(v.lat, v.lon, s.lat, s.lon)); snprintf(dir, sizeof dir, "%s", geoCompass(geoBearing(v.lat, v.lon, s.lat, s.lon))); }
      snprintf(line, sizeof line, "%-10s %6s %s", call, d, dir);
    } else {
      char age[8]; ageText(age, sizeof age, (uint32_t)(v.now - s.heard) / 1000);
      snprintf(line, sizeof line, "%-10s %+4.0f %4s", call, s.snr, age);
    }
    putAt(g, 2, 16 + i * 12, line);
  }
}

// The custom channel: the chosen row in inverse.
static void customRows(Adafruit_GFX &g, const Menu &m) {
  char v[CUSTOM_N][12] = {};
  snprintf(v[0], 12, "SF%d", m.sf); snprintf(v[1], 12, "%g kHz", (double)LORA_BW_LIST[m.bwi]); snprintf(v[2], 12, "%.4f", m.freq / 10000.0);
  static const char *const NAME[CUSTOM_N] = {"Spreading", "Bandwidth", "Freq", "Done"};
  for (int k = 0; k < CUSTOM_N; k++) {
    const int y = 14 + k * 12; const uint16_t c = k == m.row ? 0 : 1;
    if (k == m.row) g.fillRect(0, y, 128, 11, 1);
    putAt(g, 2, y + 2, NAME[k], 1, c); putAt(g, 126 - 6 * (int)strlen(v[k]), y + 2, v[k], 1, c);
  }
}
// The frequency in large digits, the place being changed underlined.
static void freqEditor(Adafruit_GFX &g, const Menu &m) {
  char s[12]; snprintf(s, sizeof s, "%.4f", m.edit / 10000.0);        // "433.7750"
  const int x = (128 - 12 * (int)strlen(s)) / 2;
  putAt(g, x, 18, s, 2);
  static const int AT[FREQ_DIGITS] = {1, 2, 4, 5, 6};
  g.fillRect(x + 12 * AT[m.digit], 36, m.digit == FREQ_DIGITS - 1 ? 22 : 10, 3, 1);
  putAt(g, 2, 44, "BOOT: change digit"); putAt(g, 2, 54, "IO17: next, then save");
}

// Join code on a lit square at the left (phones read dark on light), name and password at the right.
static void joinScreen(Adafruit_GFX &g, const View &v) {
  if (!v.apOk) { header(g, "PHONE SETUP"); rows(g, "", "Wi-Fi FAILED", "", "HOLD to close"); return; }
  g.fillRect(0, 0, 64, 64, 1);
  const int o = (64 - v.qrSize * 2) / 2;
  for (int y = 0; y < v.qrSize; y++) for (int x = 0; x < v.qrSize; x++) if ((v.qr[y] >> x) & 1) g.fillRect(o + x * 2, o + y * 2, 2, 2, 0);
  putAt(g, 67, 1, "Scan, or"); putAt(g, 67, 11, "join:");
  putAt(g, 67, 23, v.apName);                                       // "TBeam-1A2B": 10 characters fit
  putAt(g, 67, 37, "Password"); putAt(g, 67, 47, v.apPass);
}

static void drawScreen(Adafruit_GFX &g, const Menu &m, const View &v) {
  g.fillScreen(0); g.setTextWrap(false);
  char buf[32], buf2[32];
  switch (m.sc) {
    case SC_HOME:
      switch (battShow(v.battPct, v.now)) {
        case SHOW_TIME: header(g, v.call, v.clock[0] ? v.clock : "NO FIX"); break;
        case SHOW_NOTHING: header(g, v.call); break;
        case SHOW_BATT: {                        // icon and figure, right-aligned in the black-on-white bar
          snprintf(buf, sizeof buf, "%d%%", v.battPct); header(g, v.call, buf);
          const int x = 127 - 6 * (int)strlen(buf) - 17, fill = (v.battPct * 8 + 50) / 100;
          g.drawRect(x, 2, 12, 8, 0); g.fillRect(x + 12, 4, 2, 4, 0);
          if (fill) g.fillRect(x + 2, 4, fill, 4, 0);
          break;
        }
      }
      if (v.fix) {
        char loc[7]; locator(loc, v.lat, v.lon); snprintf(buf, sizeof buf, "%s  %d sat", loc, v.used);
        int n = snprintf(buf2, sizeof buf2, "%.0f km/h", v.kmh);
        if (v.kmh >= 3 && v.courseDeg >= 0) n += snprintf(buf2 + n, sizeof buf2 - n, "  %s", geoCompass(v.courseDeg));
        if (v.haveAlt) snprintf(buf2 + n, sizeof buf2 - n, "  %.0f m", v.altM);
      } else {
        snprintf(buf, sizeof buf, "%s", v.everFix ? "Fix lost" : "Searching for GPS");
        snprintf(buf2, sizeof buf2, "%d satellites seen", v.inView);
      }
      {
        char heard[32] = "Listening", state[32]; int order[STATIONS_N]; const int n = stationOrder(v, order, false);
        if (!v.radioOk) snprintf(heard, sizeof heard, "Radio not found");
        else if (n) { char age[8]; ageText(age, sizeof age, (uint32_t)(v.now - v.stations[order[0]].heard) / 1000); snprintf(heard, sizeof heard, "%-10s %4s ago", v.stations[order[0]].call, age); }
        static const char *const OUT[] = {"10", "22", "30"};                       // dBm at the antenna (config.h)
        char tx[10] = "";
        if (v.sentAny) { char age[8]; ageText(age, sizeof age, (uint32_t)(v.now - v.sentAt) / 1000); snprintf(tx, sizeof tx, " TX %s", age); }
        snprintf(state, sizeof state, "%s %sdBm%s", m.autoBeacon ? "Auto" : "Off", OUT[m.val[SET_POWER]], v.btPhone ? " BT phone" : tx);
        if (m.val[SET_BT] && !v.btPhone) strncat(state, " BT", sizeof state - strlen(state) - 1);
        rows(g, buf, buf2, heard, state);
      }
      break;
    case SC_MENU: { static const char *const T[TOP_N] = {"BEACON", "MESSAGES", "STATIONS", "GPS", "SETTINGS"}; card(g, "MENU", T[m.top], m.top, TOP_N); break; }
    case SC_BEACON: card(g, "BEACON", m.beacon == 0 ? "SEND NOW" : m.autoBeacon ? "AUTO: ON" : "AUTO: OFF", m.beacon, BEACON_N); break;
    case SC_MSGS:
      if (!m.msgCount) { header(g, "MESSAGES"); rows(g, "", "No messages yet"); putAt(g, 73, 54, "HOLD back"); break; }
      snprintf(buf, sizeof buf, "%d/%d", m.msg + 1, m.msgCount); header(g, "MESSAGES", buf);
      for (int i = 0; i < 2 && v.list[i].from[0]; i++) {
        snprintf(buf, sizeof buf, "%c%s", i == m.msg % 2 ? '>' : ' ', v.list[i].from); putAt(g, 2, 15 + i * 22, buf);
        putAt(g, 127 - 6 * (int)strlen(v.list[i].age), 15 + i * 22, v.list[i].age);
        if (strlen(v.list[i].text) > 19) snprintf(buf, sizeof buf, "%.17s..", v.list[i].text); else snprintf(buf, sizeof buf, "%s", v.list[i].text);
        putAt(g, 8, 25 + i * 22, buf);
      }
      break;
    case SC_MSG:
    case SC_POPUP: {
      if (m.sc == SC_POPUP) header(g, "MESSAGE", v.cur.from); else header(g, v.cur.from, v.cur.age);
      char line[WRAP_LINES][WRAP_COLS + 1]; const int n = wrapText(v.cur.text, line);
      for (int i = 0; i < n; i++) putAt(g, 2, 15 + i * 10, line[i]);
      putAt(g, 2, 55, m.sc == SC_POPUP ? "SEL reply  BOOT close" : "SEL reply  HOLD back");
      break;
    }
    case SC_REPLY: card(g, "REPLY", m.reply == 1 ? "On my\nway" : m.reply == 2 ? "Running\nlate" : REPLIES[m.reply], m.reply, REPLY_N); break;
    case SC_CONFIRM:
      header(g, "SEND?"); snprintf(buf, sizeof buf, "To: %s", v.cur.from);
      rows(g, buf, REPLIES[m.reply], "", "SEL send   HOLD back");
      break;
    case SC_HEARD: {
      const Heard &h = v.heard;
      header(g, h.call, h.repeat ? "REPEATED" : "HEARD");
      char d[12] = ""; const char *dir = "";
      if (h.hasPos && v.everFix) { geoFmtDist(d, sizeof d, geoDistKm(v.lat, v.lon, h.lat, h.lon)); dir = geoCompass(geoBearing(v.lat, v.lon, h.lat, h.lon)); }
      if (d[0]) { snprintf(buf, sizeof buf, "%s %s", d, dir); putAt(g, 2, 15, buf, 2); }
      else putAt(g, 2, 19, h.repeat ? "your beacon" : h.hasPos ? "distance needs a fix" : "no position");
      snprintf(buf, sizeof buf, "%.0f dBm  SNR %+.0f", h.rssi, h.snr); putAt(g, 2, 33, buf);
      putAt(g, 2, 44, h.text);
      if (h.via[0]) { snprintf(buf2, sizeof buf2, "via %s", h.via); putAt(g, 2, 55, buf2); }
      break;
    }
    case SC_STATIONS:
      header(g, m.page ? "NEWEST  SNR" : "NEAREST", m.page ? "2/2" : "1/2");
      stationRows(g, v, !m.page);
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
      static const char *const T[SET_N] = {"BLUETOOTH", "BEACON\nRATE", "RADIO", "TX POWER", "DISPLAY", "POWER\nSAVING", "PHONE\nSETUP"};
      char radioCard[16]; snprintf(radioCard, sizeof radioCard, "RADIO\nSF%d", m.sf);
      card(g, "SETTINGS", m.set == SET_RADIO ? radioCard : m.set == SET_BT ? (m.val[SET_BT] ? "BLUETOOTH\nON" : "BLUETOOTH\nOFF") : T[m.set], m.set, SET_N);
      break;
    }
    case SC_VALUE: {
      static const char *const T[VAL_COUNT] = {"BLUETOOTH", "BEACON RATE", "", "TX POWER", "SCREEN OFF", "POWER SAVING", "", "BRIGHTNESS"};
      card(g, T[m.set], valueText(m.set, m.pick), m.pick, VAL_N[m.set]);
      break;
    }
    case SC_PAIR:
      header(g, "PAIR PHONE");
      if (v.pairState == 1) {                                       // six digits, as large as they fit
        snprintf(buf, sizeof buf, "%03lu", (unsigned long)(v.passkey / 1000)); putAt(g, 6, 18, buf, 3);
        snprintf(buf, sizeof buf, "%03lu", (unsigned long)(v.passkey % 1000)); putAt(g, 70, 18, buf, 3);
        putAt(g, 2, 52, "Type it on the phone");
      } else rows(g, "", v.pairState == 2 ? "  Phone paired" : "  Pairing failed", "", "");
      break;
    case SC_RADIO: card(g, "RADIO", m.pick == 0 ? "SF12\nstandard" : m.pick == 1 ? "SF7\nstandard" : "Custom", m.pick, PRESET_CUSTOM + 1); break;
    case SC_CUSTOM: header(g, "CUSTOM"); customRows(g, m); break;
    case SC_FREQ: header(g, "FREQUENCY", "MHz"); freqEditor(g, m); break;
    case SC_DISPMENU: {
      char item[24]; const int k = m.disp ? SET_BRIGHT : SET_DISPLAY;
      snprintf(item, sizeof item, "%s\n%s", m.disp ? "BRIGHTNESS" : "SCREEN OFF", valueText(k, m.val[k]));
      card(g, "DISPLAY", item, m.disp, DISP_N); break;
    }
    case SC_PHONE:
      if (v.saved) { header(g, "PHONE SETUP"); rows(g, "", "      Saved", "", "HOLD to close"); }
      else if (v.joined) { header(g, "PHONE SETUP"); rows(g, "Phone joined.", "Open in browser:", "192.168.4.1", "HOLD to close"); }
      else joinScreen(g, v);
      break;
    case SC_TOAST:
      header(g, m.toast == T_BEACON ? "BEACON" : m.toast == T_REPLY ? "REPLY" : m.toast == T_PHONE ? "BLUETOOTH" : m.toast == T_HOT ? "TEMPERATURE" : "");
      rows(g, "", v.tx1, "", v.tx2);
      break;
  }
}
