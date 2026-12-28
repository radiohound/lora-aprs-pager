// Pager settings: the values, the validation rules, and the JSON for the phone page. Plain C++ (no Arduino), tested in
// test/host/test_settings.cpp. Everything a phone sends is checked here before it is used or saved.
#pragma once
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include "loraparams.h"
#include "voicelink.h"

struct PagerSettings {
  char call[10] = "N0CALL";        // N0CALL = not set yet: the pager will not transmit until you set a real call sign
  char path[21] = "WIDE1-1";
  char table = '/', sym = '[';     // APRS symbol: person
#ifdef BOARD_TDECK
  char comment[44] = "LilyGO T-Deck Plus";
#elif defined(BOARD_TBEAM)
  char comment[44] = "LilyGO T-Beam 1W";
#elif defined(BOARD_T3)
  char comment[44] = "LilyGO T3";
#else
  char comment[44] = "T-LoRa Pager";
#endif
  int commentEvery = 10;            // the comment goes with the first beacon and then every this many
  char status[63] = "";             // a status report, sent as its own packet after a beacon; empty = none
  int statusMin = 60;               // at least this many minutes between status reports
  int beaconFormat = 1;             // 0 = the position as plain text, 1 = compressed with course and speed (aprs.h)
  bool sendAltitude = true;         // the altitude goes in the beacon ("/A=" in feet)
  bool smartBeacon = true;          // smart beaconing: the moving interval follows the speed, and turns are beaconed (beacon.h, turnbeacon.h)
  int txDbm = 22;                   // the chip's most: the pager's small antenna needs it
  int movingSec = 60;              // beacon at most this often while moving
  int stationaryMin = 10;          // beacon this often while standing still
  int moveMetres = 200;            // how far counts as "moved" (GPS drift on a still pager has reached about 170 m)
  bool autoAtBoot = false;         // start auto-beaconing at power-on
  bool haptic = true;
  int msgSound = 5;                // the sound for a received message (msgsounds.h): 0 off, 1 robot chirps, 2 voice, 3 sonar, 4 pager, 5 read aloud
  int volume = 4;                  // speaker volume 1 to 5 (levels.h)
  bool batSound = true;            // the speaker sounds when the battery gets low (off: vibration and the message only)
  bool startSound = true;          // the T-Deck plays a sound (HELLO in Morse) when it has started
  int brightness = 160;
  int utcOffset = -8;              // hours from UTC for the clock on the screen (Pacific standard time)
  bool usDst = true;               // add one hour in US daylight saving time
  int dimSec = 60;                 // screen dims after this many seconds without a key or knob (0 = never)
  int offSec = 300;                // backlight off after this many seconds (0 = never); any key or knob wakes it at once, there is no lock screen
  bool batIcon = true;             // battery shape in the top right corner
  bool gpsSleep = true;            // while the screen is off the GPS sleeps and wakes now and then for a fix (off: it stays on, which costs battery)
  int gpsMoveSec = 60;             // GPS wake interval while the pager is moving, seconds
#if defined(BOARD_TDECK) || defined(BOARD_TBEAM)
  int gpsStillMin = 1;             // the T-Deck and T-Beam have no motion sensor to cut a long GPS sleep short, so it wakes every minute even when still (about 17 mA less than GPS sleep off; a saved choice is kept)
#else
  int gpsStillMin = 5;             // GPS wake interval once the pager has stayed put, minutes (without the motion sensor)
#endif
  bool gpsMotion = true;           // the motion sensor (Bosch BHI260AP) wakes the GPS when the pager moves (the other boards have none and ignore it)
  int sf = 12;                      // LoRa spreading factor, 5 to 12; the stations to be heard must use the same one (loraparams.h)
  float bwKHz = 125.0f;             // LoRa bandwidth: 31.25, 62.5, 125, 250 or 500 kHz
  double freqMHz = 433.775;         // LoRa frequency, 420 to 450 MHz in 2.5 kHz steps
  bool rxDuty = false;             // while the screen is off the radio sleeps and wakes in short bursts to catch a packet's preamble (only at SF11/SF12; off until tested against real traffic)
  bool slow40 = true;              // processor at 40 MHz instead of 80 while the screen is off and no USB is connected (saves about 9 mA while awake)
  bool gpsPowerOff = true;          // switch the GPS supply off between searches (screen off) instead of its backup mode: saved 7.7 mA in the leak test
  bool gyroHeading = true;          // the gyro carries the heading-up direction between GPS readings and holds it while transmitting (headingfilter.h)
  bool predictPos = true;           // my marker is drawn a little ahead of the last GPS fix while moving (predict.h); the real position is unchanged
  bool headingUp = true;            // turn the map so the way I am moving is at the top (only while it follows me); H key, menu, phone page
  int terrain = 0;                  // shaded terrain under the vector map: 0 full, 1 lightened, 2 off, which draws faster (menu, phone page)
  bool trailEdge = false;           // a light edge round trails on the close-up map (menu, phone page)
  // LoRa Voice (experimental), src/voicecall.h: one-to-one push-to-talk calls on a side channel. Off until switched on in the menu.
  bool voiceOn = false;             // voice calls on this device
  int voiceKHz = 433200;            // the voice channel in kHz (420000 to 450000)
  int voiceSf = 7;                  // its spreading factor, 5 to 12 (125 kHz wide)
  int voiceDbm = 22;                // transmit power for voice, 2 to 22 dBm
  int voiceRate = 3200;             // speech rate in bit/s: 1600, 2400 or 3200 (Codec2); SF7 + 3200 is the default (best sound); SF8 + 1600 is for long-distance trials
  bool voiceBackup = false;         // each voice packet also carries a backup copy of the previous one's speech (700C), to fill a lost packet; off unless it fits (voicelink.h)
  int voiceGain = 18;               // microphone gain in dB: 12 to 30
  int digiMode = 0;                 // digipeater: 0 off, 1 fill-in, 2 wide. NEVER saved and not on the phone page: it is off at every power-on and is switched on in the menu
  int bleMode = 0;                  // Bluetooth LE TNC now: 0 off, 1 on (blelink.h). Not saved: what it is at power-on comes from bleStart
  int bleStart = 1;                 // at power-on: 0 off, 1 on for 5 minutes (off if no phone connects), 2 on (blelink.h)
  int bleTx = 1;                    // what a phone may have transmitted: 0 nothing, 1 messages from my call sign, 2 any packet from my call sign, 3 also messages from the internet, as an iGate (ax25kiss.h)
  bool txLacf = false;              // send our own packets as LACF 3.0.0-dev.2 (a draft, experimental; lacfrx.h). Repeats stay as they arrived
  bool digiMoving = true;           // digipeater: repeat only stations that have moved (the default) (the digipeater itself is off at every power-on, digipeat.h)
  bool voiceRing = true;            // ring (sound and vibration) on an incoming call
  bool voiceAuto = false;           // answer a call by itself, but only for the call signs in voiceAllow (a base station)
  char voiceAllow[63] = "";          // call signs allowed to be answered by itself, separated by commas; empty = only my own call sign (any SSID)
  int gpsBackstopMin = 60;         // with the motion sensor: how often the GPS wakes anyway while nothing moves (keeps its satellite data fresh), minutes
};

