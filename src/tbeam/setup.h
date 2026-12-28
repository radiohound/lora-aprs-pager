// Phone setup: the T-Beam's own Wi-Fi network, a code to join it, and the page. Runs from the main loop while the screen is open; the
// radio is kept quiet meanwhile (main.cpp). Included once, from main.cpp, which provides S, menu and view.
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <qrcode.h>                              // esp_qrcode, part of the Arduino core
#include "page.h"
#include "webform.h"

static const uint32_t SETUP_IDLE_MS = 600000UL;          // closes by itself
extern const uint8_t sym0Start[] asm("_binary_src_web_sym0_png_start");
extern const uint8_t sym0End[] asm("_binary_src_web_sym0_png_end");
extern const uint8_t sym1Start[] asm("_binary_src_web_sym1_png_start");
extern const uint8_t sym1End[] asm("_binary_src_web_sym1_png_end");

static WebServer web(80);
static DNSServer dns;
static bool setupOn = false;
static uint32_t setupUsedAt = 0, setupSavedAt = 0;
static void setupSaved(const PagerSettings &before, int power);      // main.cpp: put the new settings to use

static void qrKeep(esp_qrcode_handle_t q) {
  const int n = esp_qrcode_get_size(q); if (n > 31) return;
  view.qrSize = n;
  for (int y = 0; y < n; y++) { view.qr[y] = 0; for (int x = 0; x < n; x++) if (esp_qrcode_get_module(q, x, y)) view.qr[y] |= 1UL << x; }
}
static void webReply(int code, const std::string &json) { setupUsedAt = millis(); web.sendHeader("Cache-Control", "no-store"); web.send(code, "application/json", json.c_str()); }
static void handleSave() {
  const PagerSettings before = S;
  int power = menu.val[SET_POWER]; std::string err;
  const int bt = web.hasArg("bton") ? web.arg("bton").toInt() : menu.val[SET_BT];
  if (bt < 0 || bt > 2) { webReply(400, "{\"ok\":false,\"error\":\"Bluetooth: 0, 1 or 2\"}"); return; }
  Preferences p; p.begin("pgr-aprs", false);
  const bool ok = webApply([](const char *k, std::string &v) { if (!web.hasArg(k)) return false; v = web.arg(k).c_str(); return true; },
                           S, power, err, [&](const char *k, const char *v) { p.putString(k, v); });
  p.end();
  if (!ok) { webReply(400, "{\"ok\":false,\"error\":\"" + settingsJsonEscape(err.c_str()) + "\"}"); return; }
  menu.val[SET_BT] = strcmp(S.call, "N0CALL") ? bt : 0;          // nothing to send under: off
  { const char b[2] = {(char)('0' + menu.val[SET_BT]), 0}; saveSetting("bton", b); }
  setupSaved(before, power); setupSavedAt = millis();
  webReply(200, "{\"ok\":true}");
}
static void setupRoutes() {
  web.on("/", HTTP_GET, []() { setupUsedAt = millis(); web.sendHeader("Cache-Control", "no-store"); web.send_P(200, "text/html", SETUP_PAGE); });
  web.on("/settings.json", HTTP_GET, []() { std::string j = settingsToJson(S); j.pop_back(); webReply(200, j + ",\"tbpwr\":" + std::to_string(menu.val[SET_POWER]) + ",\"bton\":" + std::to_string(menu.val[SET_BT]) + "}"); });
  web.on("/save", HTTP_POST, handleSave);
  web.on("/sym0.png", HTTP_GET, []() { web.send_P(200, "image/png", (const char *)sym0Start, sym0End - sym0Start); });
  web.on("/sym1.png", HTTP_GET, []() { web.send_P(200, "image/png", (const char *)sym1Start, sym1End - sym1Start); });
  web.onNotFound([]() { web.sendHeader("Location", "http://192.168.4.1/", true); web.send(302, "text/plain", ""); });   // phones probe a few fixed addresses
}
static void startSetup() {
  static bool routed = false;
  WiFi.mode(WIFI_AP);                            // first: the random numbers are only truly random with the radio on
  Preferences p; p.begin("pgr-aprs", false);
  if (p.getString("appass", view.apPass, sizeof view.apPass) != 9) {           // made once and kept, so a phone can remember it
    static const char alpha[] = "abcdefghjkmnpqrstuvwxyz23456789";             // no look-alike characters
    for (int i = 0; i < 8; i++) view.apPass[i] = alpha[esp_random() % (sizeof alpha - 1)];
    view.apPass[8] = 0; p.putString("appass", view.apPass);
  }
  p.end();
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  uint8_t mac[6]; WiFi.softAPmacAddress(mac); snprintf(view.apName, sizeof view.apName, "TBeam-%02X%02X", mac[4], mac[5]);
  view.apOk = WiFi.softAP(view.apName, view.apPass);
  WiFi.setSleep(false);                          // Wi-Fi power saving makes phones drop or stall
  char join[64]; snprintf(join, sizeof join, "WIFI:T:WPA;S:%s;P:%s;;", view.apName, view.apPass);
  view.qrSize = 0;
  esp_qrcode_config_t qc = ESP_QRCODE_CONFIG_DEFAULT(); qc.display_func = qrKeep; qc.max_qrcode_version = 3; qc.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
  esp_qrcode_generate(&qc, join);
  if (!routed) { setupRoutes(); routed = true; }
  web.begin(); dns.start(53, "*", WiFi.softAPIP());
  setupOn = true; setupUsedAt = millis(); setupSavedAt = 0;
  Serial.printf("phone setup: %s, network %s, join code %d modules\n", view.apOk ? "open" : "Wi-Fi FAILED", view.apName, view.qrSize);
}
static void stopSetup() {
  dns.stop(); web.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF);
  setupOn = false; Serial.println("phone setup: closed");
}
// Returns true when the screen should be drawn again.
static bool setupTick() {
  dns.processNextRequest(); web.handleClient();
  view.joined = WiFi.softAPgetStationNum() > 0;
  view.saved = setupSavedAt && millis() - setupSavedAt < 6000;
  static bool wasJoined = false, wasSaved = false;
  const bool changed = view.joined != wasJoined || view.saved != wasSaved;
  wasJoined = view.joined; wasSaved = view.saved;
  return changed;
}
