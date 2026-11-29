#include <stdio.h>
#include <math.h>
#include "gsv.h"
#include "nmea.h"
#include <string.h>
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
int main() {
  GsvTable t;
  expect(!gsvFeedLine(t, "$GNGGA,120000.00,,,,,0,00,99.99,,,,,,*00", 0), "other sentences are ignored");
  expect(gsvFeedLine(t, "$GPGSV,2,1,07,02,45,120,41,05,10,300,,12,80,010,35,15,22,200,28,1*00", 1000), "a GSV sentence");
  expect(gsvFeedLine(t, "$GPGSV,2,2,07,18,05,090,19,24,30,150,44,25,60,250,33,1*00", 1005), "the second part (three satellites and a signal id)");
  GsvSummary s = gsvSummary(t, 1100);
  expect(s.inView == 7 && s.heard == 6 && s.strong == 4, "7 in view, 6 heard, 4 at 30 or more");
  expect(s.n == 6 && s.best[0].cno == 44 && s.best[0].id == 24 && s.best[1].cno == 41 && s.best[2].cno == 35 && s.best[3].cno == 33, "strongest first");
  expect(fabs(s.top4 - (44 + 41 + 35 + 33) / 4.0) < 0.01, "average of the four strongest");
  gsvFeedLine(t, "$GAGSV,1,1,02,02,45,120,30,05,10,300,10,7*00", 1010);
  expect(gsvSummary(t, 1100).inView == 9, "the same number in another system is another satellite");
  gsvFeedLine(t, "$GPGSV,1,1,01,24,30,150,20,6*00", 1020);
  expect(gsvSummary(t, 1100).best[0].cno == 44, "a weaker second signal of the same satellite does not lower it");
  gsvFeedLine(t, "$GPGSV,1,1,01,24,30,150,20,1*00", 2020);
  expect(gsvSummary(t, 2100).best[0].cno == 41, "a later reading replaces it");
  expect(gsvSummary(t, 9000).inView == 0 && gsvSummary(t, 9000).top4 == 0, "old satellites expire");
  GsvTable u; gsvFeedLine(u, "$GPGSV,1,1,02,03,45,120,40,04,10,300,38,1*00", 100);
  expect(fabs(gsvSummary(u, 200).top4 - 19.5) < 0.01, "fewer than four heard: the missing ones count as zero");
  GsvTable m; char line[100]; for (int i = 1; i <= 12; i++) { snprintf(line, sizeof line, "$GPGSV,1,1,12,%02d,45,120,%d,1*00", i, 10 + i); gsvFeedLine(m, line, 100); }
  GsvSummary x = gsvSummary(m, 200); expect(x.n == 8 && x.best[0].cno == 22 && x.best[7].cno == 15, "the eight strongest kept in order");
  GsvTable e; gsvFeedLine(e, "$GPGSV,1,1,00,1*00", 100); expect(gsvSummary(e, 200).inView == 0, "none in view");
  // positions on the sky map, and the satellites used in the fix
  { GsvTable p; gsvFeedLine(p, "$GPGSV,1,1,04,02,90,000,40,05,00,090,30,12,45,180,35,15,,,20,1*00", 1000);
    int x, y; expect(p.s[0].el == 90 && gsvSkyXY(p.s[0], 100, 100, 90, x, y) && x == 100 && y == 100, "overhead is the middle");
    expect(gsvSkyXY(p.s[1], 100, 100, 90, x, y) && x == 190 && y == 100, "on the horizon, east is the right edge");
    expect(gsvSkyXY(p.s[2], 100, 100, 90, x, y) && x == 100 && y == 145, "half way up, south is below the middle");
    expect(p.s[3].el == -1 && !gsvSkyXY(p.s[3], 100, 100, 90, x, y) && p.s[3].cno == 20, "no position yet: heard, but not on the map");
    gsvFeedLine(p, "$GLGSV,1,1,01,66,30,300,33,1*00", 1000);
    expect(gsaFeedLine(p, "$GNGSA,A,3,02,12,,,,,,,,,,,1.5,0.9,1.2,1*00", 1010), "a GSA sentence");
    expect(gsvInFix(p.s[0], 1100) && !gsvInFix(p.s[1], 1100) && gsvInFix(p.s[2], 1100), "the listed GPS satellites are in the fix");
    expect(!gsvInFix(p.s[4], 1100), "a GLONASS satellite is not marked by a GPS list");
    gsaFeedLine(p, "$GNGSA,A,3,66,,,,,,,,,,,,1.5,0.9,1.2,2*00", 1020); expect(gsvInFix(p.s[4], 1100), "the system number picks the system");
    expect(!gsvInFix(p.s[0], 9000), "an old list is forgotten");
    expect(!gsaFeedLine(p, "$GPGSV,1,1,00,1*00", 1030), "other sentences are not GSA"); }
  { GsvTable q; gsaFeedLine(q, "$GNGSA,A,3,02,,,,,,,,,,,,1.5,0.9,1.2,1*00", 1000); expect(gsvFixMode(q, 1100) == 3, "3D fix from GSA");
    gsaFeedLine(q, "$GNGSA,A,2,02,,,,,,,,,,,,1.5,0.9,1.2,1*00", 1200); expect(gsvFixMode(q, 1300) == 2 && gsvFixMode(q, 9000) == 0, "2D, and an old one is forgotten");
    gsaFeedLine(q, "$GNGSA,A,1,,,,,,,,,,,,,99.9,99.9,99.9,1*00", 9100); expect(gsvFixMode(q, 9200) == 0, "no fix"); }
  { GsvTable c; char line[120]; const char *sys[2] = {"GP", "GA"};                 // eight in use from each of two systems: more than 12
    for (int j = 0; j < 2; j++) for (int i = 1; i <= 8; i++) { snprintf(line, sizeof line, "$%sGSV,1,1,08,%02d,45,120,30,1*00", sys[j], i); gsvFeedLine(c, line, 100); }
    gsaFeedLine(c, "$GNGSA,A,3,01,02,03,04,05,06,07,08,,,,,1.5,0.9,1.2,1*00", 110); gsaFeedLine(c, "$GNGSA,A,3,01,02,03,04,05,06,07,08,,,,,1.5,0.9,1.2,3*00", 110);
    expect(gsvUsedCount(c, 200) == 16 && gsvUsedCount(c, 9000) == 0, "satellites in use are counted past 12"); }
  expect(gsvLetter('P') == 'G' && gsvLetter('L') == 'R' && gsvLetter('A') == 'E' && gsvLetter('B') == 'C' && gsvLetter('Q') == 'J', "system letters");
  expect(strcmp(gsvDopWord(0.9), "very good") == 0 && strcmp(gsvDopWord(3), "good") == 0 && strcmp(gsvDopWord(8), "fair") == 0 && strcmp(gsvDopWord(25), "poor") == 0, "HDOP words");
  { auto send = [](NmeaParser &p, const char *body) { unsigned x = 0; for (const char *c = body; *c; c++) x ^= (unsigned char)*c; char l[128]; snprintf(l, sizeof l, "$%s*%02X\n", body, x); for (const char *c = l; *c; c++) p.feed(*c); };
    NmeaParser p; send(p, "GNGGA,120000.00,3730.0000,N,12200.0000,W,1,09,0.92,245.3,M,-30.0,M,,");
    expect(p.fix.valid && p.fix.sats == 9 && fabs(p.fix.hdop - 0.92) < 1e-6 && p.fix.haveAlt && fabs(p.fix.altM - 245.3) < 1e-6, "HDOP and altitude from GGA");
    send(p, "GNGGA,120001.00,3730.0000,N,12200.0000,W,1,03,4.10,,M,,M,,"); expect(!p.fix.haveAlt, "no altitude given");
    send(p, "GNGGA,120002.00,,,,,0,00,99.99,,,,,,"); expect(!p.fix.valid && !p.fix.haveAlt, "no fix"); }
  { GsvTable t; if (gsvStrongCount(t, 20, 1000) != -1) { fails++; printf("FAIL: no signal list yet must read as unknown\n"); }
    const char *l = "$GPGSV,1,1,05,01,40,100,25,02,50,200,20,03,10,020,19,04,60,300,,05,30,150,41*00";
    gsvFeedLine(t, l, 1000);
    if (gsvStrongCount(t, 20, 1000) != 3) { fails++; printf("FAIL: three satellites at 20 or more\n"); }
    if (gsvStrongCount(t, 20, 1000 + 4000) != 0) { fails++; printf("FAIL: old readings do not count\n"); } }
  printf(fails ? "%d FAILED\n" : "all GSV tests passed\n", fails); return fails ? 1 : 0;
}
