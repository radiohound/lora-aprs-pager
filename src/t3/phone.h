// The settings a phone reads and changes: name=value lines, checked by the pager's rules (settings_core.h), all or nothing. The
// names are those of the other radios, with the power in dBm ("txdbm", this radio gives at most 20) and the voice frequency ("vfreq").
#pragma once
#include <string>
#include <stdlib.h>
#include "../settings_core.h"
#include "station.h"

static const char *const PHONE_KEYS[] = {"call", "comment", "comev", "status", "stmin", "path", "table", "sym", "sf", "bw", "freq",
                                         "txdbm", "moving", "stationary", "movem", "bfmt", "balt", "smart", "auto", "off", "tz", "dst", "bletx", "bright", "digimov", "txlacf"};
static const int T3_MOST_DBM = 20;

inline std::string phoneText(const PagerSettings &s, double voiceMHz, const Station &st) {
  std::string out, v;
  for (const char *k : PHONE_KEYS) if (settingsText(s, k, v)) out += std::string(k) + "=" + v + "\n";
  char b[24]; snprintf(b, sizeof b, "vfreq=%.4f\n", voiceMHz);
  out += b;
  for (const char *k : STATION_KEYS) if (std::string(k) != "wpass") out += std::string(k) + "=" + stationText(st, k) + "\n";      // the password is never told
  return out;
}
template <class Put> bool phoneApply(const std::string &text, PagerSettings &s, double &voiceMHz, Station &st, std::string &err, Put put) {
  static std::string keys[48], vals[48]; int n = 0;
  for (size_t at = 0; at < text.size();) {
    size_t end = text.find('\n', at); if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(at, end - at); at = end + 1;
    if (line.empty()) continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos || n >= 48) { err = "Not understood"; return false; }
    keys[n] = line.substr(0, eq); vals[n] = line.substr(eq + 1);
    bool known = keys[n] == "vfreq" || stationKey(keys[n]);
    for (const char *k : PHONE_KEYS) known = known || keys[n] == k;
    if (!known) { err = "Unknown setting: " + keys[n]; return false; }
    n++;
  }
  auto given = [&](const char *k, std::string &v) { for (int i = 0; i < n; i++) if (keys[i] == k) { v = vals[i]; return true; } return false; };
  double mhz = voiceMHz; std::string v;
  if (given("vfreq", v)) {
    char *end = nullptr; const double f = strtod(v.c_str(), &end);
    if (v.empty() || *end || !loraFreqOk(f)) { err = "Voice frequency: 420 to 450 MHz, in steps of 0.0025 MHz"; return false; }
    mhz = loraFreqSnap(f);
  }
  Station y = st;
  if (!stationParse(given, y, err)) return false;
  PagerSettings x;
  if (!settingsParse([&](const char *k, std::string &out) { return given(k, out) || settingsText(s, k, out); }, x, err)) return false;
  if (settingsPathTrap(x.path)) { err = SETTINGS_PATH_TRAP_MSG; return false; }
  if (x.txDbm > T3_MOST_DBM) { err = "This radio gives at most 20 dBm"; return false; }
  s = x; voiceMHz = mhz; st = y;
  s.digiMode = st.digi;
  for (const char *k : STATION_KEYS) put((std::string(k).rfind("fix", 0) == 0 && k[3] == 'l') ? (k[4] == 'a' ? "t3lat" : "t3lon") : (std::string("t3") + k).c_str(), stationText(st, k).c_str());
  for (const char *k : PHONE_KEYS) if (settingsText(s, k, v)) put(k, v.c_str());
  char b[16]; snprintf(b, sizeof b, "%.4f", mhz); put("vmhz", (const char *)b);
  return true;
}