namespace settings_detail {
inline bool toInt(const std::string &s, int lo, int hi, int &out) {
  if (s.empty()) return false;
  char *e = nullptr; long v = strtol(s.c_str(), &e, 10);
  if (*e || v < lo || v > hi) return false;
  out = (int)v; return true;
}
inline bool toDouble(const std::string &s, double &out) {
  if (s.empty()) return false;
  char *e = nullptr; double v = strtod(s.c_str(), &e);
  if (*e || !std::isfinite(v)) return false;
  out = v; return true;
}
inline std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
inline std::string upper(std::string s) { for (auto &c : s) c = toupper((unsigned char)c); return s; }
}  // namespace settings_detail

// "W1AW-7": 3-6 letters/digits with at least one of each, then an optional -0..15
inline bool settingsValidCall(const std::string &c) {
  size_t dash = c.find('-'); std::string base = c.substr(0, dash);
  if (base.size() < 3 || base.size() > 6) return false;
  bool l = false, d = false;
  for (char ch : base) { if (isalpha((unsigned char)ch) && isupper((unsigned char)ch)) l = true; else if (isdigit((unsigned char)ch)) d = true; else return false; }
  if (!l || !d) return false;
  if (dash == std::string::npos) return true;
  std::string sd = c.substr(dash + 1);
  int ssid; return settings_detail::toInt(sd, 0, 15, ssid) && sd.size() <= 2 && !(sd.size() == 2 && sd[0] == '0');     // -0 to -15, no leading zero
}
// "WIDE1-1" or "WIDE1-1,WIDE2-1" or empty: up to 3 hops of A-Z, 0-9 and a dash
inline bool settingsValidPath(const std::string &p) {
  if (p.size() > 20) return false;
  if (p.empty()) return true;
  int hops = 1;
  size_t run = 0;
  for (char ch : p) {
    if (ch == ',') { if (!run) return false; hops++; run = 0; continue; }
    if (!(isupper((unsigned char)ch) || isdigit((unsigned char)ch) || ch == '-')) return false;
    if (++run > 9) return false;
  }
  return run > 0 && hops <= 3;
}
// "WIDE-1" (or plain "WIDE") looks like an address, so the rules above allow it, but no digipeater repeats it: the hop number is missing
// ("WIDE1-1"). Refused where a path is typed (the phone page, the pager). Not part of settingsParse, which also reads SAVED settings: a pager
// that already holds such a path must keep all its settings.
inline bool settingsPathTrap(const std::string &p) {
  size_t i = 0;
  while (i <= p.size()) { size_t e = p.find(',', i); if (e == std::string::npos) e = p.size(); std::string h = p.substr(i, e - i);
    if (h == "WIDE" || h.compare(0, 5, "WIDE-") == 0) return true;
    i = e + 1; }
  return false;
}
static const char *const SETTINGS_PATH_TRAP_MSG = "No digipeater repeats WIDE-1. Did you mean WIDE1-1?";
inline bool settingsValidComment(const std::string &c) {
  if (c.size() > 43) return false;
  for (unsigned char ch : c) if (ch < 32 || ch > 126 || ch == '|' || ch == '~') return false;   // | and ~ are reserved in APRS comments
  return true;
}
inline bool settingsValidStatus(const std::string &c) {
  if (c.size() > 62) return false;                                    // the most a status report without a time stamp may hold
  for (unsigned char ch : c) if (ch < 32 || ch > 126 || ch == '|' || ch == '~') return false;
  return true;
}
// "K6ATV,W1AW-7": call signs (with or without SSID) separated by commas, up to 62 characters; empty is fine.
inline bool settingsValidAllow(const std::string &l) {
  if (l.size() > 62) return false;
  size_t i = 0;
  while (i < l.size()) { size_t e = l.find(',', i); if (e == std::string::npos) e = l.size(); std::string c = l.substr(i, e - i); if (!settingsValidCall(c)) return false; i = e + 1; if (e == l.size()) break; }
  return l.empty() || l.back() != ',';
}
inline bool settingsValidSymbol(char table, char code) {
  bool t = table == '/' || table == '\\' || (table >= '0' && table <= '9') || (table >= 'A' && table <= 'Z');
  return t && code >= 33 && code <= 126;
}

