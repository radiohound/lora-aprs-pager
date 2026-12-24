// Host tests for src/stations.h.  Run:  c++ -std=c++17 test/host/test_stations.cpp -o /tmp/test_stations && /tmp/test_stations
#include <cassert>
#include <cstdio>
#include "../../src/stations.h"

static void hear(Station *t, const char *text, uint32_t ms) {
  AprsPos p; assert(aprsParse((const unsigned char *)text, strlen(text), p));
  stationHeard(t, 3, p, -90, 5, text, strlen(text), ms, 0);
}

int main() {
  Station t[3] = {};
  hear(t, "N0CALL-1>APRS:!3700.00N/12200.00W>one", 10);
  hear(t, "N0CALL-2>APRS,N0CALL-3*:!3701.00N/12200.00W>two", 20);
  hear(t, "N0CALL-1>APRS:!3702.00N/12200.00W>again", 30);
  assert(t[0].used && t[0].count == 2 && t[0].first == 10 && t[0].heard == 30 && !strcmp(t[0].comment, "again"));
  assert(!strcmp(t[1].via, "N0CALL-3") && !t[2].used);
  stationRepeater(t, 3, "N0CALL-9", -100, -3, "x", 1, 40, 0);
  assert(t[2].used && t[2].noPos && t[2].count == 1);
  hear(t, "N0CALL-4>APRS:!3703.00N/12200.00W>four", 50);            // full: the one heard longest ago makes way
  assert(!strcmp(t[1].call, "N0CALL-4") && t[1].count == 1 && !t[1].via[0]);
  stationRepeater(t, 3, "N0CALL-1", -80, 7, "x", 1, 60, 0);          // a known station keeps what we knew
  assert(!strcmp(t[0].comment, "again") && t[0].count == 3 && t[0].rssi == -80 && !t[0].noPos);
  puts("station list tests passed");
}
