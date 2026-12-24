// T-Beam 1W: menu on two buttons, the GPS, and saved settings. There is no radio code yet; the radio is held powered off.
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_SH110X.h>
#include <Preferences.h>
#include <algorithm>
#include "../nmea.h"
#include "../gsv.h"
#include "../clock.h"
#include "buttons.h"
#include "screens.h"

static const int PIN_SDA = 8, PIN_SCL = 9, PIN_BOOT = 0, PIN_SEL = 17;
static const int PIN_RADIO_LDO = 40, PIN_RADIO_LNA = 21, PIN_FAN = 41, PIN_GPS_EN = 16, PIN_LED = 18;
static const int PIN_GPS_RX = 5, PIN_GPS_TX = 6;                  // our side of the serial line to the L76K

static Adafruit_SH1106G oled(128, 64, &Wire, -1, 400000, 400000);
static GFXcanvas1 oldFrame(128, 64), newFrame(128, 64);
static Menu menu;
static Button boot, sel;
static int slideStep = 16;                  // pixels per redraw; serial 's' changes it
static const uint32_t TOAST_MS = 2000;

static void push(GFXcanvas1 &c) {
  oled.clearDisplay(); oled.drawBitmap(0, 0, c.getBuffer(), 128, 64, SH110X_WHITE); oled.display();
}
// The header changes at once; the content below it slides in from the right.
static void slide() {
  uint32_t t0 = millis(); int frames = 0;
  for (int off = slideStep; off < 128; off += slideStep, frames++) {
    oled.clearDisplay();
    for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++) {
      bool on = y < 12 ? newFrame.getPixel(x, y) : x + off < 128 ? oldFrame.getPixel(x + off, y) : newFrame.getPixel(x + off - 128, y);
      if (on) oled.drawPixel(x, y, SH110X_WHITE);
    }
    oled.display();
  }
  push(newFrame);
  Serial.printf("slide: step %d px, %d redraws, %lu ms\n", slideStep, frames + 1, (unsigned long)(millis() - t0));
}
static uint32_t toastAt = 0;
static PagerSettings S;
static NmeaParser gps;
static GsvTable sats;
static View view;
static double lastLat = 0, lastLon = 0, lastAlt = 0;
static bool everFix = false, lastHaveAlt = false;
static uint32_t fixAt = 0, gpsBytes = 0;

// Settings: the same flash namespace and names as the pager, checked by the same rules (settings_core.h).
static void loadSettings() {
  Preferences p; p.begin("pgr-aprs", true); std::string err; PagerSettings x;
  if (settingsLoad([&](const char *k, std::string &v) { if (!p.isKey(k)) return false; v = p.getString(k, "").c_str(); return true; }, x, err)) S = x;
  else Serial.printf("saved settings not used: %s\n", err.c_str());
  p.end(); menuFromSettings(menu, S); view.call = S.call;
}
static void saveSetting(const char *k, const char *v) { Preferences p; p.begin("pgr-aprs", false); p.putString(k, v); p.end(); }

