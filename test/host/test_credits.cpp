#include <stdio.h>
#include "credits.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
int main() {
  std::vector<std::string> l;
  expect(creditsWrap("Roads \xC2\xA9 OpenStreetMap contributors\nTerrain: USGS", 20, 10, l) && l.size() == 4 && l[0] == "Roads (c)" && l[1] == "OpenStreetMap" && l[2] == "contributors" && l[3] == "Terrain: USGS", "wraps at spaces and keeps line breaks");
  l.clear(); expect(creditsWrap("a\n\nb\n", 10, 10, l) && l.size() == 3 && l[1].empty(), "empty lines stay, a final line end adds none");
  l.clear(); expect(creditsWrap("openstreetmap.org/copyright", 10, 10, l) && l.size() == 3 && l[0] == "openstreet" && l[1] == "map.org/co" && l[2] == "pyright", "a long word is cut");
  l.clear(); expect(!creditsWrap("one two three four five six", 5, 2, l) && l.size() == 2, "says when it did not all fit");
  expect(creditsAscii("\xC2\xA9 2026 \xE2\x80\x99s caf\xC3\xA9\r\n") == "(c) 2026 's caf?\n", "signs outside ASCII");
  expect(creditsScroll(0, 160, 80) == 0 && creditsScroll(3000, 160, 80) == 0 && creditsScroll(3900, 160, 80) == 10 && creditsScroll(60000, 160, 80) == 80, "waits, then scrolls, and stops at the end");
  expect(creditsScroll(50000, 60, 80) == 0, "short text does not move");
  expect(!creditsMayClose(5000, 160, 80, true) && !creditsMayClose(12100, 160, 80, true) && creditsMayClose(12200, 160, 80, true), "not before all of it has been seen");
  expect(!creditsMayClose(4900, 60, 80, true) && creditsMayClose(5000, 60, 80, true) && !creditsMayClose(30000, 60, 80, false) && creditsMayClose(60000, 160, 80, false), "5 s at least; waits for a position, a minute at most");
  expect(!creditsMayClose(3900, 60, 80, true, 4000) && creditsMayClose(4000, 60, 80, true, 4000) && !creditsMayClose(12100, 160, 80, true, 4000), "a shorter minimum still waits for all of the text");
  printf(fails ? "%d FAILED\n" : "all credits tests passed\n", fails); return fails ? 1 : 0;
}
