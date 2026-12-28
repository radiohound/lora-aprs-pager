// T-Beam 1W: menu on two buttons, the GPS, saved settings (also from a phone, over Wi-Fi), LoRa APRS receive, a Bluetooth TNC for phone apps, and beacons: by hand (Beacon, Send now) or automatic.
// When to beacon is decided by the pager's own rules (beacon.h, turnbeacon.h, fixgate.h, txbackoff.h, beacontext.h).
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_SH110X.h>
#include <Preferences.h>
#include <algorithm>
#include "btrules.h"
#include "../nmea.h"
#include "../gsv.h"
#include "../clock.h"
#include "../beacon.h"
#include "../turnbeacon.h"
#include "../fixgate.h"
#include "../txbackoff.h"
#include "../beacontext.h"
#include "../repeater.h"
#include "buttons.h"
#include "screens.h"
#include "radio.h"
#include "fan.h"
#include "voice.h"
static Thermal thermal;
SET_LOOP_TASK_STACK_SIZE(20 * 1024);       // the usual 8 K overflows when the phone asks for the settings

static const int PIN_SDA = 8, PIN_SCL = 9, PIN_BOOT = 0, PIN_SEL = 17;
static const int PIN_NTC = 14, PIN_BATT = 4;
// The pack (7.4 V, two cells) through LilyGo's 300k / 150k divider, so a third of it reaches the pin. Averaged, in volts.
static float battVolts() {
  uint32_t mv = 0; for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(PIN_BATT);
  return mv / 16 * 3 / 1000.0f;
}
static const int PIN_FAN = 41, PIN_GPS_EN = 16, PIN_LED = 18;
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
static Station stations[STATIONS_N];
static int radioState = -1;
static uint32_t rxGood = 0, rxBad = 0;
static const char *TOCALL = "APZPGR";                        // experimental tocall, as the pager's
static bool overUsb = false;                                  // a button press injected over USB never transmits
static const uint32_t HEARD_MS = 10000;                       // how long a packet's card stays up
static uint32_t heardAt = 0;
static bool heardInDark = false;                              // the packet woke the display: dark again after the card
static bool screenOff = false;
static uint32_t usedAt = 0;                                  // last button press or message, for switching the display off
static void redraw();
static PagerSettings S;
static NmeaParser gps;
static GsvTable sats;
static View view;
static double lastLat = 0, lastLon = 0, lastAlt = 0;
static bool everFix = false, lastHaveAlt = false;
static uint32_t fixAt = 0, gpsBytes = 0;
static BeaconScheduler beacon;
static CommentTurn commentTurn; static StatusSchedule statusPlan;       // which beacons carry the comment; when the status report goes
static TurnWatch turnW; static TxBackoff txBack; static FixGate fixGate;
static double smartKmh = -1, smartCourse = -1; static uint32_t smartKmhAt = 0;   // the latest speed from a trusted fix, and when it came
static uint32_t lastSentAt = 0, nextTry = 0, turnBeacons = 0; static bool sentAny = false;

// Settings: the same flash namespace and names as the pager, checked by the same rules (settings_core.h).
static void loadSettings() {
  Preferences p;
  p.begin("pgr-aprs", false);   // once: a saved 5 minute still wake becomes 1 minute, as on the T-Deck; a later choice is kept
  if (!p.isKey("tbgp1")) { if (p.getString("gpsst", "") == "5") p.putString("gpsst", "1"); p.putString("tbgp1", "1"); }
  p.end();
  p.begin("pgr-aprs", true); std::string err; PagerSettings x;
  if (settingsLoad([&](const char *k, std::string &v) { if (!p.isKey(k)) return false; v = p.getString(k, "").c_str(); return true; }, x, err)) S = x;
  else Serial.printf("saved settings not used: %s\n", err.c_str());
  const int power = p.getString("tbpwr", "1").toInt();
  const bool newUnit = !strcmp(S.call, "N0CALL") && !p.isKey("bton");       // no call sign, no choice made: Bluetooth on, so a phone can set it
  const int bt = newUnit ? BT_ALL : p.getString("bton", "0").toInt();
  const double mhz = p.getString("vmhz", "433.2").toDouble(); if (loraFreqOk(mhz)) voiceMHz = loraFreqSnap(mhz);
  p.end(); menuFromSettings(menu, S, power, bt); view.call = S.call;
  if (newUnit) { p.begin("pgr-aprs", false); p.putString("bton", "1"); p.end(); }     // and it stays on once the call sign is set
}
static void saveSetting(const char *k, const char *v) { Preferences p; p.begin("pgr-aprs", false); p.putString(k, v); p.end(); }

