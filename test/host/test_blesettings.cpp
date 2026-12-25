// Host tests for src/blesettings.h.  Run:  c++ -std=c++17 -I src test/host/test_blesettings.cpp -o /tmp/test_blesettings && /tmp/test_blesettings
#include <cstdio>
#include <cstring>
#include "blesettings.h"
static int fails = 0, n = 0;
static void expect(bool ok, const char *what) { n++; if (!ok) { fails++; printf("FAIL: %s\n", what); } }

int main() {
  // a pager with everything changed from the defaults: nothing the phone does not send may move
  PagerSettings now; strcpy(now.call, "K6ATV-6"); now.haptic = false; now.msgSound = 2; now.volume = 2; now.brightness = 90; now.offSec = 120; now.gpsSleep = false;
  now.voiceOn = true; now.voiceSf = 8; now.voiceRate = 1600; now.voiceDbm = 14; now.voiceRing = false; strcpy(now.voiceAllow, "W1AW-7"); now.bleTx = 2; now.bleMode = 1; now.digiMode = 2;
  now.digiMoving = false; now.gpsBackstopMin = 90; now.startSound = false; now.terrain = 2; now.utcOffset = 3;

  const std::string t = bleSettingsText(now);
  expect(t.find("call=K6ATV-6\n") == 0 && t.find("\ntxdbm=22\n") != std::string::npos && t.find("\nfreq=433.7750\n") != std::string::npos, "the settings as lines");
  expect(t.find("haptic") == std::string::npos && t.find("vgain") == std::string::npos, "only what the app uses");
  expect(t.find("\nbletx=2\n") != std::string::npos, "and what apps may transmit");
  expect(t.find("\nvkhz=433200\n") != std::string::npos && t.find("\nvdbm=14\n") != std::string::npos, "and the voice channel and power, for voice from the phone");
  expect(t.size() < 600, "fits an answer");

  PagerSettings out; std::string err;
  expect(bleSettingsApply(t, now, out, err) && settingsToJson(out) == settingsToJson(now), "sent back unchanged: nothing changes");
  expect(bleSettingsApply("bletx=3\n", now, out, err) && out.bleTx == 3, "iGate may be chosen");
  expect(bleSettingsApply("call=w1aw-9\ncomment=hello = there\nfreq=433.9\ntxdbm=17\nauto=1\n", now, out, err), "a change is taken");
  expect(!strcmp(out.call, "W1AW-9") && !strcmp(out.comment, "hello = there") && out.freqMHz > 433.89 && out.freqMHz < 433.91 && out.txDbm == 17 && out.autoAtBoot, "what was sent is changed");
  PagerSettings same = out; strcpy(same.call, now.call); strcpy(same.comment, now.comment); same.freqMHz = now.freqMHz; same.txDbm = now.txDbm; same.autoAtBoot = now.autoAtBoot;
  expect(settingsToJson(same) == settingsToJson(now), "and nothing else");
  expect(out.bleMode == 1 && out.digiMode == 2, "Bluetooth and the digipeater stay as they are");

  expect(bleSettingsApply("bletx=1\n", now, out, err) && out.bleTx == 1, "the app may change what apps may transmit");
  expect(bleSettingsApply("bletx=3\n", now, out, err) && out.bleTx == 3, "iGate may be chosen");
  expect(bleSettingsApply("call=w1aw-9\ncomment=hello = there\nfreq=433.9\ntxdbm=17\nauto=1\n", now, out, err), "and back");
  const PagerSettings was = out;
  auto refused = [&](const char *lines, const char *what) { err.clear(); expect(!bleSettingsApply(lines, now, out, err) && !err.empty() && settingsToJson(out) == settingsToJson(was), what); };
  refused("txdbm=23\n", "23 dBm refused");
  refused("call=K6ATV-6\nfreq=146.52\n", "one bad value refuses them all");
  refused("path=WIDE\n", "the path trap");
  refused("bletx=4\n", "no such permission");
  refused("vgain=20\n", "nor anything the app does not use");
  refused("nonsense\n", "a line without =");

  printf("%d checks, %d failures\n", n, fails);
  return fails ? 1 : 0;
}
