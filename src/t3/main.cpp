// LilyGO T3 v1.6.1: listens on the LoRa APRS channel, shows what it hears and gives it to a paired phone,
// and sends what the phone asks: its packets, and a beacon at the phone's position.
// The settings are the pager's (settings_core.h), in the same flash namespace.
#include <Arduino.h>
#include <Preferences.h>
#include <string>
#include "../aprs.h"
#include "../beacontext.h"
#include "../geo.h"
#include "../messaging.h"
#include "radio.h"
#include "screens.h"
#include "link.h"
#include "phone.h"
#include "voice.h"

static const char *const VERSION = "t3 0.4";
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

static void loadSettings() {
  Preferences p; p.begin("pgr-aprs", true); std::string err; PagerSettings x;
  if (settingsLoad([&](const char *k, std::string &v) { if (!p.isKey(k)) return false; v = p.getString(k, "").c_str(); return true; }, x, err)) S = x;
  else Serial.printf("saved settings not used: %s\n", err.c_str());
  const double mhz = p.getString("vmhz", "433.2").toDouble(); if (loraFreqOk(mhz)) voiceMHz = loraFreqSnap(mhz);
  myPos = p.isKey("t3lat") && p.isKey("t3lon");
  if (myPos) { myLat = p.getString("t3lat", "0").toDouble(); myLon = p.getString("t3lon", "0").toDouble(); }
  if (!p.isKey("txdbm")) S.txDbm = T3_DEFAULT_DBM;
  p.end();
}
static float battVolts() {
  uint32_t mv = 0; for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(PIN_BATT);
  return mv / 16 * 2 / 1000.0f;
}
static void wake() { usedAt = millis(); if (dim) { dim = false; oled.dim(false); } }
static void normal() { card = false; showNormal(S, volts, rxGood, radioState == RADIOLIB_ERR_NONE, blePhone()); drawnAt = millis(); }

