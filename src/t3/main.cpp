// LilyGO T3 v1.6.1: listens on the LoRa APRS channel, shows what it hears and gives it to a paired phone,
// and sends what the phone asks: its packets, and a beacon at the phone's position. As a fixed station (station.h) it also
// beacons from a set place, digipeats and gates to APRS-IS over Wi-Fi, with no phone.
// The settings are the pager's (settings_core.h), in the same flash namespace.
#include <Arduino.h>
#include <Preferences.h>
#include <string>
#include "../bleversion.h"
#include "../aprs.h"
#include "../beacontext.h"
#include "../digipeat.h"
#include "../geo.h"
#include "../messaging.h"
#include "radio.h"
#include "screens.h"
#include "link.h"
#include "phone.h"
#include "voice.h"
#include "net.h"
#include "setup.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);       // the LACF codec needs about 10 K of stack; the usual 8 K overflows

static const char *const VERSION = FW_VERSION;          // from git (tools/version_flag.py)
static const int PIN_BATT = 35;                          // the cell through a half divider
static const uint32_t CARD_MS = 10000, DIM_MS = 60000, START_MS = 2500;

static PagerSettings S;
static int radioState = -1;
static unsigned long rxGood = 0, rxBad = 0;
static uint32_t cardAt = 0, usedAt = 0, drawnAt = 0;
static bool card = false, dim = false, pairShown = false;
static float volts = -1;
static double myLat = 0, myLon = 0;                      // a fixed position, set over USB until the phone sends one
static bool myPos = false;
static uint32_t posAt = 0, sent = 0;                      // when the phone last said where it is
static Station st;
static dg::Digi digi;
static gate::Heard heardRf;
static bl::SendLimiter netLim;                            // from the internet to the air: 8 a minute
static uint32_t beaconAt = 30000;                         // the fixed beacon: first half a minute after power-on

static void loadSettings() {
  Preferences p; p.begin("pgr-aprs", true); std::string err; PagerSettings x;
  if (settingsLoad([&](const char *k, std::string &v) { if (!p.isKey(k)) return false; v = p.getString(k, "").c_str(); return true; }, x, err)) S = x;
  else Serial.printf("saved settings not used: %s\n", err.c_str());
  const double mhz = p.getString("vmhz", "433.2").toDouble(); if (loraFreqOk(mhz)) voiceMHz = loraFreqSnap(mhz);
  if (!stationParse([&](const char *k, std::string &v) {
        const std::string key = !strcmp(k, "fixlat") ? "t3lat" : !strcmp(k, "fixlon") ? "t3lon" : std::string("t3") + k;
        if (!p.isKey(key.c_str())) return false; v = p.getString(key.c_str(), "").c_str(); return true; }, st, err))
    Serial.printf("saved station settings not used: %s\n", err.c_str());
  S.digiMode = st.digi;
  if (!strcmp(S.comment, "T-LoRa Pager")) strcpy(S.comment, "LilyGO T3");           // an early T3 took the pager's default, and kept it
  if (!p.isKey("txdbm")) S.txDbm = T3_DEFAULT_DBM;
  p.end();
}
static float battVolts() {
  uint32_t mv = 0; for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(PIN_BATT);
  return mv / 16 * 2 / 1000.0f;
}
static void wake() { usedAt = millis(); if (dim) { dim = false; oled.dim(false); } }
static void normal() {
  char doing[16] = ""; snprintf(doing, sizeof doing, "%s%s", st.digi ? " DIGI" : "", !st.igate || st.bleOnly ? "" : isUp ? " IGATE" : " no-net");
  card = false; showNormal(S, volts, rxGood, radioState == RADIOLIB_ERR_NONE, blePhone(), doing, setupOn ? apName : nullptr, apPass); drawnAt = millis();
}
static bool haveCall() { return strcmp(S.call, "N0CALL") != 0; }
// Where this station is, for distances: the phone's word if it is fresh, else the fixed place.
static bool whereAmI(double &la, double &lo) {
  if (myPos && (!posAt || millis() - posAt < 120000)) { la = myLat; lo = myLon; return true; }
  if (st.have) { la = st.lat; lo = st.lon; return true; }
  return false;
}

