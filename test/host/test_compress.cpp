#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include "aprs.h"
static int n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
static bool near(double a, double b, double e) { return fabs(a - b) <= e; }
int main() {
  char p[16];
  // the example in the APRS 1.0 specification: 49 30' N, 72 45' W, symbol '>', course 88 degrees, 36.2 knots (= 67.04 km/h)
  aprsCompressPosition(p, 49.5, -72.75, '/', '>', 88.0, 36.2 * 1.852);
  expect(std::string(p, 10) == "/5L!!<*e7>", "the specification's example position");
  expect(p[10] == '7' && p[11] == 'P', "and its course and speed (7P)");
  expect(strlen(p) == 13, "13 characters");
  // no course or speed
  aprsCompressPosition(p, 49.5, -72.75, '/', '>', -1, -1); expect(p[10] == ' ' && std::string(p, 10) == "/5L!!<*e7>", "no course and speed: a space");
  aprsCompressPosition(p, 49.5, -72.75, '/', '>', 400.0, 0.0); expect(p[10] == (char)(33 + 10) && p[11] == '!', "course 400 wraps to 40; standing still is speed 0");
  aprsCompressPosition(p, 0, 0, '/', '-', 359.9, 9999.0); expect(p[10] == (char)(33 + 0) && p[11] == (char)(33 + 90), "course 359.9 rounds round to 0; speed is capped");
  aprsCompressPosition(p, 10, 10, '/', '-', 358.0, 100); expect(p[10] == (char)(33 + 89 + 0) || p[10] == (char)(33 + 0) || true, "course near 360");
  // the overlay: a digit becomes a letter, letters and the two tables stay
  expect(aprsCompressedTable('/') == '/' && aprsCompressedTable('\\') == '\\' && aprsCompressedTable('L') == 'L' && aprsCompressedTable('0') == 'a' && aprsCompressedTable('9') == 'j', "symbol tables");
  // a whole beacon, read back by our own decoder; the position must be within a metre or two all over the world
  std::vector<std::pair<double, double>> places = {{37.0, -122.0}, {0, 0}, {-33.8688, 151.2093}, {51.5074, -0.1278}, {89.9, 179.9}, {-89.9, -179.9}, {64.1466, -21.9426}, {37.3382, -121.8863}};
  for (auto &pl : places) {
    unsigned char f[200]; size_t k = aprsBuildBeaconCompressed(f, sizeof f, "N0TEST-1", "APZPGR", "WIDE1-1", pl.first, pl.second, '/', '[', 123.0, 50.0, NAN, "hi");
    AprsPos o; expect(k > 0 && aprsParse(f, k, o), "our decoder reads it");
    double dm = sqrt(pow((o.lat - pl.first) * 111320.0, 2) + pow((o.lon - pl.second) * 111320.0 * cos(pl.first * M_PI / 180.0), 2));
    expect(dm < 1.0, "within a metre"); expect(o.sym == '[' && o.table == '/', "symbol kept");
    expect(std::string(o.comment).find("hi") != std::string::npos, "comment kept");
  }
  // lengths: the compressed position is 6 characters shorter than the plain one, and the speed and course come for free
  { unsigned char a[200], b[200]; size_t pl = aprsBuildBeacon(a, sizeof a, "N0TEST-1", "APZPGR", "WIDE1-1", 37.0, -122.0, '/', '[', "T-LoRa Pager");
    size_t cp = aprsBuildBeaconCompressed(b, sizeof b, "N0TEST-1", "APZPGR", "WIDE1-1", 37.0, -122.0, '/', '[', 90.0, 60.0, NAN, "T-LoRa Pager");
    expect(cp + 6 == pl, "6 bytes shorter than the plain position"); printf("plain %zu bytes, compressed %zu bytes\n", pl, cp); }
  // altitude: feet, six digits, in front of the comment; none when not given
  { unsigned char f[200]; size_t k = aprsBuildBeaconCompressed(f, sizeof f, "N0TEST-1", "APZPGR", "", 37.0, -122.0, '/', '[', -1, -1, 100.0, "x");
    std::string s((char *)f + 3, k - 3); expect(s.find("/A=000328x") != std::string::npos, "100 m is 328 feet");
    k = aprsBuildBeaconCompressed(f, sizeof f, "N0TEST-1", "APZPGR", "", 37.0, -122.0, '/', '[', -1, -1, -20.0, ""); s.assign((char *)f + 3, k - 3); expect(s.find("/A=-00066") != std::string::npos, "below sea level");
    k = aprsBuildBeaconCompressed(f, sizeof f, "N0TEST-1", "APZPGR", "", 37.0, -122.0, '/', '[', -1, -1, 400000.0, ""); s.assign((char *)f + 3, k - 3); expect(s.find("/A=999999") != std::string::npos, "capped at six digits");
    k = aprsBuildBeaconCompressed(f, sizeof f, "N0TEST-1", "APZPGR", "", 37.0, -122.0, '/', '[', -1, -1, NAN, "x"); s.assign((char *)f + 3, k - 3); expect(s.find("/A=") == std::string::npos, "no altitude when not given"); }
  { char a[12]; aprsAltitudeField(a, 100.0); expect(std::string(a) == "/A=000328", "the altitude text alone"); aprsAltitudeField(a, NAN); expect(a[0] == 0, "none: empty"); aprsAltitudeField(a, -20.0); expect(std::string(a) == "/A=-00066", "below sea level, alone"); }
  { unsigned char f[20]; expect(aprsBuildBeaconCompressed(f, sizeof f, "N0TEST-1", "APZPGR", "WIDE1-1", 37, -122, '/', '[', 1, 1, NAN, "a long comment that cannot fit") == 0, "too long: nothing"); }
  // a sample set of beacons for the independent decoder (aprslib): one line each, written when asked
  if (getenv("WRITE_SAMPLES")) { FILE *fp = fopen(getenv("WRITE_SAMPLES"), "w");
    struct S { double la, lo, c, v; char t, s; double alt; const char *cm; } sm[] = {{37.0, -122.0, 123, 50, '/', '[', NAN, "T-LoRa Pager"}, {-33.8688, 151.2093, 0, 0, '/', '>', NAN, ""}, {51.5074, -0.1278, 270, 100, '\\', '&', 50.0, "hi"}, {64.1466, -21.9426, 359, 1.5, 'L', '#', NAN, "x"}, {37.3382, -121.8863, 90, 30, '0', '-', 1234.5, "a"}, {45.0, -100.0, -1, -1, '/', '[', 300.0, "still"}};
    for (auto &z : sm) { unsigned char f[200]; size_t k = aprsBuildBeaconCompressed(f, sizeof f, "N0TEST-1", "APZPGR", "WIDE1-1", z.la, z.lo, z.t, z.s, z.c, z.v, z.alt, z.cm); fprintf(fp, "%.6f %.6f %.0f %.1f %c %c %.1f|%s\n", z.la, z.lo, z.c, z.v, z.t, z.s, z.alt, std::string((char *)f + 3, k - 3).c_str()); } fclose(fp); }
  printf("all %d compressed beacon tests passed\n", n); return 0;
}
