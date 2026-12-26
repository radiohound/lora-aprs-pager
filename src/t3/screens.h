// What the OLED shows (mockups/step19-t3.png in the app's repository). No button: it changes by itself.
#pragma once
#include <Wire.h>
#include <Adafruit_SSD1306.h>

static const int PIN_SDA = 21, PIN_SCL = 22;
static Adafruit_SSD1306 oled(128, 64, &Wire, -1);

static void text(int y, const char *s, int size, bool middle = true, int x = 0) {
  oled.setTextSize(size); oled.setTextColor(SSD1306_WHITE);
  const int w = (int)strlen(s) * 6 * size;
  oled.setCursor(middle && w < 128 ? (128 - w) / 2 : x, y); oled.print(s);
}
static void bar(const char *left, const char *right) {
  oled.clearDisplay(); oled.fillRect(0, 0, 128, 11, SSD1306_WHITE);
  oled.setTextSize(1); oled.setTextColor(SSD1306_BLACK);
  oled.setCursor(2, 2); oled.print(left);
  oled.setCursor(126 - 6 * (int)strlen(right), 2); oled.print(right);
}
// Up to `lines` lines of 21 characters, broken at spaces where there is one.
static void wrapped(int y, const char *s, int lines) {
  for (int i = 0; i < lines && *s; i++, y += 10) {
    size_t n = strlen(s);
    if (n > 21) { n = 21; for (size_t k = 21; k > 8; k--) if (s[k] == ' ') { n = k; break; } }
    char line[22]; memcpy(line, s, n); line[n] = 0; text(y, line, 1, false);
    s += n; while (*s == ' ') s++;
  }
}
static void showStart(const PagerSettings &s, const char *version) {
  char f[20]; snprintf(f, sizeof f, "%.3f MHz", s.freqMHz);
  oled.clearDisplay(); text(4, "K6ATV Labs", 2); text(26, "LoRa APRS", 1); text(40, f, 1); text(53, version, 1); oled.display();
}
// doing: " DIGI IGATE" and the like. setup/pass: the setup network's, while it is up.
static void showNormal(const PagerSettings &s, float volts, unsigned long heard, bool radioOk, bool phone, const char *doing, const char *setup, const char *pass) {
  char batt[16] = "", f[12], line[24];
  if (volts > 2.5f) { int pct = (int)((volts - 3.3f) / 0.9f * 100); pct = pct < 0 ? 0 : pct > 100 ? 100 : pct; snprintf(batt, sizeof batt, "%.1fV %d%%", volts, pct); }
  bar(strcmp(s.call, "N0CALL") ? s.call : "NO CALL", batt);
  if (setup) {
    snprintf(line, sizeof line, "Wi-Fi  %s", setup); text(15, line, 1, false);
    snprintf(line, sizeof line, "pass   %s", pass); text(27, line, 1, false);
    text(39, "page   192.168.4.1", 1, false);
  } else {
    snprintf(f, sizeof f, "%.3f", s.freqMHz); text(17, f, 3);
    snprintf(line, sizeof line, "SF%d %gk%s", s.sf, (double)s.bwKHz, doing); text(42, line, 1);
  }
  if (radioOk) { snprintf(line, sizeof line, "heard %lu", heard); text(55, line, 1, false); }
  else text(55, "RADIO NOT FOUND", 1);
  if (radioOk && phone) text(55, "phone on", 1, false, 78);
  oled.display();
}
// where: distance and direction, "" when either position is unknown (then the signal-to-noise ratio is shown).
static void showHeard(const char *call, float rssi, float snr, const char *where, const char *says) {
  char r[12], line[24]; snprintf(r, sizeof r, "%.0f dBm", rssi); bar("HEARD", r);
  text(14, call, 2, false);
  if (*where) snprintf(line, sizeof line, "%s", where); else snprintf(line, sizeof line, "SNR %.1f dB", snr);
  text(33, line, 1, false);
  wrapped(45, says, 2); oled.display();
}
static void showPairing(uint32_t code) {
  char c[12]; snprintf(c, sizeof c, "%03lu %03lu", (unsigned long)(code / 1000), (unsigned long)(code % 1000));
  bar("PAIRING", ""); text(17, "Type this code", 1); text(34, c, 2); oled.display();
}
static void showVoice(const char *call, double mhz, float rssi) {
  char f[12], line[24]; snprintf(f, sizeof f, "%.3f", mhz); bar("LoRa VOICE", f);
  text(15, call, 2); snprintf(line, sizeof line, "talking  %.0f dBm", rssi); text(36, line, 1);
  const int lit = rssi < -130 ? 0 : rssi > -50 ? 20 : (int)((rssi + 130) / 4);
  for (int i = 0; i < 20; i++) { const int x = 4 + i * 6; if (i < lit) oled.fillRect(x, 50, 4, 13, SSD1306_WHITE); else oled.drawRect(x, 50, 4, 13, SSD1306_WHITE); }
  oled.display();
}
static void showSending(double mhz) {
  char f[12]; snprintf(f, sizeof f, "%.3f", mhz); bar("LoRa VOICE", f);
  text(20, "SENDING", 2); text(44, "you, from phone", 1); oled.display();
}
static void showMessage(const char *from, const char *says) {
  bar("MESSAGE", "for you"); text(14, from, 2, false); wrapped(34, says, 3); oled.display();
}