static void readGps() {
  static char line[128]; static size_t n = 0;
  while (Serial1.available()) {
    const char c = (char)Serial1.read(); gpsBytes++;
    if (gps.feed(c)) {
      if (gps.fix.valid) { lastLat = gps.fix.lat; lastLon = gps.fix.lon; lastAlt = gps.fix.altM; lastHaveAlt = gps.fix.haveAlt; everFix = true; fixAt = millis(); }
    }
    if (c == '\n') { line[n] = 0; n = 0; if (NmeaParser::checksumOk(line)) { gsvFeedLine(sats, line, millis()); gsaFeedLine(sats, line, millis()); } }
    else if (c != '\r' && n < sizeof line - 1) line[n++] = c;
  }
}
// A command to the L76K: the text between $ and *, the checksum added here.
static void gpsSend(const char *body) {
  unsigned x = 0; for (const char *p = body; *p; p++) x ^= (unsigned char)*p;
  Serial1.printf("$%s*%02X\r\n", body, x);
}
// Position (GGA), satellites used (GSA), satellites in view (GSV) and time and speed (RMC); nothing else.
static void gpsSetOutput() { gpsSend("PCAS03,1,0,1,1,1,0,0,0,0,0,,,0,0"); }
static void updateView() {
  const uint32_t now = millis();
  view.everFix = everFix; view.fix = everFix && now - fixAt < 5000; view.fixAgeS = everFix ? (now - fixAt) / 1000 : 0;
  view.lat = lastLat; view.lon = lastLon; view.altM = lastAlt; view.haveAlt = lastHaveAlt;
  view.kmh = gps.fix.speedKmh; view.courseDeg = gps.fix.courseDeg;
  view.clock[0] = 0;
  if (view.fix && gps.fix.epoch) { const LocalTime t = clockLocal(gps.fix.epoch, S.utcOffset, S.usDst); snprintf(view.clock, sizeof view.clock, "%02d:%02d", t.hour, t.min); }
  const GsvSummary sum = gsvSummary(sats, now);
  view.inView = sum.inView; view.used = gsvUsedCount(sats, now);
  if (!view.used && view.fix) view.used = gps.fix.sats;       // no satellite lists: the count from the position sentence
  if (view.inView < view.used) view.inView = view.used;
  bool taken[GSV_MAX] = {}; int pick[14], n = 0;             // the 14 strongest
  while (n < 14) {
    int best = -1;
    for (int k = 0; k < GSV_MAX; k++) if (!taken[k] && gsvLive(sats.s[k], now) && sats.s[k].cno && (best < 0 || sats.s[k].cno > sats.s[best].cno)) best = k;
    if (best < 0) break;
    taken[best] = true; pick[n++] = best;
  }
  auto rank = [](char sys) { const char *p = strchr("PLABQ", sys); return p && *p ? (int)(p - "PLABQ") : 5; };   // GPS, GLONASS, Galileo, BeiDou, QZSS
  std::sort(pick, pick + n, [&](int a, int b) {
    const int ra = rank(sats.s[a].sys), rb = rank(sats.s[b].sys);
    return ra != rb ? ra < rb : sats.s[a].id < sats.s[b].id;
  });
  view.bars = n;
  for (int k = 0; k < n; k++) {
    const GsvSat &sv = sats.s[pick[k]];
    view.sys[k] = gsvLetter(sv.sys); view.id[k] = sv.id; view.cno[k] = sv.cno; view.inFix[k] = gsvInFix(sv, now);
  }
}

static bool screenOff = false;
static uint32_t usedAt = 0;                                  // last button press or message, for switching the display off
static void wake() { usedAt = millis(); if (screenOff) { screenOff = false; oled.oled_command(SH110X_DISPLAYON); } }
static void redraw() { updateView(); drawScreen(newFrame, menu, view); push(newFrame); }
static void act(Input in, bool animate) {
  updateView();
  drawScreen(oldFrame, menu, view);
  const Menu before = menu;
  bool moved = menu.input(in);
  if (menu.sc == SC_TOAST) toastAt = millis();
  settingsFromMenu(S, before, menu, saveSetting);
  drawScreen(newFrame, menu, view);
  if (moved && animate) slide(); else push(newFrame);
}
static void dumpScreen() {                  // for screenshots: 1024 bytes as hex
  Serial.print("SCREEN ");
  for (int i = 0; i < 1024; i++) Serial.printf("%02x", newFrame.getBuffer()[i]);
  Serial.println();
}

