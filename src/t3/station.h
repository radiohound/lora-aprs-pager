// The T3 as a fixed station (mockups/step21-fixed-station.png in the app's repository): a beacon from a set place, the digipeater,
// Wi-Fi and the iGate. These are kept in the T3 and carry on with no phone and after a power cut. Set from the app or the web page,
// as name=value like the other settings; all or nothing. Plain C++, tested on a PC in test/host/test_t3.cpp.
#pragma once
#include <string>
#include <stdlib.h>
#include <stdio.h>

struct Station {
  bool fix = false;                 // beacon from the fixed place
  bool have = false;                // a place has been set
  double lat = 0, lon = 0;
  int fixMin = 30;                  // minutes between beacons
  int digi = 0;                     // 0 off, 1 fill-in, 2 wide
  std::string ssid, pass;
  bool igate = false;
  bool bleOnly = false;             // Wi-Fi stays off altogether: no network joined, no setup page, no iGate
  bool toRf = false;                // messages from the internet to a station heard here, sent on the air
  std::string server = "rotate.aprs2.net";
};

static const char *const STATION_KEYS[] = {"fix", "fixlat", "fixlon", "fixmin", "digi", "wssid", "wpass", "igate", "igtx", "igsrv", "bleonly"};

inline bool stationKey(const std::string &k) { for (const char *s : STATION_KEYS) if (k == s) return true; return false; }

// The value as kept (and, but for the password, as told to the phone). "" for a place not set.
inline std::string stationText(const Station &s, const std::string &k) {
  char b[24] = "";
  if (k == "fix") return s.fix ? "1" : "0";
  if (k == "fixlat") { if (s.have) snprintf(b, sizeof b, "%.5f", s.lat); return b; }
  if (k == "fixlon") { if (s.have) snprintf(b, sizeof b, "%.5f", s.lon); return b; }
  if (k == "fixmin") return std::to_string(s.fixMin);
  if (k == "digi") return std::to_string(s.digi);
  if (k == "wssid") return s.ssid;
  if (k == "wpass") return s.pass;
  if (k == "igate") return s.igate ? "1" : "0";
  if (k == "igtx") return s.toRf ? "1" : "0";
  if (k == "bleonly") return s.bleOnly ? "1" : "0";
  if (k == "igsrv") return s.server;
  return "";
}

// given(key, value) says whether a new value was sent. On a false return s is unchanged and err says why.
template <class Given> bool stationParse(Given given, Station &s, std::string &err) {
  Station n = s; std::string v;
  auto number = [](const std::string &t, double lo, double hi, double &out) {
    char *end = nullptr; const double d = strtod(t.c_str(), &end);
    if (t.empty() || *end || !(d >= lo && d <= hi)) return false;
    out = d; return true;
  };
  auto flag = [&](const char *k, bool &out, const char *why) { if (!given(k, v)) return true; if (v != "0" && v != "1") { err = why; return false; } out = v == "1"; return true; };
  std::string la, lo; const bool gotLat = given("fixlat", la), gotLon = given("fixlon", lo);
  if (gotLat || gotLon) {
    if (!gotLat) la = stationText(s, "fixlat");
    if (!gotLon) lo = stationText(s, "fixlon");
    if (la.empty() && lo.empty()) n.have = false;
    else {
      if (!number(la, -90, 90, n.lat) || !number(lo, -180, 180, n.lon)) { err = "Position: latitude and longitude in degrees, like 37.0021 and -121.583"; return false; }
      n.have = true;
    }
  }
  double d;
  if (!flag("fix", n.fix, "Fixed beacon: 0 or 1")) return false;
  if (given("fixmin", v)) { if (!number(v, 10, 1440, d) || d != (int)d) { err = "Beacon every: 10 to 1440 minutes"; return false; } n.fixMin = (int)d; }
  if (given("digi", v)) { if (v != "0" && v != "1" && v != "2") { err = "Digipeater: 0 off, 1 fill-in, 2 wide"; return false; } n.digi = v[0] - '0'; }
  if (given("wssid", v)) { if (v.size() > 32) { err = "Wi-Fi network name: at most 32 characters"; return false; } n.ssid = v; }
  if (given("wpass", v)) { if (!v.empty() && (v.size() < 8 || v.size() > 63)) { err = "Wi-Fi password: 8 to 63 characters, or none"; return false; } n.pass = v; }
  if (!flag("bleonly", n.bleOnly, "Bluetooth only: 0 or 1")) return false;
  if (!flag("igate", n.igate, "iGate: 0 or 1") || !flag("igtx", n.toRf, "Internet to RF: 0 or 1")) return false;
  if (given("igsrv", v)) {
    bool ok = !v.empty() && v.size() <= 60;
    for (char c : v) ok = ok && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-');
    if (!ok) { err = "iGate server: a name like rotate.aprs2.net"; return false; }
    n.server = v;
  }
  if (n.fix && !n.have) { err = "Set the position before turning the fixed beacon on"; return false; }
  if (n.igate && n.ssid.empty()) { err = "The iGate needs a Wi-Fi network"; return false; }
  s = n; return true;
}