static void packet(const uint8_t *d, size_t n, float rssi, float snr) {
  const size_t skip = n > 3 && d[0] == 0x3C ? 3 : 0;
  const char *t = (const char *)d + skip; const size_t tn = n - skip;
  char shown[200]; size_t k = 0; for (size_t i = 0; i < tn && k < sizeof shown - 1; i++) shown[k++] = t[i] >= 32 && t[i] < 127 ? t[i] : '.'; shown[k] = 0;
  Serial.printf("rx rssi=%.0f snr=%.1f (%u bytes): %s\n", rssi, snr, (unsigned)n, shown);
  const char *gt = strchr(shown, '>'), *colon = strchr(shown, ':');
  if (!gt || !colon || gt > colon || gt == shown || gt - shown > 9) return;
  bleForward(d, n);
  rxGood++; wake(); card = true; cardAt = millis();
  const msg::Parsed pm = msg::parse(t, tn);
  if (pm.kind == msg::K_MESSAGE && !strcasecmp(pm.to, S.call)) { showMessage(pm.from, pm.text.c_str()); return; }
  char call[10]; memcpy(call, shown, gt - shown); call[gt - shown] = 0;
  AprsPos pos; const char *says = colon + 1;
  char where[24] = "";
  if (aprsParse(d, n, pos)) {
    says = pos.comment;
    if (myPos) {
      const double mi = geoDistKm(myLat, myLon, pos.lat, pos.lon) / 1.609344, deg = geoBearing(myLat, myLon, pos.lat, pos.lon);
      snprintf(where, sizeof where, mi < 10 ? "%.1f mi %s %03d" : "%.0f mi %s %03d", mi, geoCompass(deg), (int)(deg + 0.5) % 360);
    }
  }
  Serial.printf("  %s %s\n", call, where);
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
  if (st == RADIOLIB_ERR_NONE) { d[n] = 0; packet(d, n, rssi, snr); }
  else if (n) rxBad++;
}
static void info() {
  Serial.printf("%s, call %s, radio %d, %.4f MHz SF%d %gk, good %lu, bad %lu, sent %lu, %d dBm, battery %.2f V, free memory %u B\n", VERSION, S.call, radioState,
                S.freqMHz, S.sf, (double)S.bwKHz, rxGood, rxBad, (unsigned long)sent, S.txDbm, volts, (unsigned)ESP.getFreeHeap());
}
static void sentCard(const uint8_t *f, size_t len) { sent++; bleLim.note(millis()); bleForward(f, len); wake(); }
// The phone's BEACON button. Only at a position the phone gave in the last two minutes, or one stored over USB.
static std::string beaconNow() {
  if (S.bleTx == ax::TX_OFF) return "Not sent: Apps may transmit is Nothing";
  if (voiceOn) return "Not sent: voice is on";
  if (radioState != RADIOLIB_ERR_NONE) return "Not sent: radio not found";
  if (!strcmp(S.call, "N0CALL")) return "Not sent: set a call sign";
  if (!myPos || (posAt && millis() - posAt > 120000)) return "Not sent: no position from the phone yet";
  if (!bleLim.allow(millis())) return "Not sent: too many in a minute";
  uint8_t f[200];
  const size_t len = aprsBuildBeacon(f, sizeof f, S.call, "APZPGR", S.path, myLat, myLon, S.table, S.sym, S.comment);
  const int st = len ? radioSend(f, len, S.txDbm) : -1;
  Serial.printf("beacon: %u bytes, result %d\n", (unsigned)len, st);
  if (st == RADIO_BUSY) return "Not sent: channel busy";
  if (st != 0) return "Not sent: radio error " + std::to_string(st);
  sentCard(f, len);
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
  const int st = radioSend(f, tn + 3, S.txDbm);
  if (st == RADIO_BUSY && ++busy < 5) { busyAt = millis(); return; }
  Serial.printf("ble: from the phone, %s: %.*s\n", st == 0 ? "sent" : "NOT sent", (int)tn, t);
  if (st == 0) sentCard(f, tn + 3);
  blePq.pop(); busy = 0;
}
// What the phone asks: G settings, P change them, L battery, B beacon, F where the phone is ("lat<tab>lon").
static void phoneCommand(const uint8_t *p, size_t l) {
  const std::string rest((const char *)p + 1, l - 1);
  if (p[0] == 'V' || p[0] == 'T') { voicePhone(p, l, S, radioState == RADIOLIB_ERR_NONE); if (p[0] == 'V' && !voiceOn && card) normal(); }
  else if (p[0] == 'F') {
    double la, lo;
    if (sscanf(rest.c_str(), "%lf\t%lf", &la, &lo) == 2 && la >= -90 && la <= 90 && lo >= -180 && lo <= 180) { myLat = la; myLon = lo; myPos = true; posAt = millis(); }
  } else if (p[0] == 'L') {
    if (volts > 2.5f) { int pct = (int)((volts - 3.3f) / 0.9f * 100); bleTell('L', std::to_string(pct < 0 ? 0 : pct > 100 ? 100 : pct)); }
  } else if (p[0] == 'B') bleTell('M', beaconNow());
  else if (p[0] == 'P') {
    Preferences pr; pr.begin("pgr-aprs", false); std::string err;
    const bool ok = phoneApply(rest, S, voiceMHz, err, [&](const char *k, const char *v) { pr.putString(k, v); });
    pr.end();
    if (!ok) { bleTell('E', err); return; }
    if (radioState == RADIOLIB_ERR_NONE) { if (voiceOn) voiceRadio(); else { radio.standby(); radioState = radioListen(S); } }
    bleTell('C', phoneText(S, voiceMHz)); wake(); normal();
  } else if (p[0] == 'G') bleTell('C', phoneText(S, voiceMHz));
}
static void pairing() {
  if (blePairing && !pairShown) { pairShown = true; wake(); card = true; cardAt = millis(); showPairing(blePass); }
  if (blePairResult) { pairShown = false; if (blePairResult == 2 && blePhone()) bleSrv->disconnect(bleSrv->getConnId()); blePairResult = 0; normal(); }
}
// USB: "i" reports; "p <lat> <lon>" stores a fixed position; "p off" forgets it.
static void command(char *c) {
  double la, lo;
  if (c[0] == 'i') { info(); return; }
  if (c[0] != 'p') return;
  Preferences p; p.begin("pgr-aprs", false);
  if (!strcmp(c, "p off")) { p.remove("t3lat"); p.remove("t3lon"); myPos = false; Serial.println("position forgotten"); }
  else if (sscanf(c + 1, "%lf %lf", &la, &lo) == 2 && la >= -90 && la <= 90 && lo >= -180 && lo <= 180) {
    p.putString("t3lat", String(la, 5)); p.putString("t3lon", String(lo, 5)); myLat = la; myLon = lo; myPos = true;
    Serial.printf("position %.5f %.5f stored\n", la, lo);
  } else Serial.println("p <lat> <lon>, or p off");
  p.end();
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
  delay(START_MS);
  volts = battVolts(); usedAt = millis(); normal(); info();
}
void loop() {
  readRadio();
  serialIn();
  bleTick();
  pairing();
  sendWaiting();
  voiceTick(S);
  const uint32_t now = millis();
  if (card && now - cardAt >= CARD_MS) normal();
  if (!card && now - drawnAt >= 5000) { volts = volts * 0.8f + battVolts() * 0.2f; normal(); }
  if (!dim && now - usedAt >= DIM_MS) { dim = true; oled.dim(true); }
  delay(2);
}
