#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <algorithm>
#include <cmath>
#include "aprs.h"
#include "beacontext.h"
static int n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { printf("FAIL: %s\n", what); exit(1); } }
int main() {
  const uint32_t MIN = 60000, HOUR = 60 * MIN;
  { unsigned char f[200]; size_t k = aprsBuildStatus(f, sizeof f, "N0CALL-1", "APZPGR", "WIDE1-1", "On the hill");
    expect(k == 3 + strlen("N0CALL-1>APZPGR,WIDE1-1:>On the hill") && f[0] == 0x3C && f[1] == 0xFF && f[2] == 1 && std::string((char *)f + 3, k - 3) == "N0CALL-1>APZPGR,WIDE1-1:>On the hill", "the status packet");
    k = aprsBuildStatus(f, sizeof f, "N0CALL-1", "APZPGR", "", "x"); expect(std::string((char *)f + 3, k - 3) == "N0CALL-1>APZPGR:>x", "without a path");
    expect(aprsBuildStatus(f, sizeof f, "N0CALL-1", "APZPGR", "", "") == 0 && aprsBuildStatus(f, 10, "N0CALL-1", "APZPGR", "", "text") == 0, "no text, or no room: nothing"); }
  { CommentTurn c; int with = 0; for (int i = 0; i < 12; i++) { with += c.withComment(1); c.beaconSent(); } expect(with == 12, "every 1: every beacon"); }
  { CommentTurn c; char got[16] = {0}; for (int i = 0; i < 12; i++) { got[i] = c.withComment(5) ? 'C' : '.'; c.beaconSent(); }
    for (int i = 0; i < 12; i++) expect((got[i] == 'C') == (i == 0 || i == 5 || i == 10), "every 5: the 1st, 6th and 11th"); }
  { CommentTurn c; expect(c.withComment(10) && c.withComment(10), "a beacon that is not sent does not use up the turn"); c.beaconSent(); expect(!c.withComment(10), "after a sent one it is not due");
    c.restart(); expect(c.withComment(10), "after a change the next one has it"); }
  { CommentTurn c; expect(c.withComment(0) && c.withComment(-3), "nonsense numbers mean every beacon"); }
  { StatusSchedule s; s.beaconSent(2 * MIN, true, HOUR); expect(!s.waiting(), "nothing in the first 10 minutes");
    s.beaconSent(11 * MIN, true, HOUR); expect(s.waiting() && !s.ready(11 * MIN + 19999, true) && s.ready(11 * MIN + 20000, true), "first one 20 s after the first beacon past 10 minutes");
    s.sent(11 * MIN + 20000); expect(!s.waiting(), "done");
    s.beaconSent(40 * MIN, true, HOUR); expect(!s.waiting(), "not again before the time is up");
    s.beaconSent(70 * MIN, true, HOUR); expect(!s.waiting(), "59 minutes 40 s is not an hour");
    s.beaconSent(72 * MIN, true, HOUR); expect(s.waiting(), "after the hour, with the next beacon"); }
  { StatusSchedule s; for (int i = 1; i < 30; i++) s.beaconSent(i * 10 * MIN, false, HOUR); expect(!s.waiting() && !s.ready(400 * MIN, false), "no text: never"); }
  { StatusSchedule s; uint32_t t = 15 * MIN; s.beaconSent(t, true, HOUR); expect(!s.ready(t + MIN, false), "text taken away while waiting: not sent"); }
  { StatusSchedule s; expect(!s.ready(30 * MIN, true) && !s.ready(500 * MIN, true), "without a beacon nothing is ever sent"); }
  { StatusSchedule s; uint32_t t = 15 * MIN; s.beaconSent(t, true, HOUR); s.notSent(t + 20000);
    expect(!s.ready(t + 29999, true) && s.ready(t + 30000, true), "busy: tried again 10 s later"); s.notSent(t + 30000); s.notSent(t + 40000);
    expect(!s.waiting(), "gives up after 3 tries"); s.beaconSent(t + 10 * MIN, true, HOUR); expect(s.waiting(), "and tries after the next beacon"); }
  { StatusSchedule s; uint32_t t = 15 * MIN; s.beaconSent(t, true, HOUR); s.beaconSent(t + 15000, true, HOUR);
    expect(!s.ready(t + 20000, true) && s.ready(t + 35000, true), "another beacon in between: 20 s after that one"); }
  { StatusSchedule s; s.beaconSent(15 * MIN, true, HOUR); s.sent(15 * MIN + 20000); s.restart(); s.beaconSent(20 * MIN, true, HOUR); expect(s.waiting(), "new text goes after the next beacon"); }
  { StatusSchedule s; s.beaconSent(15 * MIN, true, HOUR); s.cancel(); expect(!s.waiting(), "cancelled"); }
  { StatusSchedule s; uint32_t t = 0xFFFFFFFFu - 5000; s.beaconSent(t, true, HOUR); expect(!s.ready(t + 19999, true) && s.ready(t + 20000, true), "across the clock wrapping round");
    s.sent(t + 20000); s.beaconSent(t + 20000 + HOUR, true, HOUR); expect(s.waiting(), "an hour later, after the wrap"); }
  { StatusSchedule s; s.beaconSent(15 * MIN, true, HOUR); s.sent(16 * MIN); s.restart(); s.beaconSent(3 * MIN, true, HOUR); expect(s.waiting(), "after the wrap the first-10-minutes wait does not come back"); }
  printf("all %d beacon text tests passed\n", n); return 0;
}
