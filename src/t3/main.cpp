// LilyGO T3 v1.6.1, first stage: listens on the LoRa APRS channel and shows what it hears. It does not transmit.
// The settings are the pager's (settings_core.h), in the same flash namespace.
#include <Arduino.h>
#include <Preferences.h>
#include <string>
#include "../aprs.h"
#include "../messaging.h"
#include "radio.h"
#include "screens.h"

static const char *const VERSION = "t3 0.1";
static const int PIN_BATT = 35;                          // the cell through a half divider
static const uint32_t CARD_MS = 10000, DIM_MS = 60000, START_MS = 2500;

static PagerSettings S;
static int radioState = -1;
static unsigned long rxGood = 0, rxBad = 0;
static uint32_t cardAt = 0, usedAt = 0, drawnAt = 0;
static bool card = false, dim = false;
static float volts = -1;

static void loadSettings() {
  Preferences p; p.begin("pgr-aprs", true); std::string err; PagerSettings x;
  if (settingsLoad([&](const char *k, std::string &v) { if (!p.isKey(k)) return false; v = p.getString(k, "").c_str(); return true; }, x, err)) S = x;
  else Serial.printf("saved settings not used: %s\n", err.c_str());
  p.end();
}
static float battVolts() {
  uint32_t mv = 0; for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(PIN_BATT);
  return mv / 16 * 2 / 1000.0f;
}
static void wake() { usedAt = millis(); if (dim) { dim = false; oled.dim(false); } }
static void normal() { card = false; showNormal(S, volts, rxGood, radioState == RADIOLIB_ERR_NONE); drawnAt = millis(); }

static void packet(const uint8_t *d, size_t n, float rssi, float snr) {
  const size_t skip = n > 3 && d[0] == 0x3C ? 3 : 0;
  const char *t = (const char *)d + skip; const size_t tn = n - skip;
  char shown[200]; size_t k = 0; for (size_t i = 0; i < tn && k < sizeof shown - 1; i++) shown[k++] = t[i] >= 32 && t[i] < 127 ? t[i] : '.'; shown[k] = 0;
  Serial.printf("rx rssi=%.0f snr=%.1f (%u bytes): %s\n", rssi, snr, (unsigned)n, shown);
  const char *gt = strchr(shown, '>'), *colon = strchr(shown, ':');
  if (!gt || !colon || gt > colon || gt == shown || gt - shown > 9) return;
  rxGood++; wake(); card = true; cardAt = millis();
  const msg::Parsed pm = msg::parse(t, tn);
  if (pm.kind == msg::K_MESSAGE && !strcasecmp(pm.to, S.call)) { showMessage(pm.from, pm.text.c_str()); return; }
  char call[10]; memcpy(call, shown, gt - shown); call[gt - shown] = 0;
  AprsPos pos; const char *says = colon + 1;
  if (aprsParse(d, n, pos)) says = pos.comment;
  showHeard(call, rssi, snr, says);
}
static void readRadio() {
  if (!rxFlag) return;
  rxFlag = false;
  uint8_t d[256]; const size_t n = radio.getPacketLength();
  const int st = n && n < sizeof d ? radio.readData(d, n) : RADIOLIB_ERR_PACKET_TOO_LONG;
  const float rssi = radio.getRSSI(), snr = radio.getSNR();
  radio.startReceive();
  if (st == RADIOLIB_ERR_NONE) { d[n] = 0; packet(d, n, rssi, snr); }
  else if (n) rxBad++;
}
static void info() {
  Serial.printf("%s, call %s, radio %d, %.4f MHz SF%d %gk, good %lu, bad %lu, battery %.2f V, free memory %u B\n", VERSION, S.call, radioState,
                S.freqMHz, S.sf, (double)S.bwKHz, rxGood, rxBad, volts, (unsigned)ESP.getFreeHeap());
}
void setup() {
  Serial.begin(115200);
  loadSettings();
  Wire.begin(PIN_SDA, PIN_SCL);
  if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C)) Serial.println("no display at 0x3C");
  oled.setTextWrap(false);
  showStart(S, VERSION);
  radioState = radioListen(S);
  delay(START_MS);
  volts = battVolts(); usedAt = millis(); normal(); info();
}
void loop() {
  readRadio();
  if (Serial.available() && Serial.read() == 'i') info();
  const uint32_t now = millis();
  if (card && now - cardAt >= CARD_MS) normal();
  if (!card && now - drawnAt >= 5000) { volts = volts * 0.8f + battVolts() * 0.2f; normal(); }
  if (!dim && now - usedAt >= DIM_MS) { dim = true; oled.dim(true); }
  delay(2);
}