// Settings added after the first release. A pager saved by an older version has no such keys; they must read as these defaults, because if a
// field is missing the whole load fails and the pager silently falls back to factory settings (the call sign would be lost).
#if defined(BOARD_TDECK) || defined(BOARD_TBEAM)
#define SETTINGS_GPSST_DEFAULT "1"      // must equal PagerSettings::gpsStillMin
#else
#define SETTINGS_GPSST_DEFAULT "5"
#endif
inline bool settingsLaterDefault(const char *k, std::string &v) {
  struct D { const char *k, *v; };
  static const D defs[] = {{"tz", "-8"}, {"dst", "1"}, {"baticon", "1"}, {"dim", "60"}, {"off", "300"}, {"gpssl", "1"}, {"gpsmv", "60"}, {"gpsst", SETTINGS_GPSST_DEFAULT}, {"gpsmo", "1"}, {"gpsbk", "60"}, {"rxd", "0"}, {"slow40", "1"}, {"gpsoff", "1"}, {"headup", "1"}, {"mapterr", "0"}, {"tedge", "0"}, {"batsnd", "1"}, {"msgsnd", "5"}, {"vol", "4"}, {"comev", "10"}, {"status", ""}, {"stmin", "60"}, {"smart", "1"}, {"bfmt", "1"}, {"balt", "1"}, {"sf", "12"}, {"bw", "125"}, {"freq", "433.775"}, {"hgyro", "1"}, {"ppos", "1"}, {"startsnd", "1"}};
  for (const D &d : defs) if (!strcmp(k, d.k)) { v = d.v; return true; }
  return false;
}

