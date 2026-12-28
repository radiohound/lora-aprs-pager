// The T3's own web page, for setting it up without the app: its own Wi-Fi network for 5 minutes after power-on (longer while the
// page is in use). The network's name and password are on the screen. Only that network gets the page, never the one it joins.
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <esp_random.h>
#include <string>

static const uint32_t SETUP_MS = 300000UL;
static WebServer web(80);
static DNSServer dns;
static bool setupOn = false;
static uint32_t setupUntil = 0;
static char apName[16], apPass[10];

static std::string webValue(const char *key);                                  // main.cpp: a setting as kept
static bool applyAll(const std::string &text, std::string &err);              // main.cpp: check and keep, all or nothing

static String esc(const std::string &v) {
  String o; for (char c : v) { if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '"') o += "&quot;"; else o += c; }
  return o;
}
static String field(const char *label, const char *key, const char *type = "text", const char *hint = "") {
  return String("<label>") + label + "<input name=" + key + " type=" + type + " value=\"" + (strcmp(type, "password") ? esc(webValue(key)) : String()) +
         "\" placeholder=\"" + hint + "\" autocapitalize=none autocomplete=off></label>";
}
static String choice(const char *label, const char *key, const char *const *names, int n) {
  String o = String("<label>") + label + "<select name=" + key + ">"; const std::string now = webValue(key);
  for (int i = 0; i < n; i++) o += String("<option value=") + i + (now == std::to_string(i) ? " selected>" : ">") + names[i] + "</option>";
  return o + "</select></label>";
}
// A list whose values are not 0, 1, 2...: the value kept is offered too when it is none of them.
static String pick(const char *label, const char *name, const std::string &now, const char *const (*opts)[2], int n) {
  String o = String("<label>") + label + "<select name=" + name + ">"; bool found = false;
  for (int i = 0; i < n; i++) { const bool is = now == opts[i][0]; found = found || is; o += "<option value=\"" + esc(opts[i][0]) + (is ? "\" selected>" : "\">") + opts[i][1] + "</option>"; }
  if (!found) o += "<option value=\"" + esc(now) + "\" selected>" + esc(now) + " (as now)</option>";
  return o + "</select></label>";
}
static void sendPage(const String &says) {
  static const char *const bws[][2] = {{"31.25", "31.25"}, {"62.5", "62.5"}, {"125", "125"}, {"250", "250"}, {"500", "500"}};
  static const char *const symVals[][2] = {{"/#", "Digipeater"}, {"L#", "LoRa digipeater"}, {"L&", "LoRa iGate"}, {"/-", "House"}, {"/r", "Antenna"}, {"/[", "Person"}};
  static const char *const offOn[] = {"Off", "On"}, *const digis[] = {"Off", "Fill-in (WIDE1-1)", "Wide (WIDE1-1, WIDE2-N)"}, *const yes[] = {"No", "Yes"};
  String p = F("<!DOCTYPE html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>T3 setup</title>"
               "<style>body{font:16px sans-serif;max-width:30em;margin:1em auto;padding:0 1em}h2{font-size:1.1em;border-bottom:1px solid #ccc}"
               "label{display:block;margin:.7em 0;color:#555;font-size:.85em}input,select{display:block;width:100%;font-size:1.1rem;padding:.4em;box-sizing:border-box}"
               "button{width:100%;font-size:1.1rem;padding:.6em;background:#1e64dc;color:#fff;border:0;border-radius:8px}b{color:#a40}</style>"
               "<h1>K6ATV Labs &middot; T3 setup</h1>");
  if (says.length()) p += "<p><b>" + says + "</b>";
  p += F("<form method=post action=/save><h2>Station</h2>");
  p += field("Call sign", "call", "text", "N0CALL-10") + field("Comment", "comment") + field("Frequency, MHz", "freq") + field("Spreading factor", "sf", "number");
  p += pick("Bandwidth, kHz", "bw", webValue("bw"), bws, 5) + field("Power, dBm (2 to 20)", "txdbm", "number");
  p += F("<small>The radio chip is rated for 20 dBm only 1% of the time.</small>");
  p += pick("Map symbol", "symbol", webValue("table") + webValue("sym"), symVals, 6) + field("Digipeater path for this station's beacons", "path", "text", "WIDE1-1");
  p += choice("Send as LACF 3.0.0-dev.2 (experimental)", "txlacf", offOn, 2);
  p += F("<small>A draft format under test: radios and iGates without it cannot read it.</small>");
  p += F("<h2>Fixed beacon</h2>");
  p += choice("Beacon from this place", "fix", offOn, 2) + field("Latitude", "fixlat", "text", "37.0021") + field("Longitude", "fixlon", "text", "-121.5830") + field("Every (minutes)", "fixmin", "number");
  p += F("<h2>Digipeater</h2>");
  p += choice("Mode", "digi", digis, 3) + choice("Repeat only stations that have moved", "digimov", yes, 2);
  p += F("<h2>Wi-Fi and iGate</h2>");
  p += field("Network", "wssid") + field("Password", "wpass", "password", "unchanged") + choice("iGate (heard stations to APRS-IS)", "igate", offOn, 2) +
       choice("Messages from the internet to RF", "igtx", offOn, 2) + field("Server", "igsrv");
  p += F("<p><button>Save</button></form>");
  web.sendHeader("Cache-Control", "no-store"); web.send(200, "text/html", p);
}
static bool fromOurNetwork() { setupUntil = millis() + SETUP_MS; return web.client().localIP() == WiFi.softAPIP(); }
static void webRoutes() {
  web.on("/", HTTP_GET, []() { if (!fromOurNetwork()) return web.send(403, "text/plain", ""); sendPage(""); });
  web.on("/save", HTTP_POST, []() {
    if (!fromOurNetwork()) return web.send(403, "text/plain", "");
    std::string text;
    for (int i = 0; i < web.args(); i++) {
      const String k = web.argName(i); String v = web.arg(i); v.replace("\n", " "); v.replace("\r", "");
      if (k == "plain" || (k == "wpass" && !v.length())) continue;                       // an empty password box leaves it as it is
      if (k == "symbol") { if (v.length() == 2) text += std::string("table=") + v[0] + "\nsym=" + v[1] + "\n"; continue; }
      text += std::string(k.c_str()) + "=" + v.c_str() + "\n";
    }
    std::string err; const bool ok = applyAll(text, err);
    sendPage(ok ? "Saved." : "Not saved. " + esc(err));
  });
  web.onNotFound([]() { web.sendHeader("Location", "http://192.168.4.1/", true); web.send(302, "text/plain", ""); });   // phones probe a few fixed addresses
}
static void setupStart() {
  Preferences p; p.begin("pgr-aprs", false);
  if (p.getString("appass", apPass, sizeof apPass) != 9) {                             // made once and kept, so a phone can remember it
    WiFi.mode(WIFI_AP);                                                                // the random numbers need a radio on
    static const char alpha[] = "abcdefghjkmnpqrstuvwxyz23456789";
    for (int i = 0; i < 8; i++) apPass[i] = alpha[esp_random() % (sizeof alpha - 1)];
    apPass[8] = 0; p.putString("appass", apPass);
  }
  p.end();
  uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA); snprintf(apName, sizeof apName, "T3-%02X%02X", mac[4], mac[5]);
  WiFi.enableAP(true);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  if (!WiFi.softAP(apName, apPass)) { Serial.println("setup network FAILED"); return; }
  webRoutes(); web.begin(); dns.start(53, "*", WiFi.softAPIP());
  setupOn = true; setupUntil = millis() + SETUP_MS;
  Serial.printf("setup network %s\n", apName);
}
// Returns true once, when the window closes.
static void setupStop() {
  if (!setupOn) return;
  dns.stop(); web.stop(); WiFi.softAPdisconnect(true); setupOn = false; Serial.println("setup network closed");
}
static bool setupTick() {
  if (!setupOn) return false;
  dns.processNextRequest(); web.handleClient();
  if ((int32_t)(millis() - setupUntil) < 0) return false;
  setupStop();
  return true;
}