void setup() {
  const int low[] = {PIN_RADIO_LDO, PIN_RADIO_LNA, PIN_FAN, PIN_LED};        // radio off, fan off
  for (int p : low) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  pinMode(PIN_GPS_EN, OUTPUT); digitalWrite(PIN_GPS_EN, HIGH);                // GPS on
  pinMode(PIN_BOOT, INPUT_PULLUP); pinMode(PIN_SEL, INPUT_PULLUP);
  setCpuFrequencyMhz(80);
  Serial.begin(115200);                                                      // leave the write timeout alone: 0 hung the old core
  Serial1.setRxBufferSize(2048); Serial1.begin(9600, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
  Wire.begin(PIN_SDA, PIN_SCL);
  delay(100);
  gpsSetOutput();
  if (!oled.begin(0x3C, false)) Serial.println("display not found");
  loadSettings();
  redraw();
}

static void command(char *c) {               // USB commands, one per line
  if (!strcmp(c, "m")) { wake(); menu.popup(); redraw(); }
  else if (!strcmp(c, "n") || !strcmp(c, "e") || !strcmp(c, "b") || !strcmp(c, "h")) {   // next, select, back, home: for testing over USB
    wake(); act(*c == 'n' ? IN_NEXT : *c == 'e' ? IN_SELECT : *c == 'b' ? IN_BACK : IN_HOME, false);
  }
  else if (!strcmp(c, "p")) { redraw(); dumpScreen(); }
  else if (!strcmp(c, "s")) { slideStep = slideStep >= 32 ? 4 : slideStep * 2; Serial.printf("slide step %d px\n", slideStep); }
  else if (!strcmp(c, "g")) Serial.printf("gps: %lu bytes, %lu lines, %lu bad, %lu satellite lists, fix %d, used %d of %d\n",
                                          (unsigned long)gpsBytes, gps.lines, gps.bad, sats.sentences, view.fix, view.used, view.inView);
  else if (!strncmp(c, "call ", 5)) {
    std::string v = settings_detail::upper(settings_detail::trim(c + 5));
    if (!settingsValidCall(v)) Serial.println("call sign: use letters and digits like W1AW-7 (SSID 0-15)");
    else { strcpy(S.call, v.c_str()); saveSetting("call", S.call); Serial.printf("call sign saved: %s\n", S.call); redraw(); }
  }
}

void loop() {
  uint32_t now = millis();
  readGps();
  const bool bootDown = digitalRead(PIN_BOOT) == LOW, selDown = digitalRead(PIN_SEL) == LOW;
  const BtnEvent b = boot.update(bootDown, now), s = sel.update(selDown, now);
  static bool swallow = false;                                               // the press that wakes the display does nothing else
  if (bootDown || selDown) { if (screenOff) { swallow = true; redraw(); } wake(); }
  if (!swallow) {
    switch (b) {
      case BTN_CLICK: act(IN_NEXT, true); break;
      case BTN_HOLD: case BTN_REPEAT: case BTN_LONG: act(IN_NEXT, false); break;   // held: keep moving, no animation
      default: break;
    }
    switch (s) {
      case BTN_CLICK: act(IN_SELECT, false); break;
      case BTN_HOLD: act(IN_BACK, false); break;
      case BTN_LONG: act(IN_HOME, false); break;
      default: break;
    }
  } else if (!bootDown && !selDown && !boot.down && !sel.down) swallow = false;
  if (menu.sc == SC_TOAST && millis() - toastAt >= TOAST_MS) { menu.sc = menu.from; redraw(); }

  static uint32_t asked = 0; static int tries = 0;                           // the receiver misses a command sent while it is waking
  if (!sats.sentences && tries < 6 && millis() - asked >= 5000) { asked = millis(); tries++; gpsSetOutput(); }

  static uint32_t tick = 0;                                                  // the live screens follow the GPS
  if (!screenOff && millis() - tick >= 1000) { tick = millis(); if (menu.sc == SC_HOME || menu.sc == SC_GPS) redraw(); }
  const int offSec = DISPLAY_SEC[menu.val[SET_DISPLAY]];
  if (!screenOff && offSec && millis() - usedAt >= (uint32_t)offSec * 1000) { screenOff = true; oled.oled_command(SH110X_DISPLAYOFF); }

  static char cmd[32]; static size_t n = 0;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\n' || c == '\r') { cmd[n] = 0; n = 0; if (cmd[0]) command(cmd); }
    else if (n < sizeof cmd - 1) cmd[n++] = c;
  }
  delay(5);
}
