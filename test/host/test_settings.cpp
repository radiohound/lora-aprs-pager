// Host tests for src/settings_core.h.  Run:  c++ -std=c++17 -I src test/host/test_settings.cpp -o /tmp/test_settings && /tmp/test_settings
#include <cstdio>
#include <map>
#include "settings_core.h"
static int fails = 0;
static void expect(bool c, const char *w) { if (!c) { fails++; printf("FAIL: %s\n", w); } }
using M = std::map<std::string, std::string>;
static M good() { return {{"call","k6atv-6"},{"path","wide1-1"},{"table","/"},{"sym","["},{"comment","T-LoRa Pager"},{"txdbm","20"},{"moving","60"},{"stationary","10"},{"movem","150"},{"auto","0"},{"haptic","1"},{"batsnd","1"},{"startsnd","1"},{"msgsnd","1"},{"vol","4"},{"bright","160"},{"tz","-8"},{"dst","1"},{"baticon","1"},{"dim","60"},{"off","300"},{"gpssl","1"},{"gpsmv","60"},{"gpsst","5"},{"gpsmo","0"},{"gpsbk","60"},{"rxd","0"},{"slow40","0"},{"gpsoff","0"},{"headup","0"},{"mapterr","0"},{"tedge","0"},{"comev","1"},{"status",""},{"stmin","60"},{"smart","0"},{"bfmt","0"},{"balt","0"},{"sf","12"},{"bw","125"},{"freq","433.775"},{"hgyro","0"},{"ppos","0"}}; }
static bool parse(const M &m, PagerSettings &s, std::string &err) { return settingsParse([&](const char *k, std::string &v) { auto i = m.find(k); if (i == m.end()) return false; v = i->second; return true; }, s, err); }
int main() {
  PagerSettings s; std::string err;
  { M q = good(); q["startsnd"] = "0"; PagerSettings u; std::string e; expect(parse(q, u, e) && !u.startSound && settingsToJson(u).find("\"startsnd\":0,") != std::string::npos, "start-up sound off is parsed and carried");
    std::string later; expect(PagerSettings().startSound && settingsLaterDefault("startsnd", later) && later == "1", "on by default, also for settings saved earlier"); }
  expect(parse(good(), s, err), "good form parses");
  expect(std::string(s.call) == "K6ATV-6" && std::string(s.path) == "WIDE1-1", "call and path are upper-cased");
  expect(s.table == '/' && s.sym == '[' && s.txDbm == 20 && s.movingSec == 60 && s.stationaryMin == 10 && s.moveMetres == 150 && !s.autoAtBoot && s.haptic && s.brightness == 160, "values");
  auto bad = [&](const char *field, const char *val, const char *what) { M m = good(); m[field] = val; PagerSettings t = s; t.txDbm = 7; std::string e; expect(!parse(m, t, e) && t.txDbm == 7 && !e.empty(), what); };
  bad("call", "", "empty call refused"); bad("call", "K6", "short call refused"); bad("call", "ABCDEFG-1", "long call refused");
  bad("call", "KKKKK", "call without digit refused"); bad("call", "12345", "call without letter refused"); bad("call", "K6ATV-16", "SSID 16 refused");
  bad("call", "K6ATV-", "empty SSID refused"); bad("call", "K6 ATV", "space in call refused"); bad("call", "K6ATV-1x", "non-numeric SSID refused");
  bad("path", "WIDE1-1,WIDE2-1,WIDE3-1,WIDE4-1", "four hops refused"); bad("path", "wide1/1", "slash in path refused"); bad("path", "WIDE1-1,", "trailing comma refused");
  bad("path", "VERYLONGHOPNAME", "long hop refused");
  bad("table", "", "empty table refused"); bad("table", "ab", "two-char table refused"); bad("table", "!", "bad table refused"); bad("sym", " ", "space symbol refused"); bad("sym", "\x7f", "DEL symbol refused");
  bad("comment", "has|bar", "pipe refused"); bad("comment", "has~tilde", "tilde refused"); bad("comment", "line\nbreak", "newline refused");
  bad("comment", "0123456789012345678901234567890123456789012345", "long comment refused");
  bad("txdbm", "23", "23 dBm refused"); bad("txdbm", "1", "1 dBm refused"); bad("txdbm", "abc", "non-number refused"); bad("txdbm", "20x", "trailing junk refused"); bad("txdbm", "", "empty number refused");
  bad("moving", "29", "moving too fast refused"); bad("moving", "3601", "moving too slow refused"); bad("stationary", "0", "0 min refused"); bad("stationary", "121", "121 min refused");
  bad("gpssl", "2", "GPS sleep 2 refused"); bad("gpsmv", "14", "GPS move wake 14 s refused"); bad("gpsmv", "601", "GPS move wake 601 s refused");
  bad("gpsst", "0", "GPS still wake 0 min refused"); bad("gpsst", "61", "GPS still wake 61 min refused"); bad("gpsmv", "x", "GPS move wake non-number refused");
  bad("movem", "19", "19 m refused"); bad("auto", "2", "auto 2 refused"); bad("bright", "9", "dark refused"); bad("bright", "256", "256 refused"); bad("tz", "15", "tz 15 refused"); { M m = good(); m["call"] = "W1AW-01"; std::string e; PagerSettings t; expect(!parse(m, t, e), "SSID with a leading zero refused"); } bad("tz", "-13", "tz -13 refused"); bad("dst", "2", "dst 2 refused"); bad("baticon", "2", "baticon 2 refused"); bad("dim", "-1", "dim -1 refused"); bad("off", "3601", "off 3601 refused");
  { expect(s.gpsSleep && s.gpsMoveSec == 60 && s.gpsStillMin == 5, "GPS sleep values parsed");
    M m = good(); m["gpssl"] = "0"; m["gpsmv"] = "15"; m["gpsst"] = "60"; PagerSettings t; std::string e; expect(parse(m, t, e) && !t.gpsSleep && t.gpsMoveSec == 15 && t.gpsStillMin == 60, "GPS sleep edge values accepted");
    std::string j = settingsToJson(t); expect(j.find("\"gpssl\":0") != std::string::npos && j.find("\"gpsmv\":15") != std::string::npos && j.find("\"gpsst\":60") != std::string::npos, "JSON carries the GPS sleep settings");
    { M m2 = good(); m2["gpsmo"] = "1"; m2["gpsbk"] = "240"; PagerSettings u; std::string e2; expect(parse(m2, u, e2) && u.gpsMotion && u.gpsBackstopMin == 240, "motion wake settings parsed");
      std::string j2 = settingsToJson(u); expect(j2.find("\"gpsmo\":1") != std::string::npos && j2.find("\"gpsbk\":240") != std::string::npos, "JSON carries the motion wake settings");
      M m3 = good(); m3["rxd"] = "1"; PagerSettings r; std::string e3; expect(parse(m3, r, e3) && r.rxDuty && settingsToJson(r).find("\"rxd\":1") != std::string::npos, "burst receive setting parsed and in the JSON");
      PagerSettings d3; expect(!d3.rxDuty, "default: burst receive off");
      PagerSettings d2; expect(d2.gpsMotion && d2.gpsBackstopMin == 60, "defaults: motion wake on, 60 min backstop");
      PagerSettings mw; mw.gpsMotion = false; settingsUpgradeMotion(mw, false); expect(mw.gpsMotion, "motion wake upgrade: a saved off becomes on, once");
      mw.gpsMotion = false; settingsUpgradeMotion(mw, true); expect(!mw.gpsMotion, "motion wake upgrade: a later off is kept"); }
    PagerSettings d;
#if defined(BOARD_TDECK) || defined(BOARD_TBEAM)
    expect(d.gpsSleep && d.gpsMoveSec == 60 && d.gpsStillMin == 1, "defaults (T-Deck, T-Beam): GPS sleeps, 60 s moving, 1 min still");
#else
    expect(d.gpsSleep && d.gpsMoveSec == 60 && d.gpsStillMin == 5, "defaults: GPS sleeps, 60 s moving, 5 min still");
#endif
  }
  { // T-Deck GPS wake upgrade (once): old defaults become sleep on, 1 min; other values and later choices are left alone
    PagerSettings a; a.gpsSleep = false; a.gpsStillMin = 5; settingsUpgradeGpsWake(a, false); expect(a.gpsSleep && a.gpsStillMin == 1, "GPS wake upgrade: old defaults (off, 5 min) become on, 1 min");
    PagerSettings b; b.gpsSleep = false; b.gpsStillMin = 5; settingsUpgradeGpsWake(b, true); expect(!b.gpsSleep && b.gpsStillMin == 5, "GPS wake upgrade: not applied again once chosen");
    PagerSettings c; c.gpsSleep = true; c.gpsStillMin = 5; settingsUpgradeGpsWake(c, false); expect(c.gpsSleep && c.gpsStillMin == 5, "GPS wake upgrade: sleep already on with 5 min is left alone");
    PagerSettings d2; d2.gpsSleep = false; d2.gpsStillMin = 10; settingsUpgradeGpsWake(d2, false); expect(!d2.gpsSleep && d2.gpsStillMin == 10, "GPS wake upgrade: other values left alone"); }
  { // a pager saved by the first release has none of the later settings: they must read as defaults and everything else must load
    M old = good(); for (const char *k : {"tz", "dst", "baticon", "dim", "off", "gpssl", "gpsmv", "gpsst", "gpsmo", "gpsbk", "rxd", "slow40", "gpsoff", "headup", "mapterr", "tedge", "batsnd", "msgsnd", "vol", "comev", "status", "stmin", "smart", "bfmt", "balt", "sf", "bw", "freq", "hgyro", "ppos"}) old.erase(k);
    PagerSettings t; std::string e;
    bool ok = settingsParse([&](const char *k, std::string &v) { auto i = old.find(k); if (i != old.end()) { v = i->second; return true; } return settingsLaterDefault(k, v); }, t, e);
    expect(ok && std::string(t.call) == "K6ATV-6" && t.gpsSleep && t.gpsMoveSec == 60 && t.gpsStillMin == PagerSettings().gpsStillMin && t.offSec == 300 && t.dimSec == 60 && t.utcOffset == -8 && t.usDst && t.batIcon, "settings saved by an older version load with the defaults for the new ones");
    std::string dummy; expect(!settingsLaterDefault("call", dummy) && !settingsLaterDefault("bright", dummy), "no silent default for the original fields"); }
  { PagerSettings d; expect(d.commentEvery == 10 && d.status[0] == 0 && d.statusMin == 60, "defaults: comment with every tenth beacon, no status, 60 minutes");
    std::string a, b, c; expect(settingsLaterDefault("comev", a) && a == "10" && settingsLaterDefault("status", b) && b == "" && settingsLaterDefault("stmin", c) && c == "60", "older saved settings read the same");
    M m = good(); m["comev"] = "5"; m["status"] = "  on the hill, \"QRV\"  "; m["stmin"] = "30"; PagerSettings u; std::string e; expect(parse(m, u, e) && u.commentEvery == 5 && std::string(u.status) == "on the hill, \"QRV\"" && u.statusMin == 30, "comment turn and status parsed, text trimmed");
    std::string j = settingsToJson(u); expect(j.find("\"comev\":5,\"status\":\"on the hill, \\\"QRV\\\"\",\"stmin\":30,\"smart\":0,\"bfmt\":0,\"balt\":0,\"sf\":12,\"bw\":125,\"freq\":433.7750,\"hgyro\":0,\"ppos\":0,\"digimov\":1,\"bletx\":1}") != std::string::npos, "JSON carries them, quotes escaped");
    m["status"] = std::string(62, 'x'); expect(parse(m, u, e), "62 characters of status"); m["status"] = std::string(63, 'x'); expect(!parse(m, u, e), "63 refused");
    m["status"] = "a|b"; expect(!parse(m, u, e), "reserved character refused"); m["status"] = ""; m["comev"] = "0"; expect(!parse(m, u, e), "every 0 refused"); m["comev"] = "101"; expect(!parse(m, u, e), "every 101 refused");
    m["comev"] = "1"; m["stmin"] = "9"; expect(!parse(m, u, e), "status more often than 10 minutes refused");
    PagerSettings big; memset(big.status, '"', 62); big.status[62] = 0; memset(big.comment, '\\', 43); big.comment[43] = 0; std::string k = settingsToJson(big); expect(k.back() == '}' && k.find("\"freq\":433.7750,\"hgyro\":1,\"ppos\":1,\"digimov\":1,\"bletx\":1}") != std::string::npos, "the longest text still fits the JSON"); }
  { M m = good(); m["smart"] = "0"; m["hgyro"] = "0"; m["ppos"] = "0"; PagerSettings u; std::string e; expect(parse(m, u, e) && !u.smartBeacon && !u.gyroHeading && !u.predictPos, "a saved choice of off stays off"); }
  // only what the pager's menus changed is saved: it is kept, and the rest has the defaults
  { M only = {{"call", "W1AW-7"}, {"comment", "set on the pager \"here\""}, {"msgsnd", "5"}, {"path", "WIDE2-1"}}; PagerSettings u; std::string e;
    SettingsGet get = [&](const char *k, std::string &v) { auto it = only.find(k); if (it == only.end()) return false; v = it->second; return true; };
    PagerSettings d; expect(settingsLoad(get, u, e) && !strcmp(u.call, "W1AW-7") && !strcmp(u.comment, "set on the pager \"here\"") && u.msgSound == 5 && !strcmp(u.path, "WIDE2-1"), "a partly saved pager keeps what it has");
    expect(u.txDbm == d.txDbm && u.movingSec == d.movingSec && u.commentEvery == d.commentEvery && u.smartBeacon == d.smartBeacon && u.brightness == d.brightness, "and has the defaults for the rest"); }
  { PagerSettings u; std::string e; SettingsGet none = [](const char *, std::string &) { return false; }; expect(settingsLoad(none, u, e) && settingsToJson(u) == settingsToJson(PagerSettings()), "nothing saved: exactly the defaults"); }
  { std::string j = settingsToJson(PagerSettings()), v; size_t at = 1; int n_ = 0; bool all = true; while ((at = j.find("\":", at)) != std::string::npos) { size_t s0 = j.rfind('"', at - 1); std::string k = j.substr(s0 + 1, at - s0 - 1); all = all && settingsDefaultText(k.c_str(), v); n_++; at += 2; } expect(all && n_ > 35, "every field has a default text"); }
  { M bad = {{"call", "nonsense!"}}; PagerSettings u; std::string e; expect(!settingsLoad([&](const char *k, std::string &v) { auto it = bad.find(k); if (it == bad.end()) return false; v = it->second; return true; }, u, e), "a damaged value is still refused"); }
  { PagerSettings d; expect(d.smartBeacon, "smart beaconing is on by default"); std::string v; expect(settingsLaterDefault("smart", v) && v == "1", "and on for older saved settings");
    M m = good(); m["smart"] = "1"; PagerSettings u; std::string e; expect(parse(m, u, e) && u.smartBeacon && settingsToJson(u).find("\"smart\":1,") != std::string::npos, "smart beaconing parsed and carried"); m["smart"] = "2"; expect(!parse(m, u, e), "2 refused"); }
  { PagerSettings d; expect(d.beaconFormat == 1 && d.sendAltitude, "beacons are compressed, with the altitude, by default"); std::string a, b; expect(settingsLaterDefault("bfmt", a) && a == "1" && settingsLaterDefault("balt", b) && b == "1", "and for older saved settings");
    M m = good(); m["bfmt"] = "1"; m["balt"] = "1"; PagerSettings u; std::string e; expect(parse(m, u, e) && u.beaconFormat == 1 && u.sendAltitude && settingsToJson(u).find("\"bfmt\":1,\"balt\":1,") != std::string::npos, "compressed beacon with altitude parsed and carried");
    { M q = good(); q["bfmt"] = "0"; q["balt"] = "0"; PagerSettings o; expect(parse(q, o, e) && o.beaconFormat == 0 && !o.sendAltitude, "a saved plain, no altitude, stays"); }
    for (const char *bad : {"2", "-1", "", "x"}) { M q = good(); q["bfmt"] = bad; expect(!parse(q, u, e), "other formats refused"); }
    for (const char *bad : {"2", "-1", "", "x"}) { M q = good(); q["balt"] = bad; expect(!parse(q, u, e), "other altitude values refused"); } }
  { PagerSettings d; expect(d.sf == 12, "SF12 by default"); std::string v; expect(settingsLaterDefault("sf", v) && v == "12", "and for older saved settings");
    for (int k = 5; k <= 12; k++) { M m = good(); m["sf"] = std::to_string(k); PagerSettings u; std::string e; expect(parse(m, u, e) && u.sf == k && settingsToJson(u).find("\"sf\":" + std::to_string(k) + ",") != std::string::npos, "SF5 to SF12 parsed and carried"); }
    for (const char *bad : {"4", "13", "0", "", "seven"}) { M m = good(); m["sf"] = bad; PagerSettings u; std::string e; expect(!parse(m, u, e), "other spreading factors refused"); }
    { PagerSettings d2; expect(d2.bwKHz == 125.0f && fabs(d2.freqMHz - 433.775) < 1e-9, "bandwidth 125 kHz and 433.775 MHz by default");
      std::string v1, v2; expect(settingsLaterDefault("bw", v1) && v1 == "125" && settingsLaterDefault("freq", v2) && v2 == "433.775", "and for older saved settings"); }
    for (const char *bw : {"31.25", "62.5", "125", "250", "500", " 250 ", "250.0"}) { M m = good(); m["bw"] = bw; PagerSettings u; std::string e; expect(parse(m, u, e), "bandwidths accepted"); }
    { M m = good(); m["bw"] = "250"; PagerSettings u; std::string e; expect(parse(m, u, e) && u.bwKHz == 250.0f && settingsToJson(u).find("\"bw\":250,") != std::string::npos, "bandwidth carried"); m["bw"] = "62.5"; expect(parse(m, u, e) && settingsToJson(u).find("\"bw\":62.5,") != std::string::npos, "62.5 carried"); }
    for (const char *bw : {"7.8", "100", "0", "-125", "", "abc", "125x", "nan", "inf"}) { M m = good(); m["bw"] = bw; PagerSettings u; std::string e; expect(!parse(m, u, e) && e.find("Bandwidth") != std::string::npos, "other bandwidths refused"); }
    for (const char *f : {"433.775", "434.855", "439.9125", "420", "450", "433.7750", " 433.9 "}) { M m = good(); m["freq"] = f; PagerSettings u; std::string e; expect(parse(m, u, e), "frequencies accepted"); }
    { M m = good(); m["freq"] = "439.9125"; PagerSettings u; std::string e; expect(parse(m, u, e) && fabs(u.freqMHz - 439.9125) < 1e-9 && settingsToJson(u).find("\"freq\":439.9125,") != std::string::npos, "439.9125 carried exactly"); }
    for (const char *f : {"419.99", "450.01", "868.1", "433.7751", "433.776", "0", "-1", "", "abc", "433,775", "433.775 MHz", "nan", "inf", "1e3"}) { M m = good(); m["freq"] = f; PagerSettings u; std::string e; expect(!parse(m, u, e) && e.find("Frequency") != std::string::npos, "other frequencies refused"); } }
  { PagerSettings d; expect(d.gyroHeading, "the gyro-steadied heading is on by default"); std::string v; expect(settingsLaterDefault("hgyro", v) && v == "1", "and for older saved settings");
    M m = good(); m["hgyro"] = "1"; PagerSettings u; std::string e; expect(parse(m, u, e) && u.gyroHeading && settingsToJson(u).find("\"hgyro\":1,") != std::string::npos, "parsed and carried"); m["hgyro"] = "2"; expect(!parse(m, u, e), "2 refused"); }
  { PagerSettings d; expect(d.predictPos, "the predicted position is on by default"); std::string v; expect(settingsLaterDefault("ppos", v) && v == "1", "and for older saved settings");
    M m = good(); m["ppos"] = "1"; PagerSettings u; std::string e; expect(parse(m, u, e) && u.predictPos && settingsToJson(u).find("\"ppos\":1,\"digimov\":1,\"bletx\":1}") != std::string::npos, "parsed and carried"); m["ppos"] = "2"; expect(!parse(m, u, e), "2 refused"); }
  { M m = good(); m.erase("bright"); std::string e; PagerSettings t; expect(!parse(m, t, e) && e.find("bright") != std::string::npos, "missing field named in the error"); }
  { M m = good(); m["table"] = "L"; m["sym"] = "&"; PagerSettings t; std::string e; expect(parse(m, t, e) && t.table == 'L' && t.sym == '&', "overlay symbol L& accepted"); }
  { M m = good(); m["table"] = "\\"; m["sym"] = "&"; PagerSettings t; std::string e; expect(parse(m, t, e) && t.table == '\\', "alternate table accepted"); }
  { M m = good(); m["comment"] = ""; m["path"] = ""; PagerSettings t; std::string e; expect(parse(m, t, e) && t.comment[0] == 0 && t.path[0] == 0, "empty comment and path are fine"); }
  { M m = good(); m["comment"] = "  spaced  "; PagerSettings t; std::string e; expect(parse(m, t, e) && std::string(t.comment) == "spaced", "comment is trimmed"); }
  // JSON round trip including characters that need escaping
  { PagerSettings t; strcpy(t.comment, "say \"hi\" \\o/"); std::string j = settingsToJson(t);
    expect(j.find("\"comment\":\"say \\\"hi\\\" \\\\o/\"") != std::string::npos, "JSON escapes quotes and backslashes");
    t.table = '\\'; j = settingsToJson(t); expect(j.find("\"table\":\"\\\\\"") != std::string::npos, "JSON escapes a backslash table"); }
  expect(std::string(PagerSettings().call) == "N0CALL", "default call is N0CALL");
  { M m4 = good(); m4["slow40"] = "1"; PagerSettings u4; std::string e4; expect(parse(m4, u4, e4) && u4.slow40, "slow processor setting parsed");
    std::string j4 = settingsToJson(u4); expect(j4.find("\"slow40\":1,") != std::string::npos, "JSON carries it");
    PagerSettings d4; expect(d4.slow40 && d4.gpsPowerOff, "both screen-off power settings are on by default"); }
  { PagerSettings o; o.slow40 = false; o.gpsPowerOff = false; settingsUpgradePower(o, false); expect(o.slow40 && o.gpsPowerOff, "settings saved before: both switched on once");
    o.slow40 = false; o.gpsPowerOff = false; settingsUpgradePower(o, true); expect(!o.slow40 && !o.gpsPowerOff, "switched off since: kept off"); }
  { M m5 = good(); m5["gpsoff"] = "1"; PagerSettings u5; std::string e5; expect(parse(m5, u5, e5) && u5.gpsPowerOff, "GPS power off setting parsed");
    std::string j5 = settingsToJson(u5); expect(j5.find("\"gpsoff\":1,") != std::string::npos, "JSON carries it"); }
  { PagerSettings d9; expect(d9.batSound, "low battery sound is on by default");
    M m9 = good(); m9["batsnd"] = "0"; PagerSettings u9; std::string e9; expect(parse(m9, u9, e9) && !u9.batSound && settingsToJson(u9).find("\"batsnd\":0,") != std::string::npos, "it can be switched off, and the JSON carries it"); }
  { PagerSettings d10; expect(d10.msgSound == 5, "reading the message aloud is the default");
    M m10 = good(); m10["msgsnd"] = "4"; PagerSettings u10; std::string e10; expect(parse(m10, u10, e10) && u10.msgSound == 4 && settingsToJson(u10).find("\"msgsnd\":4,") != std::string::npos, "another can be chosen, and the JSON carries it");
    m10["msgsnd"] = "5"; expect(parse(m10, u10, e10) && u10.msgSound == 5, "5 reads the message aloud");
    m10["msgsnd"] = "6"; expect(!parse(m10, u10, e10), "no sound number 6"); }
  { PagerSettings d12; expect(d12.volume == 4, "volume 4 of 5 by default");
    M m12 = good(); m12["vol"] = "2"; PagerSettings u12; std::string e12; expect(parse(m12, u12, e12) && u12.volume == 2 && settingsToJson(u12).find("\"vol\":2,") != std::string::npos, "it can be changed, and the JSON carries it");
    m12["vol"] = "0"; expect(!parse(m12, u12, e12), "no volume 0"); m12["vol"] = "6"; expect(!parse(m12, u12, e12), "no volume 6"); }
  { PagerSettings d6; expect(d6.moveMetres == 200, "moved distance defaults to 200 m");
    PagerSettings a1; a1.moveMetres = 150; settingsUpgradeMove(a1, false); expect(a1.moveMetres == 200, "an old saved 150 m becomes 200");
    PagerSettings a2; a2.moveMetres = 150; settingsUpgradeMove(a2, true); expect(a2.moveMetres == 150, "150 chosen since then is kept");
    PagerSettings a3; a3.moveMetres = 300; settingsUpgradeMove(a3, false); expect(a3.moveMetres == 300, "another saved distance is kept"); }
  { M m7 = good(); m7["headup"] = "1"; PagerSettings u7; std::string e7; expect(parse(m7, u7, e7) && u7.headingUp, "heading-up setting parsed");
    std::string j7 = settingsToJson(u7); expect(j7.find("\"headup\":1,") != std::string::npos, "JSON carries it");
    PagerSettings d7; expect(d7.headingUp, "heading-up is on by default");
    std::string later; expect(settingsLaterDefault("headup", later) && later == "1", "settings saved before heading-up existed read as on");
    M off = good(); off["headup"] = "0"; PagerSettings u0; expect(parse(off, u0, e7) && !u0.headingUp, "a saved north-up choice is kept"); }
  { M m8 = good(); m8["mapterr"] = "1"; m8["tedge"] = "1"; PagerSettings u8; std::string e8; expect(parse(m8, u8, e8) && u8.terrain == 1 && u8.trailEdge, "map terrain and trail outline parsed");
    { M m9 = good(); m9["mapterr"] = "2"; PagerSettings u9; std::string e9; expect(parse(m9, u9, e9) && u9.terrain == 2 && settingsToJson(u9).find("\"mapterr\":2") != std::string::npos, "terrain off");
      m9["mapterr"] = "3"; expect(!parse(m9, u9, e9), "terrain 3 refused"); }
    std::string j8 = settingsToJson(u8); expect(j8.find("\"mapterr\":1,\"tedge\":1,") != std::string::npos && j8.find("\"ppos\":0,\"digimov\":1,\"bletx\":1}") == j8.size() - 31, "JSON carries them, and is not cut off");
    PagerSettings d8; expect(d8.terrain == 0 && !d8.trailEdge, "full terrain and no trail outline by default"); }
  // ---- LoRa Voice (experimental): off by default, every key optional, limits checked
  { M m = good(); m["vsf"] = "8"; m["vrate"] = "3200"; PagerSettings u; std::string e; expect(parse(m, u, e) && u.voiceSf == 8 && u.voiceRate == 1600, "SF8 with 3200 is corrected to 1600"); }
  { M m = good(); m["vsf"] = "7"; m["vrate"] = "1200"; PagerSettings u; std::string e; expect(parse(m, u, e) && u.voiceRate == 1600, "a saved 1200 becomes 1600"); }
  { M m = good(); PagerSettings u; std::string e; expect(parse(m, u, e) && !u.voiceBackup, "default: no backup copy");
    m["vbk"] = "1"; expect(parse(m, u, e) && u.voiceBackup && settingsToJson(u).find("\"vbk\":1,") != std::string::npos, "backup copy on at SF7 + 3200, and in the JSON");
    m["vsf"] = "8"; m["vrate"] = "1600"; expect(parse(m, u, e) && !u.voiceBackup && u.voiceSf == 8 && u.voiceRate == 1600, "SF8 + backup: the backup is switched off, SF8 stays");
    m["vbk"] = "2"; expect(!parse(m, u, e), "backup copy 2 refused"); }
  { M m = good(); PagerSettings u; std::string e; expect(parse(m, u, e) && !u.voiceOn && u.voiceKHz == 433200 && u.voiceSf == 7 && u.voiceDbm == 22 && u.voiceRate == 3200 && u.voiceGain == 18 && u.voiceRing, "voice is off by default and settings without voice keys still load");
    m["voice"] = "1"; m["vkhz"] = "433300"; m["vsf"] = "5"; m["vdbm"] = "22"; m["vrate"] = "3200"; m["vgain"] = "24"; m["vring"] = "0";
    expect(parse(m, u, e) && u.voiceOn && u.voiceKHz == 433300 && u.voiceSf == 5 && u.voiceDbm == 22 && u.voiceRate == 3200 && u.voiceGain == 24 && !u.voiceRing, "voice settings parsed");
    std::string j = settingsToJson(u); expect(j.find("\"voice\":1,\"vkhz\":433300,\"vsf\":5,\"vdbm\":22,\"vrate\":3200,\"vgain\":24,\"vring\":0,") != std::string::npos, "and carried in the JSON");
    const char *bad[][2] = {{"voice", "2"}, {"vkhz", "419999"}, {"vkhz", "450001"}, {"vsf", "4"}, {"vsf", "13"}, {"vdbm", "1"}, {"vdbm", "23"}, {"vrate", "2500"}, {"vrate", "1199"}, {"vgain", "11"}, {"vgain", "31"}, {"vring", "x"}};
    for (auto &b : bad) { M t = good(); t[b[0]] = b[1]; PagerSettings w; expect(!parse(t, w, e), (std::string("refused: ") + b[0] + "=" + b[1]).c_str()); } }
  { M m = good(); PagerSettings u; std::string e; expect(parse(m, u, e) && !u.voiceAuto && u.voiceAllow[0] == 0, "answering by itself is off by default, with no list");
    m["vauto"] = "1"; m["vallow"] = "k6atv, w1aw-7"; expect(!parse(m, u, e), "a list with a space is refused");
    m["vallow"] = "k6atv,W1AW-7"; expect(parse(m, u, e) && u.voiceAuto && std::string(u.voiceAllow) == "K6ATV,W1AW-7", "upper-cased and kept");
    expect(settingsToJson(u).find("\"vring\":1,\"vauto\":1,\"vbk\":0,\"vallow\":\"K6ATV,W1AW-7\",\"comev\"") != std::string::npos, "carried in the JSON");
    const char *bad[] = {"K6ATV,", ",K6ATV", "K6ATV,,W1AW", "NOCALL", "AB", "K6ATV-16", "K6ATV-1,W1AW-99"};
    for (auto b : bad) { M t = good(); t["vallow"] = b; PagerSettings w; expect(!parse(t, w, e), (std::string("refused list: ") + b).c_str()); }
    M t = good(); t["vallow"] = std::string(63, 'A'); PagerSettings w; expect(!parse(t, w, e), "too long");
    t["vallow"] = ""; expect(parse(t, w, e) && w.voiceAllow[0] == 0, "an empty list is fine"); t["vauto"] = "2"; expect(!parse(t, w, e), "vauto 2 refused"); }
  { PagerSettings now; now.voiceOn = true; now.voiceKHz = 433400; now.voiceSf = 8; now.voiceDbm = 17; now.voiceRate = 1600; now.voiceGain = 20; now.voiceRing = false; now.voiceAuto = true; now.voiceBackup = false; strcpy(now.voiceAllow, "W1AW");
    PagerSettings page; std::string err;
    const bool ok = settingsParse([&](const char *k, std::string &v) {          // the setup page: everything but voice
      if (settingsNotOnPage(now, k, v)) return true;
      return settingsDefaultText(k, v); }, page, err);
    expect(ok && page.voiceOn && page.voiceKHz == 433400 && page.voiceSf == 8 && page.voiceDbm == 17 && page.voiceRate == 1600 && page.voiceGain == 20 && !page.voiceRing && page.voiceAuto && !page.voiceBackup && !strcmp(page.voiceAllow, "W1AW"), "saving the page keeps the voice settings");
    std::string v; expect(!settingsNotOnPage(now, "call", v) && !settingsNotOnPage(now, "volume", v), "what the page sends is taken from the page"); }
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