// lacf/lacfN: the frame as received when it came as LACF (d is then the text it decodes to).
static void packet(const uint8_t *d, size_t n, float rssi, float snr, const uint8_t *lacf = nullptr, size_t lacfN = 0, float offsetHz = 0) {
  const size_t skip = n > 3 && d[0] == 0x3C ? 3 : 0;
  const char *t = (const char *)d + skip; const size_t tn = n - skip;
  char shown[200]; size_t k = 0; for (size_t i = 0; i < tn && k < sizeof shown - 1; i++) shown[k++] = t[i] >= 32 && t[i] < 127 ? t[i] : '.'; shown[k] = 0;
  Serial.printf("rx rssi=%.0f snr=%.1f (%u bytes): %s\n", rssi, snr, (unsigned)n, shown);
  const char *gt = strchr(shown, '>'), *colon = strchr(shown, ':');
  if (!gt || !colon || gt > colon || gt == shown || gt - shown > 9) return;
  bleForward(d, n);
  char from[10]; memcpy(from, shown, gt - shown); from[gt - shown] = 0;
  heardRf.note(from, millis());
  if (st.igate && haveCall()) { std::string line; if (gate::toIs(t, tn, S.call, line)) isSend(line); }
  if (st.digi && haveCall()) {
    digi.heard(d, n);
    AprsPos dp; const bool hasPos = aprsParse(d, n, dp);
    const dg::Why w = digi.consider(d, n, S.call, (dg::Mode)st.digi, S.digiMoving, S.moveMetres, hasPos, hasPos ? dp.lat : 0, hasPos ? dp.lon : 0, millis(), esp_random() & 0xFFFF);
    if (w != dg::OK) Serial.printf("digi: not repeated: %s\n", dg::whyText(w));
    else if (lacf) digi.keepOrigin(lacf, lacfN, rssi, snr, offsetHz, millis());
  }
  rxGood++; wake(); card = true; cardAt = millis();
  const msg::Parsed pm = msg::parse(t, tn);
  if (pm.kind == msg::K_MESSAGE && !strcasecmp(pm.to, S.call)) { showMessage(pm.from, pm.text.c_str()); return; }
  char call[10]; memcpy(call, shown, gt - shown); call[gt - shown] = 0;
  AprsPos pos; const char *says = colon + 1;
  char where[24] = "";
  if (aprsParse(d, n, pos)) {
    says = pos.comment;
    double la, lo;
    if (whereAmI(la, lo)) {
      const double mi = geoDistKm(la, lo, pos.lat, pos.lon) / 1.609344, deg = geoBearing(la, lo, pos.lat, pos.lon);
      snprintf(where, sizeof where, mi < 10 ? "%.1f mi %s %03d" : "%.0f mi %s %03d", mi, geoCompass(deg), (int)(deg + 0.5) % 360);
    }
  }
  Serial.printf("  %s %s\n", call, where);
  if (setupOn) return;                                   // the setup network's name and password stay up: they have to be typed
  showHeard(call, rssi, snr, where, says);
}
static void readRadio() {
  if (!rxFlag) return;
  rxFlag = false;
  uint8_t d[256]; const size_t n = radio.getPacketLength();
  const int st = n && n < sizeof d ? radio.readData(d, n) : RADIOLIB_ERR_PACKET_TOO_LONG;
  const float rssi = radio.getRSSI(), snr = radio.getSNR();
  radio.startReceive();
  if (voiceOn) {                                          // on the voice channel; a damaged error-corrected packet is for the phone to repair
    const bool damaged = st == RADIOLIB_ERR_CRC_MISMATCH && (n == vm::EC_BYTES || n == vm::EC_BYTES + 1);
    if (st == RADIOLIB_ERR_NONE || damaged) { wake(); card = true; cardAt = millis(); voicePacket(d, n, rssi, snr, damaged); }
    return;
  }
  if (st == RADIOLIB_ERR_NONE && lacfrx::isLacf(d, n)) {
    static char text[600]; const float fo = radio.getFrequencyError(); const int tn = lacfrx::toText(d, n, text, sizeof text);
    if (tn > 0) packet((const uint8_t *)text, tn, rssi, snr, d, n, fo);
    else { rxBad++; Serial.printf("lacf: frame dropped: %s\n", hb3_reason(tn)); }
  } else if (st == RADIOLIB_ERR_NONE) { d[n] = 0; packet(d, n, rssi, snr); }
  else if (n) rxBad++;
}
static void info() {
  Serial.printf("%s, call %s, radio %d, %.4f MHz SF%d %gk, good %lu, bad %lu, sent %lu, %d dBm, battery %.2f V, free memory %u B, lowest %u B\n", VERSION, S.call, radioState,
                S.freqMHz, S.sf, (double)S.bwKHz, rxGood, rxBad, (unsigned long)sent, S.txDbm, volts, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  Serial.printf("ble: advertising %d, phone %d, setup network %d\n", NimBLEDevice::getAdvertising()->isAdvertising(), blePhone(), setupOn);
  Serial.printf("digi %d (repeated %lu), igate %d %s (sent %lu), Wi-Fi %s, fixed beacon %d\n", st.digi, (unsigned long)digi.repeated, st.igate, isUp ? "up" : "down", (unsigned long)isSent,
                WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "not joined", st.fix);
}
static void sentCard(const uint8_t *f, size_t len) { sent++; bleForward(f, len); wake(); }       // the phone's limit counts only what the phone sends
// The phone's BEACON button. Only at a position the phone gave in the last two minutes, or one stored over USB.
static std::string beaconNow() {
  if (S.bleTx == ax::TX_OFF) return "Not sent: Apps may transmit is Nothing";
  if (voiceOn) return "Not sent: voice is on";
  if (radioState != RADIOLIB_ERR_NONE) return "Not sent: radio not found";
  if (!haveCall()) return "Not sent: set a call sign";
  double la, lo;
  if (!whereAmI(la, lo)) return "Not sent: no position from the phone yet";
  if (!bleLim.allow(millis())) return "Not sent: too many in a minute";
  uint8_t f[200];
  const size_t len = aprsBuildBeacon(f, sizeof f, S.call, "APZPGR", S.path, la, lo, S.table, S.sym, S.comment);
  const int st = len ? radioSendAprs(f, len, S.txDbm) : -1;
  Serial.printf("beacon: %u bytes, result %d\n", (unsigned)len, st);
  if (st == RADIO_BUSY) return "Not sent: channel busy";
  if (st != 0) return "Not sent: radio error " + std::to_string(st);
  bleLim.note(millis()); sentCard(f, len);
  return "Beacon sent";
}
static void phonePacket(const uint8_t *p, size_t l) {
  static char t[400]; const size_t tn = ax::ax25ToTnc2(p, l, t, sizeof t);
  const ax::Verdict v = tn ? ax::phoneMayTransmit((ax::PhoneTx)S.bleTx, S.call, t, tn) : ax::V_NOT_PACKET;
  if (v != ax::V_OK) { Serial.printf("ble: refused: %s\n", ax::verdictText(v)); return; }
  if (!blePq.push(t, tn)) Serial.println("ble: too many waiting; dropped");
}
// One of the phone's packets on the air, when the channel and the limit allow it; a busy channel is tried again 5 times.
static void sendWaiting() {
  static uint32_t busyAt = 0; static int busy = 0;
  const char *t; size_t tn;
  if (voiceOn || !blePq.peek(t, tn) || radioState != RADIOLIB_ERR_NONE || !bleLim.allow(millis()) || (busy && millis() - busyAt < 3000)) return;
  static uint8_t f[270]; f[0] = 0x3C; f[1] = 0xFF; f[2] = 0x01; memcpy(f + 3, t, tn);
  const int st = radioSendAprs(f, tn + 3, S.txDbm);
  if (st == RADIO_BUSY && ++busy < 5) { busyAt = millis(); return; }
  Serial.printf("ble: from the phone, %s: %.*s\n", st == 0 ? "sent" : "NOT sent", (int)tn, t);
  if (st == 0) { bleLim.note(millis()); sentCard(f, tn + 3); }
  blePq.pop(); busy = 0;
}
// The fixed station's own work: its beacon, the repeats that are due, and messages coming back from APRS-IS.
static void fixedTick() {
  static bool wasUp = false;
  if (isUp != wasUp) { wasUp = isUp; if (!card) normal(); }
  if (radioState != RADIOLIB_ERR_NONE || voiceOn || !haveCall()) { digi.clear(); return; }
  if (st.fix && st.have && (int32_t)(millis() - beaconAt) >= 0) {
    static uint8_t f[200];
    const size_t len = aprsBuildBeacon(f, sizeof f, S.call, "APZPGR", S.path, st.lat, st.lon, S.table, S.sym, S.comment);
    const int r = len ? radioSendAprs(f, len, S.txDbm) : -1;
    Serial.printf("fixed beacon: result %d\n", r);
    beaconAt = millis() + (r == RADIO_BUSY ? 10000UL : (uint32_t)st.fixMin * 60000UL);
    if (r == 0) {
      sentCard(f, len);
      static uint8_t g[200]; const size_t gl = aprsBuildBeacon(g, sizeof g, S.call, "APZPGR", "TCPIP*", st.lat, st.lon, S.table, S.sym, S.comment);
      if (st.igate && gl > 3) isSend(std::string((const char *)g + 3, gl - 3));         // the iGate puts itself on the map
    }
  }
  if (st.digi) if (dg::Job *j = digi.due(millis())) {
    static uint8_t rep[256]; const uint8_t *air = (const uint8_t *)j->text; size_t airN = j->len;
    if (j->originN) {                                      // it came as LACF: it is repeated as LACF, or not at all
      const uint32_t held = millis() - j->heardAt + radio.getTimeOnAir(j->originN + 9) / 1000;
      airN = lacfrx::repeat(j->origin, j->originN, air, j->len, S.call, {j->rssi, j->snr, j->offsetHz, j->heardAt}, held, S.sf, S.bwKHz, rep, sizeof rep);
      air = rep;
    }
    if (!airN) { Serial.println("digi: this LACF frame cannot be repeated"); digi.drop(j); return; }
    const int r = radioSend(air, airN, S.txDbm);
    Serial.printf("digi: %s: %s\n", r == 0 ? "repeated" : r == RADIO_BUSY ? "busy" : "FAILED", j->text + 3);
    if (r == 0) { sentCard((const uint8_t *)j->text, j->len); digi.sent(j, millis()); } else digi.busy(j, millis(), esp_random() & 0xFFFF);
  }
  static IsIn m;
  if (isInQ && xQueueReceive(isInQ, &m, 0) == pdTRUE && st.igate && st.toRf) {
    std::string out;
    if (gate::toRf(m.line, S.call, "APZPGR", heardRf, millis(), out) && netLim.allow(millis())) {
      static uint8_t f[260]; f[0] = 0x3C; f[1] = 0xFF; f[2] = 0x01; memcpy(f + 3, out.data(), out.size());
      const int r = radioSendAprs(f, out.size() + 3, S.txDbm);
      Serial.printf("igate: to RF, %s: %s\n", r == 0 ? "sent" : "NOT sent", out.c_str());
      if (r == 0) { netLim.note(millis()); sentCard(f, out.size() + 3); }
    }
  }
}
// Wi-Fi and APRS-IS as the settings now say.
static void netApply() {
  static std::string ssid, pass;
  const bool gating = st.igate && !st.bleOnly;
  if (st.bleOnly) setupStop();
  if (gating && !st.ssid.empty()) {
    if (st.ssid != ssid || st.pass != pass || !(WiFi.getMode() & WIFI_STA)) {
      ssid = st.ssid; pass = st.pass;
      WiFi.persistent(false); WiFi.enableSTA(true); WiFi.setSleep(true); WiFi.setAutoReconnect(true); WiFi.begin(ssid.c_str(), pass.c_str());
    }
  } else if (WiFi.getMode() & WIFI_STA) { WiFi.disconnect(); WiFi.enableSTA(false); ssid.clear(); }
  isUse(gating && haveCall(), st.server.c_str(), S.call);
  if (st.bleOnly && WiFi.getMode() != WIFI_OFF) WiFi.mode(WIFI_OFF);
}
static std::string webValue(const char *key) {
  if (stationKey(key)) return stationText(st, key);
  std::string v; return settingsText(S, key, v) ? v : std::string();
}
static bool applyAll(const std::string &text, std::string &err) {
  Preferences pr; pr.begin("pgr-aprs", false);
  const bool ok = phoneApply(text, S, voiceMHz, st, err, [&](const char *k, const char *v) { pr.putString(k, v); });
  pr.end();
  if (!ok) return false;
  if (radioState == RADIOLIB_ERR_NONE) { if (voiceOn) voiceRadio(); else { radio.standby(); radioState = radioListen(S); } }
  digi.clear(); beaconAt = millis() + 5000; netApply(); wake(); normal();
  return true;
}
// The settings, with how the station is doing.
static std::string settingsNow() {
  return phoneText(S, voiceMHz, st) + "wip=" + (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "") +
         "\nigst=" + (!st.igate || st.bleOnly ? "" : !isUp ? "not connected" : isVerified ? "connected" : "not verified") +
         "\nrpt=" + std::to_string(digi.repeated) + "\nigsent=" + std::to_string((uint32_t)isSent) + "\n";
}
// What the phone asks: G settings, P change them, L battery, B beacon, F where the phone is ("lat<tab>lon").
static void phoneCommand(const uint8_t *p, size_t l) {
  const std::string rest((const char *)p + 1, l - 1);
  if (p[0] == 'V' || p[0] == 'T') { voicePhone(p, l, S, radioState == RADIOLIB_ERR_NONE); if (p[0] == 'V' && !voiceOn && card) normal(); }
  else if (p[0] == 'Q') bleTell('Q', bleVersionText("t3", CAPS_T3, VERSION));
  else if (p[0] == 'F') {
    double la, lo;
    if (sscanf(rest.c_str(), "%lf\t%lf", &la, &lo) == 2 && la >= -90 && la <= 90 && lo >= -180 && lo <= 180) { myLat = la; myLon = lo; myPos = true; posAt = millis(); }
  } else if (p[0] == 'L') {
    if (volts > 2.5f) { int pct = (int)((volts - 3.3f) / 0.9f * 100); bleTell('L', std::to_string(pct < 0 ? 0 : pct > 100 ? 100 : pct)); }
  } else if (p[0] == 'B') bleTell('M', beaconNow());
  else if (p[0] == 'P') {
    std::string err;
    if (!applyAll(rest, err)) bleTell('E', err); else bleTell('C', settingsNow());
  } else if (p[0] == 'G') bleTell('C', settingsNow());
}
static void pairing() {
  if (blePairing && !pairShown) { pairShown = true; wake(); card = true; cardAt = millis(); showPairing(blePass); }
  if (blePairResult) { pairShown = false; if (blePairResult == 2) bleHangUp(); blePairResult = 0; normal(); }
}
// USB: "i" reports; "wifi on" ends Bluetooth only, for when the phone that set it isn't to hand.
static void command(char *c) {
  if (c[0] == 'i') info();
  else if (!strcmp(c, "lacf on") || !strcmp(c, "lacf off")) {                   // test branch: the setting without the setup page
    std::string err; if (applyAll(c[6] == 'n' ? "txlacf=1\n" : "txlacf=0\n", err)) Serial.printf("sending as LACF: %s\n", S.txLacf ? "on" : "off"); else Serial.println(err.c_str()); }
  else if (!strcmp(c, "wifi on")) { std::string err; if (applyAll("bleonly=0\n", err)) { setupStart(); Serial.println("Wi-Fi allowed again"); } else Serial.println(err.c_str()); }
}
static void serialIn() {
  static char line[64]; static size_t n = 0;
  while (Serial.available()) {
    const char c = (char)Serial.read();
    if (c == '\n' || c == '\r') { line[n] = 0; if (n) command(line); n = 0; }
    else if (n < sizeof line - 1) line[n++] = c;
  }
}
void setup() {
  Serial.begin(115200);
  loadSettings();
  Wire.begin(PIN_SDA, PIN_SCL);
  if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C)) Serial.println("no display at 0x3C");
  oled.setTextWrap(false);
  showStart(S, VERSION);
  radioState = radioListen(S);
  bleStart();
  isStart(); if (!st.bleOnly) setupStart(); netApply();
  delay(START_MS);
  volts = battVolts(); usedAt = millis(); normal(); info();
}
void loop() {
  readRadio();
  serialIn();
  bleTick();
  pairing();
  lacfTx.station(S.txLacf, !st.digi ? 1 : st.igate && !st.bleOnly ? 5 : 2, S.sf, S.bwKHz, S.txDbm, S.freqMHz);
  sendWaiting();
  voiceTick(S);
  fixedTick();
  if (setupTick() && !card) normal();
  const uint32_t now = millis();
  if (card && now - cardAt >= CARD_MS) normal();
  if (!card && now - drawnAt >= 5000) { volts = volts * 0.8f + battVolts() * 0.2f; normal(); }
  if (!dim && now - usedAt >= DIM_MS) { dim = true; oled.dim(true); }
  delay(2);
}