// The "moved" distance used to default to 150 m, and a saved set of settings keeps its number. Once: a saved 150 becomes 200. `savedSince200` is
// true when the settings were saved by a version with the new default, so a 150 chosen after that is kept. Other distances are never changed.
inline void settingsUpgradeMove(PagerSettings &s, bool savedSince200) { if (!savedSince200 && s.moveMetres == 150) s.moveMetres = 200; }

// T-Deck only: GPS sleep used to be off by default there, and a still wake of 5 minutes; both are now on with 1 minute. Once: a saved set that still has the old
// defaults (sleep off, 5 minutes) gets the new ones. `chosen` is true once the T-Deck has saved settings with the new defaults or the user changed either of the
// two by hand (the marker key "tdgp1"), so a later choice, including switching sleep off again, is kept. Other values are never changed.
inline void settingsUpgradeGpsWake(PagerSettings &s, bool chosen) { if (!chosen && !s.gpsSleep && s.gpsStillMin == 5) { s.gpsSleep = true; s.gpsStillMin = 1; } }

// The two screen-off power settings (40 MHz, GPS supply off between searches) used to be off by default, and a saved set of settings keeps its
// values. Once: both are switched on. `savedSincePowerOn` is true when the settings were saved by a version with the new defaults, so a setting
// switched off after that stays off.
inline void settingsUpgradePower(PagerSettings &s, bool savedSincePowerOn) { if (!savedSincePowerOn) { s.slow40 = true; s.gpsPowerOff = true; } }

// Motion wake used to be off by default. Once: a saved set gets it on. `chosen` is true once settings were saved by a version with the new default,
// so switching it off after that is kept.
inline void settingsUpgradeMotion(PagerSettings &s, bool chosen) { if (!chosen) s.gpsMotion = true; }

