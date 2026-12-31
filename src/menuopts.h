// The settings that the pager's own menus change: on/off ones and ones with a list of usual values, in groups that are menus. A press moves
// to the next value; a value set on the phone page that is not in the list is shown as it is, and a press goes to the next listed one above
// it. The keys are the saved settings' names. Plain C++, tested in test/host/test_menuopts.cpp (every listed value passes the page's rules).
#pragma once
#include <stdio.h>
#include <string>
#include "settings_core.h"

enum MenuGroup : int { MG_BEACON = 0, MG_CONTENT, MG_MAP, MG_SCREEN, MG_GPS, MG_VOICE, MG_DIGI, MG_BLE, MG_COUNT };
enum MenuOptKind : int { MO_FLAG, MO_LIST, MO_BRIGHT, MO_VOLUME, MO_MSGSOUND, MO_HEADING, MO_TOUCHCAL };     // the last five have their own handling
struct MenuOpt { int group, kind; const char *key, *label; bool PagerSettings::*flag; int PagerSettings::*num; const int *vals; int n; const char *const *names; const char *unit; };

namespace menuopt_lists {
static const int MOVING[] = {30, 45, 60, 90, 120, 180, 300}, STILL[] = {5, 10, 15, 20, 30, 60}, DIST[] = {50, 100, 150, 200, 300, 500, 1000};
static const int POWER[] = {2, 5, 10, 14, 17, 20, 22}, FORMAT[] = {0, 1}, EVERY[] = {1, 2, 3, 5, 10, 20}, STATUS[] = {10, 15, 30, 60, 120, 360};
static const int TERR[] = {0, 1, 2}, DIM[] = {0, 15, 30, 60, 120, 300}, OFF[] = {0, 60, 120, 300, 600, 1800}, GPSMV[] = {30, 60, 120, 300}, GPSST[] = {1, 2, 5, 10, 15, 30, 60};
static const int VKHZ[] = {433200, 433300, 433400, 433600}, VSF[] = {5, 6, 7, 8}, VRATE[] = {1600, 2400, 2401,          // in number order: a press takes the next higher one
#ifdef NEURAL_VOICE
  2402, 2403,
#endif
  3200}, VGAIN[] = {12, 18, 24, 30};
static const int BLETX[] = {0, 1, 2, 3};
static const int TZ[] = {-12, -11, -10, -9, -8, -7, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14};
static const char *const VRATE_N[] = {"1600 bit/s", "2400 bit/s", "2400 EC",
#ifdef NEURAL_VOICE
  "2400 neural", "2400 neural EC",
#endif
  "3200 bit/s"}, *const BLETX_N[] = {"nothing", "my messages", "my packets", "iGate"}, *const VKHZ_N[] = {"433.200 MHz", "433.300 MHz", "433.400 MHz", "433.600 MHz"}, *const FORMAT_N[] = {"plain", "compressed"}, *const TERR_N[] = {"full", "light", "off (faster map)"};
static const char *const DIM_N[] = {"never", "15 seconds", "30 seconds", "1 minute", "2 minutes", "5 minutes"}, *const OFF_N[] = {"never", "1 minute", "2 minutes", "5 minutes", "10 minutes", "30 minutes"};
}
#define MO_F(g, key, label, m) {g, MO_FLAG, key, label, &PagerSettings::m, nullptr, nullptr, 0, nullptr, nullptr}
#define MO_L(g, key, label, m, list, names, unit) {g, MO_LIST, key, label, nullptr, &PagerSettings::m, menuopt_lists::list, (int)(sizeof menuopt_lists::list / sizeof(int)), names, unit}
#define MO_S(g, kind, label) {g, kind, "", label, nullptr, nullptr, nullptr, 0, nullptr, nullptr}
static const MenuOpt MENU_OPTS[] = {
  MO_F(MG_BEACON, "auto", "Auto-beacon at start-up", autoAtBoot),
  MO_L(MG_BEACON, "moving", "While moving, every", movingSec, MOVING, nullptr, "s"),
  MO_L(MG_BEACON, "stationary", "Standing still, every", stationaryMin, STILL, nullptr, "min"),
  MO_L(MG_BEACON, "movem", "Moved means", moveMetres, DIST, nullptr, "m"),
  MO_F(MG_BEACON, "smart", "Smart beaconing", smartBeacon),
  MO_L(MG_BEACON, "txdbm", "Transmit power", txDbm, POWER, nullptr, "dBm"),
  MO_L(MG_CONTENT, "bfmt", "Position format", beaconFormat, FORMAT, menuopt_lists::FORMAT_N, nullptr),
  MO_F(MG_CONTENT, "balt", "Send altitude", sendAltitude),
  MO_L(MG_CONTENT, "comev", "Comment, every Nth beacon", commentEvery, EVERY, nullptr, ""),
  MO_L(MG_CONTENT, "stmin", "Status at most every", statusMin, STATUS, nullptr, "min"),
  MO_S(MG_MAP, MO_HEADING, "Heading up"),
  MO_F(MG_MAP, "hgyro", "Gyro-steadied heading", gyroHeading),
  MO_F(MG_MAP, "ppos", "Position a little ahead", predictPos),
  MO_L(MG_MAP, "mapterr", "Terrain", terrain, TERR, menuopt_lists::TERR_N, nullptr),
  MO_F(MG_MAP, "tedge", "Trail outline", trailEdge),
  MO_S(MG_SCREEN, MO_BRIGHT, "Brightness"),
  MO_L(MG_SCREEN, "dim", "Dim after", dimSec, DIM, menuopt_lists::DIM_N, "s"),
  MO_L(MG_SCREEN, "off", "Screen off after", offSec, OFF, menuopt_lists::OFF_N, "s"),
  MO_F(MG_SCREEN, "baticon", "Battery shape", batIcon),
#ifdef BOARD_TDECK
  MO_S(MG_SCREEN, MO_TOUCHCAL, "Calibrate touch screen"),         // the T-Deck only: it has a touch screen (a menu holds eleven rows: the T-Deck hides the buzz)
#endif
  MO_S(MG_SCREEN, MO_MSGSOUND, "Mail"),
  MO_S(MG_SCREEN, MO_VOLUME, "Speaker volume"),
  MO_F(MG_SCREEN, "haptic", "Buzz", haptic),
  MO_F(MG_SCREEN, "batsnd", "Low battery sound", batSound),
  MO_F(MG_SCREEN, "startsnd", "Start-up sound", startSound),          // the T-Deck only
  MO_F(MG_GPS, "gpssl", "GPS sleeps (screen off)", gpsSleep),
  MO_L(MG_GPS, "gpsmv", "GPS wake, moving", gpsMoveSec, GPSMV, nullptr, "s"),
  MO_L(MG_GPS, "gpsst", "GPS wake, still", gpsStillMin, GPSST, nullptr, "min"),
  MO_F(MG_GPS, "gpsmo", "Motion wakes GPS", gpsMotion),
  MO_F(MG_GPS, "gpsoff", "GPS power off between", gpsPowerOff),
  MO_F(MG_GPS, "rxd", "Receive in bursts", rxDuty),
  MO_F(MG_GPS, "slow40", "40 MHz with screen off", slow40),
  MO_L(MG_GPS, "tz", "Time zone, hours from UTC", utcOffset, TZ, nullptr, ""),
  MO_F(MG_GPS, "dst", "US daylight saving", usDst),
  MO_F(MG_DIGI, "digimov", "Moving stations only", digiMoving),
  MO_L(MG_BLE, "bletx", "Phone may send", bleTx, BLETX, menuopt_lists::BLETX_N, nullptr),
  MO_F(MG_VOICE, "voice", "Voice calls", voiceOn),
  MO_L(MG_VOICE, "vkhz", "Voice channel", voiceKHz, VKHZ, menuopt_lists::VKHZ_N, nullptr),
  MO_L(MG_VOICE, "vsf", "Spreading factor", voiceSf, VSF, nullptr, ""),
  MO_L(MG_VOICE, "vdbm", "Voice power", voiceDbm, POWER, nullptr, "dBm"),
  MO_L(MG_VOICE, "vrate", "Speech", voiceRate, VRATE, menuopt_lists::VRATE_N, nullptr),
  MO_L(MG_VOICE, "vgain", "Microphone gain", voiceGain, VGAIN, nullptr, "dB"),
  MO_F(MG_VOICE, "vring", "Ring on a call", voiceRing),
  MO_F(MG_VOICE, "vauto", "Answer by itself", voiceAuto),
  MO_F(MG_VOICE, "vbk", "Backup copy of speech", voiceBackup),
};
static const int MENU_OPT_COUNT = sizeof MENU_OPTS / sizeof MENU_OPTS[0];
inline const char *menuGroupTitle(int g) { static const char *const T[MG_COUNT] = {"Beacons", "Beacon contents", "Map", "Screen and sound", "GPS, power and clock", "LoRa Voice (experimental)", "Digipeater", "Bluetooth LE TNC"}; return g >= 0 && g < MG_COUNT ? T[g] : ""; }
// "label: value" for a flag or list setting.
inline std::string menuOptText(const PagerSettings &s, const MenuOpt &o) {
  std::string t = o.label; t += ": ";
  if (o.kind == MO_FLAG) return t + (s.*o.flag ? "ON" : "off");
  if (o.kind != MO_LIST) return o.label;
  int v = s.*o.num;
  if (o.names) for (int i = 0; i < o.n; i++) if (o.vals[i] == v) return t + o.names[i];
  char b[24]; snprintf(b, sizeof b, "%d%s%s", v, o.unit && *o.unit ? " " : "", o.unit ? o.unit : "");
  return t + b;
}
// The press: the next value. The saved text of the new value is returned (empty for the kinds with their own handling).
inline std::string menuOptNext(PagerSettings &s, const MenuOpt &o) {
  if (o.kind == MO_FLAG) { s.*o.flag = !(s.*o.flag); return s.*o.flag ? "1" : "0"; }
  if (o.kind != MO_LIST) return "";
  int v = s.*o.num, next = o.vals[0]; for (int i = 0; i < o.n; i++) if (o.vals[i] > v) { next = o.vals[i]; break; }
  s.*o.num = next; return std::to_string(next);
}
