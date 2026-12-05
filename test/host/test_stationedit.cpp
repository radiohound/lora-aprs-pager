#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "stationedit.h"
static int n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
int main() {
  PagerSettings s; std::string e;
  expect(stationSet(s, ST_CALL, " w1aw-7 ", e) && !strcmp(s.call, "W1AW-7"), "a call sign, upper case, trimmed");
  expect(!stationSet(s, ST_CALL, "W1AW-16", e) && !e.empty() && !strcmp(s.call, "W1AW-7"), "a bad one changes nothing and says why");
  expect(!stationSet(s, ST_CALL, "", e), "no call sign is refused");
  expect(stationSet(s, ST_COMMENT, "On the road", e) && !strcmp(s.comment, "On the road"), "comment");
  expect(!stationSet(s, ST_COMMENT, "a|b", e), "a bar is refused");
  expect(stationSet(s, ST_STATUS, "", e) && !s.status[0], "an empty status is allowed");
  expect(stationSet(s, ST_STATUS, std::string(62, 'x'), e) && strlen(s.status) == 62, "the longest status fits");
  expect(!stationSet(s, ST_STATUS, std::string(63, 'x'), e), "longer is refused");
  expect(stationSet(s, ST_SYMBOL, "/>", e) && s.table == '/' && s.sym == '>', "symbol");
  expect(!stationSet(s, ST_SYMBOL, "/", e) && !stationSet(s, ST_SYMBOL, "??", e) && s.sym == '>', "a bad symbol changes nothing");
  expect(stationSet(s, ST_PATH, "wide1-1,wide2-1", e) && !strcmp(s.path, "WIDE1-1,WIDE2-1"), "path");
  for (const char *bad : {"WIDE-1", "wide-1", "WIDE", "WIDE1-1,WIDE-1", "WIDE-2,WIDE2-1"}) { PagerSettings d; std::string x; expect(!stationSet(d, ST_PATH, bad, x) && x.find("WIDE1-1") != std::string::npos && !strcmp(d.path, "WIDE1-1"), "a path nobody repeats is refused, with the likely meaning"); }
  for (const char *ok : {"WIDE1-1", "WIDE2-2", "WIDE1-1,WIDE2-1", "K6DEMO-3", "WIDEN", ""}) { PagerSettings d; std::string x; expect(stationSet(d, ST_PATH, ok, x), "others are accepted"); }
  for (int i = 0; i < STATION_PATH_COUNT; i++) { PagerSettings d; std::string x; expect(stationSet(d, ST_PATH, STATION_PATHS[i].path, x), "every listed path is valid"); }
  expect(stationPathMove("WIDE1-1", 1) == "WIDE1-1,WIDE2-1" && stationPathMove("WIDE1-1", -1) == "" && stationPathMove("WIDE-1", 1) == "WIDE1-1", "the knob steps through the paths, and from anything else to the usual one");
  expect(settingsValidPath("WIDE-1"), "a saved WIDE-1 still loads (the trap is only where a path is typed)");
  for (int f = 0; f < ST_FIELDS; f++) { PagerSettings d; std::string t = stationText(d, f), x; expect((int)t.size() <= stationMaxLen(f) && (f == ST_CALL || stationSet(d, f, t, x)), "the defaults are accepted as they are"); expect(strlen(stationTitle(f)) > 0 && strlen(stationTitle(f)) < 34, "a title that fits"); }
  for (int i = 0; i < STATION_SYMBOL_COUNT; i++) { PagerSettings d; std::string x; expect(stationSet(d, ST_SYMBOL, STATION_SYMBOLS[i].code, x), "every listed symbol is valid"); }
  expect(stationSymbolMove("/[", 1) == "/>" && stationSymbolMove("/[", -1) == "/_" && stationSymbolMove("\\k", 1) == "/[", "the knob steps through them");
  printf("all %d station editing tests passed\n", n); return 0;
}