// Read all fields through get(name, value). Returns true and fills `out` only if EVERY field is valid; otherwise `err` says
// which one is wrong and `out` is left untouched. Fields: call path table sym comment txdbm moving stationary movem auto haptic batsnd msgsnd vol bright tz dst baticon dim off gpssl gpsmv gpsst gpsmo gpsbk rxd slow40 gpsoff headup mapterr tedge comev status stmin smart bfmt balt sf bw freq hgyro ppos startsnd
using SettingsGet = std::function<bool(const char *, std::string &)>;
inline bool settingsParse(const SettingsGet &get, PagerSettings &out, std::string &err) {
  using namespace settings_detail;
  PagerSettings n; std::string v;
  auto need = [&](const char *name) { if (!get(name, v)) { err = std::string("Missing field: ") + name; return false; } return true; };
  if (!need("call")) return false;
  { std::string c = upper(trim(v)); if (!settingsValidCall(c)) { err = "Call sign: use letters and digits like W1AW-7 (SSID 0-15)"; return false; } strcpy(n.call, c.c_str()); }
  if (!need("path")) return false;
  { std::string p = upper(trim(v)); if (!settingsValidPath(p)) { err = "Path: up to 3 hops like WIDE1-1 or WIDE1-1,WIDE2-1"; return false; } strcpy(n.path, p.c_str()); }
  if (!need("table")) return false;
  if (v.size() != 1) { err = "Symbol table: one character"; return false; }
  n.table = v[0];
  if (!need("sym")) return false;
  if (v.size() != 1) { err = "Symbol: one character"; return false; }
  n.sym = v[0];
  if (!settingsValidSymbol(n.table, n.sym)) { err = "Symbol: table must be / or \\ or an overlay 0-9 / A-Z, and the symbol a printable character"; return false; }
  if (!need("comment")) return false;
  { std::string c = trim(v); if (!settingsValidComment(c)) { err = "Comment: up to 43 plain characters, no | or ~"; return false; } strcpy(n.comment, c.c_str()); }
  auto num = [&](const char *name, int lo, int hi, int &dst, const char *msg) {
    if (!need(name)) return false;
    if (!toInt(v, lo, hi, dst)) { err = msg; return false; }
    return true;
  };
  int b = 0;
  if (!num("comev", 1, 100, n.commentEvery, "Comment every: 1 to 100 beacons")) return false;
  if (!need("status")) return false;
  { std::string c = trim(v); if (!settingsValidStatus(c)) { err = "Status: up to 62 plain characters, no | or ~"; return false; } strcpy(n.status, c.c_str()); }
  if (!num("stmin", 10, 1440, n.statusMin, "Status at most every: 10 to 1440 minutes")) return false;
  if (!num("bfmt", 0, 1, n.beaconFormat, "Beacon format: 0 (plain) or 1 (compressed)")) return false;
  if (!num("balt", 0, 1, b, "Send altitude: 0 or 1")) return false;
  n.sendAltitude = b;
  if (!num("smart", 0, 1, b, "Smart beaconing: 0 or 1")) return false;
  n.smartBeacon = b;
  if (!num("sf", LORA_SF_MIN, LORA_SF_MAX, n.sf, "Spreading factor: 5 to 12")) return false;
  { if (!need("bw")) return false; double bw = 0; if (!toDouble(trim(v), bw) || loraBwIndex(bw) < 0) { err = "Bandwidth: 31.25, 62.5, 125, 250 or 500 kHz"; return false; } n.bwKHz = LORA_BW_LIST[loraBwIndex(bw)]; }
  { if (!need("freq")) return false; double f = 0; if (!toDouble(trim(v), f) || !loraFreqOk(f)) { err = "Frequency: 420 to 450 MHz, in steps of 0.0025 MHz"; return false; } n.freqMHz = loraFreqSnap(f); }
  if (!num("txdbm", 2, 22, n.txDbm, "TX power: 2 to 22 dBm")) return false;
  if (!num("moving", 30, 3600, n.movingSec, "Moving interval: 30 to 3600 seconds")) return false;
  if (!num("stationary", 1, 120, n.stationaryMin, "Standing-still interval: 1 to 120 minutes")) return false;
  if (!num("movem", 20, 5000, n.moveMetres, "Distance: 20 to 5000 metres")) return false;
  if (!num("auto", 0, 1, b, "Auto-beacon at start: 0 or 1")) return false;
  n.autoAtBoot = b;
  if (!num("haptic", 0, 1, b, "Haptics: 0 or 1")) return false;
  n.haptic = b;
  if (!num("msgsnd", 0, 5, n.msgSound, "Message sound: 0 to 5")) return false;
  if (!num("vol", 1, 5, n.volume, "Speaker volume: 1 to 5")) return false;
  if (!num("batsnd", 0, 1, b, "Low battery sound: 0 or 1")) return false;
  n.batSound = b;
  if (!num("startsnd", 0, 1, b, "Start-up sound: 0 or 1")) return false;
  n.startSound = b;
  if (!num("bright", 10, 255, n.brightness, "Brightness: 10 to 255")) return false;
  if (!num("tz", -12, 14, n.utcOffset, "Time zone: -12 to 14 hours from UTC")) return false;
  if (!num("dst", 0, 1, b, "Daylight saving: 0 or 1")) return false;
  n.usDst = b;
  if (!num("dim", 0, 3600, n.dimSec, "Dim after: 0 to 3600 seconds")) return false;
  if (!num("off", 0, 3600, n.offSec, "Screen off after: 0 to 3600 seconds")) return false;
  if (!num("baticon", 0, 1, b, "Battery icon: 0 or 1")) return false;
  n.batIcon = b;
  if (!num("gpssl", 0, 1, b, "GPS sleep: 0 or 1")) return false;
  n.gpsSleep = b;
  if (!num("gpsmv", 15, 600, n.gpsMoveSec, "GPS wake while moving: 15 to 600 seconds")) return false;
  if (!num("gpsst", 1, 60, n.gpsStillMin, "GPS wake while still: 1 to 60 minutes")) return false;
  if (!num("gpsmo", 0, 1, b, "GPS wake on motion: 0 or 1")) return false;
  n.gpsMotion = b;
  if (get("gpsbk", v) && !num("gpsbk", 10, 240, n.gpsBackstopMin, "GPS backstop wake: 10 to 240 minutes")) return false;   // not on the phone page: not used yet
  if (!num("rxd", 0, 1, b, "Receive in bursts: 0 or 1")) return false;
  n.rxDuty = b;
  if (!num("slow40", 0, 1, b, "Slow processor: 0 or 1")) return false;
  n.slow40 = b;
  if (!num("gpsoff", 0, 1, b, "GPS power off between searches: 0 or 1")) return false;
  n.gpsPowerOff = b;
  if (!num("headup", 0, 1, b, "Heading-up map: 0 or 1")) return false;
  n.headingUp = b;
  if (!num("mapterr", 0, 2, b, "Map terrain: 0 (full), 1 (light) or 2 (off)")) return false;
  n.terrain = b;
  if (!num("hgyro", 0, 1, b, "Gyro-steadied heading: 0 or 1")) return false;
  n.gyroHeading = b;
  if (!num("ppos", 0, 1, b, "Predicted position: 0 or 1")) return false;
  n.predictPos = b;
  if (!num("tedge", 0, 1, b, "Trail outline: 0 or 1")) return false;
  n.trailEdge = b;
  // LoRa Voice: not on the phone page yet, so each key is optional
  { int vb = 0;
    if (get("voice", v)) { if (!toInt(v, 0, 1, vb)) { err = "LoRa Voice: 0 or 1"; return false; } n.voiceOn = vb; }
    if (get("vkhz", v) && !toInt(v, 420000, 450000, n.voiceKHz)) { err = "Voice channel: 420000 to 450000 kHz"; return false; }
    if (get("vsf", v) && !toInt(v, LORA_SF_MIN, LORA_SF_MAX, n.voiceSf)) { err = "Voice spreading factor: 5 to 12"; return false; }
    if (get("vdbm", v) && !toInt(v, 2, 22, n.voiceDbm)) { err = "Voice power: 2 to 22 dBm"; return false; }
    if (get("vrate", v)) { if (!toInt(v, 1200, 3200, n.voiceRate) || (n.voiceRate != 1200 && n.voiceRate != 1600 && n.voiceRate != 2400 && n.voiceRate != vl::RATE_2400EC && n.voiceRate != 3200)) { err = "Voice speech rate: 1600, 2400, 2401 (2400 EC) or 3200"; return false; } }
    if (get("vgain", v) && !toInt(v, 12, 30, n.voiceGain)) { err = "Voice microphone gain: 12 to 30 dB"; return false; }
    if (get("vring", v)) { if (!toInt(v, 0, 1, vb)) { err = "Voice ring: 0 or 1"; return false; } n.voiceRing = vb; }
    if (get("vauto", v)) { if (!toInt(v, 0, 1, vb)) { err = "Answer by itself: 0 or 1"; return false; } n.voiceAuto = vb; }
    if (get("bletx", v)) { if (!toInt(v, 0, 3, vb)) { err = "Phone may transmit: 0 to 3"; return false; } n.bleTx = vb; }
    if (get("blest", v)) { if (!toInt(v, 0, 2, vb)) { err = "Bluetooth at start: 0, 1 or 2"; return false; } n.bleStart = vb; }
    if (get("txlacf", v)) { if (!toInt(v, 0, 1, vb)) { err = "Send LACF: 0 or 1"; return false; } n.txLacf = vb; }
    if (get("digimov", v)) { if (!toInt(v, 0, 1, vb)) { err = "Digipeater, moving stations only: 0 or 1"; return false; } n.digiMoving = vb; }
    if (get("vbk", v)) { if (!toInt(v, 0, 1, vb)) { err = "Voice backup copy: 0 or 1"; return false; } n.voiceBackup = vb; }
    if (get("vallow", v)) { std::string a = upper(trim(v)); if (!settingsValidAllow(a)) { err = "Allowed call signs: up to 62 characters, call signs separated by commas"; return false; } strcpy(n.voiceAllow, a.c_str()); } }
  if (n.voiceRate == 1200) n.voiceRate = 1600;                       // 1200 is no longer offered: a saved one becomes 1600
  vl::fixVoiceParams(n.voiceSf, n.voiceRate, n.voiceBackup);      // a combination that cannot keep up with real time is corrected (SF7: any rate, SF8: 1600 only)
  out = n; return true;
}

