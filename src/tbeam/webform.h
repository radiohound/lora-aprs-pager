// What the T-Beam's phone setup page may change, and how a submitted form is checked: by the pager's rules (settings_core.h), all or
// nothing. Settings the page does not show keep their values. Plain C++, tested in test/host/test_tbeam_menu.cpp.
#pragma once
#include <functional>
#include <string>
#include <stdlib.h>
#include "../settings_core.h"

static const char *const WEB_KEYS[] = {"call", "comment", "comev", "status", "stmin", "path", "table", "sym", "sf", "bw", "freq",
                                       "moving", "stationary", "movem", "bfmt", "balt", "smart", "auto", "off", "tz", "dst", "bletx", "bright", "txlacf"};

// `form` gives a submitted field. On success `s` and `power` (0 to 2) are updated and put(key, text) is called for each field to save.
template <class Put> bool webApply(const SettingsGet &form, PagerSettings &s, int &power, std::string &err, Put put) {
  std::string v;
  for (const char *k : WEB_KEYS) if (!form(k, v)) { err = std::string("Missing field: ") + k; return false; }
  if (!form("tbpwr", v) || v.size() != 1 || v[0] < '0' || v[0] > '2') { err = "TX power: choose 10, 22 or 30 dBm"; return false; }
  const int level = v[0] - '0';
  PagerSettings n;
  const bool ok = settingsParse([&](const char *k, std::string &out) {
    if (!strcmp(k, "gpssl") && form(k, out)) return true;           // Power saving: on the page only
    for (const char *w : WEB_KEYS) if (!strcmp(k, w)) return form(k, out);
    return settingsText(s, k, out);                                  // not on the page: as it is now
  }, n, err);
  if (!ok) return false;
  if (settingsPathTrap(n.path)) { err = SETTINGS_PATH_TRAP_MSG; return false; }
  s = n; power = level;
  for (const char *k : WEB_KEYS) if (settingsText(s, k, v)) put(k, v.c_str());
  v = std::string(1, (char)('0' + level)); put("tbpwr", v.c_str());
  if (form("gpssl", v)) put("gpssl", s.gpsSleep ? "1" : "0");
  return true;
}

// The same settings over Bluetooth (tnc.h), for the iPhone app: the page's fields, the power level and the voice frequency ("vfreq",
// MHz), as name=value lines.
inline std::string phoneSettingsText(const PagerSettings &s, int power, double voiceMHz) {
  std::string out, v;
  for (const char *k : WEB_KEYS) if (settingsText(s, k, v)) out += std::string(k) + "=" + v + "\n";
  char b[48]; snprintf(b, sizeof b, "tbpwr=%d\nvfreq=%.4f\n", power, voiceMHz);
  return out + b;
}
// `text`: name=value lines, only what is to change. All or nothing: on success `s`, `power` and `voiceMHz` are updated and put(key, text)
// is called for each thing to save (the voice frequency as "vmhz").
template <class Put> bool phoneApply(const std::string &text, PagerSettings &s, int &power, double &voiceMHz, std::string &err, Put put) {
  static std::string keys[40], vals[40]; int n = 0;       // static: too big for the stack
  for (size_t at = 0; at < text.size();) {
    size_t end = text.find('\n', at); if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(at, end - at); at = end + 1;
    if (line.empty()) continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos || n >= 40) { err = "Not understood"; return false; }
    keys[n] = line.substr(0, eq); vals[n] = line.substr(eq + 1);
    bool known = keys[n] == "tbpwr" || keys[n] == "vfreq";
    for (const char *k : WEB_KEYS) known = known || keys[n] == k;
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
  const bool ok = webApply([&](const char *k, std::string &out) {
    if (given(k, out)) return true;
    if (!strcmp(k, "tbpwr")) { out = std::string(1, (char)('0' + power)); return true; }
    return settingsText(s, k, out);
  }, s, power, err, put);
  if (!ok) return false;
  voiceMHz = mhz; char b[16]; snprintf(b, sizeof b, "%.4f", mhz); put("vmhz", (const char *)b);
  return true;
}
