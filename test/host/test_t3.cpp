#include <stdio.h>
#include <string>
#include <map>
#include "t3/gate.h"
#include "t3/station.h"
static int bad = 0, n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { bad++; printf("FAIL: %s\n", what); } }
static bool set(Station &s, std::map<std::string, std::string> m, std::string *why = nullptr) {
  std::string err; const bool ok = stationParse([&](const char *k, std::string &v) { if (!m.count(k)) return false; v = m[k]; return true; }, s, err);
  if (why) *why = err; return ok;
}
static bool is(const std::string &t, std::string &line) { return gate::toIs(t.c_str(), t.size(), "N0CALL-10", line); }
int main() {
  Station s;
  expect(!set(s, {{"fix", "1"}}), "no beacon without a place");
  expect(set(s, {{"fix", "1"}, {"fixlat", "37.0021"}, {"fixlon", "-121.583"}}) && s.fix && s.have, "a place and the beacon together");
  expect(stationText(s, "fixlat") == "37.00210" && stationText(s, "fixlon") == "-121.58300", "told as kept");
  expect(!set(s, {{"fixlat", "95"}}) && s.lat > 37 && s.lat < 37.01, "a bad latitude changes nothing");
  expect(!set(s, {{"fixmin", "5"}}) && !set(s, {{"digi", "3"}}) && !set(s, {{"wpass", "short"}}), "out of range");
  expect(!set(s, {{"igate", "1"}}), "the iGate needs a network");
  expect(set(s, {{"igate", "1"}, {"wssid", "Ranch"}, {"wpass", "abcdefgh"}, {"digi", "1"}}) && s.igate && s.digi == 1, "iGate and digipeater");
  expect(!set(s, {{"igsrv", "a b"}}) && !set(s, {{"digi", "2"}, {"fixmin", "x"}}) && s.digi == 1, "all or nothing");

  expect(set(s, {{"bleonly", "1"}}) && s.bleOnly && s.igate && stationText(s, "bleonly") == "1", "Bluetooth only keeps the other settings");
  expect(gate::passcode("N0CALL") == 13023 && gate::passcode("n0call-7") == 13023, "passcode");
  std::string line;
  expect(is("N0CALL-7>APRS,WIDE1-1:>hi", line) && line == "N0CALL-7>APRS,WIDE1-1,qAO,N0CALL-10:>hi", "heard, passed on");
  expect(is("N0CALL-7>APRS::N0CALL-9 :a:b{1\r\nevil", line) && line == "N0CALL-7>APRS,qAO,N0CALL-10::N0CALL-9 :a:b{1", "cut at the line end");
  expect(!is("N0CALL-7>APRS,NOGATE:>hi", line) && !is("N0CALL-7>APRS,RFONLY*:>hi", line), "kept off the internet");
  expect(!is("N0CALL-10>APRS:>me", line) && !is("N0CALL-7>APRS:?APRS?", line) && !is("rubbish", line), "our own, a query, not APRS");
  expect(!is("N0CALL-7>APRS:}W1AW>APRS,TCPIP,N0CALL*:>x", line), "gated once already");

  gate::Heard h; std::string rf;
  const std::string msg = "W1AW-1>APRS,TCPIP*,qAC,T2X::N0CALL-7 :hello{5";
  expect(!gate::toRf(msg, "N0CALL-10", "APZPGR", h, 1000, rf), "nobody heard: nothing to send");
  h.note("N0CALL-7", 1000);
  expect(gate::toRf(msg, "N0CALL-10", "APZPGR", h, 2000, rf) && rf == "N0CALL-10>APZPGR:}W1AW-1>APRS,TCPIP,N0CALL-10*::N0CALL-7 :hello{5", "for a station heard here");
  expect(!gate::toRf(msg, "N0CALL-10", "APZPGR", h, 1000 + gate::Heard::KEEP_MS, rf), "heard too long ago");
  h.note("W1AW-1", 2000);
  expect(!gate::toRf(msg, "N0CALL-10", "APZPGR", h, 3000, rf), "the sender is here on the air");
  gate::Heard h2; h2.note("N0CALL-7", 1);
  expect(!gate::toRf("W1AW-1>APRS,TCPIP*:>status", "N0CALL-10", "APZPGR", h2, 2, rf) && !gate::toRf("# aprsc", "N0CALL-10", "APZPGR", h2, 2, rf), "only messages");
  expect(!gate::toRf("W1AW-1>APRS,NOGATE,TCPIP*::N0CALL-7 :x", "N0CALL-10", "APZPGR", h2, 2, rf), "marked to stay off the air");
  for (int i = 0; i < 60; i++) { char c[10]; snprintf(c, sizeof c, "K1AA-%d", i); h2.note(c, 10 + i); }
  expect(h2.lately("K1AA-59", 100) && !h2.lately("N0CALL-7", 100), "the list is full: the oldest goes");
  printf("%d checks, %d failures\n", n, bad);
  return bad ? 1 : 0;
}