inline std::string settingsJsonEscape(const char *s) {
  std::string o;
  for (; *s; s++) { if (*s == '"' || *s == '\\') o += '\\'; o += *s; }
  return o;
}
inline std::string settingsToJson(const PagerSettings &s) {
  char b[1600];
  std::string cm = settingsJsonEscape(s.comment), pa = settingsJsonEscape(s.path), st = settingsJsonEscape(s.status), va = settingsJsonEscape(s.voiceAllow);
  char t[3] = {s.table, 0, 0}; std::string tb = settingsJsonEscape(t); char y[2] = {s.sym, 0}; std::string sy = settingsJsonEscape(y);
  snprintf(b, sizeof b, "{\"call\":\"%s\",\"path\":\"%s\",\"table\":\"%s\",\"sym\":\"%s\",\"comment\":\"%s\",\"txdbm\":%d,\"moving\":%d,"
           "\"stationary\":%d,\"movem\":%d,\"auto\":%d,\"haptic\":%d,\"batsnd\":%d,\"startsnd\":%d,\"msgsnd\":%d,\"vol\":%d,\"bright\":%d,\"tz\":%d,\"dst\":%d,\"baticon\":%d,\"dim\":%d,\"off\":%d,\"gpssl\":%d,\"gpsmv\":%d,\"gpsst\":%d,\"gpsmo\":%d,\"gpsbk\":%d,\"rxd\":%d,\"slow40\":%d,\"gpsoff\":%d,\"headup\":%d,\"mapterr\":%d,\"tedge\":%d,\"txlacf\":%d,\"blest\":%d,\"voice\":%d,\"vkhz\":%d,\"vsf\":%d,\"vdbm\":%d,\"vrate\":%d,\"vgain\":%d,\"vring\":%d,\"vauto\":%d,\"vbk\":%d,\"vallow\":\"%s\",\"comev\":%d,\"status\":\"%s\",\"stmin\":%d,\"smart\":%d,\"bfmt\":%d,\"balt\":%d,\"sf\":%d,\"bw\":%g,\"freq\":%.4f,\"hgyro\":%d,\"ppos\":%d,\"digimov\":%d,\"bletx\":%d}",
           s.call, pa.c_str(), tb.c_str(), sy.c_str(), cm.c_str(), s.txDbm, s.movingSec, s.stationaryMin, s.moveMetres,
           s.autoAtBoot ? 1 : 0, s.haptic ? 1 : 0, s.batSound ? 1 : 0, s.startSound ? 1 : 0, s.msgSound, s.volume, s.brightness, s.utcOffset, s.usDst ? 1 : 0, s.batIcon ? 1 : 0, s.dimSec, s.offSec, s.gpsSleep ? 1 : 0, s.gpsMoveSec, s.gpsStillMin, s.gpsMotion ? 1 : 0, s.gpsBackstopMin, s.rxDuty ? 1 : 0, s.slow40 ? 1 : 0, s.gpsPowerOff ? 1 : 0, s.headingUp ? 1 : 0, s.terrain, s.trailEdge ? 1 : 0, s.txLacf ? 1 : 0, s.bleStart, s.voiceOn ? 1 : 0, s.voiceKHz, s.voiceSf, s.voiceDbm, s.voiceRate, s.voiceGain, s.voiceRing ? 1 : 0, s.voiceAuto ? 1 : 0, s.voiceBackup ? 1 : 0, va.c_str(), s.commentEvery, st.c_str(), s.statusMin, s.smartBeacon ? 1 : 0, s.beaconFormat, s.sendAltitude ? 1 : 0, s.sf, (double)s.bwKHz, s.freqMHz, s.gyroHeading ? 1 : 0, s.predictPos ? 1 : 0, s.digiMoving ? 1 : 0, s.bleTx);
  return b;
}

