// What the T-Beam's phone setup page may change, and how a submitted form is checked: by the pager's rules (settings_core.h), all or
// nothing. Settings the page does not show keep their values. Plain C++, tested in test/host/test_tbeam_menu.cpp.
#pragma once
#include <functional>
#include <string>
#include "../settings_core.h"

static const char *const WEB_KEYS[] = {"call", "comment", "comev", "status", "stmin", "path", "table", "sym", "sf", "bw", "freq",
                                       "moving", "stationary", "movem", "bfmt", "balt", "smart", "auto", "off", "tz", "dst", "bletx", "bright"};

// `form` gives a submitted field. On success `s` and `power` (0 to 2) are updated and put(key, text) is called for each field to save.
template <class Put> bool webApply(const SettingsGet &form, PagerSettings &s, int &power, std::string &err, Put put) {
  std::string v;
  for (const char *k : WEB_KEYS) if (!form(k, v)) { err = std::string("Missing field: ") + k; return false; }
  if (!form("tbpwr", v) || v.size() != 1 || v[0] < '0' || v[0] > '2') { err = "TX power: choose 10, 22 or 30 dBm"; return false; }
  const int level = v[0] - '0';
  PagerSettings n;
  const bool ok = settingsParse([&](const char *k, std::string &out) {
    for (const char *w : WEB_KEYS) if (!strcmp(k, w)) return form(k, out);
    return settingsText(s, k, out);                                  // not on the page: as it is now
  }, n, err);
  if (!ok) return false;
  if (settingsPathTrap(n.path)) { err = SETTINGS_PATH_TRAP_MSG; return false; }
  s = n; power = level;
  for (const char *k : WEB_KEYS) if (settingsText(s, k, v)) put(k, v.c_str());
  v = std::string(1, (char)('0' + level)); put("tbpwr", v.c_str());
  return true;
}