static void readGps() {
  static char line[128]; static size_t n = 0;
  while (Serial1.available()) {
    const char c = (char)Serial1.read(); gpsBytes++;
    if (gps.feed(c)) {
      static uint32_t seenVel = 0;
      // Only positions the pager would believe are used, for the screens and for beacons (fixgate.h).
      const bool ok = fixGate.feed(gps.fix.valid, gps.fix.lat, gps.fix.lon, gps.fix.speedKmh, millis(), gps.fix.epoch, gps.fix.sats, gps.fix.hdop,
                                   gsvStrongCount(sats, FG_STRONG_CNO, millis()), gps.fix.haveAlt, gps.fix.altM, gps.fix.courseDeg);
      if (gps.fix.velSeq != seenVel) {
        seenVel = gps.fix.velSeq;
        if (ok && fixGate.beaconOk()) { smartKmh = gps.fix.speedKmh; smartCourse = gps.fix.courseDeg; smartKmhAt = millis(); turnFeed(turnW, smartKmh, smartCourse, millis()); }
      }
      if (ok) { lastLat = gps.fix.lat; lastLon = gps.fix.lon; lastAlt = gps.fix.altM; lastHaveAlt = gps.fix.haveAlt; everFix = true; fixAt = millis(); }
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
#include "../messaging.h"
static msg::Messenger M;                   // the messages (msgs.h)
#include "tnc.h"
#include "msgs.h"
// A packet: into the station list if it carries a position, and shown on the display, which it wakes.
static void packet(const uint8_t *d, size_t n, float rssi, float snr) {
  const size_t skip = n > 3 && d[0] == 0x3C ? 3 : 0;
  const char *t = (const char *)d + skip; const size_t tn = n - skip;
  char shown[200]; size_t k = 0; for (size_t i = 0; i < tn && k < sizeof shown - 1; i++) shown[k++] = t[i] >= 32 && t[i] < 127 ? t[i] : '.'; shown[k] = 0;
  Serial.printf("rx rssi=%.0f snr=%.1f (%u bytes): %s\n", rssi, snr, (unsigned)n, shown);
  const char *gt = strchr(shown, '>'), *colon = strchr(shown, ':');
  if (!gt || !colon || gt > colon || gt == shown || gt - shown > 9) return;      // not a LoRa APRS text packet
  bleForward(d, n);
  const msg::Parsed pm = msg::parse(t, tn);                  // addressed to us: the message's own screen, not the heard card
  if (pm.kind != msg::K_NONE && pm.kind != msg::K_BULLETIN && !strcasecmp(pm.to, S.call) && strcasecmp(pm.from, S.call)) { msgReceived(pm, rssi, snr); return; }
  Heard h; memcpy(h.call, shown, gt - shown); h.call[gt - shown] = 0;
  char path[40]; aprsPathInfo(t, tn, path, sizeof path, h.via, sizeof h.via);
  h.rssi = rssi; h.snr = snr;
  AprsPos pos; const uint32_t utc = everFix && gps.fix.epoch ? gps.fix.epoch : 0;
  if (strcasecmp(h.call, S.call) == 0) {                   // my own packet: worth showing only as "a digipeater repeated it"
    char rep[10];
    if (!aprsRepeater(path, rep, sizeof rep) || strcasecmp(rep, S.call) == 0) return;
    stationRepeater(stations, STATIONS_N, rep, rssi, snr, t, tn, millis(), utc);
    memcpy(h.call, rep, sizeof h.call); h.repeat = true; h.via[0] = 0; h.text[0] = 0;
  }
  else if (aprsParse(d, n, pos) && strcasecmp(pos.call, S.call) != 0) {
    stationHeard(stations, STATIONS_N, pos, rssi, snr, t, tn, millis(), utc);
    memcpy(h.call, pos.call, sizeof h.call); h.hasPos = true; h.lat = pos.lat; h.lon = pos.lon;
    snprintf(h.text, sizeof h.text, "%s", pos.comment);
  } else snprintf(h.text, sizeof h.text, "%s", colon + 1);
  h.text[21] = 0;                                                             // one line of the display
  view.heard = h;
  if (!menu.heard()) return;
  if (screenOff) { heardInDark = true; screenOff = false; oled.oled_command(SH110X_DISPLAYON); }
  heardAt = millis(); redraw();
}
static void readRadio() {
  if (!rxFlag) return;
  rxFlag = false;
  uint8_t d[256]; const size_t n = radio.getPacketLength();
  const int st = n && n < sizeof d ? radio.readData(d, n) : RADIOLIB_ERR_PACKET_TOO_LONG;
  const float rssi = radio.getRSSI(), snr = radio.getSNR();
  radioRx();
  if (!n) return;                                        // a nap ending, not a packet
  if (st == RADIOLIB_ERR_NONE && voiceOn) bleVoiceHeard(d, n, rssi, snr);
  else if (st == RADIOLIB_ERR_CRC_MISMATCH && voiceOn && (n == vm::EC_BYTES || n == vm::EC_BYTES + 1)) bleVoiceHeard(d, n, rssi, snr, true);
  else if (st == RADIOLIB_ERR_NONE && lacfrx::isLacf(d, n)) {
    static char text[600]; const int tn = lacfrx::toText(d, n, text, sizeof text);
    if (tn > 0) { rxGood++; packet((const uint8_t *)text, tn, rssi, snr); }
    else { rxBad++; Serial.printf("lacf: frame dropped: %s\n", hb3_reason(tn)); }
  } else if (st == RADIOLIB_ERR_NONE) { rxGood++; d[n] = 0; packet(d, n, rssi, snr); }
  else rxBad++;
}
#include "gpssleep.h"
// A position good enough to show and to send: fresh, or the last one while the GPS sleeps because nothing moved.
static bool haveFix(uint32_t now) { return everFix && (gpsAsleep || now - fixAt < 5000); }
// The board's thermistor, with LilyGo's figures (10 k in series, 10 k at 25 C, B 3950). Where it sits relative to the amplifier is
// not documented. NAN if the reading makes no sense. (GPIO14 is on ADC2, which cannot be read while Wi-Fi is on.)
static float boardTemp() {
  const float v = analogReadMilliVolts(PIN_NTC) / 1000.0f;
  if (v < 0.05f || v > 3.25f) return NAN;
  return 1.0f / (logf(10000.0f * (3.3f / v - 1) / 10000.0f) / 3950.0f + 1.0f / 298.15f) - 273.15f;
}
static void updateView() {
  const uint32_t now = millis();
  msgFillView();
  view.sentAny = sentAny; view.sentAt = lastSentAt;
  view.radioOk = radioState == RADIOLIB_ERR_NONE; view.stations = stations; view.now = now;
  view.everFix = everFix; view.fix = haveFix(now);
  static float volts = -1; static uint32_t voltsAt = 0;                  // smoothed; transmitting pulls it down for a moment
  if (volts < 0 || now - voltsAt >= 2000) { const float x = battVolts(); volts = volts < BATT_NONE_V || x < BATT_NONE_V ? x : volts + (x - volts) * 0.1f; voltsAt = now; }
  view.battPct = battPercent(volts); view.fixAgeS = everFix ? (now - fixAt) / 1000 : 0;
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

// Contrast only: also shortening the pixel charge and lowering the drive level turned this display completely black.
static void setBrightness(int level) {
  static int now = -1;
  if (level == now) return;
  now = level;
  static const uint8_t CONTRAST[3] = {0xFF, 0x70, 0x01};        // High, Medium, Low
  oled.oled_command(0x81); oled.oled_command(CONTRAST[level]);
}
static void wake() { usedAt = millis(); heardInDark = false; if (screenOff) { screenOff = false; oled.oled_command(SH110X_DISPLAYON); } }
static void redraw() { updateView(); drawScreen(newFrame, menu, view); push(newFrame); }
#include "setup.h"
// What the phone page saved is used at once; the radio is set up again when setup closes.
static void setupSaved(const PagerSettings &before, int power) {
  const int bt = menu.val[SET_BT]; const bool wasAuto = menu.autoBeacon;
  menuFromSettings(menu, S, power); menu.val[SET_BT] = bt; view.call = S.call;
  if (strcmp(before.comment, S.comment) || before.commentEvery != S.commentEvery) commentTurn.restart();
  if (strcmp(before.status, S.status) || strcmp(before.call, S.call)) statusPlan.restart();
  if (menu.autoBeacon && !wasAuto) beacon.start(millis());
  Serial.printf("phone setup: saved, call %s, %.4f MHz SF%d\n", S.call, S.freqMHz, S.sf);
}
// Bluetooth, and what it wants shown.
static uint32_t pairAt = 0;
static void bleFollow() {
  const int tell = bleTick(setupOn);
  if (tell == 1) { wake(); menu.pairing(); pairAt = millis(); redraw(); }
  if (tell == 2 && !screenOff && menu.sc == SC_HOME) { snprintf(view.tx1, sizeof view.tx1, "Sent for the phone"); menu.notice(T_PHONE, SC_HOME); toastAt = millis(); redraw(); }
  if (menu.sc == SC_PAIR && millis() - pairAt >= (view.pairState == 1 ? 30000UL : 4000UL)) { menu.sc = menu.from; redraw(); }
  static bool was = false;
  if (view.btPhone != was) { was = view.btPhone; if (!screenOff && menu.sc == SC_HOME) redraw(); }
}
// Open exactly while its screen is up. The radio neither listens nor transmits meanwhile.
static void setupFollow() {
  if (menu.sc == SC_PHONE && !setupOn) {
    voiceStop(S);
    if (radioState == RADIOLIB_ERR_NONE) radio.standby();
    rxFlag = false; startSetup(); redraw();
  }
  if (!setupOn) return;
  if (menu.sc != SC_PHONE || millis() - setupUsedAt >= SETUP_IDLE_MS) {
    if (menu.sc == SC_PHONE) menu.sc = SC_SETTINGS;
    stopSetup();
    if (radioState == RADIOLIB_ERR_NONE) radioState = radioRetune(S);
    wake(); redraw(); return;
  }
  wake();                                                    // the screen stays on
  if (setupTick()) redraw();
}
static void thermalTick(uint32_t now) {
  static uint32_t at = 0;
  if (now - at < 2000 || setupOn) return;               // (ADC2 cannot be read with Wi-Fi on, and nothing transmits then)
  at = now;
  const bool was = thermal.fan, wasHot = thermal.hot;
  const float c = boardTemp();
  thermalStep(thermal, c);
  if (thermal.fan != was) { digitalWrite(PIN_FAN, thermal.fan ? HIGH : LOW); Serial.printf("fan %s, temp %.1f C\n", thermal.fan ? "on" : "off", c); }
  if (thermal.hot != wasHot) Serial.printf("%s, temp %.1f C\n", thermal.hot ? "hot: High is sent as Medium" : "cooled: High again", c);
  if (thermal.hot && !wasHot && (screenOff || menu.sc == SC_HOME)) {      // say so, without pulling a menu away
    wake(); snprintf(view.tx1, sizeof view.tx1, "Too hot"); snprintf(view.tx2, sizeof view.tx2, "High sends Medium");
    menu.notice(T_HOT, SC_HOME); toastAt = millis(); redraw();
  }
}
// One position beacon at the power chosen in Settings. By hand: a notice says what happened. Automatic: quiet. True = sent.
static bool sendBeacon(bool automatic) {
  view.tx2[0] = 0;
  auto say = [&](const char *a, const char *b) { snprintf(view.tx1, sizeof view.tx1, "%s", a); snprintf(view.tx2, sizeof view.tx2, "%s", b); };
  bool sent = false;
  if (voiceOn) say("NOT SENT", "Voice is on");
  else if (overUsb) say("NOT SENT", "Not over USB");
  else if (radioState != RADIOLIB_ERR_NONE) say("NOT SENT", "Radio not found");
  else if (!strcmp(S.call, "N0CALL")) say("NOT SENT", "Set a call sign");
  else if (!haveFix(millis())) say("NOT SENT", "No GPS fix");
  else if (!gpsAsleep && !fixGate.beaconOk()) say("NOT SENT", "GPS not steady yet");
  else {
    if (!automatic) { say("Sending...", ""); redraw(); }
    uint8_t f[200]; size_t len;
    const char *comment = commentTurn.withComment(S.commentEvery) ? S.comment : "";
    const double sentLat = lastLat, sentLon = lastLon;           // newer positions may be read after it has gone
    const bool moving = beacon.speedKmh >= 3 && smartCourse >= 0;
    const double alt = S.sendAltitude && lastHaveAlt ? lastAlt : NAN;
    if (S.beaconFormat == 1)
      len = aprsBuildBeaconCompressed(f, sizeof f, S.call, TOCALL, S.path, sentLat, sentLon, S.table, S.sym, moving ? smartCourse : -1,
                                      moving ? beacon.speedKmh : -1, alt, comment);
    else {
      char withAlt[64] = ""; if (alt == alt) { char al[12]; aprsAltitudeField(al, alt); snprintf(withAlt, sizeof withAlt, "%s%s", al, comment); comment = withAlt; }
      len = aprsBuildBeacon(f, sizeof f, S.call, TOCALL, S.path, sentLat, sentLon, S.table, S.sym, comment);
    }
    const int level = thermalLevel(thermal, menu.val[SET_POWER]);
    static const int OUT[3] = {10, 22, 30};
    const int st = len ? radioSendAprs(f, len, POWER_CHIP_DBM[level], automatic ? 2 : 5) : -1;
    if (st == 0) {
      bleForward(f, len); M.noteTx(millis());
      sent = true; sentAny = true; lastSentAt = millis(); txBack.sent();
      beacon.sent(millis(), sentLat, sentLon); turnSent(turnW);
      commentTurn.beaconSent(); statusPlan.beaconSent(millis(), S.status[0] != 0, (uint32_t)S.statusMin * 60000UL);
      char b[22]; snprintf(b, sizeof b, "at %d dBm", OUT[level]); say("SENT", b);
    }
    else if (st == RADIO_BUSY) say("NOT SENT", "Channel busy");
    else { txBack.failed(millis()); char b[22]; snprintf(b, sizeof b, "Radio error %d", st); say("NOT SENT", b); }
    Serial.printf("beacon%s: %u bytes, level %d, result %d, temp %.1f C\n", automatic ? " (auto)" : "", (unsigned)len, level, st, boardTemp());
  }
  if (!automatic) { toastAt = millis(); redraw(); }                  // the notice's time starts when it is all done
  return sent;
}
// Automatic beacons, and the status report that follows one now and then: the pager's rules.
static void beaconTick() {
  beacon.movingMs = (uint32_t)S.movingSec * 1000UL; beacon.stationaryMs = (uint32_t)S.stationaryMin * 60000UL;
  beacon.moveM = S.moveMetres; beacon.smart = S.smartBeacon;
  const uint32_t now = millis();
  beacon.speedKmh = (smartKmh >= 0 && now - smartKmhAt <= 30000) ? smartKmh : -1;
  if (!txBack.allowed(now)) return;
  if (menu.autoBeacon && (int32_t)(now - nextTry) >= 0) {
    const bool fixOk = haveFix(now) && (gpsAsleep || fixGate.beaconOk());
    const bool timed = beacon.due(now, fixOk, lastLat, lastLon);
    const bool turn = !timed && fixOk && turnDue(turnW, now) && beacon.turnAllowed(now, lastLat, lastLon);
    if (timed || turn) {
      if (!sendBeacon(true)) nextTry = millis() + 10000;
      else if (turn) turnBeacons++;
    }
  }
  if (statusPlan.ready(millis(), S.status[0] != 0)) {
    uint8_t f[200];
    const size_t len = aprsBuildStatus(f, sizeof f, S.call, TOCALL, S.path, S.status);
    if (!len || !strcmp(S.call, "N0CALL") || radioState != RADIOLIB_ERR_NONE) { statusPlan.cancel(); return; }
    const int st = radioSendAprs(f, len, POWER_CHIP_DBM[thermalLevel(thermal, menu.val[SET_POWER])], 2);
    if (st == 0) statusPlan.sent(millis()); else statusPlan.notSent(millis());
    Serial.printf("status: %u bytes, result %d\n", (unsigned)len, st);
  }
}
static void phoneSettings(const uint8_t *p, size_t l) {
  if (ibx::isCommand(p[0])) {
    M.setCall(S.call);
    const std::string r = ibx::command(M, bleInbox, p, l, millis(), msgEpoch(), S.bleTx != ax::TX_OFF);
    if (p[0] == 'N') bleTell('N', r);
    if (p[0] != 'I' && !screenOff) redraw();
    return;
  }
  if (p[0] == 'L') {                                  // the battery, for the phone's top line
    updateView();
    if (view.battPct >= 0) bleTell('L', std::to_string(view.battPct));
    return;
  }
  if (p[0] == 'B') {
    static uint32_t asked = 0; static bool ever = false;
    if (S.bleTx == ax::TX_OFF) bleTell('M', "Not sent: Apps may transmit is Nothing");
    else if (ever && millis() - asked < 10000) bleTell('M', "Not sent: wait 10 seconds between beacons");
    else {
      asked = millis(); ever = true; sendBeacon(false);
      bleTell('M', std::string(view.tx1) + (view.tx2[0] ? std::string(": ") + view.tx2 : ""));
      if (!screenOff && menu.sc == SC_HOME) { menu.notice(T_PHONE, SC_HOME); toastAt = millis(); redraw(); }
    }
    return;
  }
  if (p[0] == 'P') {
    const PagerSettings before = S; const double was = voiceMHz;
    int power = menu.val[SET_POWER]; std::string err;
    Preferences pr; pr.begin("pgr-aprs", false);
    const bool ok = phoneApply(std::string((const char *)p + 1, l - 1), S, power, voiceMHz, err, [&](const char *k, const char *v) { pr.putString(k, v); });
    pr.end();
    if (!ok) { bleTell('E', err); return; }
    setupSaved(before, power);
    if (radioState == RADIOLIB_ERR_NONE) {
      if (!voiceOn) radioState = radioRetune(S);
      else if (was != voiceMHz) voiceRadio();
    }
    redraw();
  }
  bleTell('C', phoneSettingsText(S, menu.val[SET_POWER], voiceMHz));
}
static void act(Input in, bool animate) {
  updateView();
  drawScreen(oldFrame, menu, view);
  const Menu before = menu;
  bool moved = menu.input(in);
  if (overUsb && !before.autoBeacon) menu.autoBeacon = false;
  if (menu.sc == SC_TOAST) toastAt = millis();
  settingsFromMenu(S, before, menu, saveSetting);
  if (menu.val[SET_BT] != before.val[SET_BT]) { const char b[2] = {(char)('0' + menu.val[SET_BT]), 0}; saveSetting("bton", b); }
  if ((menu.sf != before.sf || menu.bwi != before.bwi || menu.freq != before.freq) && radioState == RADIOLIB_ERR_NONE && !voiceOn) {
    const int st = radioRetune(S);
    Serial.printf("radio: %.4f MHz SF%d BW%g (%d)\n", S.freqMHz, S.sf, (double)S.bwKHz, st);
    if (st != RADIOLIB_ERR_NONE) radioState = st;
  }
  msgFillView();                                            // another message may be in hand now
  drawScreen(newFrame, menu, view);
  if (moved && animate) slide(); else push(newFrame);
  if (menu.autoBeacon && !before.autoBeacon) beacon.start(millis());
  if (in == IN_SELECT && before.sc == SC_BEACON && menu.sc == SC_TOAST) sendBeacon(false);
  if (in == IN_SELECT && before.sc == SC_CONFIRM && menu.sc == SC_TOAST) { msgReply(!overUsb); toastAt = millis(); redraw(); }
}
static void dumpScreen() {                  // for screenshots: 1024 bytes as hex
  Serial.print("SCREEN ");
  for (int i = 0; i < 1024; i++) Serial.printf("%02x", newFrame.getBuffer()[i]);
  Serial.println();
}

void setup() {
  const int low[] = {PIN_FAN, PIN_LED};                                      // fan off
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
  msgBegin();
  radioState = radioListen(S);
  Serial.printf("%s, radio: %s (%d), %.4f MHz SF%d BW%g\n", FW_VERSION, radioState == 0 ? "listening" : "FAILED", radioState, S.freqMHz, S.sf, (double)S.bwKHz);
  if (menu.autoBeacon) beacon.start(millis());                                // it was on when last used: on again
  if (!strcmp(S.call, "N0CALL")) {          // a new unit: say how. Wi-Fi setup is not opened by itself, because Bluetooth is off while it is up
    snprintf(view.tx1, sizeof view.tx1, "Set a call sign"); snprintf(view.tx2, sizeof view.tx2, "Use the phone app"); menu.notice(T_PHONE, SC_HOME); toastAt = millis();
  }
  redraw();
}

static void command(char *c) {               // USB commands, one per line
  if (!strcmp(c, "m")) { wake(); menu.popup(); redraw(); }
  else if (!strcmp(c, "n") || !strcmp(c, "e") || !strcmp(c, "b") || !strcmp(c, "h")) {   // next, select, back, home: for testing over USB
    wake(); overUsb = true; act(*c == 'n' ? IN_NEXT : *c == 'e' ? IN_SELECT : *c == 'b' ? IN_BACK : IN_HOME, false); overUsb = false;
  }
  else if (!strcmp(c, "p")) { redraw(); dumpScreen(); }
  else if (!strcmp(c, "s")) { slideStep = slideStep >= 32 ? 4 : slideStep * 2; Serial.printf("slide step %d px\n", slideStep); }
  else if (!strcmp(c, "g")) Serial.printf("gps: %lu bytes, %lu lines, %lu bad, %lu satellite lists, fix %d, used %d of %d\n",
                                          (unsigned long)gpsBytes, gps.lines, gps.bad, sats.sentences, view.fix, view.used, view.inView);
  else if (!strcmp(c, "a")) Serial.printf("auto %d, sent %d (%lu s ago), %lu for turns, gps steady %d, speed %.0f km/h, moving every %lu s, standing every %lu s\n",
      menu.autoBeacon, sentAny, sentAny ? (unsigned long)((millis() - lastSentAt) / 1000) : 0, (unsigned long)turnBeacons, fixGate.beaconOk(),
      beacon.speedKmh, (unsigned long)(beacon.movingIntervalMs() / 1000), (unsigned long)(beacon.stationaryMs / 1000));
  else if (!strcmp(c, "t")) { bleInfo(); Serial.printf("stack never used: %u B\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr)); }
  else if (!strcmp(c, "mc")) { M.m.clear(); M.changed = true; replySeq = 0; Serial.println("messages cleared"); redraw(); }
  else if (!strcmp(c, "v")) Serial.printf("temp %.1f C (%lu mV), fan %s%s, battery %.2f V\n", boardTemp(), (unsigned long)analogReadMilliVolts(PIN_NTC), thermal.fan ? "on" : "off", thermal.hot ? ", hot" : "", battVolts());
  else if (!strcmp(c, "c")) Serial.printf("settings: %s, symbol table '%c' code '%c', path %s, comment \"%s\"\n", S.call, S.table, S.sym, S.path, S.comment);
  else if (!strcmp(c, "z")) Serial.printf("power saving %d: screen %s, radio %s, gps %s, %lu sleeps, last refix %lu ms\n", menu.val[SET_SAVING], screenOff ? "off" : "on",
      rxNap && rxDutyPlan(S.sf, S.bwKHz, loraPreamble(S.sf), RXD_MIN_SYMBOLS, 5000).usable ? "napping" : "listening", gpsAsleep ? "off" : "on", (unsigned long)gpsSleeps, (unsigned long)gpsRefixMs);
  else if (!strncmp(c, "x ", 2)) packet((const uint8_t *)c + 2, strcspn(c + 2, "{"), -101, 4);   // a made-up packet, for testing (no message number: never acked)
  else if (!strncmp(c, "power ", 6) && c[6] >= '0' && c[6] <= '2' && !c[7]) {       // 0 Low, 1 Medium, 2 High
    menu.val[SET_POWER] = c[6] - '0'; saveSetting("tbpwr", c + 6); Serial.printf("power level %c saved\n", c[6]); redraw();
  }
  else if (!strcmp(c, "l")) {
    Serial.printf("radio %d, %lu good, %lu damaged\n", radioState, (unsigned long)rxGood, (unsigned long)rxBad);
    for (const Station &t : stations) if (t.used) Serial.printf("  %-9s rssi %.0f snr %+.1f, %lu s ago, %u packets%s%s\n", t.call, t.rssi, t.snr,
                                                             (unsigned long)((millis() - t.heard) / 1000), t.count, t.via[0] ? " via " : "", t.via);
  }
  else if (!strncmp(c, "call ", 5)) {
    std::string v = settings_detail::upper(settings_detail::trim(c + 5));
    if (!settingsValidCall(v)) Serial.println("call sign: use letters and digits like W1AW-7 (SSID 0-15)");
    else { strcpy(S.call, v.c_str()); saveSetting("call", S.call); Serial.printf("call sign saved: %s\n", S.call); redraw(); }
  }
}

void loop() {
  uint32_t now = millis();
  readGps();
  setupFollow();
  setBrightness(menu.sc == SC_VALUE && menu.set == SET_BRIGHT ? menu.pick : menu.val[SET_BRIGHT]);
  bleFollow();
  thermalTick(millis());
  static const int ANTENNA_DBM[3] = {10, 22, 30};
  lacfTx.station(S.txLacf, 1, S.sf, S.bwKHz, ANTENNA_DBM[thermalLevel(thermal, menu.val[SET_POWER])], S.freqMHz);
  if (!setupOn) { readRadio(); if (!voiceOn) { beaconTick(); msgTick(); } }
  const bool saving = menu.val[SET_SAVING] == 1 && screenOff && !setupOn;
  gpsSaveTick(saving);
  if (saving != rxNap) { rxNap = saving; if (!setupOn && radioState == RADIOLIB_ERR_NONE) radioRx(); }
  static bool usbWas = true;                                                 // plugging into a computer wakes the display
  const bool usb = Serial.isPlugged();
  if (usb && !usbWas) { const bool dark = screenOff; wake(); if (dark) redraw(); }
  usbWas = usb;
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
  if (gpsAsleep) tries = 0;
  if (!gpsAsleep && !sats.sentences && tries < 6 && millis() - asked >= 5000) { asked = millis(); tries++; gpsSetOutput(); }

  static uint32_t tick = 0;                                                  // the live screens follow the GPS
  if (!screenOff && millis() - tick >= 1000) { tick = millis(); if (menu.sc == SC_HOME || menu.sc == SC_GPS || menu.sc == SC_STATIONS) redraw(); }
  const int offSec = DISPLAY_SEC[menu.val[SET_DISPLAY]];
  if (menu.sc == SC_HEARD && millis() - heardAt >= HEARD_MS) {
    menu.sc = menu.from;
    if (heardInDark) { heardInDark = false; screenOff = true; oled.oled_command(SH110X_DISPLAYOFF); } else redraw();
  }
  if (!screenOff && menu.sc != SC_HEARD && offSec && millis() - usedAt >= (uint32_t)offSec * 1000) { screenOff = true; oled.oled_command(SH110X_DISPLAYOFF); }

  static char cmd[128]; static size_t n = 0;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\n' || c == '\r') { cmd[n] = 0; n = 0; if (cmd[0]) command(cmd); }
    else if (n < sizeof cmd - 1) cmd[n++] = c;
  }
  delay(5);
}