// The text of field `k` of `s`, as the page sends and the pager saves it (read out of settingsToJson).
inline bool settingsText(const PagerSettings &s, const char *k, std::string &v) {
  const std::string j = settingsToJson(s), find = std::string("\"") + k + "\":";
  size_t i = j.find(find); if (i == std::string::npos) return false;
  i += find.size(); v.clear();
  if (j[i] == '"') { for (i++; i < j.size() && j[i] != '"'; i++) { if (j[i] == '\\' && i + 1 < j.size()) i++; v += j[i]; } return true; }
  while (i < j.size() && j[i] != ',' && j[i] != '}') v += j[i++];
  return true;
}
// A save that does not carry the LoRa Voice settings (an older page, still open) keeps them as they are, not at their defaults.
inline bool settingsNotOnPage(const PagerSettings &now, const char *k, std::string &v) {
  for (const char *w : {"voice", "vkhz", "vsf", "vdbm", "vrate", "vgain", "vring", "vauto", "vbk", "vallow"}) if (!strcmp(k, w)) return settingsText(now, k, v);
  return false;
}
// The same for settings left at their defaults.
inline bool settingsDefaultText(const char *k, std::string &v) { return settingsText(PagerSettings(), k, v); }
// Loading what the pager has saved. `saved(k, v)` gives a saved field. The pager's own menus save only what was changed, so ANY field may be
// missing: one added since the settings were saved has its "later default", every other the ordinary default. (Before this, a pager that had
// never had its settings saved as a whole, from the phone page, lost everything set on its menus at the next start, the call sign too.)
inline bool settingsLoad(const SettingsGet &saved, PagerSettings &out, std::string &err) {
  return settingsParse([&](const char *k, std::string &v) { return saved(k, v) || settingsLaterDefault(k, v) || settingsDefaultText(k, v); }, out, err);
}
