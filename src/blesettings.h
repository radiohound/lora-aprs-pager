// The pager's and T-Deck's settings over the Bluetooth TNC link, for a phone app: the Station, APRS radio and Beacon settings of the
// phone setup page, what apps may transmit, and the voice channel and power. Plain C++, tested in test/host/test_blesettings.cpp.
//
// KISS command 6 ("set hardware": other KISS programs ignore it), as on the T-Beam (tbeam/voicemodem.h). First data byte:
//   phone -> radio:  'G'                        send me the settings
//                    'P' name=value lines       change these; all or nothing
//   radio -> phone:  'C' name=value lines       the settings, answering 'G' and a good 'P'
//                    'E' text                   why a 'P' was refused; nothing changed
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "settings_core.h"

static const uint8_t BLE_SETTINGS_CMD = 0x06;
static const char *const BLE_SETTING_KEYS[] = {"call", "comment", "status", "path", "table", "sym",                    // Station
                                               "sf", "bw", "freq", "txdbm",                                          // APRS radio
                                               "auto", "smart", "moving", "stationary", "movem", "comev", "stmin", "bfmt", "balt",    // Beacon
                                               "bletx",                                                              // Bluetooth
                                               "txlacf",                                                             // LACF (experimental)
                                               "vkhz", "vdbm"};                                                      // voice from the phone

inline std::string bleSettingsText(const PagerSettings &s) {
  std::string out, v;
  for (const char *k : BLE_SETTING_KEYS) if (settingsText(s, k, v)) out += std::string(k) + "=" + v + "\n";
  return out;
}

// `text`: name=value lines, only what is to change. On success `out` is `now` with those changes, checked by the same rules as the
// setup page; otherwise `err` says why and `out` is left alone. What is never saved (Bluetooth on, the digipeater) stays as it is.
inline bool bleSettingsApply(const std::string &text, const PagerSettings &now, PagerSettings &out, std::string &err) {
  std::vector<std::pair<std::string, std::string>> given;
  for (size_t at = 0; at < text.size();) {
    size_t end = text.find('\n', at); if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(at, end - at); at = end + 1;
    if (line.empty()) continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) { err = "Not understood"; return false; }
    const std::string key = line.substr(0, eq);
    bool known = false; for (const char *k : BLE_SETTING_KEYS) known = known || key == k;
    if (!known) { err = "Unknown setting: " + key; return false; }
    given.emplace_back(key, line.substr(eq + 1));
  }
  PagerSettings n;
  const bool ok = settingsParse([&](const char *k, std::string &v) {
    for (const auto &g : given) if (g.first == k) { v = g.second; return true; }
    return settingsText(now, k, v);
  }, n, err);
  if (!ok) return false;
  if (settingsPathTrap(n.path)) { err = SETTINGS_PATH_TRAP_MSG; return false; }
  n.bleMode = now.bleMode; n.bleStart = now.bleStart; n.digiMode = now.digiMode;
  out = n; return true;
}
