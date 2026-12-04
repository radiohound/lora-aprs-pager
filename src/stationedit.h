// "My station" on the pager itself: the call sign, comment, status text, symbol and path, typed on the keyboard, so a pager can be set up
// without a phone. The rules are the phone page's (settings_core.h). Plain C++, tested in test/host/test_stationedit.cpp.
#pragma once
#include <string>
#include "settings_core.h"

enum StationField : int { ST_CALL = 0, ST_COMMENT, ST_STATUS, ST_SYMBOL, ST_PATH, ST_FIELDS };
inline const char *stationTitle(int f) { static const char *const T[ST_FIELDS] = {"Call sign", "Comment (sent with beacons)", "Status text (empty = none)", "Symbol: table, then symbol", "Path"}; return f >= 0 && f < ST_FIELDS ? T[f] : ""; }
inline int stationMaxLen(int f) { static const int N[ST_FIELDS] = {9, 43, 62, 2, 20}; return f >= 0 && f < ST_FIELDS ? N[f] : 0; }
inline std::string stationText(const PagerSettings &s, int f) {
  switch (f) { case ST_CALL: return s.call; case ST_COMMENT: return s.comment; case ST_STATUS: return s.status; case ST_SYMBOL: return std::string(1, s.table) + s.sym; case ST_PATH: return s.path; }
  return "";
}
// Checks the text for field `f` and puts it into `s`. false: not accepted (`s` unchanged) and `err` says why, short enough for the window.
inline bool stationSet(PagerSettings &s, int f, const std::string &text, std::string &err) {
  using namespace settings_detail;
  switch (f) {
    case ST_CALL: { std::string c = upper(trim(text)); if (!settingsValidCall(c)) { err = "Letters and digits, like W1AW-7 (SSID 0-15)"; return false; } strcpy(s.call, c.c_str()); return true; }
    case ST_COMMENT: { std::string c = trim(text); if (!settingsValidComment(c)) { err = "Up to 43 plain characters, no | or ~"; return false; } strcpy(s.comment, c.c_str()); return true; }
    case ST_STATUS: { std::string c = trim(text); if (!settingsValidStatus(c)) { err = "Up to 62 plain characters, no | or ~"; return false; } strcpy(s.status, c.c_str()); return true; }
    case ST_SYMBOL: if (text.size() != 2 || !settingsValidSymbol(text[0], text[1])) { err = "Two characters: / or \\ or an overlay, then the symbol"; return false; } s.table = text[0]; s.sym = text[1]; return true;
    case ST_PATH: { std::string p = upper(trim(text)); if (settingsPathTrap(p)) { err = "Not repeated! Did you mean WIDE1-1?"; return false; } if (!settingsValidPath(p)) { err = "Up to 3 hops, like WIDE1-1,WIDE2-1"; return false; } strcpy(s.path, p.c_str()); return true; }
  }
  err = "?"; return false;
}
// Usual paths, chosen with the knob in the path window (any other can be typed).
struct StationPath { const char *path, *name; };
static const StationPath STATION_PATHS[] = {{"WIDE1-1", "one hop (usual)"}, {"WIDE1-1,WIDE2-1", "two hops"}, {"WIDE2-1", "wide only"}, {"", "no digipeating"}};
static const int STATION_PATH_COUNT = sizeof STATION_PATHS / sizeof STATION_PATHS[0];
inline int stationPathIndex(const std::string &p) { for (int i = 0; i < STATION_PATH_COUNT; i++) if (p == STATION_PATHS[i].path) return i; return -1; }
inline std::string stationPathMove(const std::string &p, int d) {
  int i = stationPathIndex(p); if (i < 0) return STATION_PATHS[0].path;
  i = ((i + (d > 0 ? 1 : -1)) % STATION_PATH_COUNT + STATION_PATH_COUNT) % STATION_PATH_COUNT;
  return STATION_PATHS[i].path;
}
// Common symbols, chosen with the knob in the symbol window (any other can be typed).
struct StationSymbol { const char *code, *name; };
static const StationSymbol STATION_SYMBOLS[] = {{"/[", "Person"}, {"/>", "Car"}, {"/k", "Truck"}, {"/j", "Jeep"}, {"/v", "Van"}, {"/b", "Bicycle"}, {"/<", "Motorcycle"}, {"/R", "Camper"},
  {"/Y", "Sail boat"}, {"/s", "Power boat"}, {"/;", "Camping"}, {"/-", "House"}, {"/O", "Balloon"}, {"/'", "Small aircraft"}, {"/_", "Weather station"}};
static const int STATION_SYMBOL_COUNT = sizeof STATION_SYMBOLS / sizeof STATION_SYMBOLS[0];
inline int stationSymbolIndex(const std::string &code) { for (int i = 0; i < STATION_SYMBOL_COUNT; i++) if (code == STATION_SYMBOLS[i].code) return i; return -1; }
// The next common symbol, one step with the knob (d > 0 forward), from whatever is there.
inline std::string stationSymbolMove(const std::string &code, int d) {
  int i = stationSymbolIndex(code); if (i < 0) return STATION_SYMBOLS[0].code;
  i = ((i + (d > 0 ? 1 : -1)) % STATION_SYMBOL_COUNT + STATION_SYMBOL_COUNT) % STATION_SYMBOL_COUNT;
  return STATION_SYMBOLS[i].code;
}
