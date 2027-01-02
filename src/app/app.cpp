// The application: LoRa APRS tracker, station map and messenger for the T-LoRa Pager (see README.md).
// Map from the T-Deck card layout (/LoRa_Tracker/Maps/<REGION>/<z>/<x>/<y>.jpg|png, read-only), heard stations, beacon, messaging, phone setup.
// Knob: turn = pan / zoom / select, press = switch what the knob does, long press = centre on me.
#include "../psbss.h"
#include <Arduino.h>
#include <Wire.h>
#include "motion.h"
#include "pstable.h"
#ifdef BLE_BENCH
static bool bbOn = false, bbHold80 = true;      // Bluetooth is running (blebench.h); serial h: hold 80 MHz while it runs (on) or let the screen-off 40 MHz happen (off)
#define BB_HOLD80 && !(bbOn && bbHold80)                      // the Bluetooth controller needs at least 80 MHz: never the 40 MHz screen-off speed while it runs
#else
#define BB_HOLD80 && !bleOn()
#endif
#include "gyro.h"
#include "esp_private/panic_internal.h"
#include "../rxduty.h"
#include "../fixhold.h"
#include "../batterywarn.h"
#include "speaker.h"
#include "../msgsounds.h"
#include "../speechtext.h"
#include "tts.h"
#include "speechplay.h"
#include "../refusal.h"
#include "../voicelink.h"
#include "../voicehost.h"
#include "../levels.h"
static const int SOUND_REFUSAL = 100;       // in msgSoundDue: the spoken refusal
// "You've got packet!": 16 kHz 16 bit samples built into the firmware
extern const uint8_t voiceStart[] asm("_binary_src_voice_packet_pcm_start");
extern const uint8_t voiceEnd[] asm("_binary_src_voice_packet_pcm_end");
extern const uint8_t startupStart[] asm("_binary_src_boards_tdeck_startup_pcm_start");     // the start-up sound: HELLO in Morse (tools/make_startup_sound.py), both boards
extern const uint8_t startupEnd[] asm("_binary_src_boards_tdeck_startup_pcm_end");
#ifdef BOARD_TDECK
extern const uint8_t splashStart[] asm("_binary_src_boards_tdeck_splash_png_start");       // the start-up picture (tools/make_splash.py)
extern const uint8_t splashEnd[] asm("_binary_src_boards_tdeck_splash_png_end");
#else
extern const uint8_t splashStart[] asm("_binary_src_boards_tpager_splash_png_start");      // the pager's start-up picture (tools/make_splash_pager.py)
extern const uint8_t splashEnd[] asm("_binary_src_boards_tpager_splash_png_end");
#endif
#ifndef FW_VERSION
#define FW_VERSION ""
#endif
static void loraLabel(char *t, size_t n);
static int radioSf = 12; static float radioBw = 125.0f; static double radioFreq = 433.775;   // the channel the radio is set to now (the settings give it; loraparams.h)
static void rxApply();
#include <SPI.h>
#include <SD.h>
#include <vector>
#include <algorithm>
#include <math.h>
#include "pins.h"
#include "xl9555.h"
#include "display.h"
#include "board.h"
#include "board_chips.h"
#include "haptic.h"
#include <RadioLib.h>
#include "aprs.h"
#include "../stations.h"
#include "nmea.h"
#include "gsv.h"
#include "credits.h"
#include "inputs.h"
#include "keymap.h"
#include "geo.h"
#include "beacon.h"
#include "beacontext.h"
#include "turnbeacon.h"
#include "settings_core.h"
#include "loraparams.h"
#include <Preferences.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include "webui.h"
#ifdef BOARD_TDECK
#include "../webextra.h"
#endif
#include <LittleFS.h>
#include "messaging.h"
#include "inbox.h"
#include "clock.h"
#include "ubx.h"
#include "ui_icons.h"
#include "chase.h"
#include "headingup.h"
#include "headingfilter.h"
#include "predict.h"
#include "cardcheck.h"
#include "gaugefix.h"
#include "stationedit.h"
#include "menuopts.h"
#ifdef BOARD_TDECK
#include "../menu.h"
#include "../pocketlock.h"
#include "touch.h"
#include "touchcal.h"
#include "../sleeprule.h"
#include "kbtalk.h"
#include <driver/gpio.h>
#endif
#include "textedit.h"
#include "chargercfg.h"
#include <sd_diskio.h>
#include "fixgate.h"
#include "txbackoff.h"
#include "repeater.h"
#include "digipeat.h"
#include "rsthist.h"
#include "gpsduty.h"
#include <esp_task_wdt.h>
#include <esp_system.h>

SET_LOOP_TASK_STACK_SIZE(40 * 1024);          // the main loop's stack: drawing the close-up map left under 2 KB free of the usual 8 KB; LoRa Voice (Codec2 and the screen inside the session) needs far more

static XL9555 xp;
static PagerDisplay tft;
static Haptic haptic;
static Keys keys;
extern "C" {
#include "codec2.h"                                  // Codec2 (LGPL-2.1, David Rowe), for LoRa Voice
}
#include "voicemic.h"                                // this board's microphone and keys for LoRa Voice (boards/*/voicemic.h)
#define VS_SPLIT_AUDIO 1                          // playback (decoding and speaker) runs on the other core; the pager's speaker set-up shares the I2C bus with its keys: spkI2cLock
#include "../voicesession.h"
static lgfx::LGFX_Sprite fb(&tft);   // off-screen frame buffer (PSRAM) so redraws never show half-drawn
static bool fbOk = false;

// ---- LoRa APRS receive (433.775 MHz, SF12 unless set otherwise, BW125, CR4/5, private sync 0x12). It also transmits beacons and messages once a call sign is saved. ----
static SX1262 *radio = nullptr;
static TxBackoff txBack;                             // radio failures in a row: automatic sends wait longer, one buzz
static volatile bool rxFlag = false;
static void IRAM_ATTR onRx() { rxFlag = true; }
static bool radioOk = false;
static unsigned long rxCount = 0;

// ---- My beacon (transmit). Auto-beaconing starts OFF at every boot; the T key switches it on, B sends one now. ----
static const char *TOCALL = "APZPGR";          // experimental tocall (APZ...), pager tracker; to be replaced by a registered one
static PagerSettings S;                         // call sign, path, symbol, power, intervals...: set on the phone setup page, kept in flash
static PagerSettings loadSettings();           // defined further down
static bool autoBeacon = false;
static dg::Digi *digiP; static PsClaim digiClaim([] { digiP = psNew<dg::Digi>(); });
#define digi (*digiP)   // the digipeater (digipeat.h); its mode is S.digiMode: off at every power-on, switched on in Settings, Digipeater or on the phone page
static void autoBeaconChanged();                       // the T-Deck keeps the auto-beacon state across restarts (below)
static bool demoMode = false;     // test hook D: simulated stations and position for screenshots; NOTHING is transmitted while it is on (RST ends it)
static BeaconScheduler beacon;
static CommentTurn commentTurn; static StatusSchedule statusPlan;   // which beacons carry the comment; when the status report goes
static unsigned long txCount = 0;
static TurnWatch turnW; static unsigned turnBeacons = 0;       // smart beaconing: turns (turnbeacon.h)
static double smartKmh = -1, smartCourse = -1; static uint32_t smartKmhAt = 0;   // the latest speed from a trusted fix, and when it came

// ---- Stations heard (positions only for now) ----
static Station (*stationsP)[48] = nullptr;
#define stations (*stationsP)   // in PSRAM (pstable.h, psTablesInit): 13 KB less internal RAM
static uint32_t utcNow();
// Wakes the receiver from backup: a low level on its receive line. A 0x00 byte holds the line low for 9 bit times, 0xFF for only 1. With 0xFF
// many wake-ups went unanswered and needed several retries; PW's GPS window log shows how many each search needs now.
static const uint8_t GPS_WAKE_BYTE = 0x00;
static void gpsSendWake() { for (int i = 0; i < 4; i++) Serial1.write(GPS_WAKE_BYTE); }
static void gpsHint();
static void gpsRead();
static void plogInit();
static void rstHistBoot();
static void rstHistAlive();
static void rstHistPrint();
static bool radioSetup();
static void setupRestore();                                 // after the restart that ends phone setup (below)
static bool plogRestoreAuto();                               // after a watchdog or crash restart: should auto beacon come back on?
static void blogBeacon(char tag, int result);                // the beacon log and the GPS window log (PW prints both)
static void blogGpsWindow(bool gotFix, uint32_t awakeMs);
static uint32_t motionWakesTotal();
static uint32_t motionPinWakesTotal();
static void gpsPosSave();                           // the clock, defined further down
static char lastHeardCall[10] = "";                 // the station heard most recently, and when (the full list lights it up)
static uint32_t lastHeardAt = 0, lastKnobAt = 0;      // lastKnobAt: when the knob last moved in the full list (it stops following new packets for a while)
static int stationCount() { int n = 0; for (auto &s : stations) if (s.used) n++; return n; }
static void stationUpdate(const AprsPos &p, float rssi, float snr, const char *rawText, size_t rawLen) {   // stations.h
  stationHeard(stations, 48, p, rssi, snr, rawText, rawLen, millis(), utcNow());
  strncpy(lastHeardCall, p.call, 9); lastHeardCall[9] = 0; lastHeardAt = millis();
}
static void stationRepeatedUs(const char *call, float rssi, float snr, const char *rawText, size_t rawLen) {
  stationRepeater(stations, 48, call, rssi, snr, rawText, rawLen, millis(), utcNow());
  strncpy(lastHeardCall, call, 9); lastHeardCall[9] = 0; lastHeardAt = millis();
}

// ---- GPS ----
static NmeaParser gps;
static FixHold myFix;                      // my own marker through the short losses a transmission causes (fixhold.h)
static bool txOnAir = false;                // we are transmitting now (the antenna icon is red)
static int batBoxLevel = 0; static uint32_t batBoxUntil = 0;   // the low battery box over the screen
static BatteryOff batOff;                   // the countdown to the switch-off
static int msgSoundDue = 0;                 // a message sound waiting to be played (msgsounds.h)
static std::string speakDue;                // with MSND_READ: what is to be said (speechtext.h); empty = a sample sentence
static const int SOUND_SAY = 101;           // in msgSoundDue: say speakDue whatever the setting (serial command Y)
#ifdef BOARD_TDECK
static const int SOUND_LOCKED = 102, SOUND_LOCK_SAY = 103;   // the pocket lock's answers (pocketlock.h)
#endif
static int refusalOn = 0; static uint32_t refusalAt = 0;   // the box that says why something asked for cannot be done (refusal.h)
static void refuse(int why);
// The box that announces a new message: who it is from and what it says. It stays 30 s, or until a key.
static const uint32_t MAIL_BOX_MS = 30000;
static bool mailOn = false; static uint32_t mailAt = 0; static char mailFrom[10] = ""; static std::string mailText;
static void mailBox(const char *from, const std::string &text);

// Demo data for screenshots (test hook D<lat>,<lon>): simulated stations around a place, with obviously fake call signs.
// The pager acts as if it were at that place and sends nothing at all until it is restarted.
static void loadDemo(double lat, double lon) {
  struct D { const char *call; char table, sym; double dx, dy; int rssi; double snr; const char *path, *via, *comment; int count, ageS; };
  static const D demo[] = {
    {"N0DEMO-1", 'L', '&', 1800, 1200, -78,  4.5, "WIDE1-1",            "",         "LoRa iGate and digipeater", 42, 20},
    {"N0DEMO-2", '/', '[',   635,  -125, -62,  7.0, "N0DEMO-1*,WIDE1",   "N0DEMO-1", "walking the park", 17, 95},
    {"N0DEMO-3", '/', '>', 2500, -900, -91, -3.5, "N0DEMO-1*,WIDE1",   "N0DEMO-1", "driving, 38 km/h", 9, 300},
    {"N0DEMO-4", '/', '-', -1500, -600, -85,  2.0, "WIDE1-1",            "",         "home station", 63, 40},
    {"N0DEMO-5", '/', 'b',   -55,  -605, -54,  9.5, "WIDE1-1",            "",         "bike ride", 5, 12},
    {"N0DEMO-6", '/', 'k',  -720,  -210, -57,  8.0, "N0DEMO-4*,WIDE1",   "N0DEMO-4", "supply truck", 3, 150},
    {"N0DEMO-7", '/', '#',   530,   445, -49, 10.5, "WIDE1-1",            "",         "digipeater", 120, 5},
    {"N0DEMO-8", '/', 'O', -3000, 2200, -108, -12.5, "N0DEMO-1*,N0DEMO-4*", "N0DEMO-4", "balloon, 1520 m", 2, 1500},
  };
  memset(stations, 0, sizeof stations);
  int i = 0;
  for (auto &d : demo) {
    Station &st = stations[i++]; st.used = true;
    strncpy(st.call, d.call, 9); st.table = d.table; st.sym = d.sym;
    st.lat = lat + d.dy / 111320.0; st.lon = lon + d.dx / (111320.0 * cos(lat * M_PI / 180.0));
    st.rssi = d.rssi; st.snr = (float)d.snr; st.count = d.count; st.heard = millis() - (uint32_t)d.ageS * 1000UL; st.first = st.heard - 600000UL;
    { uint32_t u = utcNow(); st.heardUtc = u ? u - (uint32_t)d.ageS : 0; st.firstUtc = u ? st.heardUtc - 600 : 0; }
    strncpy(st.path, d.path, sizeof st.path - 1); strncpy(st.via, d.via, sizeof st.via - 1); strncpy(st.comment, d.comment, sizeof st.comment - 1);
    char pos[24]; aprsFormatPosition(pos, sizeof pos, st.lat, st.lon, d.table, d.sym);
    snprintf(st.raw, sizeof st.raw, "%s>APZDEM,%s:!%s%s", d.call, d.path, pos, d.comment);
  }
  gps.fix.valid = true; gps.fix.lat = lat; gps.fix.lon = lon; gps.fix.sats = 9;       // "me" is at the demo place too
  demoMode = true; autoBeacon = false;
  strcpy(lastHeardCall, "N0DEMO-7"); lastHeardAt = millis();                              // lights up in the full list for a few seconds
}

static bool dirty = false;
static uint32_t lastDraw = 0;
static const char *notice = nullptr; static uint32_t noticeUntil = 0;
static const uint32_t NOTICE_MS = 4000;       // shown as a large banner across the top (drawBanner)
static void say(const char *m) { notice = m; noticeUntil = millis() + NOTICE_MS; dirty = true; }
static void mailBox(const char *from, const std::string &text) { strncpy(mailFrom, from, 9); mailFrom[9] = 0; mailText = text; mailAt = millis(); mailOn = true; dirty = true; }
// The Bluetooth pairing box (bletnc.h): the passkey while waiting, then PHONE PAIRED or PAIRING FAILED. 1 = waiting for the passkey (30 s), 2 = paired, 3 = failed (5 s each).
static uint8_t pairKind = 0; static uint32_t pairAt = 0, pairNum = 0;
static uint32_t pairBoxMs() { return pairKind == 1 ? 30000 : 5000; }
static void pairBox(uint8_t kind, uint32_t num) { pairKind = kind; pairNum = num; pairAt = millis(); dirty = true; }

// ---- Clock and battery. Time: from GPS (UTC), kept running with millis(), and saved to the RTC chip (PCF85063) so it is right at power-on
// even with no fix. Shown in local time using the offset from the setup page. Battery: the BQ27220 fuel gauge (percent), BQ25896 charger (charging).
static uint32_t clkEpoch = 0, clkAt = 0, clkGpsSeen = 0, rtcWrittenAt = 0; static bool rtcWritten = false;
static int batLastMv = 0, batLastTc10 = 0;   // the last gauge voltage and temperature (tenths of a degree C), kept for the restart record
static int batPct = -1, batMv = 0; static bool batCharging = false;
static uint32_t batReads = 0;                              // counts the battery readings, for the low battery watch
static bool chargerOk = false; static unsigned chargerWrites = 0;      // the charger is set as wanted (chargercfg.h); registers written since the start
static void chargerTick() {
  int w = 0;
  chargerOk = boardChargerApply(w);
  if (w) { chargerWrites += w; Serial.printf("charger: set to %d mA with its watchdog off (%s)\n", CHARGE_MA, chargerOk ? "ok" : "NOT held"); }
}
static void rtcRead() { uint32_t e; if (boardRtcRead(e)) { clkEpoch = e; clkAt = millis(); } }
static uint32_t lastBeaconUtc = 0;                         // when we last transmitted a beacon (0 = none since power-on, or clock not set)
static uint32_t utcNow() { return clkEpoch ? clkEpoch + (millis() - clkAt) / 1000 : 0; }
static void clockTick() {                                // once a second: take new GPS time, save it to the RTC now and then, read the battery
  if (gps.fix.epoch && gps.fix.epoch != clkGpsSeen && gps.fix.epoch > 1700000000UL) {
    clkGpsSeen = gps.fix.epoch; clkEpoch = gps.fix.epoch; clkAt = millis();
    if (!rtcWritten || millis() - rtcWrittenAt > 600000UL) { boardRtcWrite(clkEpoch); rtcWritten = true; rtcWrittenAt = millis(); }
  }
  static uint32_t batAt = 0;
  if (!batAt || millis() - batAt > 5000) {
    batAt = millis();
    chargerTick();                                          // set at start-up, and put back if anything has changed it
    boardBatteryPercent(batPct);
    batMv = boardBatteryMillivolts(); batReads++;
    batLastMv = batMv; boardBatteryTempC10(batLastTc10);    // kept for the restart record
    boardCharging(batCharging);
  }
}
// Battery shape for the top right corner: white outline, green fill for the charge (yellow below 30%, red below 15%), black for the empty part,
// a white lightning bolt on it while the charger is working or the battery is full on USB. Drawn only when switched on in the setup page.
static void drawBatIcon(lgfx::LovyanGFX &D, int W) {
  if (!S.batIcon || batPct < 0) return;
  const int w = 28, h = 12, x = W - w - 5, y = 2;
  uint16_t c = batPct > 30 ? TFT_GREEN : (batPct > 15 ? TFT_YELLOW : TFT_RED);
  D.drawRect(x, y, w, h, TFT_WHITE); D.fillRect(x + w, y + 3, 2, h - 6, TFT_WHITE);
  D.fillRect(x + 1, y + 1, w - 2, h - 2, TFT_BLACK);
  int fw = (w - 4) * batPct / 100; if (fw < 1 && batPct > 0) fw = 1;
  D.fillRect(x + 2, y + 2, fw, h - 4, c);
  if (batCharging) {                                                     // white lightning bolt with a black edge, like a phone; 5 x 7 pixels in the middle of the body
    static const char *const BOLT[7] = {"...XX", "..XX.", ".XX..", "XXXXX", "..XX.", ".XX..", "XX..."};
    const int bx = x + w / 2 - 2, by = y + 3;
    for (int pass = 0; pass < 2; pass++)
      for (int r = 0; r < 7; r++) for (int k = 0; k < 5; k++) if (BOLT[r][k] == 'X') {
        if (pass == 0) { D.drawPixel(bx + k - 1, by + r, TFT_BLACK); D.drawPixel(bx + k + 1, by + r, TFT_BLACK); D.drawPixel(bx + k, by + r - 1, TFT_BLACK); D.drawPixel(bx + k, by + r + 1, TFT_BLACK); }
        else D.drawPixel(bx + k, by + r, TFT_WHITE);
      }
  }
}
// Status icons down the right edge of the map, under the battery (shapes: src/ui_icons.h). The map shows around them.
static const int ICON_COL_W = 40, ICON_COL_BOTTOM = 150;     // station labels keep out of this corner
// Where the icons down the right edge are centred (y). The pager's column is packed 6 px apart so that the three icons that come and go (relay tower, Bluetooth,
// lock) fit above the date; the T-Deck keeps its old spacing.
#ifdef BOARD_TDECK
static const int IY_GPS = 33, IY_TX = 65, IY_MOVE = 97, IY_MAIL = 128, IY_OPT0 = 164, IY_OPT_STEP = 28;
#else
static const int IY_GPS = 31, IY_TX = 58, IY_MOVE = 86, IY_MAIL = 111, IY_OPT0 = 147, IY_OPT_STEP = 32;
#endif
static const uint32_t RX_ICON_MS = 2000;                     // the antenna is purple this long after a packet was read
static uint32_t rxIconUntil = 0;                             // 0 = no recent packet
static void drawUiIcon(lgfx::LovyanGFX &D, const UiIcon &ic, int cx, int cy) {       // centred on cx, cy
  int x0 = cx - ic.w / 2, y0 = cy - ic.h / 2;
  for (int y = 0; y < ic.h; y++) for (int x = 0; x < ic.w; x++) {
    uint16_t c;
    switch (ic.rows[y][x]) {
      case 'K': c = TFT_BLACK; break;
      case 'W': c = TFT_WHITE; break;
      case 'G': c = D.color565(0, 220, 0); break;
      case 'A': c = D.color565(130, 130, 130); break;
      case 'Y': c = D.color565(255, 230, 0); break;
      case 'R': c = D.color565(255, 40, 40); break;
      case 'P': c = D.color565(200, 60, 255); break;
      case 'B': c = D.color565(75, 141, 255); break;        // Bluetooth rune, connected
      case 'L': c = D.color565(175, 175, 175); break;       // Bluetooth rune, waiting for a phone
      default: continue;
    }
    D.drawPixel(x0 + x, y0 + y, c);
  }
}
#ifdef BOARD_TDECK
// Arrows pointing all four ways, white with a black edge like the other icons: the trackball moves the map in any direction.
static void drawMoveIcon(lgfx::LovyanGFX &D, int cx, int cy) {
  static const int DIR[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
  for (int pass = 0; pass < 2; pass++) {                     // the edge first, a pixel larger all round, then the white on it
    const int g = pass ? 0 : 1; const uint16_t c = pass ? TFT_WHITE : TFT_BLACK;
    D.fillRect(cx - 1 - g, cy - 8, 3 + 2 * g, 17, c); D.fillRect(cx - 8, cy - 1 - g, 17, 3 + 2 * g, c);
    for (auto &d : DIR) {
      const int ux = d[0], uy = d[1], tip = 13 + 2 * g, back = 7 - g, half = 5 + 2 * g;
      D.fillTriangle(cx + ux * tip, cy + uy * tip, cx + ux * back - uy * half, cy + uy * back + ux * half, cx + ux * back + uy * half, cy + uy * back - ux * half, c);
    }
  }
}
#endif
// "Mon 23 Nov 14:05  87%+" (or just the time) drawn with its left edge at x; returns the width in pixels
static int drawClockBat(lgfx::LovyanGFX &D, int x, int y, uint16_t bg, bool withDate, bool rightEdge = false) {   // rightEdge: x is where the text ends
  char t[24] = "--:--", b[10] = "";
  uint32_t u = utcNow();
  if (u) { LocalTime lt = clockLocal(u, S.utcOffset, S.usDst); if (withDate) clockFmt(t, sizeof t, lt); else snprintf(t, sizeof t, "%02d:%02d", lt.hour, lt.min); }
  else if (withDate) strcpy(t, "no time yet");
  if (batPct >= 0 && !S.batIcon) snprintf(b, sizeof b, " %d%%%s", batPct, batCharging ? "+" : "");
  if (rightEdge) x -= 6 * ((int)strlen(t) + (int)strlen(b));
  D.setTextSize(1); D.setCursor(x, y); D.setTextColor(TFT_WHITE, bg); D.print(t);
  if (b[0]) { uint16_t c = batCharging ? TFT_CYAN : (batPct > 30 ? TFT_GREEN : (batPct > 15 ? TFT_YELLOW : TFT_RED)); D.setTextColor(c, bg); D.print(b); }
  return 6 * ((int)strlen(t) + (int)strlen(b));
}

static String root;
static bool appReady = false;               // setup finished: the main loop may run
static GaugeFix gaugeFix;                       // what was found and done about the battery gauge's capacity at this start (gaugefix.h)
static CardFormat cardWhy = CARD_NO_ANSWER;   // why a card that is there did not open (cardcheck.h)
static bool noCard = false, noMaps = false; // no SD card answered at start-up; no raster maps (no card, or no map folder on it)
static bool haveVector = false;             // the card has a Vector folder: with no raster maps it can still show a map
static uint8_t *buf = nullptr;
static const size_t BUFSZ = 400 * 1024;
static const int ZOOMS[] = {6, 7, 8, 10, 12, 14, 15, 16, 17};   // up to 14: the raster levels the T-Deck card holds; above: the vector map (vecmap.h)
static const int NZ = 9, NZ_RASTER = 6;
static int zi = 3;                                   // start at z10
static double clat = 37.45, clon = -122.15;          // map centre (middle of the BAYAREA box)
enum Mode { M_ZOOM, M_PANX, M_PANY, M_LIST };
static Mode mode = M_ZOOM;                         // what turning the knob does; its icon is always on the map
static const char *MODE_NAME[] = {"ZOOM", "PAN W-E", "PAN N-S", "STATIONS"};
// Station view, stepped by the L key: 0 = list + markers, 1 = markers only (full-width map), 2 = clean map (no stations), 3 = full list (no map)
static int stView = 0;
static bool sortByDistance = true;          // S key: nearest first, or most recently heard first
static char selCall[10] = "";               // selected station (kept by call sign so it survives re-sorting)
static Chase chase;                          // what the map follows (me unless a station is chosen) and "keep screen on" (chase.h)
static bool bleOn(); static bool bleConnected();              // bletnc.h (the T-Deck has stubs)
static uint8_t demoIcons = 0;                                  // screenshots only (UI_DEMO build, serial PI<n>): 1 = relay icon, 2 = Bluetooth waiting, 4 = Bluetooth connected; demo mode otherwise hides both
static bool digiIconShown() { return (S.digiMode != dg::OFF && !demoMode) || (demoIcons & 1); }
static bool bleIconShown() { return (bleOn() && !demoMode) || (demoIcons & 6); }
static bool bleIconConnected() { return (bleConnected() && !demoMode) || (demoIcons & 4); }
static int optIcons() { return (digiIconShown() ? 1 : 0) + (bleIconShown() ? 1 : 0) + (chase.keepScreen ? 1 : 0); }
static int iconColBottom() {                                  // the lowest row the icon column reaches: station labels keep out of it
#ifdef BOARD_TDECK
  return optIcons() ? ICON_COL_BOTTOM + 28 : ICON_COL_BOTTOM;
#else
  const int n = optIcons(); return 132 + (n ? IY_OPT_STEP * std::min(n, 2) : 0);
#endif
}
// The heading record: one line for each speed and course reading of the GPS, kept for the last hour or so, read with the USB command Y.
struct HdgRec { uint32_t utc; int16_t kmh10, gps10, shown10, old10; uint8_t flags; };   // flags: 1 gyro-steadied heading on, 2 GPS course not used (transmitting), 4 snapped to GPS, 8 no correction (turning), 16 stopped, 32 filter has a direction, 64 no fix
// the heading record: 57 KB, in PSRAM (allocated at the first reading), so the internal memory is left for the voice tasks
static const int HDG_REC_N = 3600; static HdgRec *hdgRec = nullptr; static uint32_t hdgRecN = 0; static unsigned hdgSkipped = 0, hdgSnaps = 0;
static Predict pred;      // the last fix, to draw my marker a little ahead of it (predict.h)
static HeadingFilter hdgFilter; static double hdgDrawn = 0; static uint32_t txGuardUntil = 0;   // the gyro-steadied direction (headingfilter.h), what was last drawn, and when the GPS course is believed again after a transmission
static HeadingUp *headingP; static PsClaim headingClaim([] { headingP = psNew<HeadingUp>(); });
#define heading (*headingP)   // the direction of travel, for the heading-up map (headingup.h)
static FixGate *fixGateP; static PsClaim fixGateClaim([] { fixGateP = psNew<FixGate>(); });
#define fixGate (*fixGateP)   // which GPS positions are believed (fixgate.h)
static void gateFix();
static FixShow myShownPos(double &la, double &lo);
static int gpsStrongSats();
static const int LIST_W = 130;
// The four views of the L key, named: shown as a pop-up when you switch.
//   LIST+MAP      list of heard stations on the left, map on the right, station icons on the map
//   MAP+STATIONS  the map full width, station icons and call signs on it (no list)
//   MAP ONLY      the map full width with NO stations at all (only you): for reading the map itself
//   FULL LIST     no map: every heard station with its details and packet text
static const uint32_t FOLLOW_PAUSE_MS = 20000;   // after you turn the knob in the full list it stays where you put it this long
static const uint32_t FRESH_MS = 8000;            // a station heard this recently is lit up in the full list
static const char *VIEW_TAG[] = {"LIST+MAP", "MAP+STATIONS", "MAP ONLY", "FULL LIST"};
static const char *VIEW_NAME[] = {"View: LIST + MAP", "View: MAP + STATIONS (no list)", "View: MAP ONLY (no stations)", "View: FULL LIST (no map)"};
static Mode nextMode(Mode m) {
#ifdef BOARD_TDECK
  return (m != M_LIST && stView == 0) ? M_LIST : M_ZOOM;    // the trackball pans by itself: a press switches between the map and the list
#endif
  static const Mode cycle[] = {M_ZOOM, M_PANX, M_PANY, M_LIST};
  int i = 0; for (int k = 0; k < 4; k++) if (cycle[k] == m) i = k;
  Mode n = cycle[(i + 1) % 4];
  if (n == M_LIST && stView != 0) n = cycle[0];    // no list on screen: skip the list mode
  return n;
}

// ---- Web-Mercator maths for 256 px tiles ----
static double worldSize(int z) { return 256.0 * (double)(1UL << z); }
static void toPx(double lat, double lon, int z, double &x, double &y) {
  double n = worldSize(z), r = lat * M_PI / 180.0;
  x = (lon + 180.0) / 360.0 * n;
  y = (1.0 - log(tan(r) + 1.0 / cos(r)) / M_PI) / 2.0 * n;
}
static void fromPx(double x, double y, int z, double &lat, double &lon) {
  double n = worldSize(z);
  lon = x / n * 360.0 - 180.0;
  lat = atan(sinh(M_PI * (1.0 - 2.0 * y / n))) * 180.0 / M_PI;
}

// ---- Knob: interrupt driven so no detent is lost while a frame is being drawn ----
volatile int32_t knobSteps = 0;
volatile uint8_t kLast = 0; static volatile int8_t kAcc = 0;
static void IRAM_ATTR knobIsr() {
  static const int8_t T[16] = {0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0};
  uint8_t s = (digitalRead(PIN_ROT_A) << 1) | digitalRead(PIN_ROT_B);
  kAcc += T[(kLast << 2) | s]; kLast = s;
  if (kAcc >= 4) { kAcc = 0; knobSteps++; } else if (kAcc <= -4) { kAcc = 0; knobSteps--; }
}

// ---- Tile cache of decoded 256x256 sprites in PSRAM (a null sprite = tile not on the card) ----
struct CT { int z, x, y; lgfx::LGFX_Sprite *s; uint32_t used; };
static std::vector<CT> cache;
static const size_t MAXC = 20;                       // 20 x 128 KB = 2.5 MB of the ~7.6 MB free PSRAM
static uint32_t tick = 0;
static int misses = 0;

// ---- Heading-up map: the tiles are drawn north-up into a square off-screen picture, which is then turned onto the screen ----
static const int ROT_SZ = 532;                       // at least the diagonal of the full 480 x 222 map, so no corner is ever empty (about 566 KB of PSRAM)
static lgfx::LGFX_Sprite rotMap(&tft);
static bool rotTried = false, rotOk = false;
static uint32_t rotMs = 0;                           // time the last turn took (PW prints it)
static bool rotMapReady() {                          // made the first time it is needed
  if (!rotTried) { rotTried = true; rotMap.setPsram(true); rotMap.setColorDepth(16); rotOk = rotMap.createSprite(ROT_SZ, ROT_SZ) != nullptr; }
  return rotOk;
}
// Turned only while the map follows me: after panning or scrolling the list it is north-up, so the pan directions stay true.
static double headingShown() { return (S.gyroHeading && hdgFilter.have) ? hdgFilter.deg : heading.deg; }      // the direction to draw: steadied by the gyro when that is on
static bool headingUpActive() { return S.headingUp && heading.have && chase.followingMe() && !chase.paused && fbOk; }

static lgfx::LGFX_Sprite *loadTile(int z, int x, int y) {
  String base = root + "/" + String(z) + "/" + String(x) + "/" + String(y);
  bool png = false;
  File f = SD.open(base + ".jpg");
  if (!f) { f = SD.open(base + ".png"); png = true; }
  if (!f) return nullptr;
  size_t len = f.size(); lgfx::LGFX_Sprite *s = nullptr;
  if (len <= BUFSZ && f.read(buf, len) == len) {
    s = new lgfx::LGFX_Sprite(&tft);
    s->setPsram(true); s->setColorDepth(16);
    bool ok = s->createSprite(256, 256) != nullptr && (png ? s->drawPng(buf, len, 0, 0) : s->drawJpg(buf, len, 0, 0));
    if (!ok) { s->deleteSprite(); delete s; s = nullptr; }
  }
  f.close();
  return s;
}

static lgfx::LGFX_Sprite *getTile(int z, int x, int y) {
  for (auto &c : cache) if (c.z == z && c.x == x && c.y == y) { c.used = ++tick; return c.s; }
  misses++;
  lgfx::LGFX_Sprite *s = loadTile(z, x, y);
  if (cache.size() >= MAXC) {
    size_t lru = 0;
    for (size_t i = 1; i < cache.size(); i++) if (cache[i].used < cache[lru].used) lru = i;
    if (cache[lru].s) { cache[lru].s->deleteSprite(); delete cache[lru].s; }
    cache.erase(cache.begin() + lru);
  }
  cache.push_back({z, x, y, s, ++tick});
  return s;
}

#include "vecmap.h"
// Is there a raster tile for the middle of the map at this zoom? The last answer is remembered; while the card is off it counts as yes.
static bool hasRasterAt(int z, double lat, double lon) {
  if (noMaps) return false;
  if (sdUnpowered) return true;
  double px, py; vt::worldPx(lat, lon, z, px, py); int x = (int)(px / 256), y = (int)(py / 256);
  static int lz = -1, lx = -1, ly = -1; static bool last = true;
  if (z != lz || x != lx || y != ly) { String b = root + "/" + String(z) + "/" + String(x) + "/" + String(y); last = SD.exists(b + ".jpg") || SD.exists(b + ".png"); lz = z; lx = x; ly = y; }
  return last;
}
static void vmRasterFree() { for (auto &c : cache) if (c.s) { c.s->deleteSprite(); delete c.s; } cache.clear(); }
static void cpuSet(int mhz);
#if !defined(BOARD_TDECK) || defined(BLE_TDECK)
#define BLE_BOARD 1                                              // this build has the Bluetooth LE TNC (the pager; the T-Deck only in env:tdeck_bletnc)
#endif
static bool bleAutoSleep = false;                                // bletnc.h: automatic light sleep is on (phone connected, battery): esp_pm owns the processor speed
#ifdef CONFIG_PM_ENABLE
#include "esp_pm.h"
#endif
#ifdef BLE_BOARD
static void bleBoot(); static void bleChoose(int start);
#endif
static bool bleOn(); static bool bleConnected();                                              // Bluetooth LE TNC (bletnc.h): while it runs the pager neither light-sleeps nor drops to 40 MHz
static void bleForwardFrame(const unsigned char *f, size_t n);
static void bleStop();
static void bleInfo();
static void bleTestFrame(); static void bleSpeedTest(); static void bleInjectTest();
static void bleCycleTest(int n);
static void bleLeakStages();

static msg::Messenger M;                       // conversations, acks, retries (src/messaging.h)
static ibx::Feed bleInbox;                     // the same messages, shared with a phone (inbox.h)

extern const uint8_t emojiBin[] asm("_binary_src_emoji18_bin_start");      // 18 x 18 emoticon pictures (src/emoji18.bin)
#include "symbols.h"

// A label: text on a coloured box with the same padding on all four sides. The 6 x 8 font leaves a blank column at the right and a blank row at the
// bottom of every character cell, so a box drawn exactly around the cells looks too big at the right and bottom; this one is 2 px clear of the ink all round.
static void drawLabel(lgfx::LovyanGFX &D, int x, int y, const char *t, uint16_t fg, uint16_t bg) {
  D.fillRect(x - 2, y - 2, 6 * (int)strlen(t) + 3, 11, bg);
  D.setTextColor(fg); D.setCursor(x, y); D.print(t);                 // one colour argument: no background of its own
}
// The call sign of a station that is not selected: black letters with a one-pixel white halo and no box, so the map shows between the letters.
static void drawHaloLabel(lgfx::LovyanGFX &D, int x, int y, const char *t) {
  D.setTextColor(TFT_WHITE);
  for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (dx || dy) { D.setCursor(x + dx, y + dy); D.print(t); }
  D.setTextColor(TFT_BLACK); D.setCursor(x, y); D.print(t);
}

// ---- Messages screens (they use the stations table, drawSymbol(), haptic and M above) ----
#include "emoticons.h"
#include "msg_ui.h"
#include "narrowui.h"                                        // smoothed text helpers (ncText...): used on both screens now
static MsgUi ui;

// Messages are kept in the pager's flash (LittleFS on the "spiffs" partition), never on the SD card.
static void msgSave() {
  std::string d = M.serialize(); File f = LittleFS.open("/msgs.bin", "w");
  if (f) { f.write((const uint8_t *)d.data(), d.size()); f.close(); }
}
static void msgLoad() {
  if (!LittleFS.begin(true, "/lfs", 10, "spiffs")) return;
  File f = LittleFS.open("/msgs.bin", "r"); if (!f) return;
  size_t n = f.size(); std::string d(n, 0); if (f.read((uint8_t *)&d[0], n) == n) M.deserialize((const uint8_t *)d.data(), n);
  f.close();
}

// ---- station list: sorted view of the heard stations ----
static int order[48]; static double sdist[48]; static int nOrd = 0;
static void buildOrder() {
  nOrd = 0;
  for (int i = 0; i < 48; i++) {
    if (!stations[i].used) continue;
    sdist[i] = (gps.fix.valid && !stations[i].noPos) ? geoDistKm(gps.fix.lat, gps.fix.lon, stations[i].lat, stations[i].lon) : -1.0;
    order[nOrd++] = i;
  }
  bool byDist = sortByDistance && gps.fix.valid;
  for (int i = 1; i < nOrd; i++) {                      // insertion sort, at most 48 entries
    int v = order[i], j = i - 1;
    while (j >= 0 && (byDist ? (sdist[order[j]] < 0 ? 1e12 : sdist[order[j]]) > (sdist[v] < 0 ? 1e12 : sdist[v]) : stations[order[j]].heard < stations[v].heard)) { order[j + 1] = order[j]; j--; }
    order[j + 1] = v;
  }
}
#ifdef BOARD_TDECK
// ---- Where the screens put things that can be touched (filled while drawing, used by touchTap): the rows of the station lists, and the station icons
// on the map. A row is chosen by where the touch falls within its band; an icon is the nearest one within a fingertip.
struct TzRow { int x, y, w, h, pos; bool panel; int up, down; };      // up, down: how far the zone reaches beyond the row (the first and last rows of a list)
static TzRow tzRows[12]; static int tzRowN = 0;
struct TzMark { int x, y, si; };
static TzMark tzMarks[48]; static int tzMarkN = 0;
static void tzRow(int x, int y, int w, int h, int pos, bool panel, int up, int down) { if (tzRowN < 12) tzRows[tzRowN++] = {x, y, w, h, pos, panel, up, down}; }
#else
static inline void tzRow(int, int, int, int, int, bool, int, int) {}
#endif
static int selIndex() {                                  // position of the selected call in the sorted list (0 if none)
  for (int i = 0; i < nOrd; i++) if (strcmp(stations[order[i]].call, selCall) == 0) return i;
  return 0;
}

#if SCREEN_NARROW
static void drawListPanel(lgfx::LovyanGFX &D, int H) {
  D.fillRect(0, 0, LIST_W, H, NC_PAGE); D.drawFastVLine(LIST_W - 1, 0, H, NC_LINE);
  char t[40]; snprintf(t, sizeof t, "%d heard \xC2\xB7 %s", nOrd, (sortByDistance && gps.fix.valid) ? "nearest" : "recent");
  D.fillRoundRect(2, 1, LIST_W - 5, 17, 6, NC_HEAD); ncText(D, smooth11(), 8, 3, TFT_WHITE, NC_HEAD, t);
  const int rowH = 19, y0 = 21, detailH = 76, rows = (H - y0 - detailH - 2) / rowH;
  int sel = selIndex(), first = constrain(sel - rows / 2, 0, nOrd > rows ? nOrd - rows : 0);
  for (int r = 0; r < rows && first + r < nOrd; r++) {
    const Station &st = stations[order[first + r]]; const int y = y0 + r * rowH; tzRow(2, y, LIST_W - 5, rowH, first + r, true, r == 0 ? 8 : 0, (r == rows - 1 || first + r == nOrd - 1) ? 8 : 0);
    unsigned long age = (millis() - st.heard) / 1000; const bool isSel = (first + r == sel);
    const uint16_t bg = isSel ? NC_PICK : NC_CARD, fg = isSel || age <= 3600 ? (uint16_t)TFT_WHITE : NC_DIM;
    D.fillRoundRect(2, y, LIST_W - 5, rowH - 2, 5, bg);
    const int callW = ncText(D, smooth11(), 6, y + 3, fg, bg, st.call);       // not bold: the distance has to fit beside it
    char as[8]; geoFmtAge(as, sizeof as, age); const uint16_t side = isSel ? (uint16_t)TFT_WHITE : NC_SOFT;
    const int ageW = ncWidth(D, smooth10(), as); ncText(D, smooth10(), LIST_W - 7 - ageW, y + 3, side, bg, as);
    if (sdist[order[first + r]] >= 0) { char ds[10]; geoFmtDist(ds, sizeof ds, sdist[order[first + r]]); const int w = ncWidth(D, smooth10(), ds), x = LIST_W - 11 - ageW - w; if (x > 7 + callW) ncText(D, smooth10(), x, y + 3, side, bg, ds); }
  }
  const int dy = H - detailH;
  if (!nOrd) return;
  const Station &st = stations[order[sel]];
  D.fillRoundRect(2, dy, LIST_W - 5, detailH - 2, 8, NC_CARD);
  ncText(D, smooth12b(), 8, dy + 5, NC_NOTE, NC_CARD, st.call); drawSymbol(D, LIST_W - 19, dy + 13, st.table, st.sym);
  char l[48];
  if (gps.fix.valid && !st.noPos) { double b = geoBearing(gps.fix.lat, gps.fix.lon, st.lat, st.lon); char ds[10]; geoFmtDist(ds, sizeof ds, sdist[order[sel]]); snprintf(l, sizeof l, "%.0f\xC2\xB0 %s  %s", b, geoCompass(b), ds); }
  else snprintf(l, sizeof l, st.noPos ? "position not known" : "no GPS: no distance");
  ncText(D, smooth11(), 8, dy + 25, NC_SOFT, NC_CARD, l);
  snprintf(l, sizeof l, "RSSI %.0f  SNR %+.1f", st.rssi, st.snr); ncText(D, smooth11(), 8, dy + 40, TFT_WHITE, NC_CARD, l);
  if (st.noPos) snprintf(l, sizeof l, "repeated our packet"); else snprintf(l, sizeof l, "%.4f  %.4f", st.lat, st.lon);
  ncText(D, smooth11(), 8, dy + 55, TFT_WHITE, NC_CARD, l);
}
#else
static void drawRelayIcon(lgfx::LovyanGFX &D, int x, int y, uint16_t c);        // below (the Full List's relay symbol)
// The list beside the map (view 0). Smooth bold call signs and the relay symbol; the small text (age, distance, the details) in the old pixel font; units with a space.
// Rows are 26 px: the call sign (13 from row+2) and the line under it (8 from row+16). With the 50 px details block that leaves six rows on the 222 px screen.
static void drawListPanel(lgfx::LovyanGFX &D, int H) {
  D.fillRect(0, 0, LIST_W, H, TFT_BLACK); D.drawFastVLine(LIST_W - 1, 0, H, TFT_DARKGREY);
  D.setFont(&lgfx::fonts::Font0); D.setTextSize(1); D.setTextColor(TFT_CYAN, TFT_BLACK); D.setCursor(2, 3);
  D.printf("%d heard  %s", nOrd, (sortByDistance && gps.fix.valid) ? "nearest" : "recent");
  const int rowH = 26, y0 = 14, detailH = 50, rows = (H - y0 - detailH) / rowH;
  int sel = selIndex(), first = constrain(sel - rows / 2, 0, nOrd > rows ? nOrd - rows : 0);
  const uint16_t DARK_YELLOW = 0x8400, DARK_GREEN = 0x0400;                        // for the line under the call sign on the yellow selected row
  for (int r = 0; r < rows && first + r < nOrd; r++) {
    const Station &st = stations[order[first + r]];
    unsigned long age = (millis() - st.heard) / 1000;
    char as[8]; geoFmtAge(as, sizeof as, age);
    bool isSel = (first + r == sel);
    uint16_t fg = isSel ? TFT_BLACK : (age > 3600 ? C_GRAY : TFT_WHITE), bg = isSel ? TFT_YELLOW : TFT_BLACK;
    const int y = y0 + r * rowH;
    D.fillRect(0, y, LIST_W - 1, rowH, bg);
    const int cw = ncText(D, smooth12b(), 4, y + 2, fg, bg, st.call);
    if (st.via[0]) drawRelayIcon(D, 4 + cw + 4, y + 2, isSel ? DARK_YELLOW : TFT_YELLOW);
    D.setFont(&lgfx::fonts::Font0); D.setTextSize(1);
    D.setTextColor(isSel ? (uint16_t)0x4208 : C_GRAY, bg); D.setCursor(LIST_W - 2 - 6 * (int)strlen(as) - 3, y + 4); D.print(as);
    if (gps.fix.valid && !st.noPos && sdist[order[first + r]] >= 0) {
      char ds[10], ln[24]; geoFmtDist(ds, sizeof ds, sdist[order[first + r]], true); double b = geoBearing(gps.fix.lat, gps.fix.lon, st.lat, st.lon); snprintf(ln, sizeof ln, "%s %s", ds, geoCompass(b));
      D.setTextColor(isSel ? (st.via[0] ? DARK_YELLOW : DARK_GREEN) : (st.via[0] ? (uint16_t)TFT_YELLOW : (uint16_t)TFT_GREEN), bg); D.setCursor(4, y + 16); D.print(ln);
    }
  }
  // detail of the selected station
  int dy = H - detailH; D.drawFastHLine(0, dy - 1, LIST_W - 1, TFT_DARKGREY);
  if (nOrd) {
    const Station &st = stations[order[sel]];
    ncText(D, smooth12b(), 4, dy + 1, TFT_YELLOW, TFT_BLACK, st.call); drawSymbol(D, LIST_W - 17, dy + 10, st.table, st.sym);
    D.setFont(&lgfx::fonts::Font0); D.setTextSize(1); D.setTextColor(TFT_WHITE, TFT_BLACK);
    D.setCursor(2, dy + 16);
    if (gps.fix.valid && !st.noPos) { double b = geoBearing(gps.fix.lat, gps.fix.lon, st.lat, st.lon); char ds[10]; geoFmtDist(ds, sizeof ds, sdist[order[sel]], true); D.printf("%3.0f %-2s  %-9s", b, geoCompass(b), ds); }
    else D.printf(st.noPos ? "position not known  " : "no GPS: no distance ");
    D.setCursor(2, dy + 26); D.printf("rssi %.0f snr %+.1f", st.rssi, st.snr);
    D.setCursor(2, dy + 36); if (st.noPos) D.print("repeated our packet"); else D.printf("%.4f %.4f", st.lat, st.lon);
  }
}
#endif

// Full-screen list of the heard stations (view 3, no map): a list on the left and everything known about the selected station on the right,
// including how its last packet reached us and the packet text itself.
#if SCREEN_NARROW
static void drawFullList(lgfx::LovyanGFX &D, int W, int H) {
  D.fillScreen(NC_PAGE);
  const int rowH = 31, top = 20, rows = 3;
  D.fillRect(0, 0, W, 18, NC_HEAD);
  char t[96]; { char rl[8]; loraLabel(rl, sizeof rl); snprintf(t, sizeof t, "%s \xC2\xB7 %d heard \xC2\xB7 %s", rl, nOrd, (sortByDistance && gps.fix.valid) ? "nearest" : "recent"); }
  ncText(D, smooth11(), 6, 3, TFT_WHITE, NC_HEAD, t);
  const bool follow = lastKnobAt == 0 || millis() - lastKnobAt > FOLLOW_PAUSE_MS;
  ncRight(D, smooth11(), W - 4 - (S.batIcon ? 36 : 0), 3, follow ? NC_GOOD : NC_NOTE, NC_HEAD, follow ? "auto" : "paused");
  D.setFont(smooth11()); drawClockBat(D, 190, 3, NC_HEAD, false); D.setFont(&lgfx::fonts::Font0); drawBatIcon(D, W);
  const int sel = selIndex(), first = constrain(sel - rows / 2, 0, std::max(0, nOrd - rows));
  if (nOrd == 0) ncText(D, smooth13(), 14, 60, NC_SOFT, NC_PAGE, "No stations heard yet.");
  for (int r = 0; r < rows && first + r < nOrd; r++) {
    const Station &st = stations[order[first + r]]; const bool isSel = first + r == sel; const int y = top + r * rowH; tzRow(4, y, W - 8, rowH, first + r, false, r == 0 ? 8 : 0, (r == rows - 1 || first + r == nOrd - 1) ? 8 : 0);
    const unsigned long age = (millis() - st.heard) / 1000;
    const bool fresh = !strcmp(st.call, lastHeardCall) && millis() - lastHeardAt < FRESH_MS;          // heard a moment ago: lit up in green
    const uint16_t bg = fresh ? NC_GREEN : (isSel ? NC_PICK : NC_CARD);
    D.fillRoundRect(4, y, W - 8, rowH - 2, 8, bg);
    if (isSel && fresh) D.drawRoundRect(4, y, W - 8, rowH - 2, 8, NC_NOTE);
    const int mid = y + (rowH - 2) / 2;                                                               // the symbol in the middle of its row
    if (!drawSymbol(D, 22, mid, st.table, st.sym)) D.fillCircle(22, mid, 4, TFT_YELLOW);
    ncText(D, smooth15b(), 40, y + 1, age > 3600 && !isSel && !fresh ? NC_DIM : (uint16_t)TFT_WHITE, bg, st.call);
    char as[8]; geoFmtAge(as, sizeof as, age); if (fresh) strcpy(as, "NEW");
    ncRight(D, smooth11(), W - 12, y + 8, fresh || isSel ? (uint16_t)TFT_WHITE : NC_SOFT, bg, as);
    char info[48] = "";
    if (gps.fix.valid && !st.noPos) { char ds[10]; geoFmtDist(ds, sizeof ds, sdist[order[first + r]]); double b = geoBearing(gps.fix.lat, gps.fix.lon, st.lat, st.lon); snprintf(info, sizeof info, "%s %s  ", ds, geoCompass(b)); }
    strncat(info, st.via[0] ? "digipeated" : "direct", sizeof info - strlen(info) - 1);
    ncText(D, smooth10(), 40, y + 17, st.via[0] ? NC_NOTE : NC_GOOD, bg, info);
  }
  const int ct = top + rows * rowH + 1, cb = H - 14;
  if (nOrd) {
    const Station &st = stations[order[sel]];
    D.fillRoundRect(4, ct, W - 8, cb - ct, 8, NC_CARD);
    int y = ct + 3; const int x = 12, step = 12;
    auto line = [&](uint16_t c, const char *text) { if (y <= cb - 12) ncText(D, smooth10(), x, y, c, NC_CARD, text); y += step; };
    char a1[8], a2[8]; geoFmtAge(a1, sizeof a1, (millis() - st.heard) / 1000); geoFmtAge(a2, sizeof a2, (millis() - st.first) / 1000);
    if (st.heardUtc) { char h[24], f[24]; clockStamp(h, sizeof h, st.heardUtc, utcNow(), S.utcOffset, S.usDst); clockStamp(f, sizeof f, st.firstUtc, utcNow(), S.utcOffset, S.usDst); snprintf(t, sizeof t, "Heard %s (%s ago)  #%u  first %s", h, a1, (unsigned)st.count, f); }
    else snprintf(t, sizeof t, "Heard %s ago   packet %u   first %s ago", a1, (unsigned)st.count, a2);
    line(TFT_WHITE, t);
    if (st.via[0]) { snprintf(t, sizeof t, "Digipeated by %s", st.via); line(NC_NOTE, t); } else line(NC_GOOD, "Heard directly from the sender");
    snprintf(t, sizeof t, "Path: %s", st.path[0] ? st.path : "(none)"); line(TFT_WHITE, t);
    snprintf(t, sizeof t, "RSSI %.0f dBm     SNR %+.1f dB", st.rssi, st.snr); line(TFT_WHITE, t);
    if (st.noPos) line(TFT_WHITE, "Position not known yet"); else { snprintf(t, sizeof t, "Position %.4f  %.4f", st.lat, st.lon); line(TFT_WHITE, t); }
    if (gps.fix.valid && !st.noPos) { double b = geoBearing(gps.fix.lat, gps.fix.lon, st.lat, st.lon); char ds[10]; geoFmtDist(ds, sizeof ds, sdist[order[sel]]); snprintf(t, sizeof t, "%s from you, %.0f\xC2\xB0 %s", ds, b, geoCompass(b)); line(TFT_WHITE, t); }
    snprintf(t, sizeof t, "Symbol table %c, code %c", st.table, st.sym); line(TFT_WHITE, t);
    if (st.comment[0]) { std::vector<std::string> w; wrapInto(w, std::string("Comment: ") + st.comment, 46); for (size_t i = 0; i < w.size() && i < 2; i++) line(TFT_WHITE, w[i].c_str()); }
    std::vector<std::string> raw; wrapInto(raw, st.raw, 44);
    for (size_t i = 0; i < raw.size(); i++) line(NC_SOFT, raw[i].c_str());
  }
  ncText(D, smooth10(), 6, H - 12, NC_SOFT, NC_PAGE, "roll: select  press: message  hold: map  S L: view");
}
#else
// The relay symbol: a dot with a wave either side (the look of the antenna icon), 15 x 14 px. Marks a station heard through a digipeater.
static void drawRelayIcon(lgfx::LovyanGFX &D, int x, int y, uint16_t c) {
  const int cx = x + 7, cy = y + 6;
  D.fillCircle(cx, cy, 2, c);
  for (int r : {4, 7}) { D.fillArc(cx, cy, r - 1, r, 310, 360, c); D.fillArc(cx, cy, r - 1, r, 0, 50, c); D.fillArc(cx, cy, r - 1, r, 130, 230, c); }
}
static void drawFullList(lgfx::LovyanGFX &D, int W, int H) {
  D.fillScreen(TFT_BLACK);
  // Wide screens: the list on the left, the selected station on the right. Smoothed letters (smoothfonts.h) placed by the top of their cell:
  // SMALL TEXT (the detail lines, the packet, the footer) uses the old pixel font: Walter compared it with smooth 10, 11 and 12 on the real screen and found it more readable at that size.
  // size 10 = 10 px high, 11 = 12, 12 = 13, 13 = 14, 15 bold = 16, 20 bold = 21. A row is 30 px: the name (16 from row+1) and the line under it (12 from row+17). A relayed station has the relay symbol after its name and its distance in yellow; no symbol = heard directly.
  const int rowH = 30, top = 14, LW = 196, rows = (H - top - 12) / rowH;
  D.fillRect(0, 0, W, 13, C_BAR);
  { char rl[8], hd[48]; loraLabel(rl, sizeof rl); snprintf(hd, sizeof hd, "FULL LIST  %s  %d heard  %s", rl, nOrd, (sortByDistance && gps.fix.valid) ? "nearest" : "newest"); ncText(D, smooth11(), 4, 0, TFT_CYAN, C_BAR, hd); }   // at most about 205 px: ends before the clock (214)
  bool follow = lastKnobAt == 0 || millis() - lastKnobAt > FOLLOW_PAUSE_MS;
  const char *ft = follow ? "Auto-showing each new packet" : "Paused: you turned the knob";   // the list jumps to each newly heard station until the knob is used, then waits 20 s
  ncRight(D, smooth11(), W - 4 - (S.batIcon ? 36 : 0), 0, follow ? TFT_GREEN : TFT_YELLOW, C_BAR, ft);
  D.setFont(smooth11()); drawClockBat(D, 214, 0, C_BAR, false); D.setFont(&lgfx::fonts::Font0); drawBatIcon(D, W);        // time only here: the date would run into the status text
  D.drawFastVLine(LW, top, H - top - 12, TFT_DARKGREY);
  int sel = selIndex(), first = constrain(sel - rows / 2, 0, std::max(0, nOrd - rows));
  if (nOrd == 0) ncText(D, smooth13(), 10, 56, C_GRAY, TFT_BLACK, "No stations heard yet.");
  for (int r = 0; r < rows && first + r < nOrd; r++) {
    const Station &st = stations[order[first + r]]; bool isSel = first + r == sel; int y = top + r * rowH;
    unsigned long age = (millis() - st.heard) / 1000;
    bool fresh = !strcmp(st.call, lastHeardCall) && millis() - lastHeardAt < FRESH_MS;                // heard a moment ago: lit up in green
    uint16_t bg = fresh ? 0x0460 : (isSel ? C_SEL : TFT_BLACK), fg = fresh ? TFT_WHITE : (isSel ? TFT_YELLOW : (age > 3600 ? C_GRAY : TFT_WHITE));
    D.fillRect(0, y, LW, rowH, bg);
    if (!drawSymbol(D, 14, y + 15, st.table, st.sym)) D.fillCircle(14, y + 15, 4, TFT_YELLOW);
    const int cw = ncText(D, smooth15b(), 30, y + 1, fg, bg, st.call);
    if (st.via[0]) drawRelayIcon(D, 30 + cw + 6, y + 3, TFT_YELLOW);
    char as[8]; geoFmtAge(as, sizeof as, age); if (fresh) strcpy(as, "NEW"); ncRight(D, smooth13(), LW - 6, y + 3, fresh ? TFT_GREEN : C_GRAY, bg, as);
    if (isSel) D.drawRect(0, y, LW, rowH, TFT_YELLOW);                                                // the selected row keeps a yellow frame even when lit green
    char info[40] = "";                                                                                  // the distance and direction; empty with no GPS fix or no position
    if (gps.fix.valid && !st.noPos) { char ds[10]; geoFmtDist(ds, sizeof ds, sdist[order[first + r]], true); double b = geoBearing(gps.fix.lat, gps.fix.lon, st.lat, st.lon); snprintf(info, sizeof info, "%s %s", ds, geoCompass(b)); }
    if (info[0]) { D.setFont(&lgfx::fonts::Font0); D.setTextSize(1); D.setTextColor(st.via[0] ? TFT_YELLOW : TFT_GREEN, bg); D.setCursor(30, y + 19); D.print(info); }   // small text: the old pixel font
  }
  // detail of the selected station
  const int X = LW + 8; int y = 18; const int DW = W - X - 4;       // DW: the width the detail lines may use
  if (nOrd) {
    const Station &st = stations[order[sel]];
    if (!drawSymbol(D, X + 12, y + 9, st.table, st.sym)) D.fillCircle(X + 12, y + 9, 4, TFT_YELLOW);
    int cw = ncText(D, smooth20b(), X + 30, y - 1, TFT_YELLOW, TFT_BLACK, st.call);
    if (!strcmp(st.call, lastHeardCall) && millis() - lastHeardAt < FRESH_MS) { D.setFont(&lgfx::fonts::Font0); D.setTextSize(1); D.setTextColor(TFT_GREEN, TFT_BLACK); D.setCursor(X + 30 + cw + 8, y + 9); D.print("JUST HEARD"); }
    y += 30;
    auto L = [&](uint16_t col, const char *t) { D.setFont(&lgfx::fonts::Font0); D.setTextSize(1); D.setTextColor(col, TFT_BLACK); D.setCursor(X, y + 2); D.print(t); y += 13; };   // 13 px a line: 8 px letters with room between
    char a1[8], a2[8], b[96]; geoFmtAge(a1, sizeof a1, (millis() - st.heard) / 1000); geoFmtAge(a2, sizeof a2, (millis() - st.first) / 1000);
    if (st.heardUtc) { char h[24], f[24]; clockStamp(h, sizeof h, st.heardUtc, utcNow(), S.utcOffset, S.usDst); clockStamp(f, sizeof f, st.firstUtc, utcNow(), S.utcOffset, S.usDst); snprintf(b, sizeof b, "Heard %s (%s ago)  #%u  first %s", h, a1, (unsigned)st.count, f); }
    else snprintf(b, sizeof b, "Heard %s ago   packet %u   first %s ago", a1, (unsigned)st.count, a2);
    L(TFT_WHITE, b);
    if (st.via[0]) { snprintf(b, sizeof b, "Digipeated by %s", st.via); L(TFT_YELLOW, b); } else L(TFT_GREEN, "Heard directly from the sender");
    snprintf(b, sizeof b, "Path: %s", st.path[0] ? st.path : "(none)"); L(TFT_WHITE, b);
    snprintf(b, sizeof b, "RSSI %.0f dBm    SNR %+.1f dB", st.rssi, st.snr); L(TFT_WHITE, b);
    if (st.noPos) L(TFT_WHITE, "Position not known yet"); else { snprintf(b, sizeof b, "Position %.4f %.4f", st.lat, st.lon); L(TFT_WHITE, b); }
    if (gps.fix.valid && !st.noPos) { double bg = geoBearing(gps.fix.lat, gps.fix.lon, st.lat, st.lon); char ds[10]; geoFmtDist(ds, sizeof ds, sdist[order[sel]], true); snprintf(b, sizeof b, "%s from you, %.0f deg %s", ds, bg, geoCompass(bg)); L(TFT_WHITE, b); }
    snprintf(b, sizeof b, "Symbol  table %c  code %c", st.table, st.sym); L(TFT_WHITE, b);
    D.setFont(&lgfx::fonts::Font0); D.setTextSize(1);
    if (st.comment[0]) { std::vector<std::string> w; wrapInto(w, std::string("Comment: ") + st.comment, 46); for (size_t i = 0; i < w.size() && i < 2; i++) L(TFT_WHITE, w[i].c_str()); }
    y += 3; D.setTextColor(C_GRAY, TFT_BLACK); D.setCursor(X, y); D.print("Packet:"); y += 11; D.setTextColor(0xC618, TFT_BLACK);
    std::vector<std::string> raw; wrapInto(raw, st.raw, 46);
    for (size_t i = 0; i < raw.size() && y + 10 <= H - 12; i++) { D.setCursor(X, y); D.print(raw[i].c_str()); y += 10; }
  }
  D.fillRect(0, H - 12, W, 12, C_BAR);
  D.setFont(&lgfx::fonts::Font0); D.setTextSize(1); D.setTextColor(C_GRAY, C_BAR); D.setCursor(4, H - 10); D.print("turn: select  press: message  hold: show on map  S: sort  L: next view");
}
#endif

// ---- Main menu (Backspace on the map): knob turn = move, press = choose, long press or Backspace = close ----
enum MenuAct { MA_NONE, MA_MESSAGES, MA_SETUP, MA_BEACON, MA_AUTO, MA_POWEROFF_ASK, MA_POWEROFF_YES, MA_NO, MA_CLOSE, MA_HELP, MA_FOLLOW_ME, MA_FOLLOW_STATION, MA_KEEP_ASK, MA_KEEP_YES, MA_KEEP_OFF, MA_HEADING, MA_MAPOPTS, MA_TERRAIN, MA_TRAILEDGE, MA_GPS, MA_VOLUME, MA_BRIGHT, MA_MSGSOUND, MA_RADIO, MA_LORA_PRESET, MA_LORA_SF, MA_LORA_BW, MA_LORA_FREQ, MA_STATION, MA_ST_FIELD, MA_ST_BACK, MA_GROUP_BEACON, MA_GROUP_MAP, MA_GROUP_SCREEN, MA_GROUP_GPS, MA_GROUP_VOICE, MA_GROUP_CONTENT, MA_OPT, MA_OPT_BACK, MA_LOCK, MA_MONITOR, MA_GROUP_DIGI, MA_DIGI_MODE, MA_GROUP_BLE, MA_BLE_MODE };
struct MainMenu { bool on = false; int sel = 0, n = 0; char label[11][40]; MenuAct act[11]; char title[34] = "Menu"; char info1[56] = "", info2[56] = "", info3[56] = ""; };
static MainMenu mainMenu;
static int stEdit = -1; static TextEdit stText; static char stError[56] = "";   // "My station": the field being typed (stationedit.h), -1 none
static bool freqAdj = false; static double freqTry = 433.775; static int freqStepIdx = 1;      // the radio menu's frequency window (see openRadioMenu)
static RstHist rstHist;                                          // restart history, kept in flash (rsthist.h)
static void drawRestarts(lgfx::LovyanGFX &D) {
  D.setTextColor(TFT_WHITE); D.setCursor(8, 28); D.printf("Starts: %u    crashes: %u    (newest first)", (unsigned)rstHist.starts, (unsigned)rstHist.crashes);
  for (int i = 0; i < rstHist.count; i++) {
    const RstRec &e = rstGet(rstHist, i); char when[20] = "time not set";
    if (e.utc) { LocalTime t = clockLocal(e.utc, S.utcOffset, S.usDst); snprintf(when, sizeof when, "%02d/%02d %02d:%02d", t.month, t.day, t.hour, t.min); }
    D.setTextColor(rstIsCrash(e.reason) ? TFT_RED : (e.reason == 9 ? TFT_YELLOW : TFT_WHITE));
#if SCREEN_NARROW
    const int ry = 42 + i * 22; if (ry + 18 > SCREEN_H) break;                       // two lines each: as many as fit
    D.setCursor(8, ry); D.printf("%-12s  %s", when, rstName(e.reason));
    D.setTextColor(0xC618); D.setCursor(92, ry + 10);
#else
    D.setCursor(8, 44 + i * 15); D.printf("%-12s  %s", when, rstName(e.reason));
    D.setTextColor(0xC618); D.setCursor(290, 44 + i * 15);
#endif
    if (i < rstHist.count - 1 || rstHist.starts > 1) D.printf("ran %s%uh %02um", rstIsCrash(e.reason) ? "" : "at least ", e.ranMin / 60, e.ranMin % 60);
    if (rstIsCrash(e.reason)) D.printf("  stage %u", e.stage);
  }
}
static bool gpsEverFix = false;                                      // any GPS fix since start-up
#include "gpsscreen.h"
static bool helpOn = false; static int helpPage = 0;       // Help screen: page 0 = keys, page 1 = QR code for the SD card guide
static const char *HELP_URL = "https://github.com/radiohound/lora-aprs-pager";
// The start-up picture (the top half of the screen), with the version under it (T-Deck: centred under the picture; pager: at the right, between the tag line and the web address).
static void drawSplash(lgfx::LovyanGFX &D) {
  D.drawPng(splashStart, (uint32_t)(splashEnd - splashStart), 0, 0);
  D.setTextSize(1); D.setFont(smooth11()); D.setTextColor(D.color565(120, 140, 165), D.color565(6, 14, 28));
#if SCREEN_NARROW
  D.setCursor((SCREEN_W - (int)D.textWidth(FW_VERSION)) / 2, 105);
#else
  D.setCursor(264, 77);
#endif
  D.print(FW_VERSION);
  D.setFont(&lgfx::fonts::Font0);
}
// ---- Map credits: the credits.txt files that come with the maps (/LoRa_Tracker/Vector/ and the raster region's folder). Shown at start-up
// for at least 5 s, until there is a GPS fix (60 s at most) or any key or the knob closes it; again in Help.
static std::vector<std::string> creditLines, creditHelp;                // wrapped for the small window, and for the Help page
static bool creditsOn = false; static uint32_t creditsAt = 0;
static const size_t CREDIT_COLS = SCREEN_NARROW ? 46 : 60, CREDIT_ROWS = 60;                 // the window is narrow and scrolls
static const int CREDIT_SHOWN = 8, CREDIT_LINE = 10;                   // lines in view, pixels a line
static int creditScrollShown = -1;            // fits the window drawn over the map
static bool creditsOnSplash = false;          // T-Deck, at start-up: the window sits under the start-up picture instead of over the map
static int creditShown() { return creditsOnSplash ? 6 : CREDIT_SHOWN; }
static std::string readText(const String &path) {
  std::string t; File f = SD.open(path);
  if (f && !f.isDirectory()) { char b[128]; int n; while (t.size() < 2000 && (n = f.read((uint8_t *)b, sizeof b)) > 0) t.append(b, n); }
  if (f) f.close();
  return t;
}
static void creditsLoad() {
  creditLines.clear();
  if (noMaps && !haveVector) { creditHelp.assign(1, "No maps are loaded."); return; }
  std::string all = readText("/LoRa_Tracker/Vector/credits.txt"), raster = noMaps ? std::string() : readText(root + "/credits.txt");
  if (!raster.empty()) { if (!all.empty()) all += "\n"; all += raster; }
  if (all.empty()) all = "No map credits were provided with the maps on this card.\n(A credits.txt file in the map folder is shown here.)";
  if (!creditsWrap(all, CREDIT_COLS, CREDIT_ROWS, creditLines)) creditLines.back() = "(more in the credits.txt files on the card)";
  creditHelp.clear(); if (!creditsWrap(all, (SCREEN_W - 16) / 6, (SCREEN_H - 28) / 11, creditHelp)) creditHelp.back() = "(more in the credits.txt files on the card)";
}
static int creditTextPx() { return (int)creditLines.size() * CREDIT_LINE; }
static int creditViewPx() { int n = (int)creditLines.size(); return (n < creditShown() ? n : creditShown()) * CREDIT_LINE; }
static void drawCreditLines(lgfx::LovyanGFX &D, int top) {
  D.setTextColor(TFT_WHITE); for (size_t i = 0; i < creditHelp.size(); i++) { D.setCursor(8, top + (int)i * 11); D.print(creditHelp[i].c_str()); }
}
// A small window over the map, in the style of the menu; the text scrolls by itself (credits.h).
static void drawCredits(lgfx::LovyanGFX &D) {
  const int w = (int)CREDIT_COLS * 6 + 12, top = 20, foot = 28, view = creditViewPx();
  int h = top + 6 + view + foot, x = (SCREEN_W - w) / 2, y = creditsOnSplash ? SCREEN_H - 3 - h : (SCREEN_H - h) / 2;
  D.fillRect(x - 2, y - 2, w + 4, h + 4, TFT_WHITE); D.fillRect(x, y, w, h, TFT_BLACK);
  D.fillRect(x, y, w, top - 3, 0x0014); D.fillRect(x, y + top - 3, w, 2, TFT_CYAN);
  D.setTextSize(1);
#ifdef BOARD_TDECK
  D.setFont(smooth11());
#endif
  D.setTextColor(TFT_CYAN); D.setCursor(x + 8, y + 5); D.print("Map credits");
  int off = creditsScroll(millis() - creditsAt, creditTextPx(), view); creditScrollShown = off;
  D.setClipRect(x, y + top + 2, w, view);
  D.setTextColor(TFT_WHITE); for (size_t i = 0; i < creditLines.size(); i++) { int ly = y + top + 3 + (int)i * CREDIT_LINE - off; if (ly > y + top - CREDIT_LINE && ly < y + top + 2 + view) { D.setCursor(x + 6, ly); D.print(creditLines[i].c_str()); } }
  D.clearClipRect();
  int fy = y + h - foot + 3; D.drawFastHLine(x + 4, fy - 2, w - 8, 0x4208);
  D.setTextColor(TFT_YELLOW); D.setCursor(x + 8, fy + 3);
  if (gps.fix.valid) D.print("GPS: position found"); else { uint32_t t = millis() / 1000; D.printf("GPS: searching %lu:%02lu", (unsigned long)(t / 60), (unsigned long)(t % 60)); }
  D.setTextColor(0xC618); const char *how = SCREEN_NARROW ? "any key: close" : "any key or knob: close";
  D.setCursor(x + w - 8 - (int)D.textWidth(how), fy + 3); D.print(how);
  D.setCursor(x + 8, fy + 14); D.print("Licences: github.com/radiohound/lora-aprs-pager");
#ifdef BOARD_TDECK
  D.setFont(&lgfx::fonts::Font0);
#endif
}
// The last beat of the start-up: the logo and credits fade out, my icon and call sign show for 1.25 s, then that fades out to the map. (Both boards.)
// The fades are the backlight going down and up; the picture is changed while it is dark.
static void fadeTo(int level, int ms) {
  const int from = tft.getBrightness(), steps = 12;
  for (int i = 1; i <= steps; i++) { tft.setBrightness(from + (level - from) * i / steps); delay(ms / steps); }
}
static void drawMyStartScreen() {
  const uint16_t bg = tft.color565(6, 14, 28);
  const int dy = (SCREEN_H - 240) / 2;                                      // the layout is for 240 px: the pager's screen is 222
  tft.fillScreen(bg);
  lgfx::LGFX_Sprite icon(&tft);                                             // my symbol at twice its size (more looks fuzzy)
  icon.setColorDepth(16);
  if (icon.createSprite(ICON, ICON)) {
    icon.fillScreen(bg);
    if (drawSymbol(icon, ICON / 2, ICON / 2, S.table, S.sym)) { icon.setPivot(0, 0); icon.pushRotateZoom(&tft, SCREEN_W / 2 - ICON, 76 + dy, 0.0f, 2.0f, 2.0f); }
    icon.deleteSprite();
  }
  tft.setTextSize(1); tft.setFont(&lgfx::fonts::DejaVu24); tft.setTextColor(TFT_WHITE, bg);
  tft.setCursor((SCREEN_W - (int)tft.textWidth(S.call)) / 2, 138 + dy); tft.print(S.call);
  tft.setFont(&lgfx::fonts::Font0);
}
static void myStartScreen() {
  const int level = S.brightness;
  fadeTo(0, 300); drawMyStartScreen(); fadeTo(level, 300); delay(1250); fadeTo(0, 300);
  tft.fillScreen(TFT_BLACK); tft.setBrightness(level);                       // the map is drawn next (dirty), over the black
}
static void creditsClose() {
  if (!creditsOn) return;
  const bool fromSplash = creditsOnSplash;
  creditsOn = creditsOnSplash = false; dirty = true;
  if (fromSplash && S.call[0]) myStartScreen();
}
static bool tcalOn();                                       // the touch screen set-up is on the screen: nothing else may draw over it
static void creditsTick(bool visible) {
  if (!creditsOn || tcalOn()) return;
  uint32_t open = millis() - creditsAt;
  if (creditsMayClose(open, creditTextPx(), creditViewPx(), creditsOnSplash || gps.fix.valid, creditsOnSplash ? 3750 : CREDITS_MIN_MS)) { creditsClose(); return; }     // the start-up screen does not wait for GPS: 3.75 s (my call sign follows), longer only to finish scrolling
  static uint32_t at = 0;                          // only the window is drawn again, over the map already in the buffer: smooth, and cheap
  bool moved = creditsScroll(open, creditTextPx(), creditViewPx()) != creditScrollShown;
  if (fbOk && visible && !mainMenu.on && !helpOn && (moved || millis() - at >= 1000) && millis() - at >= 80) { at = millis(); drawCredits(fb); fb.pushSprite(0, 0); }
}
static void drawHelp(lgfx::LovyanGFX &D) {
#if SCREEN_NARROW
  D.fillRect(0, 0, SCREEN_W, SCREEN_H, NC_PAGE); D.fillRect(0, 0, SCREEN_W, 22, NC_HEAD);
  ncText(D, smooth15b(), 8, 3, TFT_WHITE, NC_HEAD, helpPage == 0 ? "Help: keys" : helpPage == 1 ? "Help: map SD card" : helpPage == 2 ? "Help: restarts" : "Help: map credits");
  ncRight(D, smooth10(), SCREEN_W - 6, 6, NC_SOFT, NC_HEAD, "roll: page   press: close");
  if (helpPage == 0) {
    static const char *const K[12][2] = {{"M", "messages"}, {"Enter", "phone setup"}, {"L", "next view"}, {"Bksp", "menu"}, {"S", "list order"}, {"G", "satellites"},
                                         {"C", "centre on me"}, {"H", "heading / north up"}, {"I", "zoom in"}, {"O", "zoom out"}, {"B", "beacon now"}, {"T", "auto-beacon on/off"}};
    for (int i = 0; i < 12; i++) {
      const int x = i % 2 ? 152 : 8, y = 26 + (i / 2) * 18, w = std::max(18, ncWidth(D, smooth10(), K[i][0]) + 10);
      D.fillRoundRect(x, y, w, 15, 4, NC_KEY); ncMiddle(D, smooth10(), x + w / 2, y + 2, TFT_WHITE, NC_KEY, K[i][0]);
      ncText(D, smooth11(), x + w + 5, y + 1, TFT_WHITE, NC_PAGE, K[i][1]);
    }
    D.fillRoundRect(5, 135, SCREEN_W - 10, 52, 8, NC_CARD);
    ncText(D, smooth12b(), 13, 137, NC_NOTE, NC_CARD, "Trackball");
    ncText(D, smooth10(), 13, 151, TFT_WHITE, NC_CARD, "Roll: move the map, or a list or menu");
    ncText(D, smooth10(), 13, 163, TFT_WHITE, NC_CARD, "Press: select; ball moves map or list");
    ncText(D, smooth10(), 13, 175, TFT_WHITE, NC_CARD, "Hold: centre the map on me");
    ncText(D, smooth10(), 8, 191, NC_SOFT, NC_PAGE, "L steps: list+map, map, map only, full list");
    ncText(D, smooth10(), 8, 203, NC_SOFT, NC_PAGE, "Menu: follow a station, keep screen on, settings, lock");
    ncText(D, smooth10(), 8, 215, NC_SOFT, NC_PAGE, "Locked: any key unlocks");
    ncText(D, smooth10(), 8, 227, NC_DIM, NC_PAGE, "Map tiles are only read from the SD card.");
    D.setTextSize(1); return;
  }
  D.setTextSize(1); D.setTextColor(TFT_WHITE);
#else
  D.fillRect(0, 0, SCREEN_W, SCREEN_H, 0x0014); D.drawFastHLine(0, 20, SCREEN_W, TFT_CYAN);
  D.setTextSize(1); D.setTextColor(TFT_CYAN); D.setCursor(6, 6); D.print(helpPage == 0 ? "HELP  1: keys" : helpPage == 1 ? (SCREEN_NARROW ? "HELP  2: map SD card" : "HELP  2: building the map SD card") : helpPage == 2 ? "HELP  3: restart history" : "HELP  4: map credits");
  D.setTextColor(0xC618); D.setCursor(SCREEN_W - 144, 6); D.print(SCREEN_NARROW ? "roll=page press=close" : "turn=page press=close");
  D.setTextColor(TFT_WHITE);
#endif
  if (helpPage == 3) drawCreditLines(D, 28);
  else if (helpPage == 2) drawRestarts(D);
  else if (helpPage == 0) {
#ifdef BOARD_TDECK
    static const char *L[] = {
      "Backspace   menu: follow, keep on, settings",
      "M  messages           Enter  phone setup",
      "L  next view: list+map, map, map only, full list",
      "S  list order         G  GPS satellites",
      "C  centre on me       H  heading up / north up",
      "I  zoom in            O  zoom out",
      "Trackball roll   move the map, or a list or menu",
      "Trackball press  select; ball moves map or list",
      "Trackball hold   centre the map on me",
      "B  beacon now         T  auto-beacon on/off",
      "Map tiles are only read from the SD card."};
#else
    static const char *L[] = {
      "Backspace   menu: follow, keep screen on, setup, power off",
      "M           messages          Enter   phone setup",
      "L           next view: list + map, map, map only, full list",
      "S           list order: nearest/newest   G   GPS satellites",
      "C           centre the map on me    H   heading up / north up",
      "B           beacon now        T   auto-beacon on/off",
      "Knob turn   pan left-right, pan up-down, zoom, or move the list",
      "Knob press  next knob mode (an icon shows which)",
      "Knob hold   centre the map on me",
      "Screen off: the first key press only wakes it.",
      "Map tiles are only read from the SD card, never written."};
#endif
    for (int i = 0; i < 11; i++) { D.setCursor(8, 30 + i * 16); D.print(L[i]); }
  } else {
#if SCREEN_NARROW
    D.fillRect(8, 30, 120, 120, TFT_WHITE);
    D.qrcode(HELP_URL, 10, 32, 116, 3);
    D.setTextColor(TFT_WHITE);
    D.setCursor(138, 36);  D.print("Scan for the project page.");
    D.setCursor(138, 58);  D.print("README > SD card tells");
    D.setCursor(138, 70);  D.print("how to make the maps.");
    D.setCursor(138, 92);  D.print("/LoRa_Tracker/Maps/");
    D.setCursor(138, 104); D.print("  <REGION>/<z>/<x>/<y>");
    D.setCursor(138, 116); D.print("  .png or .jpg, 256 px");
    D.setCursor(138, 138); D.print("FAT32 card.");
    D.setTextColor(0xC618); D.setCursor(8, 170); D.print("github.com/radiohound/lora-aprs-pager");
#else
    D.fillRect(10, 30, 186, 186, TFT_WHITE);                // 29 modules x 6 px plus a quiet border
    D.qrcode(HELP_URL, 16, 36, 174, 3);
    D.setTextColor(TFT_WHITE);
    D.setCursor(230, 40);  D.print("Scan to open the project page.");
    D.setCursor(230, 62);  D.print("README > SD card tells how to");
    D.setCursor(230, 74);  D.print("make the map tiles:");
    D.setCursor(230, 96);  D.print("/LoRa_Tracker/Maps/<REGION>/");
    D.setCursor(230, 108); D.print("      <z>/<x>/<y>.png or .jpg");
    D.setCursor(230, 130); D.print("256 px tiles, FAT32 card.");
    D.setCursor(230, 142); D.print("T-Deck LoRa APRS tile packs");
    D.setCursor(230, 154); D.print("work as they are.");
    D.setTextColor(0xC618); D.setCursor(230, 184); D.print("github.com/radiohound/");
    D.setCursor(230, 196); D.print("lora-aprs-pager");
#endif
  }
}
static void mmAdd(const char *t, MenuAct a) { if (mainMenu.n < 11) { strncpy(mainMenu.label[mainMenu.n], t, 39); mainMenu.label[mainMenu.n][39] = 0; mainMenu.act[mainMenu.n++] = a; } }
#if SCREEN_NARROW
// The narrow screen's menus: a rounded panel over the darkened screen, smoothed letters, every choice visible at once.
static void dimScreen(lgfx::LovyanGFX &D) {
  static lgfx::rgb888_t line[SCREEN_W];
  for (int y = 0; y < SCREEN_H; y++) {
    D.readRect(0, y, SCREEN_W, 1, line);
    for (auto &p : line) { p.r = p.r * 45 / 100; p.g = p.g * 45 / 100; p.b = p.b * 45 / 100; }
    D.pushImage(0, y, SCREEN_W, 1, line);
  }
}
// Where the menu's box is, and its rows: worked out here for both the drawing and a touch on a row.
struct MmBox { int x, y, w, h, head, rowH, ni; char pct[8]; };
static MmBox mmBox(lgfx::LovyanGFX &D) {
  const char *info[3] = {mainMenu.info1, mainMenu.info2, mainMenu.info3};
  MmBox b; b.ni = mainMenu.info3[0] ? 3 : mainMenu.info2[0] ? 2 : mainMenu.info1[0] ? 1 : 0; b.pct[0] = 0;
  if (!strcmp(mainMenu.title, "Menu") && batPct >= 0) snprintf(b.pct, sizeof b.pct, "%d %%", batPct);
  D.setTextSize(1);
  int wide = 268;                                              // wider only when a line needs it
  D.setFont(smooth15b()); wide = std::max(wide, (int)D.textWidth(mainMenu.title) + (b.pct[0] ? 70 : 24));
  D.setFont(smooth11()); for (int i = 0; i < b.ni; i++) wide = std::max(wide, (int)D.textWidth(info[i]) + 24);
  D.setFont(smooth13()); for (int i = 0; i < mainMenu.n; i++) wide = std::max(wide, (int)D.textWidth(mainMenu.label[i]) + 28);
  b.head = 22 + 13 * b.ni + (b.ni ? 3 : 0); b.rowH = mainMenu.n ? std::min(17, (SCREEN_H - 14 - b.head) / mainMenu.n) : 0;
  b.w = std::min(wide, SCREEN_W - 8); b.h = b.head + (mainMenu.n ? mainMenu.n * b.rowH + 8 : 2); b.x = (SCREEN_W - b.w) / 2; b.y = (SCREEN_H - b.h) / 2;
  return b;
}
// The row of the menu under a touch at p (screen pixels), or -1. A row is about 17 px high: the line is chosen by where the touch falls between
// the rows' middles, so a touch a little above or below it still takes the nearest row, but not one outside the box.
static int mmRowAt(lgfx::LovyanGFX &D, float px, float py) {
  const MmBox b = mmBox(D);
  if (!mainMenu.n || px < b.x + 5 || px >= b.x + b.w - 5) return -1;
  const float top = b.y + b.head + 4;
  if (py < top - 4 || py >= top + mainMenu.n * b.rowH + 4) return -1;
  int r = (int)((py - top) / b.rowH); return r < 0 ? 0 : r >= mainMenu.n ? mainMenu.n - 1 : r;
}
static void drawMainMenu(lgfx::LovyanGFX &D) {
  const uint16_t panel = D.color565(24, 26, 32), band = D.color565(22, 52, 110), pick = D.color565(30, 100, 215), edge = D.color565(90, 100, 120), soft = D.color565(180, 190, 205);
  const char *info[3] = {mainMenu.info1, mainMenu.info2, mainMenu.info3};
  const MmBox bx = mmBox(D); const int ni = bx.ni, head = bx.head, rowH = bx.rowH, w = bx.w, h = bx.h, x = bx.x, y = bx.y; const char *pct = bx.pct;
  dimScreen(D);
  D.fillRoundRect(x - 1, y - 1, w + 2, h + 2, 11, edge); D.fillRoundRect(x, y, w, h, 10, panel);
  D.fillRoundRect(x, y, w, head, 10, band); if (mainMenu.n) D.fillRect(x, y + head - 10, w, 10, band);     // square where it meets the choices
  D.setFont(smooth15b()); D.setTextColor(TFT_WHITE, band); D.setCursor(x + 12, y + 4); D.print(mainMenu.title);
  D.setFont(smooth12()); if (pct[0]) { D.setCursor(x + w - 12 - D.textWidth(pct), y + 5); D.print(pct); }
  D.setFont(smooth11()); D.setTextColor(soft, band);
  for (int i = 0; i < ni; i++) { D.setCursor(x + 12, y + 22 + 13 * i); D.print(info[i]); }
  D.setFont(smooth13());
  for (int i = 0; i < mainMenu.n; i++) {
    const int yy = y + head + 4 + i * rowH; const bool sel = i == mainMenu.sel;
    if (sel) D.fillRoundRect(x + 5, yy, w - 10, rowH, 6, pick);
    D.setTextColor(TFT_WHITE, sel ? pick : panel); D.setCursor(x + 14, yy + (rowH - 13) / 2); D.print(mainMenu.label[i]);
  }
  D.setFont(&lgfx::fonts::Font0); D.setTextSize(1);
}
#else
static void drawMainMenu(lgfx::LovyanGFX &D) {
  bool info = mainMenu.info1[0] != 0; int top = info ? (mainMenu.info3[0] ? 58 : 48) : 22;
  int rowH = mainMenu.n > 10 ? 14 : mainMenu.n > 9 ? 16 : 17;   // eleven rows under the battery lines just fit the 222 px
  int h = top + 4 + mainMenu.n * rowH, w = info ? 340 : 260, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
  D.fillRect(x - 2, y - 2, w + 4, h + 4, TFT_WHITE); D.fillRect(x, y, w, h, TFT_BLACK);
  D.fillRect(x, y, w, top - 3, 0x0014);                          // the heading sits on a dark blue band, with a line under it before the choices
  D.fillRect(x, y + top - 3, w, 2, TFT_CYAN);
  D.setTextSize(1); D.setTextColor(TFT_CYAN); D.setCursor(x + 8, y + 6); D.print(mainMenu.title);
  if (info) { D.setTextColor(TFT_WHITE); D.setCursor(x + 8, y + 19); D.print(mainMenu.info1); D.setCursor(x + 8, y + 31); D.print(mainMenu.info2);
                if (mainMenu.info3[0]) { D.setTextColor(0xC618); D.setCursor(x + 8, y + 43); D.print(mainMenu.info3); } }
  for (int i = 0; i < mainMenu.n; i++) {
    int yy = y + top + i * rowH; bool sel = i == mainMenu.sel;
    D.fillRect(x + 2, yy, w - 4, rowH - 1, sel ? TFT_YELLOW : TFT_BLACK);
    D.setTextColor(sel ? TFT_BLACK : TFT_WHITE); D.setCursor(x + 10, yy + 4); D.print(mainMenu.label[i]);
  }
}
#endif

// The low battery warning: a box in the middle of whatever is on the screen. For "empty" it counts down to the switch-off.
static const uint32_t BAT_BOX_MS = 30000;
static void drawRefusalBox(lgfx::LovyanGFX &D);
static void drawVoiceBox(lgfx::LovyanGFX &D);
static void drawVcPick(lgfx::LovyanGFX &D);
static bool vcUiActive();
static void drawVoiceScreen(lgfx::LovyanGFX &D);
static bool vcInCall();
static bool vmCqReq = false; static int vcPick = 0;              // CQ asked for; the V box (0 closed, 1 CQ call, 2 call the selected station)
static bool vmMonOn = false, vmMonReq = false;                  // LoRa Voice monitor: listening to the voice channel for anybody's calls (receive only); a request from the menu
// A passing notice: large letters in a banner across the BOTTOM of the screen (the top of a heading-up map is the road ahead; small letters
// could not be read). On the GPS screen it is at the top, because the signal bars are at the bottom.
#if SCREEN_NARROW
// The narrow screen's pop-ups: a rounded card whose border colour says what kind it is, with smoothed letters.
static uint16_t cardPanel(lgfx::LovyanGFX &D) { return D.color565(24, 26, 32); }
static void popCard(lgfx::LovyanGFX &D, int x, int y, int w, int h, uint16_t edge) {
  D.fillRoundRect(x, y, w, h, 12, edge); D.fillRoundRect(x + 3, y + 3, w - 6, h - 6, 9, cardPanel(D));
}
static uint16_t cardBg = 0;                              // what the letters of the card being drawn are shaded toward
static void cardFont(lgfx::LovyanGFX &D, const lgfx::IFont *f, uint16_t colour) { D.setTextSize(1); D.setFont(f); D.setTextColor(colour, cardBg); }
static void cardCentred(lgfx::LovyanGFX &D, int y, const char *t) { D.setCursor((SCREEN_W - (int)D.textWidth(t)) / 2, y); D.print(t); }
// A pop-up with a title bar in the colour of its kind over a black body. Leaves the body's colour set for the text below.
static const int CARD_TITLE = 31;                         // from the card's top edge to the foot of the title bar
static void titledCard(lgfx::LovyanGFX &D, int x, int y, int w, int h, uint16_t edge, uint16_t bar, const char *title) {
  D.fillRoundRect(x, y, w, h, 12, edge); D.fillRoundRect(x + 3, y + 3, w - 6, h - 6, 9, TFT_BLACK);
  D.fillRoundRect(x + 3, y + 3, w - 6, CARD_TITLE - 3, 9, bar); D.fillRect(x + 3, y + CARD_TITLE - 10, w - 6, 10, bar);   // square at the foot
  D.setTextSize(1); D.setFont(smooth20b()); D.setTextColor(TFT_WHITE, bar); D.setCursor(x + (w - (int)D.textWidth(title)) / 2, y + 7); D.print(title);
  cardBg = TFT_BLACK;
}
static std::vector<std::string> cardWrap(lgfx::LovyanGFX &D, const std::string &t, int most) {     // in the large letters
  bigFont(D); std::vector<std::string> w = pixWrap(t, most, [&D](const std::string &s) { return richWidth(D, s); }); plainFont(D); return w;
}
#endif
static void drawBanner(lgfx::LovyanGFX &D) {
  bool bad = false; const char *t = ui.active() ? ui.banner(bad) : nullptr;
  if (!t && notice && millis() < noticeUntil) t = notice;
  if (!t) return;
#if SCREEN_NARROW
  {
    std::vector<std::string> lines = cardWrap(D, t, SCREEN_W - 30); if (lines.empty()) return;
    if (lines.size() > 3) lines.resize(3);
    const int h = 14 + 22 * (int)lines.size(), y = gpsScreen && !ui.active() ? 3 : SCREEN_H - h - 3;
    popCard(D, 3, y, SCREEN_W - 6, h, bad ? TFT_RED : TFT_GREEN); cardBg = cardPanel(D);
    cardFont(D, smooth18(), TFT_WHITE); for (size_t i = 0; i < lines.size(); i++) cardCentred(D, y + 8 + 22 * (int)i, lines[i].c_str());
    plainFont(D); return;
  }
#endif
  std::vector<std::string> lines; creditsWrap(t, (SCREEN_W - 24) / 12, SCREEN_NARROW ? 3 : 2, lines);
  if (lines.empty()) return;
  const int h = 8 + 20 * (int)lines.size();
  uint16_t edge = bad ? TFT_RED : TFT_GREEN;
  const int top = gpsScreen && !ui.active() ? 0 : SCREEN_H - h;
  D.fillRect(0, top ? top - 3 : 0, SCREEN_W, h + 3, edge); D.fillRect(0, top, SCREEN_W, h, TFT_BLACK);
  D.setTextSize(2); D.setTextColor(TFT_WHITE);
  for (size_t i = 0; i < lines.size(); i++) { D.setCursor(SCREEN_W / 2 - 6 * (int)lines[i].size(), top + 6 + 20 * (int)i); D.print(lines[i].c_str()); }
  D.setTextSize(1);
}
static void drawBatBox(lgfx::LovyanGFX &D) {
  drawBanner(D);
  if (!batBoxLevel) { drawRefusalBox(D); return; }        // a battery warning matters more
  uint32_t now = millis();
  if (!batOff.counting() && (int32_t)(now - batBoxUntil) >= 0) { batBoxLevel = 0; return; }
  const int w = SCREEN_W - 20, h = 92, x = (SCREEN_W - w) / 2, y = SCREEN_H - h - 3;
  uint16_t edge = batBoxLevel == 1 ? TFT_YELLOW : TFT_RED;
#if SCREEN_NARROW
  titledCard(D, x - 3, y - 3, w + 6, h + 6, edge, batBoxLevel == 1 ? D.color565(150, 104, 0) : D.color565(150, 26, 26),
             batBoxLevel == 1 ? "Battery low" : batBoxLevel == 2 ? "Battery very low" : "Battery empty");
  char how[40]; if (batOff.counting()) snprintf(how, sizeof how, "Switching off in %d s", batOff.secondsLeft(now)); else snprintf(how, sizeof how, batBoxLevel == 1 ? "Charge soon" : "Charge now");
  cardFont(D, smooth18(), TFT_WHITE); cardCentred(D, y + CARD_TITLE + 18, how); plainFont(D);
#else
  D.fillRect(x - 3, y - 3, w + 6, h + 6, edge); D.fillRect(x, y, w, h, TFT_BLACK);
  const char *title = batBoxLevel == 1 ? "BATTERY LOW" : batBoxLevel == 2 ? "BATTERY VERY LOW" : "BATTERY EMPTY";
  D.setTextSize(3); D.setTextColor(edge); D.setCursor(SCREEN_W / 2 - 9 * (int)strlen(title), y + 14); D.print(title);
  char line[40];
  if (batOff.counting()) snprintf(line, sizeof line, "Switching off in %d s", batOff.secondsLeft(now));
  else snprintf(line, sizeof line, batBoxLevel == 1 ? "Charge soon" : "Charge now");
  D.setTextSize(2); D.setTextColor(TFT_WHITE); D.setCursor(SCREEN_W / 2 - 6 * (int)strlen(line), y + 58); D.print(line);
  D.setTextSize(1);
#endif
}
static void drawMailBox(lgfx::LovyanGFX &D) {
  if (!mailOn) return;
  if (millis() - mailAt >= MAIL_BOX_MS) { mailOn = false; return; }
#if SCREEN_NARROW
  {
    const int w = SCREEN_W - 8, x = 4;
    std::vector<std::string> text = cardWrap(D, mailText, w - 26);
    if (text.size() > 4) { text.resize(4); std::string &l = text.back(); bigFont(D); while (!l.empty() && richWidth(D, l + "...") > w - 26) l.pop_back(); l += "..."; }
    const int step = 20, h = CARD_TITLE + 24 + step * std::max(1, (int)text.size()), y = SCREEN_H - h - 3;      // at the bottom, below my marker
    char who[32]; snprintf(who, sizeof who, "Message from %s", mailFrom);
    titledCard(D, x, y, w, h, TFT_GREEN, D.color565(16, 104, 40), who);
    for (size_t i = 0; i < text.size(); i++) drawRichBig(D, x + 13, y + CARD_TITLE + 3 + step * (int)i, text[i], TFT_WHITE, cardBg);
    cardFont(D, smooth11(), D.color565(180, 190, 205)); D.setCursor(x + 13, y + h - 17); D.print("M: open messages     any other key: close");
    plainFont(D); return;
  }
#endif
  std::vector<std::string> lines; bool all = creditsWrap(mailText, (SCREEN_W - 36) / 12, SCREEN_NARROW ? 4 : 3, lines);
  if (!all && !lines.empty()) { std::string &l = lines.back(); if (l.size() > (SCREEN_W - 72) / 12) l.resize((SCREEN_W - 72) / 12); l += "..."; }
  const int w = SCREEN_W - 20, h = 40 + 20 * (int)(lines.empty() ? 1 : lines.size()), x = (SCREEN_W - w) / 2, y = SCREEN_H - h - 1;   // at the bottom, below my marker
  D.fillRect(x - 3, y - 3, w + 6, h + 6, TFT_GREEN); D.fillRect(x, y, w, h, TFT_BLACK);
  char title[32]; snprintf(title, sizeof title, "MESSAGE from %s", mailFrom);
  D.setTextSize(2); D.setTextColor(TFT_GREEN); D.setCursor(SCREEN_W / 2 - 6 * (int)strlen(title), y + 4); D.print(title);
  D.setTextColor(TFT_WHITE);
  for (size_t i = 0; i < lines.size(); i++) { D.setCursor(x + 8, y + 24 + 20 * (int)i); D.print(lines[i].c_str()); }
  D.setTextSize(1); D.setTextColor(0xC618); D.setCursor(x + 8, y + h - 11); D.print(SCREEN_NARROW ? "M: open messages    other key: close" : "M: open messages        any other key: close");
}
// The Bluetooth pairing box, in the style of the message box: blue while it waits for the passkey, green when it worked, red when it did not.
static void drawPairBox(lgfx::LovyanGFX &D) {
  if (millis() - pairAt >= pairBoxMs()) { pairKind = 0; return; }
  const uint16_t col = pairKind == 2 ? (uint16_t)TFT_GREEN : pairKind == 3 ? D.color565(255, 60, 60) : D.color565(75, 141, 255);
  const char *title = pairKind == 1 ? "PAIR THE PHONE" : pairKind == 2 ? "PHONE PAIRED" : "PAIRING FAILED";
  const char *text = pairKind == 1 ? "Type this number on the phone" : pairKind == 2 ? "Bluetooth is on and the phone is connected" : "Wrong number or cancelled. Try again.";
  std::vector<std::string> lines; creditsWrap(text, (SCREEN_W - 36) / 12, 3, lines);
  const int nl = (int)std::max<size_t>(1, lines.size()), w = SCREEN_W - 20, x = 10;
  const int h = pairKind == 1 ? 62 + 20 * nl + 6 : 28 + 20 * nl + 18, y = SCREEN_H - h - 1;
  D.fillRect(x - 3, y - 3, w + 6, h + 6, col); D.fillRect(x, y, w, h, TFT_BLACK);
  D.setTextSize(2); D.setTextColor(col); D.setCursor(SCREEN_W / 2 - 6 * (int)strlen(title), y + 5); D.print(title);
  int ty = y + 28;
  if (pairKind == 1) { char n[12]; snprintf(n, sizeof n, "%06lu", (unsigned long)pairNum); D.setTextSize(4); D.setTextColor(TFT_WHITE); D.setCursor(SCREEN_W / 2 - 12 * 6, ty); D.print(n); ty += 36; }
  D.setTextSize(2); D.setTextColor(TFT_WHITE);
  for (size_t i = 0; i < lines.size(); i++) { D.setCursor(SCREEN_W / 2 - 6 * (int)lines[i].size(), ty + 20 * (int)i); D.print(lines[i].c_str()); }
  if (pairKind != 1) { const char *f = "closes by itself in 5 s, or press a key"; D.setTextSize(1); D.setTextColor(0xC618); D.setCursor(SCREEN_W / 2 - 3 * (int)strlen(f), y + h - 11); D.print(f); }
}
// Why something asked for cannot be done: a box over whatever is on the screen.
static void drawRefusalBox(lgfx::LovyanGFX &D) {
  if (vcUiActive()) { drawVoiceBox(D); return; }                   // a voice call box matters more than mail
  if (pairKind) { drawPairBox(D); return; }                        // the Bluetooth pairing box
  if (!refusalOn) { drawMailBox(D); return; }
  if (millis() - refusalAt >= REFUSAL_BOX_MS) { refusalOn = 0; return; }
  RefusalText t = refusalText(refusalOn);
#if SCREEN_NARROW
  std::vector<std::string> words = cardWrap(D, t.why, SCREEN_W - 34), todo = cardWrap(D, t.todo, SCREEN_W - 34);     // each sentence on lines of its own
  words.insert(words.end(), todo.begin(), todo.end());
  const int w = SCREEN_W - 8, h = CARD_TITLE + 14 + 22 * (int)words.size(), x = 4, y = SCREEN_H - h - 3;
  std::string title = t.title; for (size_t i = 1; i < title.size(); i++) title[i] = (char)tolower((unsigned char)title[i]);     // the pager's titles are all capitals
  titledCard(D, x, y, w, h, TFT_CYAN, D.color565(10, 96, 112), title.c_str());
  cardFont(D, smooth18(), TFT_WHITE); for (size_t i = 0; i < words.size(); i++) cardCentred(D, y + CARD_TITLE + 6 + 22 * (int)i, words[i].c_str());
  plainFont(D);
#else
  const int w = 460, h = 92, x = (480 - w) / 2, y = 222 - h - 3;
  D.fillRect(x - 3, y - 3, w + 6, h + 6, TFT_CYAN); D.fillRect(x, y, w, h, TFT_BLACK);
  D.setTextSize(3); D.setTextColor(TFT_CYAN); D.setCursor(240 - 9 * (int)strlen(t.title), y + 8); D.print(t.title);
  D.setTextSize(2); D.setTextColor(TFT_WHITE);
  D.setCursor(240 - 6 * (int)strlen(t.why), y + 44); D.print(t.why);
  D.setCursor(240 - 6 * (int)strlen(t.todo), y + 68); D.print(t.todo);
#endif
  D.setTextSize(1);
}
#ifdef BOARD_TDECK
// ---- Touch screen set-up (touchcal.h): nine crosses to touch. The flow and the arithmetic are in touchcal.h and touchmath.h; this is the screen.
static TouchCalWizard tcal;                   // tcal.st is OFF unless the set-up is on the screen
static TmCal touchCal = tmFactoryCal();       // the calibration in use: the one kept in flash, or the factory values
static bool touchCalSaved = false;            // a calibration has been made and kept
static bool touchLive = false;                // the controller is awake (only during the set-up for now)
static bool tcalOn() { return tcal.st != TouchCalWizard::OFF; }
static void touchCalLoad(); static void touchCalStart(bool first, bool fromMenu = false);      // below, where the state they use is
// A small ring where a touch was read, for 0.4 s: so that anyone can see where their finger lands, and learn to aim. Drawn on the display at once
// (a redraw of the screen would otherwise wait up to 0.3 s), and again after each redraw while it lasts.
static bool tapMarkOn = false; static uint32_t tapMarkAt = 0; static int tapMarkX = 0, tapMarkY = 0;
static void tapMarkDraw() { tft.drawCircle(tapMarkX, tapMarkY, 11, TFT_BLACK); tft.drawCircle(tapMarkX, tapMarkY, 10, TFT_WHITE); tft.drawCircle(tapMarkX, tapMarkY, 9, TFT_BLACK); tft.fillCircle(tapMarkX, tapMarkY, 2, TFT_RED); }
static void tapMarkSet(float x, float y) { tapMarkX = (int)lroundf(x); tapMarkY = (int)lroundf(y); tapMarkAt = millis(); tapMarkOn = true; tapMarkDraw(); }
struct TcRect { int x, y, w, h; bool has(TmPt p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; } };
static void tcalButtons(TcRect &a, TcRect &b) {      // a: Start or Done (the main one), b: Not now or Redo
  if (tcal.st == TouchCalWizard::RESULT) { a = {214, 176, 74, 28}; b = {130, 176, 74, 28}; }
  else if (tcal.first) { a = {90, 168, 140, 30}; b = {0, 0, 0, 0}; }
  else { a = {34, 168, 116, 30}; b = {166, 168, 120, 30}; }
}
static void drawTouchCal(lgfx::LovyanGFX &D) {
  const uint16_t bg = D.color565(8, 10, 16), panel = D.color565(24, 26, 32), band = D.color565(22, 52, 110), pick = D.color565(30, 100, 215), grey = D.color565(70, 70, 80),
                 soft = D.color565(205, 210, 220), dim = D.color565(130, 135, 145), green = D.color565(60, 180, 90), red = D.color565(150, 60, 40);
  D.setTextSize(1); D.fillScreen(bg);
  auto box = [&](int y, int h, const char *title, uint16_t head) {
    D.fillRoundRect(20, y, 280, h, 12, panel); D.fillRoundRect(20, y, 280, 28, 12, head); D.fillRect(20, y + 16, 280, 12, head);
    D.setFont(smooth15b()); D.setTextColor(TFT_WHITE, head); D.setCursor(32, y + 4); D.print(title);
  };
  auto button = [&](const TcRect &r, const char *t, uint16_t c) { D.fillRoundRect(r.x, r.y, r.w, r.h, 8, c); D.setFont(smooth13()); D.setTextColor(TFT_WHITE, c); D.setCursor(r.x + (r.w - (int)D.textWidth(t)) / 2, r.y + (r.h - 13) / 2); D.print(t); };
  auto line = [&](int x, int y, const char *t, uint16_t c, const lgfx::IFont *f) { D.setFont(f); D.setTextColor(c, panel); D.setCursor(x, y); D.print(t); };
  TcRect a, b; tcalButtons(a, b);
  switch (tcal.st) {
    case TouchCalWizard::INTRO:
      box(30, 180, "Touch screen setup", band);
      line(34, 66, "Set up the touch screen once.", soft, smooth13()); line(34, 83, "Touch the 9 crosses, one by one,", soft, smooth13());
      line(34, 100, "with a fingertip. About 30 seconds.", soft, smooth13());
      line(34, 134, tcal.first ? "This cannot be skipped." : "Also in Settings, Screen and sound.", soft, smooth13());
      button(a, "Start", pick); if (!tcal.first) button(b, "Not now", grey);
      break;
    case TouchCalWizard::POINTS: {
      D.setFont(smooth15b()); D.setTextColor(TFT_WHITE, bg); const char *t = tcal.again ? "Once more, please" : "Touch the cross"; D.setCursor(160 - (int)D.textWidth(t) / 2, 68); D.print(t);
      char n[16]; snprintf(n, sizeof n, "%d of 9", tcal.idx + 1); D.setFont(smooth13()); D.setTextColor(D.color565(180, 180, 180), bg); D.setCursor(160 - (int)D.textWidth(n) / 2, 90); D.print(n);
      for (int i = 0; i < TouchCalWizard::N; i++) {
        int x = (int)tcal.at[i].x, y = (int)tcal.at[i].y;
        if (i == tcal.idx) { const uint16_t c = TFT_YELLOW; D.drawFastHLine(x - 11, y, 23, c); D.drawFastVLine(x, y - 11, 23, c); D.drawCircle(x, y, 5, c); D.drawCircle(x, y, 6, c); }
        else if (i < tcal.idx || tcal.again) D.fillCircle(x, y, 5, green);
        else D.drawCircle(x, y, 3, D.color565(90, 90, 90));
      }
      break; }
    case TouchCalWizard::RESULT: {
      box(24, 192, "Touch screen setup: done", band);
      char t[48]; snprintf(t, sizeof t, "Accuracy: %s", tcal.good ? "good" : "fair"); line(34, 60, t, tcal.good ? D.color565(90, 220, 120) : D.color565(230, 170, 60), smooth15b());
      snprintf(t, sizeof t, "typical error %d px, worst %d px", (int)lroundf(tcal.typical), (int)lroundf(tcal.worst)); line(34, 82, t, soft, smooth13());
      for (int gx = 0; gx < 3; gx++) for (int gy = 0; gy < 3; gy++) { const float r = tcal.resid[gy * 3 + gx]; D.fillCircle(110 + gx * 50, 114 + gy * 14, 3, r <= 8 ? green : r <= 14 ? D.color565(230, 170, 60) : D.color565(220, 70, 60)); }
      line(34, 158, "Saved. Redo any time in Screen and sound.", dim, smooth11());
      button(a, "Done", pick); button(b, "Redo", grey);
      break; }
    case TouchCalWizard::NOTFOUND:
      box(60, 120, "Touch screen not found", red);
      line(34, 98, "The touch screen did not answer.", soft, smooth13()); line(34, 115, "The keys and trackball work as before.", soft, smooth13());
      line(34, 132, "Try again in Screen and sound.", soft, smooth13());
      break;
    default: break;
  }
  D.setFont(&lgfx::fonts::Font0); D.setTextSize(1);
}
#else
static bool tcalOn() { return false; }
#endif
// The colour of a dot that stands for a station: its icon's own colour, lightened if it is too dark to see against the black ring (black icons).
static uint16_t dotColour(lgfx::LovyanGFX &D, char table, char code) {
  uint8_t r, g, b; if (!symbolColour(table, code, r, g, b)) return D.color565(150, 155, 165);
  if ((r * 3 + g * 6 + b) / 10 < 70) { r = (uint8_t)((r + 255) / 2); g = (uint8_t)((g + 255) / 2); b = (uint8_t)((b + 255) / 2); }
  return D.color565(r, g, b);
}
static void render() {
  uint32_t t0 = millis(); misses = 0;
#ifdef BOARD_TDECK
  tzRowN = 0; tzMarkN = 0;                                    // the touch zones are filled again as the screen is drawn
#endif
  lgfx::LovyanGFX &D = fbOk ? (lgfx::LovyanGFX &)fb : (lgfx::LovyanGFX &)tft;   // draw off-screen, then send in one go
  if (tcalOn()) {
#ifdef BOARD_TDECK
    drawTouchCal(D); if (fbOk) fb.pushSprite(0, 0);
#endif
    return;
  }
  if (vcInCall() || vmMonOn) { drawVoiceScreen(D); if (fbOk) fb.pushSprite(0, 0); return; }                 // LoRa Voice: during a call this is the whole screen
  D.setFont(&lgfx::fonts::Font0); D.setTextSize(1); D.setTextDatum(lgfx::top_left);              // the drawing surface keeps its font between frames: the in-call screen's must not reach the map and the list
  if (stView != 3 && !gpsScreen && !noMaps && !sdUnpowered && zi >= NZ_RASTER && !vmCovers(clat, clon)) zi = NZ_RASTER - 1;    // no close-up map here: raster, zoom 14
  int z = ZOOMS[zi], W = tft.width(), H = tft.height(), nmax = 1 << z;
  // The vector map is drawn past zoom 14, and, from the public base map, at any zoom where the card has no raster tile in the middle.
  bool vec = zi >= NZ_RASTER ? (!noMaps || (haveVector && vmCovers(clat, clon)))
                             : (haveVector && !hasRasterAt(z, clat, clon) && vmWideDataZoom(z, clat, clon) >= 0);
  bool raster = !vec && !noMaps;
  int x0 = (stView == 0) ? LIST_W : 0;                // map area is x0 .. W-1
  int xc = x0 + (W - x0) / 2;                         // map centre on screen
  if (gpsScreen) { drawGpsScreen(D); if (mainMenu.on) drawMainMenu(D); if (vcPick) drawVcPick(D); if (helpOn) drawHelp(D); drawBatBox(D); if (fbOk) fb.pushSprite(0, 0); return; }   // no map behind it
  buildOrder();
  if (stView != 2 && nOrd && (selCall[0] == 0 || strcmp(stations[order[selIndex()]].call, selCall) != 0)) {
    strncpy(selCall, stations[order[0]].call, 9); selCall[9] = 0;     // nothing selected yet: take the first
  }
  if (stView == 3) { drawFullList(D, W, H); if (mainMenu.on) drawMainMenu(D); if (vcPick) drawVcPick(D); if (helpOn) drawHelp(D); drawBatBox(D); if (fbOk) fb.pushSprite(0, 0); return; }    // full list: no map at all
  double cx, cy; toPx(clat, clon, z, cx, cy);
  double ox = cx - xc, oy = cy - H / 2.0;
  hdgDrawn = headingShown();
  bool turned = headingUpActive() && (noMaps || vec || rotMapReady());   // positions and the vector map are drawn turned; raster tiles go through rotMap
  // the part of the north-up world to draw: the map area itself, or, turned, a square around the centre as wide as the area's diagonal
  lgfx::LovyanGFX &T = turned ? (lgfx::LovyanGFX &)rotMap : D;
  double tox = turned ? cx - ROT_SZ / 2.0 : ox, toy = turned ? cy - ROT_SZ / 2.0 : oy;     // world pixel at T's top left
  int side = (int)ceil(sqrt((double)(W - x0) * (W - x0) + (double)H * H)) + 2; if (side > ROT_SZ) side = ROT_SZ;
  int ax0 = turned ? (ROT_SZ - side) / 2 : x0, ax1 = turned ? ax0 + side : W, ay0 = turned ? (ROT_SZ - side) / 2 : 0, ay1 = turned ? ay0 + side : H;
  int tx0 = (int)floor((tox + ax0) / 256.0), tx1 = (int)floor((tox + ax1 - 1) / 256.0);
  int ty0 = (int)floor((toy + ay0) / 256.0), ty1 = (int)floor((toy + ay1 - 1) / 256.0);
  if (!vec) vmPicsClear();
  if (noMaps && !vec) D.fillRect(x0, 0, W - x0, H, 0x2104);   // a plain background: only the positions
  if (raster) for (int ty = ty0; ty <= ty1; ty++) for (int tx = tx0; tx <= tx1; tx++) {
    int dx = (int)floor(tx * 256.0 - tox), dy = (int)floor(ty * 256.0 - toy);
    lgfx::LGFX_Sprite *s = (tx < 0 || ty < 0 || tx >= nmax || ty >= nmax) ? nullptr : getTile(z, tx, ty);
    if (s) s->pushSprite(&T, dx, dy); else T.fillRect(dx, dy, 256, 256, 0x2104);   // dark grey = no tile here
  }
  if (turned && raster) {
    uint32_t r0 = millis();
    D.setClipRect(x0, 0, W - x0, H);
    rotMap.setPivot(ROT_SZ / 2.0f, ROT_SZ / 2.0f);
    rotMap.pushRotateZoom(&fb, (float)xc, H / 2.0f, (float)-headingShown(), 1.0f, 1.0f);
    D.clearClipRect();
    rotMs = millis() - r0;
  }
  // where a point of the north-up map is on the screen
  auto toScreen = [&](double sx, double sy, int &px, int &py) {
    double a = sx - ox, b = sy - oy;
    if (turned) headingUpRotate(headingShown(), xc, H / 2.0, a, b);
    px = (int)a; py = (int)b;
  };
  // neither a raster tile nor a vector map for the middle of the screen at this zoom: say so, instead of leaving it dark
  bool nothingHere = raster && !hasRasterAt(z, clat, clon);
  uint32_t tTiles = millis() - t0;
  // station markers (not in the clean-map view). Stations too close to show separately are small dots at their true positions: see the markers below.
  D.setTextSize(1);
  // my own position (symbol with a ring, call sign in a blue label); stations right beside it are dots
  int mx = 0, my = 0; bool hasMe = false;
  double myLat = 0, myLon = 0;
  FixShow myShow = demoMode ? (gps.fix.valid ? FIX_LIVE : FIX_NONE) : myShownPos(myLat, myLon);
  if (demoMode) { myLat = gps.fix.lat; myLon = gps.fix.lon; }
  bool myOld = myShow == FIX_OLD;                             // an old position: drawn grey
  if (myShow != FIX_NONE) {
    double sx, sy; toPx(myLat, myLon, z, sx, sy);
    toScreen(sx, sy, mx, my);
    hasMe = mx > x0 - 8 && mx < W + 8 && my > -8 && my < H + 8;
  }
  if (vec) {                                                  // the close-up map, drawn before anything that goes on top of it
    std::vector<vt::Box> keep = {{W - x0 - ICON_COL_W, 0, W - x0, 178}, {0, H - 12, W - x0, H}, {(W - x0) / 2 - 7, H / 2 - 7, (W - x0) / 2 + 8, H / 2 + 8}};
    if (notice && millis() < noticeUntil) keep.push_back({0, H - (SCREEN_NARROW ? 86 : 51), W - x0, H});  // the banner: no map names under it
    if (turned) keep.push_back({0, 12, 32, 52});                                     // the north arrow
    if (hasMe) { int sx = mx - x0, lw = 6 * (int)strlen(S.call) + 4; keep.push_back({sx - 16, my - 16, sx + 17, my + 17}); keep.push_back({sx + 16, my - 7, sx + 20 + lw, my + 7}); }
    if (stView != 2) for (auto &st : stations) {              // stations' icons and call signs: no map name under them either
      if (!st.used || st.noPos) continue;
      double sx, sy; toPx(st.lat, st.lon, z, sx, sy); int px, py; toScreen(sx, sy, px, py); px -= x0;
      if (px < -20 || px > W - x0 + 20 || py < -20 || py > H + 20) continue;
      keep.push_back({px - 13, py - 13, px + 14, py + 14}); keep.push_back({px + 13, py - 6, px + 19 + 6 * (int)strlen(st.call), py + 7});
    }
    cpuSet(240);                              // vector drawing at full speed also when nothing was touched (screenTick lowers it again)
    vmRasterFree();                                        // the terrain pictures need the room the raster tiles take
    vmDraw(D, x0, W - x0, H, clat, clon, z, turned ? headingShown() : 0.0, keep, S.terrain, S.trailEdge);
  }
  int lx[49], ly[49], lw[49], nl = 0;                          // label boxes placed so far (left, top, width; all 11 px high), mine first
  int ownTx = 0, ownTy = 0;                                    // where my label's text starts
  if (hasMe) { int w = 6 * (int)strlen(S.call); ownTx = mx + 18; if (ownTx + w + 2 > W) ownTx = mx - 18 - w - 1; ownTy = my - 4; lx[0] = ownTx - 2; ly[0] = ownTy - 2; lw[0] = w + 3; nl = heading.have ? 0 : 1; }   // no label with the chevron, so nothing to keep clear
  if (stView != 2) {
    struct Mk { const Station *st; int x, y, ix, iy; };
    Mk mk[48]; int nm = 0;
    for (auto &st : stations) {
      if (!st.used || st.noPos) continue;
      double sx, sy; toPx(st.lat, st.lon, z, sx, sy);
      int x, y; toScreen(sx, sy, x, y);
      if (x < x0 - 60 || x > W + 60 || y < -10 || y > H + 10) continue;
      mk[nm++] = {&st, x, y, x, y};
    }
    std::sort(mk, mk + nm, [](const Mk &a, const Mk &b) { return strcmp(a.st->call, b.st->call) < 0; });   // stable order, so the labels do not shuffle
    // Every station stays at its true position. One that has a neighbour within 26 px (or my own marker) is drawn as a small dot, without a label, so that
    // nothing hides where anyone really is; stations with room keep their icon and label. The selected station, and the one I am following, are always
    // full icons (drawn last, with their ring), so stepping through a crowd shows each in turn. Zooming in separates them.
    bool dot[48] = {};
    for (int i = 0; i < nm; i++) {
      for (int j = 0; j < nm && !dot[i]; j++) if (j != i && abs(mk[j].x - mk[i].x) < 26 && abs(mk[j].y - mk[i].y) < 26) dot[i] = true;
      if (!dot[i] && hasMe && abs(mk[i].x - mx) < 26 && abs(mk[i].y - my) < 26) dot[i] = true;
      if (strcmp(mk[i].st->call, selCall) == 0 || (!chase.followingMe() && strcmp(mk[i].st->call, chase.call) == 0)) dot[i] = false;
    }
    // A label is shown only where it fits. The selected station, then the one I am following, then the others in call sign order each ask for a place
    // for their label (right of the icon, or left if there is no room): the first two take the nearest free place, sliding down if they must; any other
    // whose label would cover another label or another station's icon becomes a dot instead.
    int lbx[48] = {0}, lby[48] = {0};
    {
      int ord[48], no = 0;
      for (int cat = 0; cat < 3; cat++) for (int i = 0; i < nm; i++) {
        const int c = strcmp(mk[i].st->call, selCall) == 0 ? 0 : (!chase.followingMe() && strcmp(mk[i].st->call, chase.call) == 0) ? 1 : 2;
        if (!dot[i] && c == cat) ord[no++] = i;
      }
      for (int k = 0; k < no; k++) {
        const int i = ord[k]; const bool must = strcmp(mk[i].st->call, selCall) == 0 || (!chase.followingMe() && strcmp(mk[i].st->call, chase.call) == 0);
        const int w = 6 * (int)strlen(mk[i].st->call), off = 14; int x = mk[i].ix + off, y = mk[i].iy - 4;        // x, y: where the text starts
        if (x + w + 2 > (y < iconColBottom() ? W - ICON_COL_W : W)) x = mk[i].ix - off - w - 1;     // no room on the right: put it on the left
        bool placed = false;
        const bool leftFirst = x < mk[i].ix;                                     // which side the first try is on
        for (int tries = 0; tries < (must ? 8 : 2) && !placed; tries++) {
          bool hit = false;
          for (int q = 0; q < nl && !hit; q++) if (x - 2 < lx[q] + lw[q] && lx[q] < x - 2 + w + 3 && y - 2 < ly[q] + 11 && ly[q] < y - 2 + 11) hit = true;       // another label
          if (!must) {                                                                                                  // or another station's icon, or mine
            for (int j = 0; j < nm && !hit; j++) if (j != i && !dot[j] && x - 2 < mk[j].ix + 13 && mk[j].ix - 13 < x - 2 + w + 3 && y - 2 < mk[j].iy + 13 && mk[j].iy - 13 < y - 2 + 11) hit = true;
            if (!hit && hasMe && x - 2 < mx + 17 && mx - 16 < x - 2 + w + 3 && y - 2 < my + 17 && my - 16 < y - 2 + 11) hit = true;
          }
          if (!hit) placed = true;
          else if (must) y += 11;                                                // the selected station slides down
          else {                                                                 // any other: the other side of the icon, if it fits on the screen
            y = mk[i].iy - 4; x = leftFirst ? mk[i].ix + off : mk[i].ix - off - w - 1;
            const bool inside = leftFirst ? x + w + 2 <= (y < iconColBottom() ? W - ICON_COL_W : W) : x >= x0;
            if (!inside) break;
          }
        }
        if (!placed && !must) { dot[i] = true; continue; }
        if (!placed) y -= 11;                                                    // (a must-have label that found no free place: the last try)
        lx[nl] = x - 2; ly[nl] = y - 2; lw[nl] = w + 3; nl++; lbx[i] = x; lby[i] = y;
      }
    }
#ifdef BOARD_TDECK
    for (int i = 0; i < nm && tzMarkN < 48; i++) tzMarks[tzMarkN++] = {mk[i].ix, mk[i].iy, (int)(mk[i].st - stations)};
#endif
    bool hasIcon[48];
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < nm; i++) {                // the selected station is drawn last, on top
      bool isSel = strcmp(mk[i].st->call, selCall) == 0;
      if (isSel != (pass == 1)) continue;
      if (dot[i]) { hasIcon[i] = false; D.fillCircle(mk[i].ix, mk[i].iy, 4, TFT_BLACK); D.fillCircle(mk[i].ix, mk[i].iy, 3, dotColour(D, mk[i].st->table, mk[i].st->sym)); continue; }     // crowded: a dot at its true position, in its icon's colour (yellow is the selected station's alone)
      bool icon = drawSymbol(D, mk[i].ix, mk[i].iy, mk[i].st->table, mk[i].st->sym);
      hasIcon[i] = icon;
      if (!icon) { D.fillCircle(mk[i].ix, mk[i].iy, 4, TFT_BLACK); D.fillCircle(mk[i].ix, mk[i].iy, 3, isSel ? (uint16_t)TFT_YELLOW : D.color565(150, 155, 165)); }      // no icon for this code: plain dot
      if (isSel) D.drawCircle(mk[i].ix, mk[i].iy, icon ? 15 : 8, TFT_WHITE);
      if (!chase.followingMe() && strcmp(mk[i].st->call, chase.call) == 0) { D.drawCircle(mk[i].ix, mk[i].iy, 17, TFT_RED); D.drawCircle(mk[i].ix, mk[i].iy, 18, TFT_RED); }   // the one being chased
    }
    for (int i = 0; i < nm; i++) if (!dot[i]) {                                                       // where it was decided above: yellow is the selected station's alone
      if (strcmp(mk[i].st->call, selCall) == 0) drawLabel(D, lbx[i], lby[i], mk[i].st->call, TFT_BLACK, TFT_YELLOW);
      else drawHaloLabel(D, lbx[i], lby[i], mk[i].st->call);
    }
  }
  // my own marker. Until a direction is known it has my call sign in a blue label. Once a direction of travel is known: a chevron pointing that way (on a heading-up map
  // that is straight up; it keeps the last direction while I stand still). Until then: my symbol inside a blue ring.
  bool chevron = hasMe && heading.have;
  if (chevron) {
    double point = turned ? 0.0 : headingShown();
    auto arrow = [&](double scale, uint16_t col) {
      Chevron c = huChevron(point, mx, my, scale);
      D.fillTriangle((int)lround(c.tipX), (int)lround(c.tipY), (int)lround(c.leftX), (int)lround(c.leftY), (int)lround(c.notchX), (int)lround(c.notchY), col);
      D.fillTriangle((int)lround(c.tipX), (int)lround(c.tipY), (int)lround(c.rightX), (int)lround(c.rightY), (int)lround(c.notchX), (int)lround(c.notchY), col);
    };
    arrow(1.4, TFT_WHITE); arrow(1.0, myOld ? D.color565(120, 120, 120) : D.color565(220, 20, 40));
  } else if (hasMe) {
    D.drawCircle(mx, my, 15, TFT_WHITE); D.drawCircle(mx, my, 14, myOld ? 0x7BEF : TFT_BLUE);
    if (!drawSymbol(D, mx, my, S.table, S.sym)) { D.fillCircle(mx, my, 6, TFT_WHITE); D.fillCircle(mx, my, 4, TFT_BLUE); }
  }
  if (hasMe && !chevron) drawLabel(D, ownTx, ownTy, S.call, TFT_WHITE, myOld ? 0x7BEF : TFT_BLUE);   // the chevron needs no name: we know who we are
  // crosshair at the map centre, unless my chevron is there (it would cross it out)
  if (!(chevron && abs(mx - xc) <= 12 && abs(my - H / 2) <= 12)) { D.drawFastHLine(xc - 6, H / 2, 13, TFT_RED); D.drawFastVLine(xc, H / 2 - 6, 13, TFT_RED); }
  if (stView == 0) drawListPanel(D, H);
  // status at the top of the map, position at the bottom
  D.setTextColor(TFT_WHITE, TFT_BLACK); D.setTextSize(1);
  if (demoMode) { D.setCursor(x0 + 2, 2); D.print(" DEMO MODE "); }
  else if (!chase.followingMe()) {                          // following me is normal and needs no words
    char t[72];
    if (!chase.have) snprintf(t, sizeof t, "FOLLOW %s  no position yet", chase.call);
    else {
      char age[8]; geoFmtAge(age, sizeof age, (millis() - chase.heard) / 1000);
      if (gps.fix.valid) { char ds[10]; geoFmtDist(ds, sizeof ds, geoDistKm(gps.fix.lat, gps.fix.lon, chase.lat, chase.lon)); double b = geoBearing(gps.fix.lat, gps.fix.lon, chase.lat, chase.lon);
                           snprintf(t, sizeof t, "FOLLOW %s  %s %.0f %s  heard %s", chase.call, ds, b, geoCompass(b), age); }
      else snprintf(t, sizeof t, "FOLLOW %s  heard %s  (no GPS fix)", chase.call, age);
    }
    D.setCursor(x0 + 2, 2); D.printf(" %s%s ", t, chase.paused ? "  PAUSED" : "");
  }
  if (turned) {                                             // north arrow: where north is now (red tip with an N)
    int nx = x0 + 15, ny = 28; double a = -headingShown() * M_PI / 180.0, ux = sin(a), uy = -cos(a);   // unit vector towards north on the screen
    D.fillCircle(nx, ny, 13, TFT_BLACK); D.drawCircle(nx, ny, 13, TFT_WHITE);
    D.fillTriangle(nx + (int)(11 * ux), ny + (int)(11 * uy), nx - (int)(4 * uy), ny + (int)(4 * ux), nx + (int)(4 * uy), ny - (int)(4 * ux), TFT_RED);
    D.fillTriangle(nx - (int)(11 * ux), ny - (int)(11 * uy), nx - (int)(4 * uy), ny + (int)(4 * ux), nx + (int)(4 * uy), ny - (int)(4 * ux), TFT_WHITE);
    D.setTextColor(TFT_WHITE, TFT_BLACK); D.setTextSize(1); D.setCursor(nx - 2, ny + 15); D.print("N");
  }
  {
    int ix = W - ICON_COL_W / 2;
    drawUiIcon(D, gps.fix.valid ? UI_GPS_FIX : UI_GPS_NONE, ix, IY_GPS);
    drawUiIcon(D, txOnAir ? UI_TX_NOW : rxIconUntil ? UI_RX_NOW : (autoBeacon && !demoMode) ? UI_TX_AUTO : UI_TX_OFF, ix, IY_TX);
#ifdef BOARD_TDECK
    if (mode == M_LIST) drawUiIcon(D, UI_STATIONS, ix, IY_MOVE); else drawMoveIcon(D, ix, IY_MOVE);     // the ball moves the map both ways (zoom: I and O)
#else
    drawUiIcon(D, mode == M_ZOOM ? UI_ZOOM : mode == M_PANX ? UI_PAN_X : mode == M_PANY ? UI_PAN_Y : UI_STATIONS, ix, IY_MOVE);
#endif
    if (M.unreadTotal() && !demoMode) {                                     // unread messages: envelope and count
      drawUiIcon(D, UI_MAIL, ix, IY_MAIL);
      D.setTextColor(TFT_WHITE, TFT_BLACK); D.setTextSize(1); char um[8]; snprintf(um, sizeof um, "%d", (int)M.unreadTotal());
      D.setCursor(ix - 3 * (int)strlen(um), IY_MAIL + 11); D.print(um);
    }
    // The icons that come and go, one under the other below the envelope: the relay tower (digipeater on), Bluetooth (blue = a phone is connected, grey = waiting for one)
    // and the lock (keep screen on). With all three the lock goes beside the lowest one.
    int oy = IY_OPT0, placed = 0, lastY = IY_OPT0;
    if (digiIconShown()) { drawUiIcon(D, UI_RELAY, ix, oy); lastY = oy; oy += IY_OPT_STEP; placed++; }
#ifdef BLE_BOARD
    if (bleIconShown()) { drawUiIcon(D, bleIconConnected() ? UI_BT_ON : UI_BT_WAIT, ix, oy); lastY = oy; oy += IY_OPT_STEP; placed++; }
#endif
    if (chase.keepScreen) { if (placed >= 2) drawUiIcon(D, UI_LOCK, ix - 28, lastY); else drawUiIcon(D, UI_LOCK, ix, oy); }
  }
  if (noMaps && !vec) {                                     // without a map, a scale bar says how far apart things are
    int px; double m = geoScaleBar(geoMetresPerPixel(clat, z), 100, px);
    char t[24]; if (m < 1000) snprintf(t, sizeof t, " %.0f m  no map ", m); else snprintf(t, sizeof t, " %.0f km  no map ", m / 1000);
    int bx = x0 + 6, by = H - 18;
    D.fillRect(bx, by, px + 1, 2, TFT_WHITE); D.fillRect(bx, by - 4, 2, 10, TFT_WHITE); D.fillRect(bx + px - 1, by - 4, 2, 10, TFT_WHITE);
    D.setTextColor(TFT_WHITE, 0x2104); D.setTextSize(1); D.setCursor(bx + px + 4, by - 3); D.print(t);
  }
#if SCREEN_NARROW
  {   // the position and the clock, each on a rounded black patch
    char p[48]; int n = snprintf(p, sizeof p, "%.4f %.4f", clat, clon);
    char pTx[48]; strcpy(pTx, p);
    if (lastBeaconUtc) { LocalTime bt = clockLocal(lastBeaconUtc, S.utcOffset, S.usDst); snprintf(pTx + n, sizeof pTx - n, "  TX %02d:%02d", bt.hour, bt.min); }
    // the clock and the channel box take the right end of this row (below): the position keeps its "TX hh:mm" only while there is room for it
    char cc[32] = "--:--"; { const uint32_t u0 = utcNow(); if (u0) { LocalTime l0 = clockLocal(u0, S.utcOffset, S.usDst); if (x0 == 0) clockFmt(cc, sizeof cc, l0); else snprintf(cc, sizeof cc, "%02d:%02d", l0.hour, l0.min); } else if (x0 == 0) strcpy(cc, "no time yet"); if (batPct >= 0 && !S.batIcon) snprintf(cc + strlen(cc), sizeof cc - strlen(cc), " %d%%%s", batPct, batCharging ? "+" : ""); }
    const int rightEdge = W - (ncWidth(D, smooth10(), cc) + 10) - 2 - (ncWidth(D, smooth10(), "SF12*") + 10 + 3);       // where the clock pill starts
    if (x0 + 2 + ncWidth(D, smooth10(), pTx) + 10 + 3 <= rightEdge) strcpy(p, pTx);
    D.fillRoundRect(x0 + 2, H - 15, ncWidth(D, smooth10(), p) + 10, 14, 6, TFT_BLACK); ncText(D, smooth10(), x0 + 7, H - 14, TFT_WHITE, TFT_BLACK, p);
    char c[32] = "--:--"; const uint32_t u = utcNow();
    if (u) { LocalTime lt = clockLocal(u, S.utcOffset, S.usDst); if (x0 == 0) clockFmt(c, sizeof c, lt); else snprintf(c, sizeof c, "%02d:%02d", lt.hour, lt.min); }
    else if (x0 == 0) strcpy(c, "no time yet");
    if (batPct >= 0 && !S.batIcon) snprintf(c + strlen(c), sizeof c - strlen(c), " %d%%%s", batPct, batCharging ? "+" : "");
    // the radio's spreading factor in a box of its own at the right end of this row, always shown, always the width of the widest text ("SF12*"; the star = not the standard 125 kHz / 433.775 MHz), so the clock never moves
    const bool sfBox = true; const int sfw = ncWidth(D, smooth10(), "SF12*") + 10, shift = sfBox ? sfw + 3 : 0;
    if (sfBox) { char lt[8]; loraLabel(lt, sizeof lt); D.fillRoundRect(W - sfw - 2, H - 15, sfw, 14, 6, TFT_BLACK); ncText(D, smooth10(), W - sfw + 3, H - 14, TFT_WHITE, TFT_BLACK, lt); }
    const int cw = ncWidth(D, smooth10(), c) + 10; D.fillRoundRect(W - cw - 2 - shift, H - 15, cw, 14, 6, TFT_BLACK); ncText(D, smooth10(), W - cw + 3 - shift, H - 14, TFT_WHITE, TFT_BLACK, c);
  }
#else
  {   // the position and the clock, each on a rounded black patch with room round the small pixel-font text (as on the T-Deck)
    char p[48]; int n = snprintf(p, sizeof p, "%.4f %.4f", clat, clon);
    if (lastBeaconUtc) { LocalTime bt = clockLocal(lastBeaconUtc, S.utcOffset, S.usDst); snprintf(p + n, sizeof p - n, "  TX %02d:%02d", bt.hour, bt.min); }
    D.fillRoundRect(x0 + 3, H - 17, 6 * (int)strlen(p) + 12, 14, 6, TFT_BLACK);
    D.setFont(&lgfx::fonts::Font0); D.setTextSize(1); D.setTextColor(TFT_WHITE, TFT_BLACK); D.setCursor(x0 + 9, H - 14); D.print(p);
    char c[32] = "--:--"; const uint32_t u = utcNow();
    if (u) { LocalTime lt = clockLocal(u, S.utcOffset, S.usDst); clockFmt(c, sizeof c, lt); } else strcpy(c, "no time yet");
    if (batPct >= 0 && !S.batIcon) snprintf(c + strlen(c), sizeof c - strlen(c), " %d%%%s", batPct, batCharging ? "+" : "");
    // the radio's spreading factor in a box of its own at the right end of this row, always shown, always the width of the widest text ("SF12*"; the star = not the standard 125 kHz / 433.775 MHz), so the clock never moves
    const bool sfBox = true; const int sfw = 6 * 5 + 12, shift = sfBox ? sfw + 3 : 0;
    if (sfBox) { char lt[8]; loraLabel(lt, sizeof lt); D.fillRoundRect(W - sfw - 3, H - 17, sfw, 14, 6, TFT_BLACK); D.setCursor(W - sfw - 3 + (sfw - 6 * (int)strlen(lt)) / 2, H - 14); D.print(lt); }
    const int cw = 6 * (int)strlen(c) + 12; D.fillRoundRect(W - cw - 3 - shift, H - 17, cw, 14, 6, TFT_BLACK); D.setCursor(W - cw + 3 - shift, H - 14); D.print(c);
  }
#endif
  drawBatIcon(D, W);
  if (nothingHere && !mainMenu.on && !helpOn) {
    const char *a = SCREEN_NARROW ? "NO MAP HERE" : "NO MAP HERE AT THIS ZOOM", *b = SCREEN_NARROW ? "O: zoom out" : "Turn the knob to zoom out";
    int cx = x0 + (W - x0) / 2, wid = W - x0 < 310 ? W - x0 : 310;
    D.fillRect(cx - wid / 2, 138, wid, 52, TFT_BLACK); D.drawRect(cx - wid / 2, 138, wid, 52, TFT_YELLOW);
    D.setTextSize(2); D.setTextColor(TFT_YELLOW); D.setCursor(cx - 6 * (int)strlen(a), 146); D.print(a);
    D.setTextColor(TFT_WHITE); D.setCursor(cx - 6 * (int)strlen(b), 168); D.print(b); D.setTextSize(1);
  }
  if (creditsOn && creditsOnSplash) drawSplash(D);
  if (creditsOn) drawCredits(D);
  if (mainMenu.on) drawMainMenu(D); if (vcPick) drawVcPick(D);
  if (helpOn) drawHelp(D);
  drawBatBox(D);
  if (fbOk) fb.pushSprite(0, 0);
}

// Reset the radio chip, set it up and start receiving.
// What the map's label says: the spreading factor, with a star when the bandwidth or frequency is not the usual one.
static void loraLabel(char *t, size_t n) { snprintf(t, n, "SF%d%s", radioSf, (radioBw != 125.0f || fabs(radioFreq - 433.775) > 1e-6) ? "*" : ""); }
static bool radioSetup() {
  boardRadioReset();
  if (radio->begin((float)S.freqMHz, S.bwKHz, S.sf, 5, 0x12, 10, loraPreamble(S.sf), BOARD_TCXO_VOLTS) != RADIOLIB_ERR_NONE) return false;
  radioSf = S.sf; radioBw = S.bwKHz; radioFreq = S.freqMHz;
  boardRadioAfterBegin(*radio); radio->setOutputPower(S.txDbm);
  radio->setPacketReceivedAction(onRx); radio->startReceive();
  return true;
}

// ---- LoRa Voice (experimental): the call (voicecall.h, voicehost.h), the radio on the voice channel, a call box. No audio in this step: the call
// is set up and ended, the radio goes to the voice channel and back, and APRS is paused meanwhile.
static int radioSend(const unsigned char *f, size_t len);
static bool screenTouch();
static void vcKeepAwake();                           // defined after lastActivity
static vc::Call vcCall("N0CALL");
static vc::Host vcHost(M, vcCall);
static bool vcOnVoice = false;                       // the radio is on the voice channel, and APRS is paused
static uint32_t vcToastUntil = 0, vcRingAt = 0; static vc::Reason vcLastReason = vc::R_NONE; static char vcLastPeer[10] = ""; static vc::State vcShownState = vc::IDLE;
static bool vcUiActive() { return vcCall.state() != vc::IDLE || (vcToastUntil && (int32_t)(millis() - vcToastUntil) < 0); }
static bool voiceRadioOn(const vc::Params &p) {
  boardRadioReset();
  if (radio->begin(p.mhz, 125.0f, p.sf, 5, 0x12, S.voiceDbm, 8, BOARD_TCXO_VOLTS) != RADIOLIB_ERR_NONE) return false;
  boardRadioAfterBegin(*radio); radio->setOutputPower(S.voiceDbm); radio->setPacketReceivedAction(vsIsr); radio->setPacketSentAction(vsIsr); rxFlag = false;      // the session reads the packets
  detachInterrupt(PIN_ROT_A); detachInterrupt(PIN_ROT_B);            // as when transmitting: the knob lines pick up transmitter noise
#ifdef BOARD_TDECK
  ballStop();
#endif
  return radio->startReceive() == RADIOLIB_ERR_NONE;
}
static void voiceRadioOff() {
  kLast = (digitalRead(PIN_ROT_A) << 1) | digitalRead(PIN_ROT_B); kAcc = 0; knobSteps = 0;
  attachInterrupt(PIN_ROT_A, knobIsr, CHANGE); attachInterrupt(PIN_ROT_B, knobIsr, CHANGE);
#ifdef BOARD_TDECK
  ballBegin();
#endif
  radioOk = radioSetup(); rxFlag = false;                            // the APRS channel again
}
static void voiceSendBye() { uint8_t b[16]; int n = vl::packBye(b, S.call); for (int i = 0; i < 3; i++) { if (i) delay(250); radioSend(b, n); radio->startReceive(); } }     // three times: the other station may be busy or still starting up and miss one
static void vcApply();
// Carries out what the call logic wants from the radio side.
static void vcApply() {
  for (int round = 0; round < 4; round++) {
    std::vector<vc::Action> acts = vcHost.takeRadio(); if (acts.empty()) break;
    for (auto &a : acts) switch (a.type) {
      case vc::A_RING: vcRingAt = 0; screenTouch(); creditsClose(); dirty = true; Serial.printf("voice: %s is calling\n", a.peer.c_str()); break;
      case vc::A_STOP_RING: case vc::A_PAUSE_APRS: case vc::A_RESUME_APRS: dirty = true; break;
      case vc::A_SWITCH_VOICE:
        if (voiceRadioOn(a.params)) { vcOnVoice = true; Serial.printf("voice: on the voice channel %.3f MHz SF%d\n", a.params.mhz, a.params.sf); }
        else { Serial.println("voice: the radio would not switch: ending the call"); voiceRadioOff(); vcHost.end(millis(), epochNow()); }
        dirty = true; break;
      case vc::A_SWITCH_APRS: if (vcOnVoice) { vcOnVoice = false; voiceRadioOff(); Serial.println("voice: back on the APRS channel"); } dirty = true; break;
      case vc::A_SEND_BYE: if (vcOnVoice) voiceSendBye(); break;
      default: break;
    }
  }
}
// Called often: the call's clock, the ring, the box.
static void vcTick() {
  static uint32_t at = 0; if (millis() - at < 250) return; at = millis();
  vcCall.enabled = S.voiceOn; vcCall.setMe(S.call); vcCall.autoAccept = S.voiceAuto;
  { static char shown[63] = "\x01"; static char shownMe[10] = "";                                  // the allow-list: the saved one, or only my own call sign when there is none
    if (strcmp(shown, S.voiceAllow) != 0 || strcmp(shownMe, S.call) != 0) {
      strcpy(shown, S.voiceAllow); strcpy(shownMe, S.call); vcCall.allow.clear();
      std::string l = S.voiceAllow; if (l.empty()) l = S.call;
      for (size_t i = 0; i < l.size();) { size_t e = l.find(',', i); if (e == std::string::npos) e = l.size(); std::string c = l.substr(i, e - i); if (!c.empty()) vcCall.allow.push_back(c); i = e + 1; }
      if (S.voiceAllow[0] == 0) { size_t d = vcCall.allow.empty() ? std::string::npos : vcCall.allow[0].find('-'); if (d != std::string::npos) vcCall.allow[0] = vcCall.allow[0].substr(0, d); }   // my own call sign without the SSID: any of mine
    } }
  vcHost.tick(millis(), epochNow()); vcApply();
  const vc::State st = vcCall.state();
  if (st == vc::RINGING && S.voiceRing && millis() - vcRingAt >= 3000) { vcRingAt = millis(); haptic.play(H_MESSAGE); if (S.msgSound) msgSoundDue = S.msgSound == MSND_READ ? 1 : S.msgSound; screenTouch(); }
  if (st != vc::IDLE) vcKeepAwake();                                // the screen stays on during a call
  if (st != vcShownState) {
    if (st == vc::IDLE && vcShownState != vc::IDLE && vcCall.reason() != vc::R_NONE) { vcLastReason = vcCall.reason(); vcToastUntil = millis() + 4000; if (!vcToastUntil) vcToastUntil = 1; }
    if (st != vc::IDLE) { strncpy(vcLastPeer, vcCall.peer().c_str(), 9); vcLastPeer[9] = 0; }
    Serial.printf("voice: state %d -> %d, reason %d\n", (int)vcShownState, (int)st, (int)vcCall.reason()); vcShownState = st; dirty = true;
  }
  static uint32_t sec = 0; if ((st == vc::CALLING || st == vc::RINGING) && millis() / 1000 != sec) { sec = millis() / 1000; dirty = true; }    // the countdown
}
// ---- the voice session: what vsRun() (voicesession.h) needs from this device, the in-call screen, and the call into it
static VmKeys vsKeys; static bool vsBackSeen = false, vsEndReq = false;
#ifdef BOARD_TDECK
// The T-Deck's in-call screen has an END CALL button. The touch controller is woken for the session (when a touch calibration has been made) and read with the keys.
static const int VC_END_X = SCREEN_W - 96, VC_END_Y = SCREEN_H - 29, VC_END_W = 90, VC_END_H = 25;
static bool vsTouchOn = false, vsTouchWoke = false;
static TmPt touchAt(float rx, float ry);                                // below, with the other touch code
static void vsTouchStart() { vsTouchOn = false; vsTouchWoke = false; if (!touchCalSaved) return; if (touchLive) { vsTouchOn = true; return; } if (touchWake()) { touchLive = true; vsTouchWoke = true; vsTouchOn = true; } }
static void vsTouchStop() { if (vsTouchWoke && touchLive) { boardTouchSleep(); touchLive = false; } vsTouchWoke = vsTouchOn = false; }
static bool vsTouchEnd() {                                              // true once a finger has stayed on END CALL for half a second (a brush must not end a call)
  static bool on = false; static uint32_t since = 0;
  if (!vsTouchOn || !touchLive) { on = false; return false; }
  TmPt r; r.x = -1; const int st = touchPoll(r);
  if (st == 0 || st == 2) { on = false; return false; }                 // lifted
  if (r.x >= 0) {                                                       // a fresh report of where the finger is
    const TmPt p = touchAt(r.x, r.y);
    const bool in = p.x >= VC_END_X - 8 && p.x < VC_END_X + VC_END_W + 8 && p.y >= VC_END_Y - 10 && p.y < SCREEN_H + 8;
    if (in && !on) { since = millis(); Serial.printf("voice: finger on END CALL at %d,%d\n", (int)p.x, (int)p.y); }
    on = in;
  }
  if (!on || millis() - since < 500) return false;
  on = false; return true;
}
#endif
static void vsPollKeys() { if (spkI2cLock) { if (xSemaphoreTake(spkI2cLock, 0) != pdTRUE) return; vmKeysPoll(vsKeys); xSemaphoreGive(spkI2cLock); } else vmKeysPoll(vsKeys); if (vsKeys.back && !vsBackSeen) vsEndReq = true; vsBackSeen = vsKeys.back;
#ifdef BOARD_TDECK
  if (vsTouchEnd()) { haptic.play(H_CLICK); vsEndReq = true; }
#endif
}    // Backspace counts once, when pressed
static bool vsHwPtt() { vsPollKeys(); return vsKeys.space && !vsEndReq; }
static bool vsHwOn() { return vcOnVoice && vcCall.state() == vc::IN_CALL; }
#ifdef BOARD_TDECK
static uint32_t vsDiagAt = 0;
#endif
static bool vsHwEnd() { return vsEndReq; }
static bool vsHwSpeak(bool (*next)(SpkSend &)) { return spkPlayStream(xp, [&](SpkSend &s) { return next(s); }, nullptr); }
static bool vsHwSend(const uint8_t *d, int n) {
#ifdef NO_TRANSMIT
  (void)d; (void)n; return false;                              // the test build for a pager without an antenna never transmits
#else
  return radio->transmit((uint8_t *)d, n) == RADIOLIB_ERR_NONE;
#endif
}
static bool vsHwSendStart(const uint8_t *d, int n) {
#ifdef NO_TRANSMIT
  (void)d; (void)n; return false;
#else
  return radio->startTransmit((uint8_t *)d, n) == RADIOLIB_ERR_NONE;
#endif
}
#ifdef BOARD_TDECK
static bool vsHwMicStart() { int16_t m[256]; for (int i = 0; i < 9; i++) vmBlock(m); return true; }     // the T-Deck's microphone runs for the whole call: only throw away what built up
static void vsHwMicStop() {}
#else
static bool vsHwMicStart() { return vmStart(S.voiceGain); }                                              // the pager's shares the sound port with the speaker: on only while talking
static void vsHwMicStop() { vmStop(); }
#endif
static void vsHwHeard() { vcCall.voiceHeard(millis()); }
static bool vsHwPeerHeard() { return vcCall.peerHeard(); }
static void vsHwBye(const char *who) { vcCall.bye(who, millis()); vcApply(); }
static int vlMy = 0, vlBx0 = 44, vlIy = 0;                         // where the meter and the info line are, remembered for the light redraw
static int vlPx = 0, vlPy = 0, vlPw = 0, vlPh = 0; static bool vlDp = false, vlWide = true; static uint32_t vlPanelVer = 0, vlPanelAt = 0;     // the slow-data panel (layout B): where it is, whether it is shown, when it was last drawn
// Text that ends in a degree sign. The built-in fonts have no degree sign (the two UTF-8 bytes came out as nothing), so the text is drawn without it and a small ring after it.
static void vcDeg(lgfx::LovyanGFX &D, int x, int y, const char *s, uint16_t c, uint16_t bg, const lgfx::IFont *f, bool rightAligned) {
  char t[48]; strncpy(t, s, sizeof t - 1); t[sizeof t - 1] = 0; const size_t n = strlen(t); if (n >= 2 && (uint8_t)t[n - 2] == 0xC2 && (uint8_t)t[n - 1] == 0xB0) t[n - 2] = 0;
  D.setFont(f); D.setTextColor(c, bg); const int fh = (int)D.fontHeight(), r = fh >= 20 ? 3 : 2, w = (int)D.textWidth(t), ring = 2 * r + 3;
  const int x0 = rightAligned ? x - w - ring : x;
  D.setTextDatum(lgfx::top_left); D.drawString(t, x0, y); D.drawCircle(x0 + w + 2 + r, y + r + 2, r, c);
}
// Top row, after our call sign: GPS (green with the satellite count when our position is live, so it goes out in the slow data; grey with a dash when not)
// and, while monitoring, RX (filled green while a transmission is coming in).
// Our position for the slow data and the GPS tag: the live fix, or else the last live one (the GPS is spoiled while the radio sends, and not read then).
static bool vsOwnPos(double &la, double &lo, bool *live = nullptr) {
  static double kLa = 0, kLo = 0; static uint32_t kAt = 0; static bool have = false;
  double a, o; const bool lv = myShownPos(a, o) == FIX_LIVE;
  if (lv) { kLa = a; kLo = o; kAt = millis(); have = true; }
  if (live) *live = lv;
  if (!have || (!lv && millis() - kAt > 600000UL)) return false;                // nothing live for 10 minutes: no position
  la = kLa; lo = kLo; return true;
}
static int vlTagX = 120;
static void vcTags(lgfx::LovyanGFX &D) {
  const uint16_t BK = TFT_BLACK, GN = D.color565(50, 190, 90), GY = D.color565(120, 130, 140);
  double la, lo; const bool fix = vsOwnPos(la, lo); const int sats = gpsStrongSats(); char g[12];
  if (fix && sats > 0) snprintf(g, sizeof g, "GPS %d", sats); else snprintf(g, sizeof g, fix ? "GPS" : "GPS -");
  D.setFont(&fonts::Font2); D.setTextDatum(lgfx::middle_center);
  int x = vlTagX; const int w = (int)D.textWidth("GPS 88") + 10;
  D.fillRect(x, 3, w + (vmMonOn ? 40 : 0), 19, BK); D.drawRoundRect(x, 3, w, 18, 4, fix ? GN : GY); D.setTextColor(fix ? GN : GY, BK); D.drawString(g, x + w / 2, 12);
  if (vmMonOn) { const bool rx = vsUi.mode == 2; x += w + 5; const int rw = (int)D.textWidth("RX") + 10; const uint16_t c = rx ? GN : GY;
    if (rx) D.fillRoundRect(x, 3, rw, 18, 4, c); else D.drawRoundRect(x, 3, rw, 18, 4, c); D.setTextColor(rx ? TFT_WHITE : c, rx ? c : BK); D.drawString("RX", x + rw / 2, 12); }
}
// The talker's call sign at the top right, with a tick once the slow data says it really is the station we called.
static void vcTopRight(lgfx::LovyanGFX &D, int W, bool dp) {
  if (vmMonOn) { D.setFont(&fonts::Font2); D.setTextDatum(lgfx::top_right); D.setTextColor(D.color565(175, 140, 255), TFT_BLACK); D.fillRect(W - 4 - 130, 3, 130, 20, TFT_BLACK); D.drawString(vsCq ? "CQ" : "MONITORING", W - 4, 4); return; }
  const uint16_t CY = D.color565(80, 210, 230), GN = D.color565(50, 190, 90), RD = D.color565(215, 40, 40);
  const bool third = dp && vsUi.thirdAt && millis() - vsUi.thirdAt < 3000; const bool ok = dp && vsUi.peerCallOk && !third;
  const std::string peerS = vcCall.peer(); const char *who = third ? vsUi.thirdCall : peerS.c_str(); const uint16_t c = third ? RD : CY;       // (the string must outlive the pointer)
  D.setFont(&fonts::Font2); D.setTextDatum(lgfx::top_right); D.setTextColor(c, TFT_BLACK); const int tw = (int)D.textWidth(who);
  D.fillRect(W - 4 - 130, 3, 130, 20, TFT_BLACK); D.drawString(who, W - 4, 4);
  if (ok) { const int x0 = W - 4 - tw - 16; D.drawLine(x0, 12, x0 + 4, 16, GN); D.drawLine(x0 + 4, 16, x0 + 11, 6, GN); D.drawLine(x0, 13, x0 + 4, 17, GN); D.drawLine(x0 + 4, 17, x0 + 11, 7, GN); }
}
// The monitor's box: who is talking, to whom, how far away; or that the channel is quiet and who was heard last.
static void vcMonPanel(lgfx::LovyanGFX &D, int x, int y, int w, int h, bool wide) {
  const uint16_t BG = TFT_BLACK, WHITE = TFT_WHITE, GREY = D.color565(150, 155, 165), DG = D.color565(100, 108, 120), CY = D.color565(80, 210, 230), GN = D.color565(50, 190, 90), LINE = D.color565(40, 70, 100);
  const bool hearing = vsUi.mode == 2 && vsUi.peerCallOk;
  const bool toMe = hearing && vsUi.listenOk && vl::sameCall(vsUi.listenCall, S.call);
  D.fillRect(x, y, w, h, BG); D.drawRoundRect(x, y, w, h, toMe ? 7 : 6, toMe ? GN : LINE); if (toMe) D.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 6, GN); D.setTextDatum(lgfx::top_left);
  auto tx = [&](int xx, int yy, const char *s, uint16_t c, const lgfx::IFont *f) { D.setFont(f); D.setTextColor(c, BG); D.drawString(s, xx, yy); };
  const int pad = 10; char t[48];
  if (!hearing) {
    tx(x + pad, y + 6, "listening...", GREY, &fonts::Font4);
    if (vsHeardN) { const uint32_t ago = (millis() - vsHeardList[0].at) / 1000; char when[16]; if (ago < 60) snprintf(when, sizeof when, "%lu s ago", (unsigned long)ago); else snprintf(when, sizeof when, "%lu min ago", (unsigned long)(ago / 60));
      snprintf(t, sizeof t, "last: %s > %s", vsHeardList[0].from, vsHeardList[0].to[0] ? vsHeardList[0].to : "?"); tx(x + pad, y + (wide ? 44 : 36), t, DG, &fonts::Font2); tx(x + pad, y + (wide ? 62 : 36) + (wide ? 0 : 0), "", DG, &fonts::Font2);
      if (wide) tx(x + pad, y + 62, when, DG, &fonts::Font2); else { D.setTextDatum(lgfx::top_right); tx(x + w - pad, y + 36, when, DG, &fonts::Font2); D.setTextDatum(lgfx::top_left); } }
    else tx(x + pad, y + (wide ? 44 : 36), "no voice heard yet", DG, &fonts::Font2);
    return;
  }
  const char *to = vsUi.listenOk ? vsUi.listenCall : (vsUi.slowOn ? "..." : "unknown");
  double la = 0, lo = 0; const bool mine = vsOwnPos(la, lo); char dist[40] = "";
  if (vsUi.havePos && mine) { const double km = geoDistKm(la, lo, vsUi.peerLat, vsUi.peerLon), br = geoBearing(la, lo, vsUi.peerLat, vsUi.peerLon); char ds[20]; geoFmtDist(ds, sizeof ds, km, true); snprintf(dist, sizeof dist, "%s  %s %.0f\xC2\xB0", ds, geoCompass(br), br); }
  tx(x + pad, y + 5, vsUi.peerCall, CY, &fonts::Font4); D.setFont(&fonts::Font4); const int tw = (int)D.textWidth(vsUi.peerCall);
  const int ry = wide ? y + 36 : y + 5;                                  // the row with "to <call>" and the badge: under the talker on the pager, beside it on the narrow screen
  const int rx = wide ? x + pad : x + pad + tw + 10;
  tx(rx, ry + (wide ? 6 : 6), "to", GREY, &fonts::Font2); D.setFont(&fonts::Font2); const int toW = (int)D.textWidth("to");
  tx(rx + toW + 6, ry + (wide ? 2 : 4), to, toMe ? GN : WHITE, wide ? &fonts::Font4 : &fonts::Font2);
  if (toMe) { const int bw = 60, bx = x + w - pad - bw + 4; D.fillRoundRect(bx, ry + (wide ? 3 : 2), bw, 20, 6, GN); D.setFont(&fonts::Font2); D.setTextColor(BG, GN); D.setTextDatum(lgfx::middle_center); D.drawString("TO YOU", bx + bw / 2, ry + (wide ? 13 : 12)); D.setTextDatum(lgfx::top_left); }
  else if (vsUi.listenOk) { D.setTextDatum(lgfx::top_right); tx(x + w - pad, ry + (wide ? 8 : 6), "not for you", DG, &fonts::Font2); D.setTextDatum(lgfx::top_left); }
  const int dy = wide ? y + 66 : y + 34;
  if (dist[0]) vcDeg(D, x + pad, dy, dist, WHITE, BG, &fonts::Font4, false); else if (vsUi.slowOn && !vsUi.havePos && vsUi.peerCallOk && vsSlowRx.posOk) tx(x + pad, dy + 4, "no position", DG, &fonts::Font2); else if (vsUi.slowOn && vsUi.havePos) tx(x + pad, dy + 4, "your GPS has no fix", DG, &fonts::Font2);
  if (!wide) { snprintf(t, sizeof t, "%d dBm  %+.0f dB", (int)lroundf(vsUi.rssi), vsUi.snr); D.setTextDatum(lgfx::top_right); tx(x + w - pad, y + 38, t, DG, &fonts::Font2); D.setTextDatum(lgfx::top_left); }
}
// Layout B: a box with the distance and bearing to the talker, their position, and how they heard us (all from the slow data).
static void vcDataPanel(lgfx::LovyanGFX &D, int x, int y, int w, int h, bool wide) {
  if (vmMonOn) { vcMonPanel(D, x, y, w, h, wide); return; }
  const uint16_t BG = TFT_BLACK, WHITE = TFT_WHITE, GREY = D.color565(150, 155, 165), DG = D.color565(100, 108, 120), CY = D.color565(80, 210, 230), RD = D.color565(215, 40, 40), GN = D.color565(50, 190, 90), OR = D.color565(240, 150, 30), LINE = D.color565(40, 70, 100);
  D.fillRect(x, y, w, h, BG); D.drawRoundRect(x, y, w, h, 6, LINE); D.setTextDatum(lgfx::top_left);
  auto tx = [&](int xx, int yy, const char *s, uint16_t c, const lgfx::IFont *f) { D.setFont(f); D.setTextColor(c, BG); D.drawString(s, xx, yy); };
  const int pad = 10; char a[40], b[48];
  if (vsUi.thirdAt && millis() - vsUi.thirdAt < 3000) {
    snprintf(a, sizeof a, "NOT %s", vcCall.peer().c_str()); tx(x + pad, y + 6, a, RD, &fonts::Font4); tx(x + pad, y + 6 + (wide ? 34 : 30), "speech ignored", RD, &fonts::Font2);
    snprintf(b, sizeof b, "%s is on the channel", vsUi.thirdCall); tx(x + pad, y + h - 22, b, GREY, &fonts::Font2); return;
  }
  if (!vsUi.peerCallOk) { tx(x + pad, y + 6, "who is it?", GREY, &fonts::Font4); tx(x + pad, y + 6 + (wide ? 34 : 30), "call sign in 0.5 s", GREY, &fonts::Font2); return; }
  double la = 0, lo = 0; const bool mine = vsOwnPos(la, lo);
  char pos[40] = ""; if (vsUi.havePos) { if (wide) snprintf(pos, sizeof pos, "%.5f, %.5f", vsUi.peerLat, vsUi.peerLon); else snprintf(pos, sizeof pos, "%.4f,%.4f", vsUi.peerLat, vsUi.peerLon); }
  if (vsUi.havePos && mine) {
    const double km = geoDistKm(la, lo, vsUi.peerLat, vsUi.peerLon), br = geoBearing(la, lo, vsUi.peerLat, vsUi.peerLon);
    geoFmtDist(a, sizeof a, km, true); snprintf(b, sizeof b, "%s  %.0f\xC2\xB0", geoCompass(br), br);
    tx(x + pad, y + 6, a, WHITE, &fonts::Font4);
    if (wide) { vcDeg(D, x + pad, y + 40, b, CY, BG, &fonts::Font4, false); tx(x + pad, y + 70, pos, DG, &fonts::Font0); } else { vcDeg(D, x + w - pad, y + 6, b, CY, BG, &fonts::Font4, true); }       // narrow: the bearing at the right; the position goes at the right of the bottom row, below
  } else if (vsUi.havePos) {
    tx(x + pad, y + 6, "no distance", GREY, &fonts::Font4); tx(x + pad, y + (wide ? 40 : 34), "your GPS has no fix", GREY, &fonts::Font2); if (wide) tx(x + pad, y + 58, pos, DG, &fonts::Font0);
  } else {
    tx(x + pad, y + 6, "no position", GREY, &fonts::Font4); tx(x + pad, y + (wide ? 40 : 34), "their GPS has no fix", GREY, &fonts::Font2);
  }
  if (vsUi.haveSig) { if (wide) snprintf(b, sizeof b, "heard you %d dBm  SNR %+.0f", vsUi.sigRssi, vsUi.sigSnr); else snprintf(b, sizeof b, "heard you %d dBm %+.0f dB", vsUi.sigRssi, vsUi.sigSnr); tx(x + pad, y + h - 22, b, GN, &fonts::Font2); }
  else if (vsUi.sigKnown) tx(x + pad, y + h - 22, "not heard you yet", OR, &fonts::Font2);
  if (!wide && vsUi.havePos) {                                    // narrow: the position on the same row as 'heard you', same size, at the right; fewer decimals if the two would touch
    D.setFont(&fonts::Font2); const int used = (vsUi.haveSig || vsUi.sigKnown) ? (int)D.textWidth(vsUi.haveSig ? b : "not heard you yet") : 0;
    if (used + (int)D.textWidth(pos) + 14 > w - 2 * pad) snprintf(pos, sizeof pos, "%.3f,%.3f", vsUi.peerLat, vsUi.peerLon);
    D.setTextDatum(lgfx::top_right); tx(x + w - pad, y + h - 22, pos, DG, &fonts::Font2); D.setTextDatum(lgfx::top_left);
  }
}
// While hearing the other station the screen is drawn lightly: only the tag, the meter and the info line, straight to the panel in a few ms. The
// radio holds one packet and the gap between two packets is about 50 ms, so a full redraw (50 to 80 ms) made the receiver miss some.
static void drawVoiceLight() {
  const int W = SCREEN_W, n = 32; const uint16_t BG = TFT_BLACK, WHITE = TFT_WHITE, DG = tft.color565(50, 54, 62), GN = tft.color565(50, 190, 90), OR = tft.color565(240, 150, 30);
  { const uint16_t tg = vmMonOn ? tft.color565(100, 60, 200) : GN; tft.fillRoundRect(4, 3, 46, 18, 4, tg); tft.setFont(&fonts::Font2); tft.setTextDatum(lgfx::middle_center); tft.setTextColor(WHITE, tg); tft.drawString(vmMonOn ? "MON" : "RX", 27, 12); }
  vcTags(tft);
  const float level = constrain((vsUi.rssi + 125.0f) / 85.0f, 0.0f, 1.0f), seg = (W - 8 - vlBx0) / (float)n;
  for (int i = 0; i < n; i++) { const float v = (i + 1) / (float)n; const bool on = v <= level; const uint16_t c = on ? (v < 0.3f ? OR : (v < 0.75f ? WHITE : GN)) : DG; tft.fillRect(vlBx0 + (int)(i * seg), vlMy + 3, (int)seg - 2, 8, c); }
  char t[48]; if (vmMonOn) snprintf(t, sizeof t, "%d packets  %.1f s", vsUi.rxGot, vsUi.rxGot * (vl::packetMs(vsRxMode) / 1000.0f)); else snprintf(t, sizeof t, "%s is talking: %d packets", vcCall.peer().c_str(), vsUi.rxGot);
  tft.fillRect(0, vlIy, W, 18, BG); tft.setTextDatum(lgfx::top_left); tft.setTextColor(GN, BG); tft.drawString(t, 8, vlIy);
  if (vlDp) { vcTopRight(tft, W, true); if (vsUi.dataVer != vlPanelVer || millis() - vlPanelAt >= 1500) { vlPanelVer = vsUi.dataVer; vlPanelAt = millis(); vcDataPanel(tft, vlPx, vlPy, vlPw, vlPh, vlWide); } }
  tft.setFont(&lgfx::fonts::Font0); tft.setTextSize(1); tft.setTextDatum(lgfx::top_left);     // the rest of the app draws in the plain font and expects it back
}
// While talking the microphone must be read every 16 ms: a full redraw takes 65 ms on the T-Deck and made it drop a quarter of the speech (measured: 328 of 451 blocks).
// So only the meter and the time line are redrawn often (a few ms, straight to the panel); the whole screen only about once a second.
static void drawVoiceLightTx() {
  // Talking: the loop that reads the microphone has 16 ms per block and must never be held up, so only what changed is drawn (the whole thing took 17 to 23 ms)
  static uint32_t lastCall = 0, lastMask = 0; static int lastSec = -1;
  const uint32_t now = millis(); const bool full = now - lastCall > 1000; lastCall = now;           // the first call of a transmission draws everything
  const int W = SCREEN_W, n = 32; const uint16_t BG = TFT_BLACK, WHITE = TFT_WHITE, DG = tft.color565(50, 54, 62), GN = tft.color565(50, 190, 90), RD = tft.color565(215, 40, 40);
  if (full) {
    tft.fillRoundRect(4, 3, 46, 18, 4, RD); tft.setFont(&fonts::Font2); tft.setTextDatum(lgfx::middle_center); tft.setTextColor(WHITE, RD); tft.drawString("TX", 27, 12);        // the tag and the meter's label are drawn here to
    tft.setTextDatum(lgfx::top_left); tft.setTextColor(WHITE, BG); tft.fillRect(8, vlMy, 34, 14, BG); tft.drawString("MIC", 8, vlMy);
    lastMask = 0; lastSec = -1;
  }
  const float level = vsUi.micPct / 100.0f, seg = (W - 8 - vlBx0) / (float)n;
  uint32_t mask = 0; for (int i = 0; i < n; i++) if ((i + 1) / (float)n <= level) mask |= 1u << i;
  const uint32_t diff = full ? 0xFFFFFFFFu : (mask ^ lastMask);
  for (int i = 0; i < n; i++) if ((diff >> i) & 1) { const float v = (i + 1) / (float)n; const bool on = (mask >> i) & 1; const uint16_t c = on ? (v > 0.9f ? RD : GN) : DG; tft.fillRect(vlBx0 + (int)(i * seg), vlMy + 3, (int)seg - 2, 8, c); }
  lastMask = mask;
  const int sec = (int)(vsUi.talkedMs / 1000);
  if (full || sec != lastSec) { lastSec = sec; char t[48]; snprintf(t, sizeof t, "TALKING  %d:%02d / 0:30", sec / 60, sec % 60);
    tft.fillRect(0, vlIy, W, 18, BG); tft.setFont(&fonts::Font2); tft.setTextDatum(lgfx::top_left); tft.setTextColor(WHITE, BG); tft.drawString(t, 8, vlIy); }
  tft.setFont(&lgfx::fonts::Font0); tft.setTextSize(1); tft.setTextDatum(lgfx::top_left);
}
static void sendScreenshot();                                  // (below) the 'S' byte from the Mac works during a call too: for the pictures in the docs
static void vsHwService() {
  esp_task_wdt_reset(); vsPollKeys(); vcKeepAwake(); { static uint32_t gpsHold = 0;                                                  // the GPS is spoiled while the radio sends: what it says then (and for 1.5 s after) is thrown away, the last live position is kept
    if (vsUi.mode == 1) { while (Serial1.available()) Serial1.read(); gpsHold = millis() + 1500; }
    else if ((int32_t)(millis() - gpsHold) < 0) { while (Serial1.available()) Serial1.read(); }
    else { gpsRead(); double ka, ko; vsOwnPos(ka, ko); } }               // the GPS is read during a call too (the main loop that does it waits for the call); not while sending: the radio spoils it
  while (Serial.available()) { if (Serial.read() == 'S') { render(); sendScreenshot(); } }      // (a full frame first: while hearing only a light one is drawn)
  static uint32_t drawAt = 0;
  // Nothing is redrawn while voice is on the air, either way: the processor cannot do both (a full redraw is about 90 ms). Only the small TX / RX
  // tag is put up, once. Between transmissions the screen is redrawn when something on it changed, and otherwise every 5 s.
  { static int wasMode = 0; static uint32_t wasVer = 0, wasNote = 0, wasRep = 0;
    const int m = vsUi.mode; const uint32_t note = vsUi.noteUntil && (int32_t)(millis() - vsUi.noteUntil) < 0 ? vsUi.noteUntil : 0, rep = vsUi.haveReport ? vsUi.repAt : 0;
    if (m != 0) {
      if (m != wasMode) { const uint16_t c = m == 1 ? tft.color565(215, 40, 40) : tft.color565(50, 190, 90); tft.fillRoundRect(4, 3, 46, 18, 4, c); tft.setFont(&fonts::Font2); tft.setTextDatum(lgfx::middle_center);
        tft.setTextColor(TFT_WHITE, c); tft.drawString(m == 1 ? "TX" : "RX", 27, 12); tft.setFont(&lgfx::fonts::Font0); tft.setTextDatum(lgfx::top_left); }
    } else if (m != wasMode || vsUi.dataVer != wasVer || note != wasNote || rep != wasRep || millis() - drawAt >= 5000) {
      drawAt = millis(); wasVer = vsUi.dataVer; wasNote = note; wasRep = rep; render();
    }
    wasMode = m; }
  {                                                              // failsafes: the session must never be able to hold the unit
    const uint32_t now = millis();
#ifdef BOARD_TDECK
#if KB_LEASE
    if (spkI2cLock && xSemaphoreTake(spkI2cLock, 0) == pdTRUE) { kbLeaseTick(); xSemaphoreGive(spkI2cLock); }        // the keyboard's sleep lease is not renewed by loop() during a session
#endif
    if (vmKeysOkAt && now - vmKeysOkAt > 6000 && !vsEndReq) { vsEndReq = true; Serial.println("voice: FAILSAFE: the keyboard has not answered for 6 s: ending the call"); }
#endif
    if (vsUi.mode != 0 && now - vsUi.since > 45000 && !vsEndReq) { vsEndReq = true; Serial.printf("voice: FAILSAFE: mode %d for %lu s (a transmission is 32 s at most): ending the call\n", vsUi.mode, (unsigned long)((now - vsUi.since) / 1000)); }
#ifdef BOARD_TDECK
    if (now - vsDiagAt >= 5000) { vsDiagAt = now; Serial.printf("voice: diag mode %d for %lu s, keys answered %lu ms ago, space %d back %d, endReq %d, peerHeard %d, rx %d/%d, call state %d, playFinished %d\n", vsUi.mode, (unsigned long)((now - vsUi.since) / 1000), (unsigned long)(vmKeysOkAt ? now - vmKeysOkAt : 0), (int)vsKeys.space, (int)vsKeys.back, (int)vsEndReq, (int)vcCall.peerHeard(), vsUi.rxGot, vsUi.rxTotal, (int)vcCall.state(), (int)vsPlayFinished); }
#endif
  }
  { static bool wasTalking = false; if (vsUi.mode == 1) wasTalking = true; else if (wasTalking) { wasTalking = false; vcCall.talked(millis()); } }          // a long first transmission must not use up the 30 s for hearing the other side: its report comes after it
  if (vsUi.mode != 1) vcTick();                                  // the call's own clock; not while talking, a goodbye would collide with our packets
}
static bool vcInCall() { return vcOnVoice && vcCall.state() == vc::IN_CALL; }
// ---- the monitor: the radio on the voice channel, any station's calls heard and played; nothing is ever sent
static bool vsHwMonOn() { return vmMonOn; }
static bool vsHwNoPtt() { vsPollKeys(); return false; }
static bool vsHwNoSend(const uint8_t *, int) { return false; }
static bool vsHwMonMic() { return false; }
static void vsHwMonNone() {}
static bool vsHwMonBlock(int16_t *) { return false; }
static bool vsHwMonPeerHeard() { return true; }
static void vsHwMonBye(const char *) {}
#ifdef NEURAL_VOICE
#include "neural/neural.h"
#endif
static void voiceMonitor(bool cq = false) {     // cq: the same, but holding SPACE talks to whoever is there; no messages go out
  vc::Params p; p.mhz = S.voiceKHz / 1000.0f; p.sf = S.voiceSf; p.rate = S.voiceRate;
  if (cq) vl::fixVoiceParams(p.sf, p.rate);
  vsKeys = VmKeys(); vsBackSeen = false; vsEndReq = false;
#ifdef BOARD_TDECK
  vmKeysOkAt = 0; vsDiagAt = 0; vsTouchStart();
#endif
  if (!voiceRadioOn(p)) { Serial.println("voice: monitor: the radio would not switch"); voiceRadioOff(); say("Radio would not switch"); return; }
  vcOnVoice = true; vmMonOn = true; vmKeysStart();
  VsHw hw = {vsHwMonMic, vsHwMonNone, vsHwMonBlock, vsHwSpeak, vsHwNoPtt, vsHwService, vsHwMonOn, vsHwEnd, vsHwNoSend, vsHwNoSend, vsHwMonNone, vsHwMonPeerHeard, vsHwMonBye};
  if (cq) {
    hw = {vsHwMicStart, vsHwMicStop, vmBlock, vsHwSpeak, vsHwPtt, vsHwService, vsHwMonOn, vsHwEnd, vsHwSend, vsHwSendStart, vsHwMonNone, vsHwMonPeerHeard, vsHwMonBye};
    hw.myPos = [](double *la, double *lo) -> bool { return vsOwnPos(*la, *lo); };
#ifdef BOARD_TDECK
    if (!vmStart(S.voiceGain)) Serial.println("voice: CQ: the microphone did not start");
#endif
  }
  vsCq = cq;
  const int cpuWas = (int)getCpuFrequencyMhz(); cpuSet(240);
  Serial.printf("voice: %s on %.3f MHz SF%d\n", cq ? "CQ" : "monitor (receive only)", p.mhz, p.sf);
  Serial.printf("voice: monitor starting, internal free %u B, largest block %u B\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
  vsRun(radio, hw, S.call, cq ? "CQ" : "", vl::modeFromRate(p.rate), p.sf, S.voiceDbm, 1.2f, false, true);
#ifdef BOARD_TDECK
  if (cq) vmStop();
#endif
  vsCq = false;
#ifdef BOARD_TDECK
  vsTouchStop();
#endif
  vmKeysStop(); cpuSet(cpuWas < 80 ? 80 : cpuWas);
  vmMonOn = false; vsMonitor = false; vcOnVoice = false; voiceRadioOff();
  tft.setFont(&lgfx::fonts::Font0); tft.setTextSize(1); tft.setTextDatum(lgfx::top_left);
  vsEndReq = false; dirty = true; Serial.println("voice: monitor off");
}
static void voiceSession() {
  const vc::Params p = vcCall.params(); const std::string peer = vcCall.peer();
  vsKeys = VmKeys(); vsBackSeen = false; vsEndReq = false;
#ifdef BOARD_TDECK
  vmKeysOkAt = 0; vsDiagAt = 0;
#endif
#ifdef BOARD_TDECK
  vsTouchStart();
#endif
  { const uint32_t k0 = millis(); const bool kk = vmKeysStart(); Serial.printf("voice: keys %s after %lu ms\n", kk ? "ready" : "NOT ANSWERING (space will not work; the trackball press does)", (unsigned long)(millis() - k0)); }
#ifdef BOARD_TDECK
  const uint32_t m0 = millis(); const bool micOk = vmStart(S.voiceGain); Serial.printf("voice: microphone %s after %lu ms\n", micOk ? "ready" : "DID NOT START", (unsigned long)(millis() - m0));
#endif
  VsHw hw = {vsHwMicStart, vsHwMicStop, vmBlock, vsHwSpeak, vsHwPtt, vsHwService, vsHwOn, vsHwEnd, vsHwSend, vsHwSendStart, vsHwHeard, vsHwPeerHeard, vsHwBye};
  hw.myPos = [](double *la, double *lo) -> bool { return vsOwnPos(*la, *lo); };       // slow data: our position: the live fix, or the last one while the radio is sending
  const int cpuWas = (int)getCpuFrequencyMhz(); cpuSet(240);                                    // Codec2 needs full speed: screenTick, which lowers it after 5 s, does not run during the session
  Serial.printf("voice: session with %s starts (processor was %d MHz, now %d)\n", peer.c_str(), cpuWas, (int)getCpuFrequencyMhz());
  const bool bkp = S.voiceBackup && vl::fitsRealTime(p.sf, p.rate, true);                       // the backup copy only when it keeps up with real time at this SF and rate
  if (S.voiceBackup && !bkp && !vl::isEC(vl::modeFromRate(p.rate)) && !vl::isNeural(vl::modeFromRate(p.rate))) vsNote("Backup copy off: too slow here");    // 2400 EC has no backup copy: it repairs instead
  vsRun(radio, hw, S.call, peer.c_str(), vl::modeFromRate(p.rate), p.sf, S.voiceDbm, 1.2f, bkp);
#ifdef BOARD_TDECK
  vsTouchStop();
#endif
  vmStop(); vmKeysStop(); cpuSet(cpuWas < 80 ? 80 : cpuWas);
  tft.setFont(&lgfx::fonts::Font0); tft.setTextSize(1); tft.setTextDatum(lgfx::top_left);         // the in-call screen used other fonts: back to the plain one the map and the list use
  if (vsEndReq && vcCall.state() == vc::IN_CALL) { vcHost.end(millis(), epochNow()); vcApply(); }          // the user pressed the end key: the goodbye and the way back
  vsEndReq = false; dirty = true; Serial.println("voice: session over");
}
// The in-call screen: the channel, the signal, what is being said, the other side's report.
static void drawVoiceScreen(lgfx::LovyanGFX &D) {
  const int W = SCREEN_W, H = SCREEN_H; const bool wide = !SCREEN_NARROW; const vc::Params &p = vcCall.params();
  const uint16_t BG = TFT_BLACK, WHITE = TFT_WHITE, GREY = D.color565(150, 155, 165), DG = D.color565(50, 54, 62), BLUE = D.color565(24, 96, 200), LB = D.color565(90, 170, 255),
                 CY = D.color565(80, 210, 230), RD = D.color565(215, 40, 40), GN = D.color565(50, 190, 90), OR = D.color565(240, 150, 30), PANEL = D.color565(6, 10, 18);
  D.fillScreen(BG); D.setTextSize(1); D.setFont(&fonts::Font2);
  auto text = [&](int x, int y, const char *t, uint16_t c, int datum) { D.setTextDatum(datum); D.setTextColor(c, BG); D.drawString(t, x, y); };
  const int mode = vsUi.mode; const bool mon = vmMonOn; const char *tag = mon && !vsCq ? "MON" : mon && !mode ? "CQ" : mode == 1 ? "TX" : mode == 2 ? "RX" : "STBY"; const uint16_t tc = mon ? D.color565(100, 60, 200) : mode == 1 ? RD : mode == 2 ? GN : DG;
  D.fillRoundRect(4, 3, 46, 18, 4, tc); D.setTextColor((mode || mon) ? WHITE : GREY, tc); D.setTextDatum(lgfx::middle_center); D.drawString(tag, 27, 12);
  const bool dp = mon || (mode == 2 && vsUi.slowOn);                                  // hearing a sender that sends slow data: layout B (smaller frequency, a data box, no scope)
  text(56, 4, S.call, WHITE, lgfx::top_left); vlTagX = 56 + (int)D.textWidth(S.call) + 10; vcTags(D); if (dp) vcTopRight(D, W, true); else text(W - 4, 4, vcCall.peer().c_str(), CY, lgfx::top_right);
  char t[48]; int x = 6; const int cy = 26;                                     // chips: LoRa, SFn, rate
  const char *chips[3] = {"LoRa", nullptr, nullptr}; char c2[8], c3[8]; snprintf(c2, sizeof c2, "SF%d", mon ? S.voiceSf : p.sf); { const int rr = mon ? (mode == 2 ? vl::modeRate(vsRxMode) : S.voiceRate) : p.rate; if (rr == vl::RATE_2400EC) strcpy(c3, "2400EC"); else if (rr == vl::RATE_NEURAL) strcpy(c3, "NEUR"); else if (rr == vl::RATE_NEURAL_EC) strcpy(c3, "NR EC"); else snprintf(c3, sizeof c3, "%d", rr); } chips[1] = c2; chips[2] = c3;
  for (int i = 0; i < 3; i++) { const int w = (int)D.textWidth(chips[i]) + 14; D.drawRoundRect(x, cy, w, 18, 4, i == 0 ? BLUE : LB); if (i == 0) D.fillRoundRect(x, cy, w, 18, 4, BLUE); D.setTextDatum(lgfx::middle_center); D.setTextColor(WHITE, i == 0 ? BLUE : BG); D.drawString(chips[i], x + w / 2, cy + 9); x += w + 5; }
  text(W - 4, cy + 3, "LoRa Voice (experimental)", GREY, lgfx::top_right);
  const int fy = cy + 24; snprintf(t, sizeof t, "%.3f", mon ? S.voiceKHz / 1000.0f : p.mhz);
  D.setFont((wide && !dp) ? &fonts::Font8 : &fonts::Font6); D.setTextDatum(lgfx::top_left); D.setTextColor(WHITE, BG); D.drawString(t, 8, fy); const int fh = (int)D.fontHeight();
  D.setFont(&fonts::Font2); if (dp && wide) text(8, fy + fh + 2, "MHz", GREY, lgfx::top_left); else text(W - 6, fy + fh - 18, "MHz", GREY, lgfx::top_right);
  vlDp = dp; vlWide = wide;
  if (dp) { if (wide) { vlPx = 254; vlPy = fy; vlPw = W - 6 - vlPx; vlPh = 96; } else { vlPx = 4; vlPy = fy + fh + 4; vlPw = W - 8; vlPh = 62; } vlPanelVer = vsUi.dataVer; vlPanelAt = millis(); vcDataPanel(D, vlPx, vlPy, vlPw, vlPh, wide); }
  // the meter: signal strength of the last packet heard (dBm) or the microphone level while talking
  const int my = dp ? vlPy + vlPh + 6 : fy + fh + 4; const int bx0 = 44, bx1 = W - 8; const int n = 32; const float seg = (bx1 - bx0) / (float)n;
  vlMy = my; vlBx0 = bx0;
  text(8, my, mode == 1 ? "MIC" : "dBm", WHITE, lgfx::top_left);
  const float level = mode == 1 ? vsUi.micPct / 100.0f : constrain((vsUi.rssi + 125.0f) / 85.0f, 0.0f, 1.0f);
  for (int i = 0; i < n; i++) { const float v = (i + 1) / (float)n; const bool on = (mode == 1 || mode == 2 || vsUi.rxGot > 0) ? v <= level : false;
    const uint16_t c = on ? (mode == 1 ? (v > 0.9f ? RD : GN) : (v < 0.3f ? OR : (v < 0.75f ? WHITE : GN))) : DG; D.fillRect(bx0 + (int)(i * seg), my + 3, (int)seg - 2, 8, c); }
  // the scope
#ifdef BOARD_TDECK
  const int sy0 = my + 18, sy1 = H - (vsTouchOn ? 54 : 44);                         // with the END CALL button the line under the graph has to sit above it
#else
  const int sy0 = my + 18, sy1 = H - 44;
#endif
  if (!dp) {
  D.fillRect(6, sy0, W - 12, sy1 - sy0, PANEL); D.drawRect(6, sy0, W - 12, sy1 - sy0, D.color565(40, 70, 120));
  for (int i = 1; i < 4; i++) D.drawFastHLine(6, sy0 + (sy1 - sy0) * i / 4, W - 12, D.color565(20, 30, 46));
  text(10, sy0 + 2, vsUi.traceMic ? "MICROPHONE LEVEL" : "PACKET SIGNAL", D.color565(110, 115, 125), lgfx::top_left);
  }
  if (!dp && vsUi.traceN > 1) { int px = 0, py = 0; for (int i = 0; i < vsUi.traceN; i++) { const float v = vsUi.traceMic ? vsUi.trace[i] / 100.0f : constrain((vsUi.trace[i] + 125.0f) / 85.0f, 0.0f, 1.0f);
      const int xx = 8 + (W - 16) * i / 47, yy = sy1 - 3 - (int)((sy1 - sy0 - 8) * v); if (i) D.drawLine(px, py, xx, yy, mode == 1 ? OR : CY); px = xx; py = yy; } }
  // what is happening, and the report
  const int iy = dp ? my + 20 : sy1 + 4;
  vlIy = iy;
  if (mon && vsCq && vsUi.noteUntil && (int32_t)(millis() - vsUi.noteUntil) < 0) text(8, iy, vsUi.note, OR, lgfx::top_left);
  else if (mon && !(vsCq && mode == 1)) { if (mode == 2) { snprintf(t, sizeof t, "%d packets  %.1f s", vsUi.rxGot, vsUi.rxGot * (vl::packetMs(vsRxMode) / 1000.0f)); text(8, iy, t, GN, lgfx::top_left); } else text(8, iy, vsCq ? "Hold SPACE to call CQ" : "Nothing on the channel", GREY, lgfx::top_left); }
  else if (vsUi.noteUntil && (int32_t)(millis() - vsUi.noteUntil) < 0) text(8, iy, vsUi.note, OR, lgfx::top_left);
  else if (mode == 1) { snprintf(t, sizeof t, "TALKING  %d:%02d / 0:30", (int)(vsUi.talkedMs / 60000), (int)(vsUi.talkedMs / 1000) % 60); text(8, iy, t, WHITE, lgfx::top_left); }
  else if (mode == 2) { snprintf(t, sizeof t, "%s is talking: %d packets", vcCall.peer().c_str(), vsUi.rxGot); text(8, iy, t, GN, lgfx::top_left); }
  else if (vsUi.haveReport && millis() - vsUi.repAt < 30000) {
    const vl::Result &r = vsUi.rep; const bool all = r.got >= r.total; const uint16_t c = !all ? RD : vsUi.margin >= 10 ? GN : vsUi.margin >= 5 ? OR : OR;
    snprintf(t, sizeof t, "%s heard %d of %d, margin %+.0f dB", r.call, r.got, r.total, vsUi.margin); text(8, iy, t, c, lgfx::top_left);
  } else text(8, iy, "Hold SPACE to talk", LB, lgfx::top_left);
#ifdef BOARD_TDECK
  if (vsTouchOn) {
    text(8, H - 22, mon && !vsCq ? "Bksp: stop monitoring" : "SPACE: talk   Bksp: end", GREY, lgfx::top_left);
    D.fillRoundRect(VC_END_X, VC_END_Y, VC_END_W, VC_END_H, 6, D.color565(190, 35, 35)); D.drawRoundRect(VC_END_X, VC_END_Y, VC_END_W, VC_END_H, 6, WHITE);
    D.setTextDatum(lgfx::middle_center); D.setTextColor(WHITE, D.color565(190, 35, 35)); D.drawString(mon ? "HOLD: STOP" : "HOLD: END", VC_END_X + VC_END_W / 2, VC_END_Y + VC_END_H / 2 + 1);
  } else
#endif
  text(W / 2, H - 22, mon && !vsCq ? "Backspace: stop monitoring" : wide ? "Hold SPACE: talk        Backspace: end the call" : "Hold SPACE: talk   Backspace: end", GREY, lgfx::top_center);
  D.setTextDatum(lgfx::top_left);
}
static void voiceCallStation();
static void voiceCallKey() {                                         // V: CQ, or a call to the station selected in the list
  if (!S.voiceOn) { say("LoRa Voice is off: Settings, LoRa Voice"); haptic.play(H_ERROR); return; }
  if (demoMode) { say("Demo mode: no calls"); return; }
  if (!M.callOk()) { refuse(REF_NO_CALL); return; }
  if (vcCall.state() != vc::IDLE) return;
  vcPick = 1; haptic.play(H_CLICK); dirty = true;
}
static void vcPickMove(int d) { const int w = d > 0 ? 1 : 2; if (vcPick != w) { vcPick = w; haptic.play(H_TICK); dirty = true; } }     // up on the knob = up
static void vcPickChoose() {
  const int w = vcPick; vcPick = 0; dirty = true;
  if (w == 1) { haptic.play(H_CLICK); vmCqReq = true; } else if (w == 2) voiceCallStation();
}
static void vcPickKey(uint8_t e) {
  if (!(e & 0x80)) return;
  if ((e & 0x7F) == KEY_ENTER) vcPickChoose(); else if ((e & 0x7F) == KEY_BACKSPACE) { vcPick = 0; haptic.play(H_CLICK); dirty = true; }
}
static void drawVcPick(lgfx::LovyanGFX &D) {
  const int W = SCREEN_W, H = SCREEN_H; const uint16_t BG = TFT_BLACK, GREY = D.color565(150, 155, 165);
  D.fillRect(0, 0, W, H, BG); D.setTextSize(1); D.setTextDatum(lgfx::top_left);
  D.setFont(&fonts::Font4); D.setTextColor(TFT_WHITE, BG); D.drawString("Voice call", 12, 8); D.drawFastHLine(0, 40, W, D.color565(70, 70, 70));
  vc::Params p; p.mhz = S.voiceKHz / 1000.0f; p.sf = S.voiceSf; p.rate = S.voiceRate; vl::fixVoiceParams(p.sf, p.rate);
  char cq[48]; snprintf(cq, sizeof cq, "anyone on %.3f SF%d", p.mhz, p.sf);
  for (int i = 0; i < 2; i++) {
    const int y = 52 + i * 62; const uint16_t c = vcPick == i + 1 ? D.color565(0, 90, 160) : D.color565(30, 30, 30);
    D.fillRoundRect(10, y, W - 20, 54, 8, c); D.setTextColor(TFT_WHITE, c);
    D.setFont(&fonts::Font4); D.drawString(i ? "Call a station" : "CQ call", 22, y + 5);
    D.setFont(&fonts::Font2); D.drawString(!i ? cq : selCall[0] ? selCall : "select a station first", 22, y + 34);
  }
  D.setFont(&fonts::Font2); D.setTextColor(GREY, BG); D.drawString("Enter: choose     Backspace: close", 12, H - 22);
  D.setFont(&lgfx::fonts::Font0);
}
static void voiceCallStation() {
  if (!S.voiceOn) { say("LoRa Voice is off: Settings, LoRa Voice"); haptic.play(H_ERROR); return; }
  if (demoMode) { say("Demo mode: no calls"); return; }
  if (!M.callOk()) { refuse(REF_NO_CALL); return; }
  std::string to = msg::upperStr(selCall);
  if (!selCall[0] || !msg::validCall(to)) { say("Select a station first"); return; }
  if (vcCall.state() != vc::IDLE) return;
  vc::Params p; p.mhz = S.voiceKHz / 1000.0f; p.sf = S.voiceSf; p.rate = S.voiceRate;
  if (vl::fixVoiceParams(p.sf, p.rate)) { char nb[64]; snprintf(nb, sizeof nb, "Too slow for voice: using SF%d %d", p.sf, p.rate); say(nb); }
  if (vcHost.call(to, p, millis(), epochNow())) { haptic.play(H_CLICK); vcApply(); dirty = true; } else say("Cannot call that station");
}
static void vcKey(uint8_t e) {                                       // keys while a voice box is on the screen
  if (!(e & 0x80)) return;
  const uint8_t k = e & 0x7F; const vc::State st = vcCall.state();
  if (st == vc::IDLE) { vcToastUntil = 0; dirty = true; return; }       // any key closes the "call ended" note
  if (k == KEY_ENTER && st == vc::RINGING) { haptic.play(H_CLICK); vcHost.accept(millis(), epochNow()); vcApply(); }
  else if (k == KEY_BACKSPACE) { haptic.play(H_CLICK); if (st == vc::RINGING) vcHost.decline(millis(), epochNow()); else vcHost.end(millis(), epochNow()); vcApply(); }
  dirty = true;
}
static void drawVoiceBox(lgfx::LovyanGFX &D) {
  const vc::State st = vcCall.state(); const bool toast = vcToastUntil && (int32_t)(millis() - vcToastUntil) < 0;
  if (st == vc::IDLE && !toast) return;
  char title[40] = "", l1[48] = "", l2[48] = "", l3[48] = ""; uint16_t edge = TFT_BLUE, bar = D.color565(20, 60, 140);
  const std::string peer = st == vc::IDLE ? vcLastPeer : vcCall.peer(); const vc::Params &p = vcCall.params();
  char chan[40]; if (p.rate == vl::RATE_NEURAL || p.rate == vl::RATE_NEURAL_EC) snprintf(chan, sizeof chan, "%.3f MHz  SF%d  neural%s", p.mhz, p.sf, p.rate == vl::RATE_NEURAL_EC ? " EC" : ""); else if (p.rate == vl::RATE_2400EC) snprintf(chan, sizeof chan, "%.3f MHz  SF%d  2400 EC", p.mhz, p.sf); else snprintf(chan, sizeof chan, "%.3f MHz  SF%d  %d bit/s", p.mhz, p.sf, p.rate);
  switch (st) {
    case vc::CALLING: strcpy(title, "Calling"); snprintf(l1, sizeof l1, "%s", peer.c_str()); snprintf(l2, sizeof l2, "Waiting to be accepted: %d s", vcCall.secondsLeft(millis())); strcpy(l3, "Backspace: cancel"); break;
    case vc::RINGING: strcpy(title, "Voice call"); edge = D.color565(230, 150, 30); bar = D.color565(150, 90, 10); snprintf(l1, sizeof l1, "%s calls by voice", peer.c_str()); snprintf(l2, sizeof l2, "%s  (%d s)", chan, vcCall.secondsLeft(millis())); strcpy(l3, "Enter: accept     Backspace: decline"); break;
    case vc::ACCEPTING: case vc::CONNECTING: strcpy(title, "Connecting"); snprintf(l1, sizeof l1, "%s", peer.c_str()); strcpy(l2, "Setting up the voice channel..."); strcpy(l3, "Backspace: cancel"); break;
    case vc::IN_CALL: strcpy(title, "LoRa Voice (experimental)"); edge = TFT_GREEN; bar = D.color565(16, 104, 40); snprintf(l1, sizeof l1, "In a call with %s", peer.c_str()); strcpy(l2, chan); strcpy(l3, "Starting the voice session..."); break;
    default: strcpy(title, "Voice call"); edge = TFT_RED; bar = D.color565(130, 30, 30); snprintf(l1, sizeof l1, "%s", vc::reasonText(vcLastReason)); snprintf(l2, sizeof l2, "%s", peer.c_str()); strcpy(l3, "any key: close"); break;
  }
#if SCREEN_NARROW
  const int w = std::min(SCREEN_W - 16, 300), h = CARD_TITLE + 88, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
  titledCard(D, x, y, w, h, edge, bar, title);
  cardFont(D, smooth15b(), TFT_WHITE); D.setCursor(x + 14, y + CARD_TITLE + 8); D.print(l1);
  cardFont(D, smooth13(), D.color565(210, 220, 235)); D.setCursor(x + 14, y + CARD_TITLE + 34); D.print(l2);
  cardFont(D, smooth11(), D.color565(170, 180, 195)); D.setCursor(x + 14, y + CARD_TITLE + 62); D.print(l3);
  plainFont(D);
#else
  const int w = std::min(SCREEN_W - 40, 440), h = 120, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
  D.fillRect(x - 3, y - 3, w + 6, h + 6, edge); D.fillRect(x, y, w, h, TFT_BLACK);
  D.setTextSize(2); D.setTextColor(edge, TFT_BLACK); D.setCursor(x + 10, y + 8); D.print(title);
  D.setTextColor(TFT_WHITE, TFT_BLACK); D.setCursor(x + 10, y + 34); D.print(l1);
  D.setTextSize(1); D.setTextColor(0xDEFB, TFT_BLACK); D.setCursor(x + 10, y + 64); D.print(l2);
  D.setTextColor(0xC618, TFT_BLACK); D.setCursor(x + 10, y + 90); D.print(l3);
#endif
}

// The card did not open: read its first sectors to see why (cardcheck.h). The SD library gives raw sectors only through these.
uint8_t ff_sd_initialize(uint8_t pdrv);
static CardFormat probeCard() {
  uint8_t drv = sdcard_init(PIN_SD_CS, &SPI, 4000000); if (drv == 0xFF) return CARD_NO_ANSWER;
  CardFormat f = CARD_NO_ANSWER;
  if (!(ff_sd_initialize(drv) & 0x01)) f = cardFormat([drv](uint32_t sector, uint8_t *b) { return sd_read_raw(drv, b, sector); });   // 0x01: not initialised
  sdcard_uninit(drv); return f;
}
#ifdef BOARD_TDECK
// Off on the T-Deck, whatever is saved or sent from the phone page: parts it lacks (motion sensor, vibration motor) and power saving that is
// not built for it yet (the screen dims and goes off; nothing else sleeps).
static void tdeckLimits() {
  S.gyroHeading = false; S.haptic = false;
  S.gpsPowerOff = false; S.gpsMotion = false; S.rxDuty = false;     // the GPS may sleep (it is the pager's module); the processor may slow to 40 MHz
#ifdef TDECK_MEASURE
  S.slow40 = false;                                                 // the measuring build sets speeds itself
#endif
}
#endif
#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void plogPanicHook(arduino_panic_info_t *info, void *);
#endif
// The big fixed tables, in PSRAM (pstable.h): the stations heard, the motion record and the voice playback ring. 41 KB of internal RAM stay free for Bluetooth and calls.
static void psTablesInit() {
  psClaimAll();   // the tables declared with PsClaim (psbss.h)
  stationsP = (Station (*)[48])psTable(sizeof(Station) * 48);
  motionLogP = new (psTable(sizeof(MotionLog))) MotionLog();
  vsRingP = (int16_t (*)[8192])psTable(sizeof(int16_t) * 8192);
  Serial.printf("tables in PSRAM: stations %s, motion record %s, voice ring %s\n", esp_ptr_external_ram(stationsP) ? "yes" : "NO", esp_ptr_external_ram(motionLogP) ? "yes" : "NO", esp_ptr_external_ram(vsRingP) ? "yes" : "NO");
}
#define HP(tag) Serial.printf("heap %-12s free %u largest %u\n", tag, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL))
#ifdef MEMTRACE   // TEMPORARY, never committed
#include <esp_heap_trace.h>
#include <esp_memory_utils.h>
static const int MT_RECS = 2000;
static void memTraceStart() { static heap_trace_record_t *r = (heap_trace_record_t *)ps_malloc(MT_RECS * sizeof(heap_trace_record_t));
  Serial.printf("MT init %d start %d\n", (int)heap_trace_init_standalone(r, MT_RECS), (int)heap_trace_start(HEAP_TRACE_LEAKS)); }
static void memTraceDump(const char *why) {
  heap_trace_stop();
  const int n = heap_trace_get_count(); uint32_t total = 0; int inside = 0;
  Serial.printf("MT BEGIN %s free %u records %d\n", why, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), n);
  for (int i = 0; i < n; i++) {
    heap_trace_record_t r;
    if (heap_trace_get(i, &r) != ESP_OK || !r.address || !esp_ptr_internal(r.address)) continue;
    total += r.size; inside++;
    Serial.printf("MT %u %08x", (unsigned)r.size, (unsigned)(uintptr_t)r.address);
    for (int k = 0; k < CONFIG_HEAP_TRACING_STACK_DEPTH && r.alloced_by[k]; k++) Serial.printf(" %08x", (unsigned)(uintptr_t)r.alloced_by[k]);
    Serial.println();
    if (!(i & 31)) delay(20);
  }
  static TaskStatus_t t[40]; const int nt = uxTaskGetSystemState(t, 40, nullptr);
  for (int i = 0; i < nt; i++) Serial.printf("MT TASK %s base %08x unused %u internal %d\n", t[i].pcTaskName, (unsigned)(uintptr_t)t[i].pxStackBase, (unsigned)t[i].usStackHighWaterMark, (int)esp_ptr_internal(t[i].pxStackBase));
  Serial.printf("MT END total %u in %d\n", (unsigned)total, inside);
  heap_trace_resume();
}
#endif
void setup() {
  Serial.begin(115200); delay(500);
#ifdef MEMTRACE
  memTraceStart();
#endif
  HP("start"); psTablesInit(); HP("pstables");
  plogInit();
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  set_arduino_panic_handler(plogPanicHook, nullptr);
#endif
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_deinit();                                            // ESP-IDF 5: the call takes a settings struct (idle tasks not watched: to check against the 4.4 build)
  { esp_task_wdt_config_t wc = {}; wc.timeout_ms = 30000; wc.idle_core_mask = 0; wc.trigger_panic = true; esp_task_wdt_init(&wc); }
  esp_task_wdt_add(NULL);                                           // if the main loop stops for 30 s the pager resets itself (and the log survives)
#else
  esp_task_wdt_deinit(); esp_task_wdt_init(30, true); esp_task_wdt_add(NULL);     // if the main loop stops for 30 s the pager resets itself (and the log survives)
#endif
  S = loadSettings();
#ifdef BLE_BOARD
  bleBoot();                                                        // Bluetooth on from the start, if the setting says so
#endif
#ifdef GPS_TIMING
  S.gpsSleep = true;                                        // the measurement needs the GPS to sleep (the T-Deck's default is off)
#endif
#ifdef BOARD_TDECK
  tdeckLimits();
#endif
#if defined(POWER_TEST) || defined(LEAK_TEST)
  S.slow40 = false; S.gpsPowerOff = false;  // these measurement builds set speeds and the GPS themselves, starting as they did before the two were on by default
#endif
#ifdef FORCE_SLOW40
  S.slow40 = true;                          // test builds only: the 40 MHz setting on without the phone page (a pager with no keyboard)
#endif
#ifdef FORCE_GPSOFF
  S.gpsPowerOff = true;                     // test builds only: GPS power off between searches, on without the phone page
#endif
#ifdef FORCE_HEADINGUP
  S.headingUp = true;                       // test builds only: heading-up map on without the keyboard or phone page
#endif
  M.setCall(S.call); msgLoad(); M.restoreTimers(millis()); M.startIds(esp_random());
  HP("msgload"); Wire.begin(PIN_SDA, PIN_SCL, 400000);
  rtcRead();                                // the time the RTC chip kept, until GPS gives a better one
  rstHistBoot();                            // after the clock, so the record has the time
  bool xpOk = boardPowerOn(xp);
#ifdef BOARD_TDECK
  boardTouchSleep();                                         // the touch controller sleeps unless the set-up (touchcal.h) or touch is in use
  touchCalLoad();
#endif
  HP("pre-tft"); tft.init(); HP("tft"); tft.setRotation(PAGER_ROTATION); tft.setBrightness(S.brightness); tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_GREEN, TFT_BLACK); tft.setTextSize(1);
  // the start-up picture, with the version under it: reading the card takes a moment
  drawSplash(tft);
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  if (xpOk) { haptic.begin(xp); haptic.enabled = S.haptic; }
  fb.setPsram(true); fb.setColorDepth(16); fbOk = fb.createSprite(tft.width(), tft.height()) != nullptr;

  spkBeforeUse = [] { speechFinish(xp, true); };
  gaugeFix = gaugeCapacityCheck();                          // before the first battery reading
  chargerTick();
  if (gaugeFix.tried) Serial.printf("battery gauge: design capacity was %d mAh, now %d (%s)\n", gaugeFix.designBefore, gaugeFix.designAfter, gaugeFix.ok ? "corrected" : "FAILED");
  buf = (uint8_t *)heap_caps_malloc(BUFSZ, MALLOC_CAP_SPIRAM);
  bool mounted = boardSdMount();
  if (!buf) { tft.setCursor(2, 2); tft.print("Start-up: no memory for the map buffer"); return; }
  // Without a card, or without maps on it, everything else still works: the screen shows positions only. With no card the card's power and
  // chip-select are left as they are now and never switched (powerApply): switching them off is what once stopped the radio on the shared bus.
  if (!mounted) { SD.end(); cardWhy = probeCard(); boardSdSelectIdle(); noCard = true; Serial.printf("SD card did not open: %s\n", cardWhy == CARD_NO_ANSWER ? "no answer (no card?)" : cardFormatMessage(cardWhy)); }

  const char *cands[] = {"/LoRa_Tracker/Maps", "/maps"};
  String base;
  if (!noCard) for (auto c : cands) if (SD.exists(c)) { base = c; break; }
  String region;
  if (base != "") {
    File r = SD.open(base);
    while (true) { File e = r.openNextFile(); if (!e) break; if (e.isDirectory()) { region = e.name(); e.close(); break; } e.close(); }
    r.close();
  }
  if (region == "") noMaps = true; else root = base + "/" + region;
  haveVector = !noCard && SD.exists(VM_DIR);

  // GPS on Serial1 (38400 baud), keyboard, and the radio (receive only)
  // The GPS sends each second's messages in a burst (about 500 to 600 bytes, 3840 a second on the line). The default 256 byte buffer fills in under
  // a tenth of a second, so data is lost if drawing or reading map tiles keeps the loop busy longer. With the heading-up map on, 7 % of the GPS
  // lines were bad in one drive (1.6 % in an earlier north-up one; the cause is not proven). Set before the port is first opened; it is kept
  // when the port is closed and opened again.
  Serial1.setRxBufferSize(2048);
  HP("pre-gps"); Serial1.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX); HP("gps");
  gpsSendWake();   // wake the GPS if a restart caught it in backup mode (harmless if it is awake)
  delay(300);
  gpsHint();
  keys.begin(); HP("keys");
  radio = boardNewRadio();
  if (radioSetup()) radioOk = true;

  pinMode(PIN_ROT_A, INPUT_PULLUP); pinMode(PIN_ROT_B, INPUT_PULLUP); pinMode(PIN_ROT_PRESS, INPUT_PULLUP);
  kLast = (digitalRead(PIN_ROT_A) << 1) | digitalRead(PIN_ROT_B);
  beacon.movingMs = (uint32_t)S.movingSec * 1000UL; beacon.stationaryMs = (uint32_t)S.stationaryMin * 60000UL; beacon.moveM = S.moveMetres; beacon.smart = S.smartBeacon;
  if (S.autoAtBoot) { autoBeacon = true; beacon.start(millis()); }
  else if (plogRestoreAuto()) { autoBeacon = true; beacon.start(millis()); }
  setupRestore();
  attachInterrupt(PIN_ROT_A, knobIsr, CHANGE); attachInterrupt(PIN_ROT_B, knobIsr, CHANGE);
#ifdef BOARD_TDECK
  ballBegin();
#endif
  if (rstIsCrash((int)esp_reset_reason())) say("Restarted after a crash: see Help, page 3");
#ifdef NO_TRANSMIT
  say("TEST BUILD: transmitting is OFF");
#endif
  creditsLoad(); creditsOn = !noMaps || haveVector; creditsAt = millis();
  creditsOnSplash = creditsOn;
  if (creditsOn) drawCredits(tft);                            // under the start-up picture already on the screen
  if (noMaps && !haveVector && !rstIsCrash((int)esp_reset_reason())) say(noCard ? "No SD card: positions only, no maps" : "No maps on the card: positions only");
  if (noCard && cardWhy != CARD_NO_ANSWER) { say(cardFormatMessage(cardWhy)); noticeUntil = millis() + 20000; }     // a card is there: say what is wrong, long enough to read
  // The start-up sound over the start-up picture, which stays until the sound has finished. Not after a crash or a restart of its own (a fault in a
  // pocket should not announce itself), and with the sound switched off the map comes straight away.
  { const int why = (int)esp_reset_reason();
    if (S.startSound && why != (int)ESP_RST_SW && !rstIsCrash(why)) {
      spkVolume = volumeRegister(S.volume);
      if (clipBegin(xp, (const int16_t *)startupStart, (size_t)(startupEnd - startupStart) / 2)) {
        const uint32_t t0 = millis();
        while (speechOn && millis() - t0 < 5000) { speechPoll(xp); gpsRead(); esp_task_wdt_reset(); delay(5); }      // the GPS is read meanwhile
        speechFinish(xp, true);
        creditsAt = millis();                                 // the map credits' time starts when they can be seen
      }
    } }
  appReady = true;
  render();
#ifdef BOARD_TDECK
  if (!touchCalSaved) touchCalStart(true);                   // the first start: the touch screen must be set up, there is no way round it
#endif
}

// Screenshot: send the off-screen frame buffer (exactly what is on the display) over USB serial.
// Format: "\nSHOT <w> <h>\n" + w*h*2 bytes (RGB565 as stored in the sprite) + "\nEND\n". Triggered by the P key or an 'S' byte from the Mac (tools/screenshot.py).
static void sendScreenshot() {
  if (!fbOk) return;
  const uint8_t *d = (const uint8_t *)fb.getBuffer();
  size_t n = (size_t)fb.width() * fb.height() * 2, off = 0;
  Serial.printf("\nSHOT %d %d\n", (int)fb.width(), (int)fb.height());
  uint32_t t0 = millis();
  while (off < n && millis() - t0 < 8000) {
    size_t w = Serial.write(d + off, min((size_t)512, n - off));
    off += w; if (!w) delay(1);
  }
  Serial.print("\nEND\n");
  haptic.play(H_TICK);
}

// ---- Settings kept in the pager's flash (NVS namespace "pgr-aprs"; not the SD card). Loaded values go through the same checks as the web form. ----
static void saveSettings(const PagerSettings &x) {
  Preferences p; p.begin("pgr-aprs", false);
  char t[2] = {x.table, 0}, y[2] = {x.sym, 0};
  p.putString("call", x.call); p.putString("path", x.path); p.putString("table", t); p.putString("sym", y); p.putString("comment", x.comment); p.putString("comev", String(x.commentEvery)); p.putString("status", x.status); p.putString("stmin", String(x.statusMin)); p.putString("smart", x.smartBeacon ? "1" : "0"); p.putString("bfmt", String(x.beaconFormat)); p.putString("balt", x.sendAltitude ? "1" : "0");
  p.putString("sf", String(x.sf)); p.putString("bw", String(x.bwKHz, 2)); p.putString("freq", String(x.freqMHz, 4)); p.putString("txdbm", String(x.txDbm)); p.putString("moving", String(x.movingSec)); p.putString("stationary", String(x.stationaryMin));
  p.putString("batsnd", x.batSound ? "1" : "0"); p.putString("startsnd", x.startSound ? "1" : "0"); p.putString("msgsnd", String(x.msgSound)); p.putString("vol", String(x.volume));
  
#ifdef BOARD_TDECK
  p.putString("tdgps", "1"); p.putString("tdlp", "1"); p.putString("tdgp1", "1");
#endif
  p.putString("movem", String(x.moveMetres)); p.putString("move200", "1"); p.putString("pwron", "1"); p.putString("mot1", "1"); p.putString("auto", x.autoAtBoot ? "1" : "0"); p.putString("haptic", x.haptic ? "1" : "0");
  p.putString("bright", String(x.brightness)); p.putString("tz", String(x.utcOffset)); p.putString("dst", x.usDst ? "1" : "0"); p.putString("baticon", x.batIcon ? "1" : "0"); p.putString("dim", String(x.dimSec)); p.putString("off", String(x.offSec));
  p.putString("digimov", x.digiMoving ? "1" : "0"); p.putString("bletx", String(x.bleTx)); p.putString("blest", String(x.bleStart)); p.putString("voice", x.voiceOn ? "1" : "0"); p.putString("vkhz", String(x.voiceKHz)); p.putString("vsf", String(x.voiceSf)); p.putString("vdbm", String(x.voiceDbm)); p.putString("vrate", String(x.voiceRate)); p.putString("vbk", x.voiceBackup ? "1" : "0"); p.putString("vgain", String(x.voiceGain)); p.putString("vring", x.voiceRing ? "1" : "0"); p.putString("vauto", x.voiceAuto ? "1" : "0"); p.putString("vallow", x.voiceAllow);
  p.putString("gpssl", x.gpsSleep ? "1" : "0"); p.putString("gpsmv", String(x.gpsMoveSec)); p.putString("gpsst", String(x.gpsStillMin)); p.putString("gpsmo", x.gpsMotion ? "1" : "0"); p.putString("gpsbk", String(x.gpsBackstopMin)); p.putString("slow40", x.slow40 ? "1" : "0"); p.putString("gpsoff", x.gpsPowerOff ? "1" : "0"); p.putString("headup", x.headingUp ? "1" : "0"); p.putString("hgyro", x.gyroHeading ? "1" : "0"); p.putString("ppos", x.predictPos ? "1" : "0"); p.putString("mapterr", String(x.terrain)); p.putString("tedge", x.trailEdge ? "1" : "0"); p.putString("rxd", x.rxDuty ? "1" : "0"); p.end();
}
#ifdef BOARD_TDECK
static void autoBeaconChanged() { if (S.autoAtBoot != autoBeacon) { S.autoAtBoot = autoBeacon; saveSettings(S); } }     // T or the menu: the T-Deck remembers it, so a restart keeps it
#else
static void autoBeaconChanged() {}
#endif
static PagerSettings loadSettings() {
  PagerSettings x; Preferences p; p.begin("pgr-aprs", true);
  std::string err;
  bool ok = settingsLoad([&](const char *k, std::string &v) {       // any field may be missing (settings_core.h)
    if (!p.isKey(k)) return false;
    v = p.getString(k, "").c_str(); return true; }, x, err);
  if (ok) { settingsUpgradeMove(x, p.isKey("move200")); settingsUpgradePower(x, p.isKey("pwron")); settingsUpgradeMotion(x, p.isKey("mot1")); }
#ifdef BOARD_TDECK
  if (ok && !p.isKey("tdgps")) x.gpsSleep = true;           // saved while the T-Deck could not command its GPS, and so with this off: on, once
  if (ok) settingsUpgradeGpsWake(x, p.isKey("tdgp1"));     // once: the old defaults (sleep off, 5 min still) become sleep on, 1 min
  if (ok && !p.isKey("tdlp")) { x.slow40 = true; if (x.dimSec == 60 && x.offSec == 300) { x.dimSec = 30; x.offSec = 60; } }   // once: 40 MHz on; the old default screen times become the T-Deck's
#endif
  p.end();
#ifdef BOARD_TDECK
  if (!ok) { PagerSettings d; d.dimSec = 30; d.offSec = 60; return d; }     // the T-Deck's dimmed screen draws 22 mA more than its dark one
#endif
  return ok ? x : PagerSettings();            // nothing saved yet, or damaged: the defaults
}
#ifdef BOARD_TDECK
// Serial command ?: ask the GPS what it is; nothing is changed on it. First the u-blox
// version request (UBX-MON-VER), and if that is not answered, the one for the other module LilyGO fits (Quectel L76K, $PCAS06,0).
static size_t gpsAsk(const uint8_t *q, size_t n, uint8_t *in, size_t most) {
  while (Serial1.available()) Serial1.read();
  Serial1.write(q, n); Serial1.flush();
  size_t got = 0; uint32_t t0 = millis();
  while (millis() - t0 < 1500) { while (Serial1.available() && got < most) in[got++] = (uint8_t)Serial1.read(); delay(2); esp_task_wdt_reset(); }
  return got;
}
static void gpsIdentify() {
  static uint8_t in[4096]; uint8_t q[8]; ubxFrame(0x0A, 0x04, nullptr, 0, q);
  size_t got = gpsAsk(q, sizeof q, in, sizeof in); bool found = false;
  for (size_t i = 0; i + 8 <= got && !found; i++) {
    if (in[i] != 0xB5 || in[i + 1] != 0x62 || in[i + 2] != 0x0A || in[i + 3] != 0x04) continue;
    size_t len = in[i + 4] | (in[i + 5] << 8); if (len < 40 || i + 8 + len > got) continue;
    uint8_t ca = 0, cb = 0; for (size_t k = i + 2; k < i + 6 + len; k++) { ca += in[k]; cb += ca; }
    if (ca != in[i + 6 + len] || cb != in[i + 7 + len]) continue;
    const char *p = (const char *)in + i + 6; found = true;
    Serial.printf("gps: u-blox answered. software %.30s, hardware %.10s\n", p, p + 30);
    for (size_t at = 40; at + 30 <= len; at += 30) Serial.printf("gps:   %.30s\n", p + at);
  }
  if (!found) {
    Serial.printf("gps: no u-blox answer (%u bytes heard); asking as for an L76K\n", (unsigned)got);
    static const char L76[] = "$PCAS06,0*1B\r\n";
    got = gpsAsk((const uint8_t *)L76, strlen(L76), in, sizeof in - 1); in[got] = 0;
    for (char *line = strtok((char *)in, "\r\n"); line; line = strtok(nullptr, "\r\n")) if (strstr(line, "TXT")) { Serial.printf("gps:   %s\n", line); found = true; }
    if (!found) Serial.printf("gps: no answer to that either (%u bytes heard)\n", (unsigned)got);
  }
  Serial.println("gps: identify done");
}
#endif
static int batNotice = 0;                                 // a battery warning (level) given while the screen was off: shown when it is next on
// ---- Screen timeout: dims, then the backlight goes off. No lock screen: any key or knob turn brings it back at once, showing what was there.
// When the backlight was fully off, that first touch only wakes the screen (a key pressed in a pocket does nothing); when merely dimmed it also acts.
static int screenState = 0;                               // 0 full, 1 dim, 2 off
#ifdef GAUGE_LOG
#include "gaugelog.h"                                  // measurement build only: gauge current log (serial command PG)
#endif
static uint32_t lastActivity = 0;
static void vcKeepAwake() { lastActivity = millis(); }
#ifdef BOARD_TDECK
static void openGroup(int g, int sel);
static int touchCalMenuRow = 0; static bool touchCalFromMenu = false; static uint32_t tcalNoteAt = 0;
static void touchCalLoad() {                                  // at start-up
  Preferences p; p.begin("pgr-aprs", true); String v = p.getString("tcal", ""); p.end();
  TmCal c; if (v.length() && tmUnpack(v.c_str(), c)) { touchCal = c; touchCalSaved = true; }
}
static void touchCalStart(bool first, bool fromMenu) {
  touchCalFromMenu = fromMenu; mainMenu.on = false; tcal.begin(first);
  bool found = false; for (int i = 0; i < 4 && !found; i++) { found = touchWake(); if (!found) delay(150); }
  if (found) touchLive = true; else { tcal.notFound(); tcalNoteAt = millis(); }
  dirty = true; lastActivity = millis();
}
static void touchCalEnd(bool saved) {                         // the set-up is over: keep the result, put the controller back to sleep
  if (saved) { touchCal = tcal.cal; Preferences p; p.begin("pgr-aprs", false); p.putString("tcal", tmPack(touchCal).c_str()); p.end(); touchCalSaved = true; }
  if (touchLive) { boardTouchSleep(); touchLive = false; }
  dirty = true; lastActivity = millis(); creditsAt = millis();     // the map credits, if they are still to be shown, start their time now
  if (touchCalFromMenu) { touchCalFromMenu = false; openGroup(MG_SCREEN, touchCalMenuRow); }
}
static void touchCalEnter() {                                 // Enter or the trackball: Start, Done, or read the notice
  if (tcal.st == TouchCalWizard::POINTS) return;
  bool over = tcal.enter(); dirty = true; if (over) touchCalEnd(tcal.saved);
}
static void touchCalKey(uint8_t e) {
  if (!(e & 0x80)) return; uint8_t k = e & 0x7F;
  if (k == KEY_ENTER) touchCalEnter();
  else if (k == KEY_BACKSPACE) { if (tcal.notNow()) touchCalEnd(false); }
  else if (keyLookup(k).ch == 'r') { tcal.redo(); dirty = true; }
}
static void touchCalTick() {                                  // every pass while the set-up is on
  lastActivity = millis();                                    // the screen stays on
  if (tapMarkOn && millis() - tapMarkAt > 400) { tapMarkOn = false; dirty = true; }       // the ring is over
  if (tcal.st == TouchCalWizard::NOTFOUND) { if (millis() - tcalNoteAt > 4000) { tcal.enter(); touchCalEnd(false); } return; }
  TmPt r; if (!touchLive || touchPoll(r) != 2) return;
  const TmCal rough = tmFactoryCal();                         // good enough to find a button or tell a stray touch; the fresh fit is used on the last screen
  { TmPt m = (tcal.st == TouchCalWizard::RESULT ? tcal.cal : rough).map(r.x, r.y); tapMarkSet(m.x, m.y); }
  if (tcal.st == TouchCalWizard::POINTS) { tcal.touched(r, rough); dirty = true; return; }
  TcRect a, b; tcalButtons(a, b);
  TmPt p = (tcal.st == TouchCalWizard::RESULT ? tcal.cal : rough).map(r.x, r.y);
  if (a.has(p)) touchCalEnter();
  else if (tcal.st == TouchCalWizard::INTRO && !tcal.first && b.has(p)) { if (tcal.notNow()) touchCalEnd(false); }
  else if (tcal.st == TouchCalWizard::RESULT && b.has(p)) { tcal.redo(); dirty = true; }
}
#endif
#ifdef BOARD_TDECK
static PocketLock pocket;                                    // engaged whenever the screen goes off, or from the menu (pocketlock.h)
#endif
static long asleepSum = 0; static int asleepN = 0, asleepAvg = 0; static bool asleepHave = false; static int asleepMin = 0, asleepMax = -32768, asleepUsbSkipped = 0;   // battery current sampled while the backlight was off
// Power items, switched while the screen is off. The P serial command turns each off or on to measure what it saves.
static bool setupMode = false;
#ifdef BOARD_TDECK
static bool pwrPanel = true, pwrSd = false;                  // the T-Deck sleeps the panel with the screen off; the card and the processor stay awake
static bool pwrGps = true, pwrSleep = true;                  // pwrSleep: the T-Deck's own light sleep (tdeckSleepOnce)
#else
static bool pwrPanel = true, pwrSd = true;                  // true = this saving is active
static bool pwrGps = true, pwrSleep = true;                 // pwrSleep: light sleep between events while the screen is off
#endif
static uint32_t nmeaOk[2] = {0, 0}, nmeaBad[2] = {0, 0};           // GPS lines read, [0] at 80 MHz or more, [1] below (PW prints them)
static uint32_t gpsWinBytes = 0;                                       // characters the GPS has sent during this wake-up (for the GPS window log)
static uint32_t lastGpsByte = 0;                                  // when the GPS last sent a character (light sleep waits until it has been quiet a moment)
#ifdef GPS_MODES
// GPS modes test build (env:gpsmodes), see the block "GPS modes" further down. In modes B and C the GPS stays on and sends one burst of sentences a second; the
// processor naps between bursts and is awake only around each one: the nap ends GM_LEAD_MS before the next burst is due (bursts are 1 s apart, found from the
// start of the last one), and the processor stays awake until the burst has been read.
static uint32_t gmBurstAt = 0, gmFixMs = 0; static int gmMode = 0;
static const uint32_t GM_PERIOD_MS = 1000, GM_LEAD_MS = 120, GM_QUIET_MS = 60;
static bool gmQuietNow() {
  const uint32_t now = millis();
  if (gmMode < 1 || gmMode > 2) return now - lastGpsByte > 400;
  if (!gmBurstAt || now - lastGpsByte > 3000) return false;                   // no bursts seen lately: stay awake until they are
  return now - lastGpsByte >= GM_QUIET_MS && (int32_t)(gmBurstAt + GM_PERIOD_MS - GM_LEAD_MS - now) > 10;
}
static uint64_t gmNapUs() {
  if (gmMode < 1 || gmMode > 2) return 1000000ULL;
  int32_t d = (int32_t)(gmBurstAt + GM_PERIOD_MS - GM_LEAD_MS) - (int32_t)millis();
  return d < 10 ? 10000ULL : d > 1000 ? 1000000ULL : (uint64_t)d * 1000ULL;
}
static void gmWakeStart(); static void gmWindowEnd(bool got); static void gmPoll();
#endif
// Position and time hint: after a power-up the receiver starts with an empty head. Tell it roughly where it is (the last saved fix) and the time (from the RTC), and it finds the sky faster.
static void ubxSend(const uint8_t *f, size_t n) { Serial1.write(f, n); }
// Development check: ask the receiver whether it took each hint (it answers only after CFG-NAVSPG-ACKAIDING is switched on) and keep
// the answers for PW. Waits up to about 1.5 s per message at start-up, three tries each. Set to 0 to just send the hints, as before.
#define GPS_HINT_CHECK 1
#if GPS_HINT_CHECK
struct HintRes { int tries = 0; int type = -1, info = -1; uint32_t ms = 0; };      // type: -1 no answer, 0 not used, 1 accepted
#ifdef BOARD_TDECK
static uint32_t tdWakeHints = 0, tdWakeTimeOk = 0, tdWakePosOk = 0;     // the hints given after wakes (gpsWakeHint)
#endif
static HintRes hintPos, hintTime; static int hintAckOn = -1; static bool hintHavePos = false, hintHaveTime = false;
// Send one message and read the receiver's output until the wanted answer arrives or 1.5 s pass.
template <class F> static bool gpsAsk(const uint8_t *f, size_t n, F wanted) {
  UbxScan sc; ubxSend(f, n); uint32_t t0 = millis();
  while (millis() - t0 < 1500) { while (Serial1.available()) if (sc.feed((uint8_t)Serial1.read()) && wanted(sc)) return true; delay(2); }
  return false;
}
static void gpsAskHint(const uint8_t *f, size_t n, uint8_t msgType, HintRes &r) {
  uint32_t t0 = millis();
  for (r.tries = 1; r.tries <= 3; r.tries++) {
    if (gpsAsk(f, n, [&](const UbxScan &s) { if (!ubxIsMgaAck(s, msgType)) return false; r.type = s.pl[0]; r.info = s.pl[2]; return true; }) && r.type == 1) break;
    esp_task_wdt_reset();
  }
  if (r.tries > 3) r.tries = 3;
  r.ms = millis() - t0;
}
static void gpsHintLine(const char *name, bool have, const HintRes &r) {
  static const char *const WHY[7] = {"accepted", "it does not know the time yet", "message version not supported", "wrong message size", "could not store it", "not ready", "unknown message type"};
  if (!have) Serial.printf("GPS hint %s: not sent (nothing to send)\n", name);
  else if (r.type < 0) Serial.printf("GPS hint %s: NO ANSWER after %d tries (%lu ms)\n", name, r.tries, (unsigned long)r.ms);
  else Serial.printf("GPS hint %s: %s (code %d: %s), try %d, %lu ms\n", name, r.type == 1 ? "ACCEPTED" : "NOT USED", r.info, (r.info >= 0 && r.info < 7) ? WHY[r.info] : "?", r.tries, (unsigned long)r.ms);
}
static void gpsHintReport() {
  Serial.printf("GPS acknowledgments: %s\n", hintAckOn == 1 ? "switched on" : (hintAckOn == 0 ? "REFUSED" : "no answer"));
  gpsHintLine("position", hintHavePos, hintPos); gpsHintLine("time", hintHaveTime, hintTime);
#ifdef BOARD_TDECK
  Serial.printf("GPS hints after wakes: %lu given; time accepted %lu, position accepted %lu\n", (unsigned long)tdWakeHints, (unsigned long)tdWakeTimeOk, (unsigned long)tdWakePosOk);
#endif
}
#endif
static void gpsHint() {
  if (demoMode) return;
  Preferences p; p.begin("pgr-aprs", true); bool have = p.isKey("hlat") && p.isKey("hlon"); int32_t la = p.getInt("hlat", 0), lo = p.getInt("hlon", 0); p.end();
  uint8_t f[40];
#if GPS_HINT_CHECK
  { size_t n = ubxAckAidingOn(f); for (int k = 0; k < 3 && hintAckOn != 1; k++) gpsAsk(f, n, [](const UbxScan &s) { int a = ubxValsetAnswer(s); if (a < 0) return false; hintAckOn = a; return true; }); esp_task_wdt_reset(); }
  hintHavePos = have;
  if (have) gpsAskHint(f, ubxMgaPos(la, lo, 10000000UL, f), 0x01, hintPos);   // the saved fix, told to be good to 100 km so a long trip since then does no harm
  uint32_t t = utcNow(); hintHaveTime = t > 1700000000UL;
  if (hintHaveTime) gpsAskHint(f, ubxMgaTime(t = utcNow(), 5, f), 0x10, hintTime);    // the RTC time, good to a few seconds
  gpsHintReport();
#else
  if (have) ubxSend(f, ubxMgaPos(la, lo, 10000000UL, f));   // the saved fix, told to be good to 100 km so a long trip since then does no harm
  uint32_t t = utcNow();
  if (t > 1700000000UL) ubxSend(f, ubxMgaTime(t, 5, f));    // the RTC time, good to a few seconds
#endif
}
#ifdef BOARD_TDECK
// After a sleep the T-Deck tells the GPS the time and about where it is: the module has no clock crystal here, so it is not expected to keep
// time while asleep, and the processor's clock (set from the GPS, running since) does. By a window, with this missing, wakes that should have taken
// seconds took 13 to 180 s or found nothing (that this is the reason is not yet shown). PW prints how the last hints were received.
static double wakeLat = 999, wakeLon = 999;
#ifdef GPS_TIMING
static bool gtHintsOn = true;                               // measurement build: every other wake-up gets no hints (see the GPS timing block below)
#endif
static void gpsWakeHint() {
#ifdef GPS_TIMING
  if (!gtHintsOn) return;
#endif
  if (demoMode || wakeLat > 900 || utcNow() < 1700000000UL) return;
  uint8_t f[40]; ubxSend(f, ubxAckAidingOn(f)); tdWakeHints++;
  auto ask = [&](size_t n, uint8_t type, HintRes &r) {                       // one try each: a lost answer must not hold the loop for long
    uint32_t t0 = millis(); r = HintRes(); r.tries = 1;
    gpsAsk(f, n, [&](const UbxScan &s) { if (!ubxIsMgaAck(s, type)) return false; r.type = s.pl[0]; r.info = s.pl[2]; return true; });
    r.ms = millis() - t0; esp_task_wdt_reset(); return r.type == 1;
  };
  hintHaveTime = true; if (ask(ubxMgaTime(utcNow(), 3, f), 0x10, hintTime)) tdWakeTimeOk++;
  hintHavePos = true; if (ask(ubxMgaPos((int32_t)lround(wakeLat * 1e7), (int32_t)lround(wakeLon * 1e7), 1000000UL, f), 0x01, hintPos)) tdWakePosOk++;      // good to 10 km
}
#endif
static void gpsPosSave() {                                  // remember where we are, but rarely: after a move of 3 km or more, never more often than every 10 minutes
  static double sLat = 999, sLon = 999; static uint32_t at = 0;
  if (demoMode || !gps.fix.valid || gps.fix.sats < 4) return;
  if (at && millis() - at < 600000UL) return;
  if (sLat < 900 && geoDistKm(sLat, sLon, gps.fix.lat, gps.fix.lon) < 3.0) return;
  Preferences p; p.begin("pgr-aprs", false); p.putInt("hlat", (int32_t)lround(gps.fix.lat * 1e7)); p.putInt("hlon", (int32_t)lround(gps.fix.lon * 1e7)); p.end();
  sLat = gps.fix.lat; sLon = gps.fix.lon; at = millis();
}
// A small event log kept in memory (serial command PW prints it): what the power code did and when. It survives as long as the app keeps running,
// so after a pager that "would not wake" is plugged in, the log shows what happened while it was asleep.
struct PEv { uint32_t ms; char tag; int a, b; };
// The log lives in RTC memory, which survives a watchdog or software reset (not a power loss or the RST button), so after the pager has reset itself
// the log still shows what it was doing just before. Each start adds an 'R' entry with the reset reason (1 power-on, 2 RST button, 3 software, 4 crash,
// 5 interrupt watchdog, 6 task watchdog, 9 brown-out).
struct BEv { uint32_t ms, utc; char tag; uint8_t a; uint16_t b; uint32_t c; uint16_t d, e; };
static const int BLOG_N = 128, GLOG_N = 96;
struct GInfo { uint8_t mot[4]; uint16_t movedM, nextS; };     // beside each GPS window entry: motion reports since the previous one (tilt, significant,
                                                             // steps, motion detect), metres from the previous fix (65535 = nothing to compare), sleep chosen
struct PRst { uint32_t bootMs, upMs; int reason, stage; int mv, tc10; };                       // upMs: how long the run that ended had been up; stage: the code stage it was in
struct PLogStore { uint32_t magic; int n; PEv buf[96]; uint32_t stage, stageMs, beats; int pins; PRst rst[8]; int rstN; uint32_t gpsWakes; uint32_t panics, pPc, pA0, pSp, pCore, pExc, pMs, pStack[8]; uint32_t cadTimeouts, cadMs, cadIrq; int cadStart, cadBusy, cadReinit, autoOn, autoRestores; BEv blog[BLOG_N], glog[GLOG_N]; int bN, gN; uint32_t bSent, bBusy, bFail, bNoFix, gFix, gNoFix; GInfo ginfo[GLOG_N]; };   // stage: where the code was when the last marker was written
static RTC_NOINIT_ATTR PLogStore plogRtc;
// What the chip was doing when a watchdog or crash reset hit: the panic handler is wrapped (link option -Wl,--wrap=esp_panic_handler in platformio.ini) so the
// interrupted program counter, return address, stack pointer and a few code addresses found on the stack go into RTC memory before the normal handler runs.
// Serial command PW prints them; look the addresses up with the toolchain's addr2line against the matching firmware.elf.
#if ESP_ARDUINO_VERSION_MAJOR >= 3
// Arduino-ESP32 3.x wraps the panic handler itself and offers a hook instead: it gives the core, the cause as text, the interrupted address and an unwound backtrace.
// Stored in the same fields as before: pPc = interrupted address, pA0 = first return address, pStack = the next return addresses. pSp and pExc have no equivalent (0).
static void IRAM_ATTR plogPanicHook(arduino_panic_info_t *info, void *) {
  if (info && plogRtc.magic == 0x504C4F4E) {
    plogRtc.panics++; plogRtc.pCore = info->core; plogRtc.pExc = 0; plogRtc.pMs = millis();
    plogRtc.pPc = (uint32_t)(uintptr_t)info->pc; plogRtc.pSp = 0; plogRtc.pA0 = info->backtrace_len > 1 ? info->backtrace[1] : 0;
    for (int i = 0; i < 8; i++) plogRtc.pStack[i] = (unsigned)(i + 2) < info->backtrace_len ? info->backtrace[i + 2] : 0;
  }
}
#else
extern "C" void __real_esp_panic_handler(panic_info_t *info);
extern "C" void IRAM_ATTR __wrap_esp_panic_handler(panic_info_t *info) {
  if (info && plogRtc.magic == 0x504C4F4E) {
    const uint32_t *f = (const uint32_t *)info->frame;
    plogRtc.panics++; plogRtc.pCore = info->core; plogRtc.pExc = (uint32_t)info->exception; plogRtc.pMs = millis();
    plogRtc.pPc = (uint32_t)(uintptr_t)info->addr;
    for (int i = 0; i < 8; i++) plogRtc.pStack[i] = 0;
    if (f) {
      plogRtc.pA0 = f[3]; plogRtc.pSp = f[4];
      if (f[4] >= 0x3FC80000u && f[4] < 0x3FD00000u) {                        // stack in internal RAM: collect up to 8 words that look like code addresses
        const uint32_t *w = (const uint32_t *)f[4]; int k = 0;
        for (int i = 0; i < 160 && k < 8; i++) { uint32_t v = w[i]; if ((v >= 0x42000000u && v < 0x44000000u) || (v >= 0x40370000u && v < 0x403E0000u)) plogRtc.pStack[k++] = v; }
      }
    }
  }
  __real_esp_panic_handler(info);
}
#endif
#define plogBuf plogRtc.buf
#define plogN plogRtc.n
static inline void pstage(uint32_t st) { plogRtc.stage = st; plogRtc.stageMs = millis(); }   // 1 arming wake sources, 2 about to sleep, 3 woke, 4 pins restored, 5 loop pass started, 6 received packets, 7 screen/GPS (30 screen, 31 gyro, 32 heading, 33 GPS health, 34 position save, 35 GPS wake, 36 motion, 37 GPS duty, 38 following, 39 haptic, 40 GPS screen, 41 credits, 42-45 clock + battery; the number is the call about to run) duty, 8 keyboard check, 9 auto beacon, 10 message queue (19-24 inside a transmission: 19 beacon start, 20 listening, 21 listened, 22 transmitting, 23 sent, 24 done), 11 message screens, 12 redraw
static bool plogSleepOpen = false; static uint32_t plogTimerWakes = 0;
static void plog(char tag, int a = 0, int b = 0) { PEv &e = plogBuf[plogN % 96]; e.ms = millis(); e.tag = tag; e.a = a; e.b = b; plogN++; plogSleepOpen = (tag == 's'); }
static uint32_t bootPrevStage = 0, bootPrevMs = 0;          // from RTC memory, for the restart history: valid after a crash restart
// Every start adds a record to flash. How long the run before lasted: after a crash from RTC memory; otherwise from the note this run
// leaves in flash after 1 minute and then every 10 (so "at least").
static void rstHistBoot() {
  Preferences p; p.begin("pgr-rst", false);
  if (p.getBytes("hist", &rstHist, sizeof rstHist) != sizeof rstHist || !rstValid(rstHist)) rstClear(rstHist);
  int why = (int)esp_reset_reason(); uint32_t ran = p.getUShort("ran", 0);
  if (rstIsCrash(why) && bootPrevMs / 60000UL > ran) ran = bootPrevMs / 60000UL;
  rstAdd(rstHist, utcNow(), why, rstIsCrash(why) ? (int)bootPrevStage : 0, ran);
  p.putBytes("hist", &rstHist, sizeof rstHist); p.putUShort("ran", 0); p.end();
}
static void rstHistAlive() {                                  // every pass
  static uint32_t next = 60000UL;
  if (millis() < next) return;
  Preferences p; p.begin("pgr-rst", false); p.putUShort("ran", (uint16_t)std::min<uint32_t>(millis() / 60000UL, 65535)); p.end();
  next = millis() + 600000UL;
}
static void rstHistPrint() {
  Serial.printf("restart history (flash): %u starts, %u crashes\n", (unsigned)rstHist.starts, (unsigned)rstHist.crashes);
  for (int i = 0; i < rstHist.count; i++) { const RstRec &e = rstGet(rstHist, i); LocalTime c = clockBreak(e.utc);
    Serial.printf("  %02d/%02d %02d:%02d UTC  reason %u %s, stage %u, run before %u min\n", c.month, c.day, c.hour, c.min, e.reason, rstName(e.reason), e.stage, e.ranMin); }
}
static void plogInit() {                                    // at start-up: keep the log if the RTC memory still holds one, then note why we restarted
  if (plogRtc.magic != 0x504C4F4E || plogRtc.n < 0) { memset(&plogRtc, 0, sizeof plogRtc); plogRtc.magic = 0x504C4F4E; }
  bootPrevStage = plogRtc.stage; bootPrevMs = plogRtc.stageMs;
  { PRst &r = plogRtc.rst[plogRtc.rstN % 8]; r.reason = (int)esp_reset_reason(); r.stage = (int)plogRtc.stage; r.upMs = plogRtc.stageMs; r.mv = batLastMv; r.tc10 = batLastTc10; r.bootMs = 0; plogRtc.rstN++; }   // never overwritten by ordinary entries
  plog('R', (int)esp_reset_reason(), (int)plogRtc.stage);
}
// Beacon log: 'B' a beacon was tried (a: 0 sent, 1 channel busy, 2 radio failed; b: satellites), 'N' one was due or asked for with no GPS fix
// (a: 1 = by auto beacon), 'G' the gyro saw a turn and woke the GPS (a: degrees), 'X' no turn beacon came of it (a: 1 no fix in time, 0 no turn in the GPS course), 'M' a movement woke the GPS from its long sleep (a: 1 tilt, 2 significant motion, 4 step, 8 motion detect, 16 any motion, added), 'F' the first fix since this start (b: satellites). GPS log, one entry per wake window while the screen is off:
// 'W' (a: 1 = fresh fix, 0 = gave up; b: seconds awake; third number: characters received from the GPS, 0 = it sent nothing; fourth: extra wake-ups needed; fifth: ms until data arrived, 0 = none seen). Kept apart from the event log so its routine entries cannot push these out.
static void blogPut(BEv *ring, int size, int &n, char tag, int a, int b) { BEv &e = ring[n % size]; e.ms = millis(); e.utc = utcNow(); e.tag = tag; e.a = (uint8_t)a; e.b = (uint16_t)b; e.c = tag == 'W' ? gpsWinBytes : 0; e.d = 0; e.e = 0; n++; }
static void blogBeacon(char tag, int a) {
  if (tag == 'B') { if (a == 0) plogRtc.bSent++; else if (a == 1) plogRtc.bBusy++; else plogRtc.bFail++; }
  else if (tag == 'N') plogRtc.bNoFix++;
  blogPut(plogRtc.blog, BLOG_N, plogRtc.bN, tag, a, gps.fix.sats);
}
static void gpsWinInfo(int moved, uint32_t nextMs);          // fills in the GInfo beside the newest GPS window entry
static void gpsWinLogWake(struct BEv &e);                  // fills in this wake-up's retry count and time to first data
static void blogGpsWindow(bool gotFix, uint32_t awakeMs) {
  if (gotFix) plogRtc.gFix++; else plogRtc.gNoFix++;
  blogPut(plogRtc.glog, GLOG_N, plogRtc.gN, 'W', gotFix, (int)(awakeMs / 1000));
  gpsWinLogWake(plogRtc.glog[(plogRtc.gN - 1) % GLOG_N]);
}
static void blogPrint(const char *name, const BEv *ring, int size, int n) {
  int k = n < size ? n : size;
  Serial.printf("%s: %d entries, %d shown\n", name, n, k);
  for (int i = n - k; i < n; i++) { const BEv &e = ring[i % size]; LocalTime c = clockBreak(e.utc); Serial.printf("  %9lu ms  %02d:%02d:%02d UTC  %c  %d %d %lu\n", (unsigned long)e.ms, c.hour, c.min, c.sec, e.tag, e.a, e.b, (unsigned long)e.c); if (e.tag == 'W') { const GInfo &g = plogRtc.ginfo[i % size]; Serial.printf("    rewakes %u, first data after %u ms; motion since the last window: tilt %u, significant %u, steps %u, detect %u (255 = that many or more); moved ", e.d, e.e, g.mot[0], g.mot[1], g.mot[2], g.mot[3]);
      if (g.movedM == 65535) Serial.print("?"); else Serial.printf("%u m", g.movedM); Serial.printf("; then sleeps %u s\n", g.nextS); } esp_task_wdt_reset(); }
}
// Auto beacon comes back after a crash (4) or watchdog (5, 6, 7) restart if it was on. At most AUTO_RESTORE_MAX times in a row, so a pager stuck
// in a crash loop cannot keep transmitting; the count clears after 30 minutes without a restart. Power-on, RST and "restart" never restore it.
static const int AUTO_RESTORE_MAX = 3;
static bool plogRestoreAuto() {
  int why = (int)esp_reset_reason();
  if (why < 4 || why > 7) { plogRtc.autoOn = 0; plogRtc.autoRestores = 0; return false; }
  if (plogRtc.autoOn != 1 || plogRtc.autoRestores >= AUTO_RESTORE_MAX) return false;
  plogRtc.autoRestores++; plog('A', why, plogRtc.autoRestores);
  return true;
}
static bool lightSlept = false;                              // the processor light-slept while the screen was off: the display's bus needs a full re-init on wake
static int pinBits() { return digitalRead(PIN_LORA_IRQ) | (digitalRead(PIN_KB_INT) << 1) | (digitalRead(PIN_ROT_PRESS) << 2) | (digitalRead(PIN_ROT_A) << 3) | (digitalRead(PIN_ROT_B) << 4) | (digitalRead(PIN_GPS_RX) << 5); }
static bool aSd = false, aPanel = false, aGps = false;     // what is applied right now
// GPS while the screen is off: it sleeps (backup mode, about 0.03 mA) and wakes every minute for a fix, then sleeps again. It stays powered, so it keeps
// its satellite data and wakes hot. While the screen is on it runs all the time. Wake-up is any byte sent to it.
static const uint32_t GPS_ON_MIN_MS = 6000;      // stay awake at least this long for a fresh fix; when to give up: gpsAwakeLimit() in gpsduty.h
static bool gpsSleeping = false; static uint32_t gpsWakeAt = 0, gpsOnAt = 0, gpsEpochAtOn = 0, gpsIntervalMs = 60000;
#ifdef GAUGE_LOG
static uint8_t glGpsState() { return gpsSleeping ? (gps.fix.valid ? 3 : 2) : (gps.fix.valid ? 1 : 0); }
#endif
static int gpsMisses = 0;                                              // wake-ups in a row without a fresh fix
static bool gpsHeld = false;                                           // T-Deck: kept on because it is moving
static bool gpsAwaiting = false; static uint32_t gpsSentAt = 0;        // woken, no answer yet; when the wake bytes last went out
static int gpsRewakes = 0; static uint32_t gpsFirstDataMs = 0;         // this wake-up: retries needed, and ms until data arrived (0 = none)
static GpsAdaptive gpsAd;                                              // adaptive wake interval, see src/gpsduty.h (settings: moving seconds, still minutes)
static void gpsWinInfo(int moved, uint32_t nextMs) {
  static uint32_t seen[4] = {0, 0, 0, 0};
  GInfo &g = plogRtc.ginfo[(plogRtc.gN - 1) % GLOG_N];
  for (int k = 0; k < 4; k++) { uint32_t d = motionCount[k] - seen[k]; seen[k] = motionCount[k]; g.mot[k] = (uint8_t)std::min<uint32_t>(d, 255); }
  g.movedM = moved < 0 ? 65535 : (uint16_t)moved; g.nextS = (uint16_t)std::min<uint32_t>(nextMs / 1000, 65535);
}
static void gpsWinLogWake(BEv &e) { e.d = (uint16_t)gpsRewakes; e.e = (uint16_t)std::min<uint32_t>(gpsFirstDataMs, 65535); }
// Switching the GPS supply off ("gpsPowerOff"): in the leak test the GPS in backup mode drew 7.7 mA more than with its supply off (why is not
// known). Its backup supply (V_BCKP, from the always-powered clock supply) stays on and keeps the satellite data and time, so it can start
// "hot". With the supply off its lines must not be driven (u-blox hardware backup mode): all three are released.
static bool gpsRailOff = false;
#ifdef GPS_LEAK
static int lkVar = 0; static uint32_t lkIvMs = 0;          // env:gpsleak: which way the GPS is put to sleep in this block, the window spacing it forces (0 = normal) and how many windows it was still talking after the command, counted by lkTalked() (see "GPS leak hunt" below)
static void lkWindowEnd(bool got); static void lkTalked();
#endif
static void gpsPowerCut() {
  Serial1.flush(); Serial1.end();
  boardGpsPowerCut(xp); gpsRailOff = true;
}
static void gpsPowerRestore() { boardGpsPowerRestore(xp); gpsRailOff = false; }
#ifdef GPS_TIMING
// MEASUREMENT BUILD ONLY (env:tdeck_gpstiming, -DGPS_TIMING): how long does a GPS wake-up take to give a fix, with and without the time and position
// hints, and after short and long sleeps? GPS sleep is switched on at every start; every other wake-up is given NO hints (the others get them as in the
// normal build), so both kinds meet the same sky and the same hours. One row per wake-up, kept in RAM (a restart loses them); USB command PK prints the
// rows and a summary. ms to data: the first bytes from the GPS; ms to fix: the first fresh valid fix (measured every pass, so about 0.5 s apart while the
// processor naps); a window gives up after gpsAwakeLimit() with no fix.
struct GtRow { uint32_t sleptMs, dataMs, fixMs; uint8_t hints, got, timeOk, posOk, sats, rewakes; };
static const int GT_MAX = 500; static GtRow gtRows[GT_MAX]; static int gtN = 0;
static uint32_t gtBackupAt = 0, gtFixMs = 0, gtWake = 0, gtT0 = 0, gtP0 = 0, gtSlept = 0; static bool gtOpen = false;
static void gtWakeStart() {                                 // at every GPS wake-up
  gtWake++; gtHintsOn = (gtWake % 2) == 0; gtOpen = true; gtFixMs = 0; gtT0 = tdWakeTimeOk; gtP0 = tdWakePosOk;
  gtSlept = gtBackupAt ? millis() - gtBackupAt : 0;
}
static void gtWindowEnd(bool got) {                         // when the window closes (the GPS goes back to sleep)
  if (gtOpen && gtN < GT_MAX) gtRows[gtN++] = {gtSlept, gpsFirstDataMs, got ? gtFixMs : 0, (uint8_t)gtHintsOn, (uint8_t)got, (uint8_t)(tdWakeTimeOk - gtT0), (uint8_t)(tdWakePosOk - gtP0), (uint8_t)gps.fix.sats, (uint8_t)gpsRewakes};
  gtOpen = false; gtBackupAt = millis();
}
static void gtPrint() {
  Serial.printf("GPS timing: %d wake-ups, %lu s since start\n  #  slept s  hints  fix  data ms  fix ms  sats  retries  hints accepted (time, position)\n", gtN, (unsigned long)(millis() / 1000));
  for (int i = 0; i < gtN; i++) { const GtRow &r = gtRows[i]; Serial.printf("%3d  %7lu  %5s  %3s  %7lu  %6lu  %4d  %7d  %d %d\n", i + 1, (unsigned long)(r.sleptMs / 1000), r.hints ? "yes" : "no", r.got ? "yes" : "NO", (unsigned long)r.dataMs, (unsigned long)r.fixMs, r.sats, r.rewakes, r.timeOk, r.posOk); }
  for (int h = 1; h >= 0; h--) for (int longSleep = 0; longSleep < 2; longSleep++) {
    int n = 0, ok = 0; uint32_t sum = 0, mx = 0; static uint32_t v[GT_MAX]; int k = 0;
    for (int i = 0; i < gtN; i++) { const GtRow &r = gtRows[i]; if (r.hints != h || ((r.sleptMs > 120000) ? 1 : 0) != longSleep) continue; n++; if (r.got) { ok++; sum += r.fixMs; mx = max(mx, r.fixMs); v[k++] = r.fixMs; } }
    for (int a = 1; a < k; a++) { uint32_t x = v[a]; int b = a - 1; while (b >= 0 && v[b] > x) { v[b + 1] = v[b]; b--; } v[b + 1] = x; }
    if (n) Serial.printf("summary: %s hints, sleep %s: %d wake-ups, %d with a fix (%d %%), ms to fix: mean %lu, median %lu, worst %lu\n", h ? "WITH" : "NO", longSleep ? "over 2 min" : "up to 2 min", n, ok, ok * 100 / n, ok ? (unsigned long)(sum / ok) : 0UL, k ? (unsigned long)v[k / 2] : 0UL, (unsigned long)mx);
  }
}
#endif
static void gpsWake();
#include "turnwake.h"
static void gpsBackup(bool gotFix) {
#ifdef GPS_TIMING
  gtWindowEnd(gotFix && gps.fix.valid);
#endif
#ifdef GPS_MODES
  gmWindowEnd(gotFix && gps.fix.valid);
#endif
#ifdef GPS_LEAK
  lkWindowEnd(gotFix && gps.fix.valid);
#endif
  blogGpsWindow(gotFix, millis() - gpsOnAt);
  gpsAwaiting = false;
  int moved = -1;                                              // metres from the fix the last window compared against
  if (gotFix && gps.fix.valid && gpsAd.prevLat < 900) moved = (int)std::min(geoDistKm(gpsAd.prevLat, gpsAd.prevLon, gps.fix.lat, gps.fix.lon) * 1000.0, 65000.0);
  gpsIntervalMs = gpsAdaptiveNext(gpsAd, gotFix && gps.fix.valid, gps.fix.lat, gps.fix.lon, S.gpsMoveSec, S.gpsStillMin, GPS_HOLD_S);
  if (gotFix) gpsMisses = 0;
  else { if (gpsMisses < 100) gpsMisses++; gpsIntervalMs = gpsMissSleep(gpsEverFix, gpsMisses, S.gpsStillMin); }
#ifdef GPS_LEAK
  if (lkIvMs) gpsIntervalMs = lkIvMs;                            // the block's own window spacing
#endif
  gpsWinInfo(moved, gpsIntervalMs);
  if (S.gpsPowerOff) gpsPowerCut();
#ifdef GPS_LEAK
  else {                                                       // the ways of sleeping under test; variant 0 is the normal one
    uint8_t f[24];
    if (lkVar == 7) { uint8_t pl[4] = {0, 0, 0x08, 0}; ubxSend(f, ubxFrame(0x06, 0x04, pl, 4, f)); Serial1.flush(); delay(100); }      // 7: UBX-CFG-RST "controlled GNSS stop" first
    if (lkVar == 6) { uint8_t pl[8] = {0, 0, 0, 0, 0x02, 0, 0, 0}; ubxSend(f, ubxFrame(0x02, 0x41, pl, 8, f)); }                         // 6: the old 8-byte UBX-RXM-PMREQ (backup, no wake-up field)
    else ubxSend(f, ubxBackupFlags(f, (lkVar == 0 || lkVar == 4) ? 0x02 : 0x06, 0x08));                                                 // 0, 4: normal; 1, 2, 3, 7: with the "force" flag
    Serial1.flush(); delay(20);
    delay(100); while (Serial1.available()) Serial1.read(); delay(500);                                                                  // is it still talking half a second after the command?
    if (Serial1.available() > 0) lkTalked();
    Serial1.end(); pinMode(PIN_GPS_RX, INPUT_PULLUP); pinMode(PIN_GPS_TX, OUTPUT); digitalWrite(PIN_GPS_TX, HIGH);
  }
#else
  else {
    uint8_t f[24]; ubxSend(f, ubxBackup(f)); Serial1.flush(); delay(20);
    // With the GPS in backup its serial line floats. The processor's serial port then sees noise and every restart so far was an interrupt-watchdog reset inside light sleep
    // about 12 to 14 s after this point (suspected cause, not proven). So: close the port, hold both lines idle-high, reopen at wake-up.
    Serial1.end(); pinMode(PIN_GPS_RX, INPUT_PULLUP); pinMode(PIN_GPS_TX, OUTPUT); digitalWrite(PIN_GPS_TX, HIGH);
  }
#endif
  fixGate.restarted(); myFix.restarted();                       // asleep on purpose: not a lost fix
  gpsSleeping = true; gpsWakeAt = millis() + gpsIntervalMs; plog('b', (int)(gpsIntervalMs / 1000), gpsAd.still);
}
static void gpsWake() {
  turnW.steady = 0; turnW.last = -1;                          // "steady" means readings of this wake-up, not ones from before the sleep
  if (gpsRailOff) gpsPowerRestore();                          // power first, then the serial port
  Serial1.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
  gpsSendWake();
  gpsSleeping = false; gpsHeld = false; gpsOnAt = millis(); gpsEpochAtOn = gps.fix.epoch; gpsWinBytes = 0; plog('g');
  gpsAwaiting = true; gpsSentAt = gpsOnAt; gpsRewakes = 0; gpsFirstDataMs = 0;
#ifdef GPS_TIMING
  gtWakeStart();
#endif
#ifdef GPS_MODES
  gmWakeStart();
#endif
}
static void gpsWakeCheck() {                                // every pass, screen on or off: did the receiver hear the wake-up? (gpsduty.h)
  if (!gpsAwaiting || gpsSleeping) return;
  uint32_t now = millis();
  if (gpsWinBytes >= GPS_ANSWER_BYTES) {
    gpsAwaiting = false; gpsFirstDataMs = std::max<uint32_t>(now - gpsOnAt, 1);
#ifdef BOARD_TDECK
    gpsWakeHint();                                            // it is listening now
#endif
    return;
  }
  GpsRewake r = gpsRewakeStep(now - gpsSentAt, gpsWinBytes, gpsRewakes);
  if (r == GPS_WAIT) return;
  if (r == GPS_REOPEN_AND_SEND) { Serial1.end(); delay(5); Serial1.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX); }
  gpsSendWake();
  gpsRewakes++; gpsSentAt = now;
}
// Motion wake (setting "gpsmo"). While the sensor is being proven, the 5 minute check while still stays as it is, so a movement the sensor
// misses costs no more than before; the long backstop setting is not used yet.
static uint32_t motionGpsWakes = 0, motionPinWakes = 0, motionBuzzIgnored = 0;
static uint32_t motionWakesTotal() { return motionGpsWakes; }
static uint32_t motionPinWakesTotal() { return motionPinWakes; }
static void motionDuty() {                                  // every pass
  static bool tried = false;
  if (!S.gpsMotion) { gpsAd.motionAware = false; return; }
  if (!motionOk) { if (!tried) { tried = true; motionBegin(); } if (!motionOk) return; }
  gpsAd.motionAware = true;
  motionPoll();
  if (!motionNew) return;
  uint8_t kinds = motionNew; motionNew = 0;
  if (haptic.shaking(millis())) { motionBuzzIgnored++; return; }   // our own buzz, not movement (buzzquiet.h)
  bool wake = gpsAdaptiveOnMotion(gpsAd, millis());              // once per report: it also puts the short interval back
  if (wake && aGps && gpsSleeping) {                             // only cuts the long sleep short, at most once a minute
    motionGpsWakes++; blogBeacon('M', kinds);
    gpsMisses = 0; gpsWakeAt = millis();
  }
}
static void gpsDuty() {                                     // called every pass while the screen is off
  if (!aGps) return;
  uint32_t now = millis();
  if (gpsSleeping) { if ((int32_t)(now - gpsWakeAt) >= 0) gpsWake(); return; }
  if (gyroW.active) return;                                  // awake until the turn the gyro saw is confirmed, or not (60 s at most)
  bool fresh = gps.fix.valid && gps.fix.epoch != gpsEpochAtOn;        // a fix from this wake-up, not the one from before
#ifdef GPS_TIMING
  if (fresh && !gtFixMs) gtFixMs = std::max<uint32_t>(now - gpsOnAt, 1);
#endif
#ifdef GPS_MODES
  if (fresh && !gmFixMs) gmFixMs = std::max<uint32_t>(now - gpsOnAt, 1);
#endif
  const uint32_t onMin = gpsHeld ? (uint32_t)S.gpsMoveSec * 1000UL : GPS_ON_MIN_MS;      // held on: the next check is one moving interval on
  const uint32_t limit = gpsAwakeLimit(gpsEverFix, gpsMisses) + (gpsHeld ? onMin : 0);
  if (fresh && now - gpsOnAt > onMin) {
#ifdef BOARD_TDECK
    // No motion sensor to say when a drive starts or turns: while moving, keep the GPS (and so the processor) awake and check once a moving interval
    if (gpsStayOn(gpsAd, gps.fix.lat, gps.fix.lon, S.gpsMoveSec, S.gpsStillMin, GPS_HOLD_S)) { gpsHeld = true; gpsMisses = 0; gpsOnAt = now; gpsEpochAtOn = gps.fix.epoch; return; }
#endif
    gpsBackup(true);
  }
  else if (now - gpsOnAt > limit && !(fixGate.held && now - gpsOnAt <= limit + 40000)) { gpsHeld = false; gpsBackup(false); }   // a jump being checked gets time to finish
}
// What the screen being off switches off. The SD card's chip-select is floated too: driven high into an unpowered card it leaked about 14 mA.
// The panel's sleep command saves about 13 mA.
static uint32_t panelRetryUntil = 0, panelRetryAt = 0;      // after a wake, the panel's sleep-out is repeated for a few seconds (see below)
// Receive mode: continuous, or (screen off, setting on, and the channel's preamble long enough) in short bursts. Restarts reception either way.
static void rxApply() {
  if (!radioOk) return;
  RxDutyPlan p = rxDutyPlan(radioSf, radioBw, loraPreamble(radioSf), RXD_MIN_SYMBOLS, 5000);
  if (S.rxDuty && screenState == 2 && !setupMode && p.usable) radio->startReceiveDutyCycle(p.wakeUs, p.sleepUs); else radio->startReceive();
}
static void powerApply() {
  static bool rxWasDuty = false; bool rxWantDuty = S.rxDuty && screenState == 2 && !setupMode;
  if (rxWantDuty != rxWasDuty) { rxWasDuty = rxWantDuty; rxApply(); }                       // the screen went off or on: switch the receive mode
  bool off = screenState == 2 && !setupMode;
  bool wSd = off && pwrSd && !noCard, wPanel = off && pwrPanel, wGps = off && pwrGps && S.gpsSleep && !demoMode;
  if (wSd != aSd || wPanel != aPanel || wGps != aGps) plog(off ? 'O' : 'o', wSd | (wPanel << 1) | (wGps << 2));
  if (wGps != aGps) { if (wGps) { myFix.restarted(); gpsSleeping = false; gpsHeld = false; gpsOnAt = millis(); gpsEpochAtOn = gps.fix.epoch; gpsMisses = 0; gpsWinBytes = 0; gpsAwaiting = true; gpsSentAt = millis(); gpsRewakes = 0; gpsFirstDataMs = 0; gpsAdaptiveReset(gpsAd, gps.fix.valid, gps.fix.lat, gps.fix.lon); } else if (gpsSleeping) gpsWake(); aGps = wGps; }
  // Waking: the SD card first, then the panel. After light sleep the panel's first sleep-out command, sent straight away, did not take; the same command
  // sent later (after the SD card was back) did. Going to sleep: panel first, then the SD card.
  if (!wSd && aSd) {
    boardSdPowerOn(xp);
    bool ok = boardSdMount(); plog('d', ok);
    aSd = false;
  }
  if (wPanel != aPanel) {
    if (wPanel) tft.sleep();
    else {
      tft.wakeup(); delay(130);                                           // sleep out; the panel needs 120 ms before it takes more commands
      tft.startWrite(); tft.writeCommand(0x29); tft.endWrite();           // display on
      boardBacklightReattach();                                            // the backlight's PWM channel is set up again: it can stop in light sleep
      panelRetryUntil = millis() + 3000; panelRetryAt = millis();         // and screenTick repeats the sleep-out for a few seconds, in case the first did not take
    }
    aPanel = wPanel; plog('p', wPanel, (int)(ESP.getFreeHeap() / 1024));
  }
  if (wSd && !aSd) { vmClose(); SD.end(); boardSdPowerOff(xp); aSd = true; }
}
#ifdef GPS_MODES
// MEASUREMENT BUILD ONLY (env:gpsmodes, -DGPS_MODES -DGAUGE_LOG -DNO_TRANSMIT: for the pager WITHOUT a LoRa antenna, it never transmits): which way of keeping the GPS
// costs least, and still gives fixes? Four modes, each for 20 minutes in the order A B C D A B C D, then round again. Unplug USB and leave the pager with the
// screen dark (a view of the sky if possible): the first time the screen is off with USB unplugged starts the clock. The gauge logger (PQ) keeps its rows; PK
// prints one line per block: the gauge's instantaneous and averaged current, the coulomb count, the share of time asleep (light sleep), fixes a minute, the
// longest gap between fixes, whether the receiver accepted the settings, and a list of the GPS windows of modes A and D (time to first fix).
//   A  GPS in software standby (the UBX backup command, as the T-Deck does), a window every 60 s
//   B  GPS on with continuous tracking, one burst a second of only RMC and GGA, the processor naps between bursts
//   C  the same but the receiver in cyclic tracking (its own power save, 1 s update period); the processor naps between bursts
//   D  the GPS supply cut between windows of 60 s (the pager's normal setting)
// Settings are changed in RAM only; if one is saved afterwards, flash a normal build and check them.
static const int GM_MODES = 4, GM_MAXBLK = 24; static const uint32_t GM_BLOCK_S = 1200;
static const uint8_t GM_ORDER[8] = {0, 1, 2, 3, 0, 1, 2, 3};
static const char GM_LETTER[GM_MODES] = {'A', 'B', 'C', 'D'};
static bool gmStarted = false; static uint32_t gmT0 = 0; static int gmBlk = -1;
static int8_t gmAck[GM_MAXBLK]; static uint32_t gmBlkFixes[GM_MAXBLK], gmBlkMaxGap[GM_MAXBLK]; static uint8_t gmBlkMode[GM_MAXBLK];
static uint32_t gmLastFixAt = 0, gmLastEpoch = 0; static bool gmPending = false; static int gmPendingMode = 0, gmAckNow = 2;
static uint8_t gmRowBlk[GL_MOST]; static uint16_t gmRowFixes[GL_MOST]; static int gmRowsSeen = 0; static uint32_t gmFixesSinceRow = 0;
struct GmWin { uint8_t mode, got; uint32_t sleptMs, dataMs, fixMs; };
static GmWin gmWins[200]; static int gmWinN = 0; static uint32_t gmBackupAt = 0, gmSlept = 0; static bool gmWinOpen = false;
static void gmWakeStart() { gmWinOpen = true; gmFixMs = 0; gmSlept = gmBackupAt ? millis() - gmBackupAt : 0; }
static void gmWindowEnd(bool got) {
  if (gmWinOpen && gmWinN < 200 && (gmMode == 0 || gmMode == 3)) gmWins[gmWinN++] = {(uint8_t)gmMode, (uint8_t)got, gmSlept, gpsFirstDataMs, got ? gmFixMs : 0};
  gmWinOpen = false; gmBackupAt = millis();
}
static int gmSend(const uint32_t *k, const uint32_t *v, const uint8_t *sz, int n) {      // 1 accepted, 0 refused, -1 no answer
  uint8_t f[64]; size_t len = ubxValset(k, v, sz, n, f); int ans = -1;
  for (int t = 0; t < 2 && ans != 1; t++) gpsAsk(f, len, [&](const UbxScan &s) { int a = ubxValsetAnswer(s); if (a < 0) return false; ans = a; return true; });
  return ans;
}
static void gmConfigure(int mode) {                          // the GPS is awake and answering: set what the mode wants
  const uint32_t mk[4] = {0x209100c5, 0x209100c0, 0x209100ca, 0x209100b1};            // CFG-MSGOUT-NMEA_ID_GSV, GSA, GLL, VTG on UART1
  const uint8_t one[4] = {1, 1, 1, 1}; const uint32_t on[4] = {1, 1, 1, 1}, off[4] = {0, 0, 0, 0};
  int a1, a2;
  if (mode == 1 || mode == 2) {
    a1 = gmSend(mk, off, one, 4);
    const uint32_t pk[2] = {0x20d00001, 0x40d00002}; const uint32_t pv[2] = {mode == 2 ? 2u : 0u, 1u}; const uint8_t ps[2] = {1, 4};   // CFG-PM-OPERATEMODE (0 full power, 2 cyclic tracking), POSUPDATEPERIOD 1 s
    a2 = gmSend(pk, pv, ps, 2);
  } else {                                                    // back to the receiver's defaults
    a1 = gmSend(mk, on, one, 4);
    const uint32_t pk[1] = {0x20d00001}; const uint32_t pv[1] = {0}; const uint8_t ps[1] = {1};
    a2 = gmSend(pk, pv, ps, 1);
  }
  gmAckNow = (a1 == 1 && a2 == 1) ? 1 : (a1 == 0 || a2 == 0) ? 0 : -1;
  if (gmBlk >= 0 && gmBlk < GM_MAXBLK) gmAck[gmBlk] = (int8_t)gmAckNow;
  Serial.printf("GPS modes: mode %c configured: %s\n", GM_LETTER[mode], gmAckNow == 1 ? "accepted" : gmAckNow == 0 ? "REFUSED by the receiver" : "no answer");
}
static void gmSetMode(int m) {
  gmMode = m; gmBurstAt = 0;
  if (m == 1 || m == 2) { S.gpsSleep = false; }
  else { S.gpsSleep = true; S.gpsPowerOff = (m == 3); S.gpsMoveSec = 60; S.gpsStillMin = 1; }
  gmPending = true; gmPendingMode = m;                        // configured as soon as the GPS is awake and answering
  powerApply();
  if (gpsSleeping && (m == 1 || m == 2)) gpsWake();
  Serial.printf("GPS modes: block %d, mode %c begins at %lu s\n", gmBlk + 1, GM_LETTER[m], (unsigned long)(millis() / 1000));
}
static void gmPoll() {
  const uint32_t now = millis();
  if (!gmStarted) {
    if (screenState == 2 && !usbPresent()) { gmStarted = true; gmT0 = now; Serial.println("GPS modes: clock started (screen off, USB unplugged)"); } else return;
  }
  int blk = (int)((now - gmT0) / (GM_BLOCK_S * 1000UL));
  if (blk != gmBlk && blk < GM_MAXBLK) {
    gmBlk = blk; int m = GM_ORDER[blk % 8]; gmBlkMode[blk] = (uint8_t)m; gmBlkFixes[blk] = 0; gmBlkMaxGap[blk] = 0; gmAck[blk] = 2; gmLastFixAt = now;
    if (gmMode == 1 || gmMode == 2) gmConfigure(0);          // leaving a mode that changed the receiver: back to defaults first (it is awake)
    gmSetMode(m);
  }
  if (gmPending && !gpsSleeping && !gpsAwaiting && gpsWinBytes >= GPS_ANSWER_BYTES) { gmPending = false; gmConfigure(gmPendingMode); }
  if (gps.fix.valid && gps.fix.epoch != gmLastEpoch) {
    gmLastEpoch = gps.fix.epoch; gmFixesSinceRow++;
    if (gmBlk >= 0 && gmBlk < GM_MAXBLK) { gmBlkFixes[gmBlk]++; uint32_t gap = now - gmLastFixAt; if (gap > gmBlkMaxGap[gmBlk]) gmBlkMaxGap[gmBlk] = gap; }
    gmLastFixAt = now;
  }
  while (gmRowsSeen < glN && gmRowsSeen < GL_MOST) { gmRowBlk[gmRowsSeen] = (uint8_t)std::max(gmBlk, 0); gmRowFixes[gmRowsSeen] = (uint16_t)std::min<uint32_t>(gmFixesSinceRow, 65535); gmFixesSinceRow = 0; gmRowsSeen++; }
}
static void gmPrint() {
  Serial.printf("GPS modes: clock %s, now block %d of %d s each, run %lu s; gauge rows kept %d (PQ prints them)\n", gmStarted ? "running" : "NOT started", gmBlk + 1, (int)GM_BLOCK_S, (unsigned long)(millis() / 1000), glN);
  Serial.println("  blk mode  rows  inst mA  avg mA  coulomb mA  asleep %  fixes/min  longest gap s  settings  (first 2 minutes of a block left out)");
  for (int b = 0; b <= gmBlk && b < GM_MAXBLK; b++) {
    int idx[GL_MOST], n = 0; for (int i = 0; i < glN; i++) if (gmRowBlk[i] == b && glRows[i].screen == 2) idx[n++] = i;
    int from = 0; while (from < n && glRows[idx[from]].sec < glRows[idx[0]].sec + GL_SETTLE_S) from++;
    int cnt = n - from; float si = 0, sa = 0; for (int i = from; i < n; i++) { si += glRows[idx[i]].inst; sa += glRows[idx[i]].avg; }
    if (cnt >= 3) {
      const GlRow &a = glRows[idx[from]], &z = glRows[idx[n - 1]]; float secs = (float)(z.sec - a.sec);
      float mins = secs / 60.0f; uint32_t fx = 0; for (int i = from; i < n; i++) fx += gmRowFixes[idx[i]];
      Serial.printf("  %3d   %c   %4d  %7.1f  %6.1f  %10.1f  %8.1f  %9.1f  %13.1f  %s\n", b + 1, GM_LETTER[gmBlkMode[b]], cnt, si / cnt, sa / cnt, secs > 0 ? (a.rem - z.rem) * 3600.0f / secs : 0.0f,
                    secs > 0 ? (z.napMs - a.napMs) / (secs * 10.0f) : 0.0f, mins > 0 ? fx / mins : 0.0f, gmBlkMaxGap[b] / 1000.0f, gmAck[b] == 1 ? "accepted" : gmAck[b] == 0 ? "REFUSED" : gmAck[b] == 2 ? "n/a" : "no answer");
    } else Serial.printf("  %3d   %c   %4d  too few rows with the screen dark and USB unplugged\n", b + 1, GM_LETTER[gmBlkMode[b]], cnt);
  }
  Serial.printf("GPS windows in modes A and D: %d\n  mode  slept s  fix?  data ms  fix ms\n", gmWinN);
  for (int i = 0; i < gmWinN; i++) Serial.printf("   %c   %7lu   %3s  %7lu  %6lu\n", GM_LETTER[gmWins[i].mode], (unsigned long)(gmWins[i].sleptMs / 1000), gmWins[i].got ? "yes" : "NO", (unsigned long)gmWins[i].dataMs, (unsigned long)gmWins[i].fixMs);
}
#endif
#ifdef GPS_LEAK
// MEASUREMENT BUILD ONLY (env:gpsleak, -DGPS_LEAK -DGAUGE_LOG -DNO_TRANSMIT: for the pager WITHOUT a LoRa antenna, it never transmits): why does the GPS in backup mode cost
// about 7.7 mA more than with its supply cut (the datasheet says software standby is 0.05 mA)? Eight conditions, one hour each, in a run of eight hours; a run starts
// the first time the screen is dark with USB unplugged. Every run shifts the order by one place (the run counter is kept in flash), so after eight runs each
// condition has had every slot of the eight hours once and the battery's slow drift cancels. The gauge readings are added up as they come (no row limit); the
// results are kept in flash and survive a restart. USB command PK prints one line per block and the average per condition. The first 5 minutes of a block are left out.
//   0 control: the normal standby (backup command, wake on the serial line), a window every 60 s
//   1 the same with the "force: minimum power" flag (the one that saved 2.2 mA in the first two runs)
//   2 force flag, a window every 120 s     3 force flag, every 300 s     4 control, every 300 s     5 supply cut, every 300 s
//      (2, 3, 1 give the current against windows per hour for the force flag: the extrapolation to no windows is the standby floor)
//   6 the old 8-byte form of the backup request (no wake-up field)
//   7 a "controlled GNSS stop" (UBX-CFG-RST) before the force-flag backup request
// After every backup request the serial port is watched for half a second: a receiver that is really in standby is silent; the PK column "still talking"
// counts the windows where it was not. The old results (first two runs, other conditions) are kept in flash under another key and not shown.
// Windows are 60 s apart as in the earlier gpsmodes test. Settings are changed in RAM only.
static const int LK_CONDS = 8, LK_KEEP = 64; static const uint32_t LK_BLOCK_S = 3600, LK_SETTLE_S = 300;
static const char *const LK_NAME[LK_CONDS] = {"control 60 s", "force flag 60 s", "force flag 120 s", "force flag 300 s", "control 300 s", "supply cut 300 s", "old 8-byte request", "GNSS stop + force"};
struct LkBlk { uint8_t run, slot, cond, ack; uint16_t n, windows, windowsOk, talk; uint32_t fixes, secA, secZ, napA, napZ; int16_t remA, remZ; float sumInst, sumAvg; };
static LkBlk lkRes[LK_KEEP]; static int lkResN = 0, lkCur = -1, lkSlot = -1; static bool lkLoaded = false, lkStarted = false, lkDone = false;
static uint32_t lkT0 = 0, lkRun = 0, lkSaveAt = 0, lkLastEpoch = 0, lkBlockAt = 0;
static void lkLoad() {
  lkLoaded = true; Preferences p; p.begin("pgr-lk", true); size_t n = p.getBytesLength("re2"); if (n && n % sizeof(LkBlk) == 0 && n <= sizeof lkRes) { p.getBytes("re2", lkRes, n); lkResN = (int)(n / sizeof(LkBlk)); } p.end();
}
static void lkSave() { Preferences p; p.begin("pgr-lk", false); p.putBytes("re2", lkRes, lkResN * sizeof(LkBlk)); p.end(); lkSaveAt = millis(); }
static void lkEnter(int cond) {
  static const uint32_t IV[LK_CONDS] = {0, 0, 120000, 300000, 300000, 300000, 0, 0};       // the window spacing each condition forces (0 = the normal 60 s)
  lkVar = cond; lkIvMs = IV[cond]; S.gpsPowerOff = (cond == 5); S.gpsSleep = true; S.gpsMoveSec = 60; S.gpsStillMin = 1;
  powerApply();
  Serial.printf("GPS leak: run %lu slot %d condition %d (%s) begins at %lu s\n", (unsigned long)lkRun, lkSlot + 1, cond, LK_NAME[cond], (unsigned long)(millis() / 1000));
}
static void lkWindowEnd(bool got) { if (lkCur >= 0 && !lkDone) { lkRes[lkCur].windows++; if (got) lkRes[lkCur].windowsOk++; } }
static void lkTalked() { if (lkCur >= 0 && !lkDone) lkRes[lkCur].talk++; }
static void lkSample(uint32_t now, int inst, int avg, int rem) {      // from the gauge logger, every 30 s while USB is unplugged
  if (!lkStarted || lkDone || lkCur < 0 || screenState != 2 || now - lkBlockAt < LK_SETTLE_S * 1000UL) return;
  LkBlk &b = lkRes[lkCur]; if (b.n == 0) { b.secA = now / 1000; b.remA = (int16_t)rem; b.napA = glNapMs; }
  b.n++; b.sumInst += (float)inst; b.sumAvg += (float)avg; b.secZ = now / 1000; b.remZ = (int16_t)rem; b.napZ = glNapMs;
}
static void lkPoll() {
  const uint32_t now = millis();
  if (!lkLoaded) lkLoad();
  if (!lkStarted) {
    if (screenState == 2 && !usbPresent()) {
      Preferences p; p.begin("pgr-lk", false); lkRun = p.getUInt("ru2", 0); p.putUInt("ru2", lkRun + 1); p.end();
      lkStarted = true; lkT0 = now; Serial.printf("GPS leak: run %lu started (screen off, USB unplugged)\n", (unsigned long)lkRun);
    } else return;
  }
  if (lkDone) return;
  int slot = (int)((now - lkT0) / (LK_BLOCK_S * 1000UL));
  if (slot != lkSlot) {
    if (lkCur >= 0) lkSave();
    if (slot >= LK_CONDS) { lkDone = true; lkCur = -1; lkEnter(0); Serial.println("GPS leak: run finished, back to the control"); return; }
    lkSlot = slot; lkBlockAt = now; int cond = (int)((lkRun + slot) % LK_CONDS);
    if (lkResN >= LK_KEEP) { memmove(lkRes, lkRes + 1, (LK_KEEP - 1) * sizeof(LkBlk)); lkResN = LK_KEEP - 1; }       // the oldest result goes
    lkCur = lkResN++; memset(&lkRes[lkCur], 0, sizeof(LkBlk)); lkRes[lkCur].run = (uint8_t)lkRun; lkRes[lkCur].slot = (uint8_t)slot; lkRes[lkCur].cond = (uint8_t)cond; lkRes[lkCur].ack = 2;
    lkEnter(cond);
  }
  if (gps.fix.valid && gps.fix.epoch != lkLastEpoch) { lkLastEpoch = gps.fix.epoch; if (lkCur >= 0) lkRes[lkCur].fixes++; }
  static bool usbWas = false; bool usbNow = usbPresent();
  if (lkCur >= 0 && ((now - lkSaveAt > 300000UL) || (usbNow && !usbWas))) lkSave();       // every 5 minutes, and the moment USB is plugged in
  usbWas = usbNow;
}
static void lkPrint() {
  if (!lkLoaded) lkLoad();
  Serial.printf("GPS leak: run %lu, %s, slot %d of %d (blocks of %d s, first %d s of each left out); %d blocks kept in flash\n", (unsigned long)lkRun, lkStarted ? (lkDone ? "finished" : "running") : "NOT started", lkSlot + 1, LK_CONDS, (int)LK_BLOCK_S, (int)LK_SETTLE_S, lkResN);
  Serial.println("  run slot cond name                 rows  inst mA  avg mA  coulomb mA  asleep %  windows ok  fixes  still talking");
  float sI[LK_CONDS] = {0}, sA[LK_CONDS] = {0}, dRem[LK_CONDS] = {0}, dSec[LK_CONDS] = {0}, dNap[LK_CONDS] = {0}; uint32_t cn[LK_CONDS] = {0}, cw[LK_CONDS] = {0}, cok[LK_CONDS] = {0}; int cb[LK_CONDS] = {0};
  for (int i = 0; i < lkResN; i++) {
    const LkBlk &b = lkRes[i]; float secs = (float)(b.secZ - b.secA);
    if (b.n >= 3 && secs > 0) {
      Serial.printf("  %3u  %3u  %3u  %-20s %4u  %7.1f  %6.1f  %10.1f  %8.1f  %4u/%-4u  %5lu  %d\n", b.run, b.slot + 1, b.cond, LK_NAME[b.cond % LK_CONDS], b.n, b.sumInst / b.n, b.sumAvg / b.n, (b.remA - b.remZ) * 3600.0f / secs, (b.napZ - b.napA) / (secs * 10.0f),
                    b.windowsOk, b.windows, (unsigned long)b.fixes, (int)b.talk);
      int c = b.cond % LK_CONDS; sI[c] += b.sumInst; sA[c] += b.sumAvg; cn[c] += b.n; dRem[c] += b.remA - b.remZ; dSec[c] += secs; dNap[c] += b.napZ - b.napA; cw[c] += b.windows; cok[c] += b.windowsOk; cb[c]++;
    } else Serial.printf("  %3u  %3u  %3u  %-20s %4u  too few rows (screen dark and USB unplugged)\n", b.run, b.slot + 1, b.cond, LK_NAME[b.cond % LK_CONDS], b.n);
  }
  Serial.println("per condition, all blocks pooled:\n  cond name                 blocks  rows  inst mA  avg mA  coulomb mA  asleep %  windows ok");
  for (int c = 0; c < LK_CONDS; c++) if (cn[c]) Serial.printf("  %3d  %-20s %5d  %5lu  %7.1f  %6.1f  %10.1f  %8.1f  %lu/%lu\n", c, LK_NAME[c], cb[c], (unsigned long)cn[c], sI[c] / cn[c], sA[c] / cn[c], dRem[c] * 3600.0f / dSec[c], dNap[c] / (dSec[c] * 10.0f), (unsigned long)cok[c], (unsigned long)cw[c]);
}
#endif
// One place that changes the processor speed. The GPS serial port's baud rate is set again afterwards, as its clock may have changed.
static void cpuSet(int mhz) {
  if (speechOn) { if (!ttsDone()) mhz = 240; else if (mhz < 80) mhz = 80; }   // speech: full speed while it is made, then the sound clock needs 80
  if (bleAutoSleep) return;                                  // esp_pm owns the speed while it sleeps with a phone connected (bletnc.h)
  if ((int)getCpuFrequencyMhz() == mhz) return;
#ifdef CONFIG_PM_ENABLE
  { esp_pm_config_t c = {}; c.max_freq_mhz = mhz; c.min_freq_mhz = mhz; c.light_sleep_enable = false; esp_pm_configure(&c); }   // our own SDK build: through the power manager, which would otherwise undo a direct change
#else
  setCpuFrequencyMhz(mhz);
#endif
  if (!gpsSleeping) Serial1.updateBaudRate(GPS_BAUD);
}
static bool screenTouch() {
  if (screenState == 2 && asleepN >= 2) { asleepAvg = (int)(asleepSum / asleepN); asleepHave = true; }                                // returns true when the screen was off: the caller then ignores that key press
  lastActivity = millis(); bool wasOff = screenState == 2; plog('t', wasOff, screenState);
  if (getCpuFrequencyMhz() < 80) cpuSet(80);                 // back to full bus speed before the card and the display are woken
  if (screenState) { screenState = 0; powerApply(); tft.setBrightness(S.brightness); dirty = true; }
  if (wasOff && batNotice) { batBoxLevel = batNotice; batBoxUntil = millis() + BAT_BOX_MS; batNotice = 0; dirty = true; }   // the box, for 30 s from now
  return wasOff;
}
static void toPx(double lat, double lon, int z, double &x, double &y);
// Where my marker is drawn: the real fix, the estimate over a transmission, or (when asked for) the fix moved on a little along the way I am going.
static FixShow myShownPos(double &la, double &lo) {
  FixShow s = myFix.show(millis(), la, lo);
  if (S.predictPos && s == FIX_LIVE && !demoMode) { double pl, po; if (pred.at_(millis(), (S.gyroHeading && hdgFilter.have) ? hdgFilter.deg : -1.0, pl, po)) { la = pl; lo = po; } }
  return s;
}
// Following, every pass: remember where the followed station is, move the map when it has moved a pixel or more, warn when the battery is low.
static void chaseTick() {
  if (demoMode) return;                                        // demo screenshots set the map position themselves
  if (!chase.followingMe()) for (auto &s : stations) if (s.used && !s.noPos && strcmp(s.call, chase.call) == 0) { chase.have = true; chase.lat = s.lat; chase.lon = s.lon; chase.heard = s.heard; break; }
  if (int w = chaseBatteryWarning(chase, batPct, batCharging)) { say(w == 10 ? "Battery 10 %: the screen is kept on" : "Battery 20 %: the screen is kept on"); haptic.play(H_ERROR); }
  bool wasPaused = chase.paused;
  if (!chaseFollowing(chase, millis())) return;
  if (wasPaused) dirty = true;
  bool me = chase.followingMe();
  double myLat = gps.fix.lat, myLon = gps.fix.lon; bool myUsable = gps.fix.valid;
  if (me && gps.fix.valid && S.predictPos) { double pl, po; if (myShownPos(pl, po) == FIX_LIVE) { myLat = pl; myLon = po; } }          // moved on a little, when asked for
  if (me && !gps.fix.valid) myUsable = myFix.show(millis(), myLat, myLon) == FIX_HELD;       // the estimate over a transmission: the map goes there too
  if (me ? !myUsable : !chase.have) return;
  double lat = me ? myLat : chase.lat, lon = me ? myLon : chase.lon, ax, ay, bx, by;
  toPx(lat, lon, ZOOMS[zi], ax, ay); toPx(clat, clon, ZOOMS[zi], bx, by);
  if (fabs(ax - bx) >= 1.0 || fabs(ay - by) >= 1.0) { clat = lat; clon = lon; dirty = true; }
}
static void screenTick() {
  // Backlight audit (a screen was seen lit while the app believed it was off, twice, 2026-12-07): with the screen off, every 5 s check the brightness the
  // display driver holds. Not 0: logged as 'L' (brightness, audit number) and set to 0. Clean audits are logged as 'l' once a minute. The USB command PL says
  // the same on demand and sets 0 again, to see whether a lit backlight with a clean audit goes dark (then the pin, not the app, was stuck).
  { static uint32_t auditAt = 0, audits = 0;
    if (screenState != 2) auditAt = millis();
    else if (millis() - auditAt >= 5000) { auditAt = millis(); audits++; int b = tft.getBrightness(); if (b != 0) { plog('L', b, (int)audits); tft.setBrightness(0); } else if (audits % 12 == 1) plog('l', 0, (int)audits); } }
  if (panelRetryUntil && screenState != 2) {                  // the panel's sleep-out, repeated for 3 s after a wake (harmless when it is already out)
    if ((int32_t)(millis() - panelRetryUntil) >= 0) panelRetryUntil = 0;
    else if (millis() - panelRetryAt > 500) { panelRetryAt = millis(); tft.wakeup(); tft.setBrightness(S.brightness); dirty = true; plog('x'); }
  }
  // Processor speed: 240 MHz while in use, 80 MHz when nothing was touched for 5 s. With the setting "slow40", 40 MHz while the screen is off,
  // but not with USB power (the USB port) or in phone setup (WiFi). Measured with the GPS on: 52 mA at 80, 42 at 40; at 20 MHz GPS data broke.
  static bool usbIn = true; static uint32_t usbAt = 0;
  if (!(S.slow40 && screenState == 2)) { usbIn = true; usbAt = 0; }
#ifdef BOARD_TDECK
  else if (!usbAt || millis() - usbAt > 2000) { usbAt = millis() | 1; usbIn = tdBat.usb; }     // usbPresent() always says yes here
#else
  else if (!usbAt || millis() - usbAt > 2000) { usbAt = millis() | 1; usbIn = usbPresent(); }
#endif
  cpuSet(millis() - lastActivity <= 5000 ? 240 : ((S.slow40 && screenState == 2 && !setupMode && !demoMode && !usbIn BB_HOLD80) ? 40 : 80));
#ifdef BOARD_TDECK
  if (pocket.on) {                                            // locked: lit only for a while after something lit it, whatever the screen settings say
    int w = millis() - lastActivity >= POCKET_LIT_MS ? 2 : 0;
    if (w != screenState) { screenState = w; powerApply(); tft.setBrightness(w == 2 ? 0 : S.brightness); }
    return;
  }
#endif
  if (chase.keepScreen) { if (screenState) { screenState = 0; powerApply(); tft.setBrightness(S.brightness); dirty = true; } return; }   // never dims or switches off
  if (!S.dimSec && !S.offSec) { if (screenState) { screenState = 0; tft.setBrightness(S.brightness); } return; }
  uint32_t idle = (millis() - lastActivity) / 1000;
  int want = (S.offSec && idle >= (uint32_t)S.offSec) ? 2 : ((S.dimSec && idle >= (uint32_t)S.dimSec) ? 1 : 0);
  if (want == 2 && screenState != 2) { asleepSum = 0; asleepN = 0; asleepMin = 0; asleepMax = -32768; asleepUsbSkipped = 0; }
  if (want == 2) { static uint32_t sampledAt = 0; if (millis() - sampledAt > 2000) { sampledAt = millis(); int ma; if (boardBatteryMilliamps(ma)) { if (sampledAt - lastActivity > 6000) { if (usbPresent()) asleepUsbSkipped++; else { asleepSum += ma; asleepN++; if (ma < asleepMin) asleepMin = ma; if (ma > asleepMax) asleepMax = ma; } } } } }
#ifdef BOARD_TDECK
  if (want == 2 && !setupMode) pocket.engage();
#endif
  if (want != screenState) { screenState = want; powerApply(); tft.setBrightness(want == 2 ? 0 : (want == 1 ? std::min(S.brightness, 20) : S.brightness)); }
}
#ifdef BOARD_TDECK
static void lockedPress() {                       // a press the pocket lock refused: answered by sound, the screen is left as it is
  PocketSound s = pocket.refused(millis());
  if (s != POCKET_QUIET && !msgSoundDue && !speechOn) msgSoundDue = s == POCKET_SPEAK ? SOUND_LOCK_SAY : SOUND_LOCKED;     // a message's sound comes first
}
#endif
static uint8_t keyFiltered() {
  uint8_t e = keys.poll(); if (e) plog('k', e);
#ifdef BOARD_TDECK
  if (e) { bool unlocked; if (pocket.key(e, unlocked)) { if (unlocked) screenTouch(); else if (pocketCounts(e)) lockedPress(); return 0; } }
#endif
  if (e && screenTouch()) return 0; return e;
}
// Put the radio on the channel the settings give (spreading factor, bandwidth, frequency, and the preamble that goes with the spreading factor),
// then listen again. If the radio refuses, it is set up from scratch.
static void radioChannelApply() {
  if (!radioOk || (S.sf == radioSf && S.bwKHz == radioBw && S.freqMHz == radioFreq)) return;
  radio->standby();
  int st = radio->setBandwidth(S.bwKHz);
  if (st == RADIOLIB_ERR_NONE) st = radio->setSpreadingFactor(S.sf);
  if (st == RADIOLIB_ERR_NONE) st = radio->setPreambleLength(loraPreamble(S.sf));
  if (st == RADIOLIB_ERR_NONE) st = radio->setFrequency((float)S.freqMHz);
  if (st == RADIOLIB_ERR_NONE) { radioSf = S.sf; radioBw = S.bwKHz; radioFreq = S.freqMHz; } else radioOk = radioSetup();
  rxFlag = false; rxApply();
  Serial.printf("radio now %.4f MHz, SF%d, %g kHz%s\n", radioFreq, radioSf, (double)radioBw, st == RADIOLIB_ERR_NONE ? "" : " (set up again)");
}
static void applySettings() {
#ifdef BOARD_TDECK
  tdeckLimits();
#endif
  screenState = 0; powerApply(); lastActivity = millis();
  tft.setBrightness(S.brightness);
  haptic.enabled = S.haptic; M.setCall(S.call);
  if (radioOk) radio->setOutputPower(S.txDbm);
  radioChannelApply();
  beacon.movingMs = (uint32_t)S.movingSec * 1000UL; beacon.stationaryMs = (uint32_t)S.stationaryMin * 60000UL; beacon.moveM = S.moveMetres; beacon.smart = S.smartBeacon;
}

// ---- Phone setup: the pager opens its own WiFi hotspot and serves the setup page (Enter key). Off again when you leave. ----
static WebServer web(80);
static DNSServer dns;     // answers every name with the pager's own address, so phones show the "sign in to network" prompt and open the page
static char apSsid[16], apPass[10];
static uint32_t savedAt = 0;
// diagnostics shown on the setup screen: what the hotspot has seen so far
static volatile int evJoined = 0, evLeft = 0, evIp = 0, evReq = 0;
static char lastReq[28] = "";
static void noteReq() { evReq++; strncpy(lastReq, web.uri().c_str(), sizeof lastReq - 1); lastReq[sizeof lastReq - 1] = 0; }
extern const uint8_t sym0Start[] asm("_binary_src_web_sym0_png_start");
extern const uint8_t sym0End[] asm("_binary_src_web_sym0_png_end");
extern const uint8_t sym1Start[] asm("_binary_src_web_sym1_png_start");
extern const uint8_t sym1End[] asm("_binary_src_web_sym1_png_end");
static void webReply(int code, const char *type, const String &body) { web.sendHeader("Cache-Control", "no-store"); web.send(code, type, body); }
static void useSettings(const PagerSettings &wanted) {      // settings checked already, from the setup page or a phone over Bluetooth: kept and put to use
  PagerSettings n = wanted;
  bool newSound = n.msgSound != S.msgSound || n.volume != S.volume;
  if (strcmp(n.comment, S.comment) || n.commentEvery != S.commentEvery) commentTurn.restart();
  if (strcmp(n.status, S.status) || strcmp(n.call, S.call)) statusPlan.restart();
  n.bleMode = S.bleMode; n.bleStart = S.bleStart; n.digiMode = S.digiMode;                                   // the digipeater is switched on in the menu only: saving leaves it as it is
  S = n; saveSettings(S); applySettings();
  if (newSound) msgSoundDue = S.msgSound ? S.msgSound : MSND_ROBOT;   // a sound or a volume chosen on the phone: hear it
}
static void handleSave() {
  PagerSettings n; std::string err;
  bool ok = settingsParse([&](const char *k, std::string &v) { if (!web.hasArg(k)) return settingsNotOnPage(S, k, v); v = web.arg(k).c_str(); return true; }, n, err);
  if (ok && settingsPathTrap(n.path)) { ok = false; err = SETTINGS_PATH_TRAP_MSG; }
  if (!ok) { webReply(400, "application/json", String("{\"ok\":false,\"error\":\"") + settingsJsonEscape(err.c_str()).c_str() + "\"}"); return; }
  const int ble = web.hasArg("blest") ? n.bleStart : -1;    // the Bluetooth choice is put to use as the menu does it
  useSettings(n); savedAt = millis();
#ifdef BLE_BOARD
  if (ble >= 0 && ble != S.bleStart) bleChoose(ble);
#endif
  webReply(200, "application/json", "{\"ok\":true}");
}
static void startSetup() {
  uint8_t mac[6]; WiFi.macAddress(mac);
  snprintf(apSsid, sizeof apSsid, SCREEN_NARROW ? "TDeck-%02X%02X" : "Pager-%02X%02X", mac[4], mac[5]);
  static const char alpha[] = "abcdefghjkmnpqrstuvwxyz23456789";             // no look-alike characters
  for (int i = 0; i < 8; i++) apPass[i] = alpha[esp_random() % (sizeof alpha - 1)];
  apPass[8] = 0;
  evJoined = evLeft = evIp = evReq = 0; lastReq[0] = 0;
  WiFi.onEvent([](WiFiEvent_t e) {
    if (e == ARDUINO_EVENT_WIFI_AP_STACONNECTED) evJoined++;
    else if (e == ARDUINO_EVENT_WIFI_AP_STADISCONNECTED) evLeft++;
    else if (e == ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED) evIp++;
  });
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAP(apSsid, apPass);
  WiFi.setSleep(false);                                    // WiFi power saving makes phones drop or stall on a soft AP
  web.on("/", HTTP_GET, []() { noteReq(); web.sendHeader("Cache-Control", "no-store");
#ifdef BOARD_TDECK
    web.setContentLength(CONTENT_LENGTH_UNKNOWN); web.send(200, "text/html", ""); web.sendContent_P(SETUP_PAGE); web.sendContent_P(TDECK_PAGE_EXTRA); web.sendContent(""); });
#else
    web.send_P(200, "text/html", SETUP_PAGE); });
#endif
  web.on("/settings.json", HTTP_GET, []() { noteReq(); webReply(200, "application/json", settingsToJson(S).c_str()); });
  web.on("/save", HTTP_POST, []() { noteReq(); handleSave(); });
  web.on("/sym0.png", HTTP_GET, []() { noteReq(); web.send_P(200, "image/png", (const char *)sym0Start, sym0End - sym0Start); });
  web.on("/sym1.png", HTTP_GET, []() { noteReq(); web.send_P(200, "image/png", (const char *)sym1Start, sym1End - sym1Start); });
  web.onNotFound([]() { noteReq(); web.sendHeader("Location", "http://192.168.4.1/", true); web.send(302, "text/plain", ""); });   // phones probe a few fixed addresses: send them to the page
  web.begin();
  dns.start(53, "*", WiFi.softAPIP());
  setupMode = true; savedAt = 0;
}
// Leaving phone setup restarts the device. Wi-Fi leaves the internal memory in small pieces (largest block 31 KB, against 106 KB after a start,
// measured on the T-Deck), too small for voice playback (32 KB) and Bluetooth (60 KB). The saved settings and messages are kept; what is only
// in memory and was switched on by hand (auto beacon, digipeater) is carried across in RTC memory.
static const uint32_t SETUP_RESUME = 0x5E7B0000;
static RTC_NOINIT_ATTR uint32_t setupResume;
static void stopSetup() {
  dns.stop(); web.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF);
  if (M.changed) { msgSave(); M.changed = false; }
  gpsPosSave();
  lgfx::LovyanGFX &D = fbOk ? (lgfx::LovyanGFX &)fb : (lgfx::LovyanGFX &)tft;
  D.fillScreen(TFT_BLACK); D.setTextSize(2); D.setTextColor(TFT_WHITE); D.setCursor((D.width() - 13 * 12) / 2, D.height() / 2 - 8); D.print("Restarting...");
  if (fbOk) fb.pushSprite(0, 0);
  setupResume = SETUP_RESUME | (autoBeacon ? 0x100 : 0) | (uint32_t)S.digiMode;
  delay(600);                                             // the word is seen, and the click is felt
  esp_restart();
}
// Once, at a start: put back what the restart from phone setup would have switched off.
static void setupRestore() {
  const uint32_t v = setupResume; setupResume = 0;
  if (esp_reset_reason() != ESP_RST_SW || (v & 0xFFFF0000) != SETUP_RESUME) return;
  if ((v & 0x100) && !autoBeacon) { autoBeacon = true; beacon.start(millis()); }
  S.digiMode = v & 0xFF;
}
static void drawSetup() {
  lgfx::LovyanGFX &D = fbOk ? (lgfx::LovyanGFX &)fb : (lgfx::LovyanGFX &)tft;
  D.fillScreen(TFT_BLACK);
#if SCREEN_NARROW
  D.fillRect(0, 0, SCREEN_W, 15, C_BAR); D.setTextSize(1);
  D.setTextColor(TFT_CYAN); D.setCursor(4, 4); D.print("1  JOIN THE WIFI");
  D.setCursor(202, 4); D.print("2  OPEN THE PAGE");
  char pay[64]; snprintf(pay, sizeof pay, "WIFI:T:WPA;S:%s;P:%s;;", apSsid, apPass);
  D.fillRect(4, 18, 138, 138, TFT_WHITE);   D.qrcode(pay, 7, 21, 132, 4);                       // version 4 = 33 modules, 4 px each
  D.fillRect(178, 18, 138, 138, TFT_WHITE); D.qrcode("http://192.168.4.1", 184, 24, 125, 2);    // version 2 = 25 modules, 5 px each
  D.setTextSize(1); D.setTextColor(C_GRAY); D.setCursor(4, 165); D.print("WiFi name"); D.setCursor(4, 184); D.print("Password"); D.setCursor(4, 203); D.print("Page");
  D.setTextSize(2); D.setTextColor(TFT_YELLOW); D.setCursor(70, 161); D.print(apSsid); D.setCursor(70, 180); D.print(apPass); D.setCursor(70, 199); D.print("192.168.4.1");
  D.setTextSize(1); D.setTextColor(TFT_WHITE); D.setCursor(4, 218); D.printf("Phones joined: %d   pages: %d", WiFi.softAPgetStationNum(), evReq);
  if (savedAt && millis() - savedAt < 6000) { D.setTextColor(TFT_GREEN); D.setCursor(224, 218); D.print("Settings saved"); }
  D.setTextColor(C_GRAY); D.setCursor(4, 230); D.print("Exit: Enter, Backspace or a trackball press");
#else
  D.fillRect(0, 0, 480, 15, C_BAR); D.setTextSize(1);
  D.setTextColor(TFT_CYAN); D.setCursor(4, 4); D.print("1  JOIN THE WIFI");
  D.setCursor(194, 4); D.print("PHONE SETUP");
  D.setCursor(312, 4); D.print("2  OPEN THE PAGE");
  // left: QR that joins the hotspot. right: QR that opens the setup page (works once the phone is on the hotspot; no pop-up needed)
  char pay[64]; snprintf(pay, sizeof pay, "WIFI:T:WPA;S:%s;P:%s;;", apSsid, apPass);
  D.fillRect(2, 18, 168, 168, TFT_WHITE);   D.qrcode(pay, 3, 19, 165, 4);                       // version 4 = 33 modules, 5 px each
  D.fillRect(310, 18, 168, 168, TFT_WHITE); D.qrcode("http://192.168.4.1", 319, 27, 150, 2);    // version 2 = 25 modules, 6 px each
  D.setTextColor(C_GRAY);
  D.setCursor(4, 192); D.print("Scan with the camera,"); D.setCursor(4, 203); D.print("then tap Join.");
  D.setCursor(312, 192); D.print("After joining, scan this"); D.setCursor(312, 203); D.print("to open the setup page.");
  // middle: the same things in words, for typing, and what the hotspot has seen
  const int x = 174;
  D.setTextColor(C_GRAY); D.setCursor(x, 22); D.print("WiFi name");
  D.setTextSize(2); D.setTextColor(TFT_YELLOW); D.setCursor(x, 32); D.print(apSsid);
  D.setTextSize(1); D.setTextColor(C_GRAY); D.setCursor(x, 58); D.print("Password");
  D.setTextSize(2); D.setTextColor(TFT_YELLOW); D.setCursor(x, 68); D.print(apPass);
  D.setTextSize(1); D.setTextColor(C_GRAY); D.setCursor(x, 94); D.print("Page address");
  D.setTextSize(2); D.setTextColor(TFT_YELLOW); D.setCursor(x, 104); D.print("192.168.4.1");
  D.setTextSize(1); D.setTextColor(TFT_WHITE); D.setCursor(x, 136); D.printf("Phones joined: %d", WiFi.softAPgetStationNum());
  D.setTextColor(C_GRAY);
  D.setCursor(x, 148); D.printf("joined %d  left %d", evJoined, evLeft);
  D.setCursor(x, 159); D.printf("IP given %d", evIp);
  D.setCursor(x, 170); D.printf("pages %d %.8s", evReq, lastReq);
  if (savedAt && millis() - savedAt < 6000) { D.setTextColor(TFT_GREEN); D.setCursor(x, 183); D.print("Settings saved"); }
  D.setTextColor(C_GRAY); D.setCursor(x, 203); D.print("Exit: Enter, Backspace");
  D.setCursor(x, 212); D.print("or a knob press");
#endif
  if (batBoxLevel) drawBatBox(D);                            // a battery warning covers the setup screen too
  if (fbOk) fb.pushSprite(0, 0);
}
static void setupTick() {
  dns.processNextRequest();
  web.handleClient();
  noInterrupts(); knobSteps = 0; interrupts();
  static uint32_t lastDrawS = 0; static int lastClients = -1; static bool lastSaved = false; static bool wasPressed = false;
  bool saved = savedAt && millis() - savedAt < 6000;
  int clients = WiFi.softAPgetStationNum();
  static int lastEv = -1; int evSum = evJoined + evLeft * 7 + evIp * 31 + evReq * 101;
  if (millis() - lastDrawS > 1000 || clients != lastClients || saved != lastSaved || evSum != lastEv) { lastDrawS = millis(); lastClients = clients; lastSaved = saved; lastEv = evSum; drawSetup(); }
  bool exitNow = false;
  if (uint8_t e = keys.poll()) { if ((e & 0x80) && ((e & 0x7F) == KEY_ENTER || (e & 0x7F) == KEY_BACKSPACE)) exitNow = true; }
  bool pressed = digitalRead(PIN_ROT_PRESS) == LOW;
  if (pressed && !wasPressed) exitNow = true;
  wasPressed = pressed;
  if (exitNow) { haptic.play(H_CLICK); stopSetup(); }
}

// Channel activity detection with a time limit. RadioLib's scanChannel() waits for the radio's "done" pin with no limit, and on this pager the
// main loop hung there until the watchdog reset it. A normal check takes a few LoRa symbols (about 33 ms each at SF12, about 1 ms at SF7).
static uint32_t cadTimeoutMs() { uint32_t t = (uint32_t)(12.0 * loraSymbolMs(radioSf, radioBw)); return t > 1500 ? t : 1500; }   // longer symbols (SF12, narrow bandwidth) take longer to check
static const int CAD_STUCK = -30000;                 // our own result: the check did not start or did not finish
static bool cadForceTimeout = false;                 // serial command PT: pretend the next check never finishes (tests the recovery)
static int scanChannelBounded() {
  bool forced = cadForceTimeout; cadForceTimeout = false;
  int st = radio->startChannelScan();
  if (st == RADIOLIB_ERR_NONE) {
    uint32_t t0 = millis();
    uint32_t cadMost = cadTimeoutMs();
    while (millis() - t0 < cadMost) {
      if (!forced && digitalRead(PIN_LORA_IRQ)) return radio->getChannelScanResult();
      yield();
    }
  }
  // stuck: note what the radio looked like (kept across restarts, printed by PW), then reset it
  plogRtc.cadTimeouts++; plogRtc.cadMs = millis(); plogRtc.cadStart = st;
  plogRtc.cadBusy = digitalRead(PIN_LORA_BUSY); plogRtc.cadIrq = radio->getIrqFlags();
  plogRtc.cadReinit = radioSetup() ? 1 : 0;
  rxFlag = false; rxApply();
  plog('c', plogRtc.cadReinit, (int)plogRtc.cadTimeouts);
  Serial.printf("channel check stuck%s: start %d, busy pin %d, irq flags 0x%04lx, radio reset %s\n", forced ? " (forced by PT)" : "",
                st, plogRtc.cadBusy, (unsigned long)plogRtc.cadIrq, plogRtc.cadReinit ? "ok" : "FAILED");
  return CAD_STUCK;
}

// Reads what the GPS has sent: the position, the satellites for the GPS screen, the heading. Called from the main loop, and while a
// transmission is on the air with the screen on.
// Every position report passes here before anything uses it. A position that is not believed counts as no fix, and gps.fix keeps the last
// one that was: the map, the beacons, distances and the saved position never see the other.
static void gateFix() {
  static double okLat = 0, okLon = 0; static bool okHave = false;
  bool ok = fixGate.feed(gps.fix.valid, gps.fix.lat, gps.fix.lon, gps.fix.speedKmh, millis(), utcNow(), gps.fix.sats, gps.fix.hdop,
                         gpsStrongSats(), gps.fix.haveAlt, gps.fix.altM, gps.fix.courseDeg);
  if (ok) { okLat = gps.fix.lat; okLon = gps.fix.lon; okHave = true; return; }
  gps.fix.valid = false;
  heading.moving = heading.sure = heading.steady = 0;     // the arrow wants unbroken readings
  if (okHave) { gps.fix.lat = okLat; gps.fix.lon = okLon; }
}
// A record every 5 s of how the pager moves beside what the GPS says (motionrec.h), and a restart for a receiver that is stuck (fixgate.h).
static void gpsRestartReceiver() { uint8_t f[12]; Serial1.write(f, ubxColdStart(f)); Serial1.flush(); fixGate.resetDone(millis(), utcNow()); }
static void gpsHealthTick() {
  if (!demoMode && !gpsSleeping && fixGate.wantsReset(millis())) { gpsRestartReceiver(); say("GPS stuck: restarting it"); }
  static uint32_t at = 0; static double lastTurn = 0; static uint32_t lastRun = 0, lastSteps = 0;
  if (!gyroOn || screenState == 2) { at = 0; return; }        // the motion record is for the screen on
  if (!at) { at = millis(); lastTurn = gyroT.deg; lastRun = gyroT.run; lastSteps = motionCount[2]; uint16_t a, b, c; motionStats.take(a, b, c); return; }
  if (millis() - at < MREC_MS) return;
  at = millis();
  MotionRec m = {}; m.utc = utcNow(); motionStats.take(m.shake, m.peak, m.samples);
  m.turn = (int16_t)(gyroT.run == lastRun ? lround(gyroT.deg - lastTurn) : 0); lastTurn = gyroT.deg; lastRun = gyroT.run;
  m.steps = (uint8_t)std::min<uint32_t>(motionCount[2] - lastSteps, 255); lastSteps = motionCount[2];
  m.kmh = (uint8_t)(gps.fix.speedKmh > 255 ? 255 : lround(gps.fix.speedKmh)); int s = gpsStrongSats(); m.strong = (uint8_t)(s < 0 ? 255 : s);
  m.flags = (gps.fix.valid ? 1 : 0) | (fixGate.driving ? 2 : 0) | (gyroTurnReady(gyroT, millis()) ? 4 : 0);
  motionLog.add(m);
}
static void gpsRead() {
  while (Serial1.available()) {
#ifdef GPS_MODES
    if (millis() - lastGpsByte > 300) gmBurstAt = millis();     // the first character after a pause: a burst begins
#endif
    lastGpsByte = millis(); gpsWinBytes++;
    if (demoMode) { Serial1.read(); continue; }                // demo: the real GPS is ignored
    char gc = (char)Serial1.read(); unsigned long badBefore = gps.bad; bool gpsUpdate = gps.feed(gc);
    satFeed(gc);
    if (gc == '\n') { int k = getCpuFrequencyMhz() < 80; if (gps.bad != badBefore) nmeaBad[k]++; else nmeaOk[k]++; }
    { static uint32_t seenVel = 0;                               // a new speed and course reading: turn the map if the direction changed
      if (gps.fix.velSeq != seenVel) { seenVel = gps.fix.velSeq;
        if (gps.fix.valid && fixGate.beaconOk()) { smartKmh = gps.fix.speedKmh; smartCourse = gps.fix.courseDeg; smartKmhAt = millis(); turnFeed(turnW, gps.fix.speedKmh, gps.fix.courseDeg, millis()); if (turnW.steady >= TB_STEADY_READINGS) gyroCalibrate(gyroH, gps.fix.speedKmh, gps.fix.courseDeg, millis(), nullptr); }   // doubtful positions give no speed and no turns
        // while transmitting (and just after) the GPS course is spoiled: with the gyro-steadied heading on, it is not used at all
        bool courseOk = !S.gyroHeading || (!txOnAir && (int32_t)(millis() - txGuardUntil) >= 0);
        if (gps.fix.valid && courseOk) {
          if (headingUpFeed(heading, gps.fix.speedKmh, gps.fix.courseDeg, gps.fix.lat, gps.fix.lon, utcNow(), {gyroTurnReady(gyroT, millis()), gyroT.run, gyroT.deg})) dirty = true;
          if (S.gyroHeading && heading.acceptedNow && hdgFilter.gps(heading.acceptedCourse, true, heading.released)) dirty = true;
        }
        if (!courseOk) hdgSkipped++;
        if (hdgFilter.ev & HF_EV_SNAP) hdgSnaps++;
        if (!hdgRec) hdgRec = (HdgRec *)ps_calloc(HDG_REC_N, sizeof(HdgRec));
        if (hdgRec) { HdgRec &r = hdgRec[hdgRecN++ % HDG_REC_N]; r.utc = utcNow(); r.kmh10 = (int16_t)lround(gps.fix.speedKmh * 10); r.gps10 = gps.fix.courseDeg < 0 ? -1 : (int16_t)lround(gps.fix.courseDeg * 10);
          r.shown10 = (heading.have || hdgFilter.have) ? (int16_t)lround(headingShown() * 10) : -1; r.old10 = heading.have ? (int16_t)lround(heading.deg * 10) : -1;
          r.flags = (S.gyroHeading ? 1 : 0) | (courseOk ? 0 : 2) | ((hdgFilter.ev & HF_EV_SNAP) ? 4 : 0) | ((hdgFilter.ev & HF_EV_TURNING) ? 8 : 0) | (heading.stopped ? 16 : 0) | (hdgFilter.have ? 32 : 0) | (gps.fix.valid ? 0 : 64); hdgFilter.ev = 0; }
        } }      // north-up too: my chevron turns
    if (!gpsUpdate) continue;
    gateFix();
    if (gps.fix.valid) gpsEverFix = true;
#ifdef BOARD_TDECK
    if (gps.fix.valid) { wakeLat = gps.fix.lat; wakeLon = gps.fix.lon; }
#endif
    myFix.feed(gps.fix.valid, gps.fix.lat, gps.fix.lon, gps.fix.speedKmh, gps.fix.courseDeg, millis(), utcNow());
    pred.fix(gps.fix.valid, gps.fix.lat, gps.fix.lon, gps.fix.speedKmh, gps.fix.courseDeg, millis());
    // only redraw when my dot would move at least a pixel at this zoom, or the fix appeared/vanished
    static bool lastValid = false; static double lastX = 0, lastY = 0;
    double gx = 0, gy = 0; if (gps.fix.valid) toPx(gps.fix.lat, gps.fix.lon, ZOOMS[zi], gx, gy);
    if (gps.fix.valid != lastValid || (gps.fix.valid && (fabs(gx - lastX) >= 1.0 || fabs(gy - lastY) >= 1.0))) {
      lastValid = gps.fix.valid; lastX = gx; lastY = gy; dirty = true;
    }
  }
}

// Sends one frame. With the screen on, the pager goes on reading the GPS and redraws the map while the radio sends, so my marker keeps
// moving (fixhold.h); the radio needs nothing from the processor meanwhile, and the display and card can use the bus. With the screen off it
// is the library's plain blocking send, as before.
static int radioSend(const unsigned char *f, size_t len) {
#ifdef NO_TRANSMIT
  // TEST BUILD for a pager without a LoRa antenna (env:notx): nothing is ever sent. Every transmission in this firmware goes through here.
  (void)f; Serial.printf("NO TRANSMIT build: %u bytes not sent\n", (unsigned)len); return -1;
#endif
  myFix.txBegins();
  if (screenState == 2 || setupMode) { int st = radio->transmit((uint8_t *)f, len); myFix.txEnded(millis()); txGuardUntil = millis() + HF_TX_GUARD_MS; return st; }
  int st = radio->startTransmit((uint8_t *)f, len);
  if (st == RADIOLIB_ERR_NONE) {
    txOnAir = true;
    uint32_t t0 = millis(), most = 5 + (uint32_t)(radio->getTimeOnAir(len) * 5 / 1000), drawnAt = 0;     // the library's own time limit
    double wasLat = 0, wasLon = 0; FixShow was = FIX_NONE;
    while (!digitalRead(PIN_LORA_IRQ)) {                    // goes high when the frame has been sent
      if (millis() - t0 > most) { st = RADIOLIB_ERR_TX_TIMEOUT; break; }
      esp_task_wdt_reset();
      gpsRead();
      double la = 0, lo = 0; FixShow now = myFix.show(millis(), la, lo);
      if (!vcOnVoice && !ui.active() && !mainMenu.on && !helpOn && millis() - drawnAt >= 300 && (now != was || la != wasLat || lo != wasLon)) {
        was = now; wasLat = la; wasLon = lo; drawnAt = millis();
        if ((now == FIX_LIVE || now == FIX_HELD) && chase.followingMe() && !chase.paused) { clat = la; clon = lo; }
        render();
      }
      delay(5);
    }
    int done = radio->finishTransmit(); if (st == RADIOLIB_ERR_NONE) st = done;
    txOnAir = false; dirty = true;
  }
  myFix.txEnded(millis()); txGuardUntil = millis() + HF_TX_GUARD_MS;
  return st;
}

// Put one frame on the air after listening first (channel activity detection, up to 3 tries with a random wait).
// Returns 0 = sent, 1 = channel busy (nothing sent), 2 = the radio failed. Blocks about 3 s at SF12, far less at a lower spreading factor.
static int txFrame(const unsigned char *f, size_t len) {
  if (demoMode || vcOnVoice) return 1;                 // demo mode never transmits; on the voice channel APRS is paused                              // demo mode never transmits
  bool free = false;
  for (int tries = 0; tries < 3 && !free; tries++) {
    pstage(20); int c = scanChannelBounded(); pstage(21);
    if (c == CAD_STUCK) { txBack.failed(millis()); return 2; }     // nothing sent; the radio has been reset, the caller tries again later
    if (c == RADIOLIB_CHANNEL_FREE) free = true; else delay(300 + (esp_random() % 1200));
  }
  if (!free) { rxApply(); return 1; }
  // On battery the knob lines pick up transmitter noise and their pin-change interrupts can fire thousands of times a second, which trips the
  // interrupt watchdog (seen on this pager by the Meshtastic project). So the knob interrupts are off while we transmit.
  detachInterrupt(PIN_ROT_A); detachInterrupt(PIN_ROT_B);
#ifdef BOARD_TDECK
  ballStop();
#endif
  // The antenna icon turns red while we are on the air. transmit() blocks, so it is drawn straight onto the panel just before (a few ms, far
  // quicker than a full redraw), on the map only and never with the screen off; the next redraw puts the normal icon back.
  if (screenState != 2 && stView != 3 && !ui.active() && !mainMenu.on && !helpOn && !setupMode && !tcalOn()) { drawUiIcon(tft, UI_TX_NOW, tft.width() - ICON_COL_W / 2, IY_TX); dirty = true; }
  pstage(22); int st = radioSend(f, len); pstage(23);
  kLast = (digitalRead(PIN_ROT_A) << 1) | digitalRead(PIN_ROT_B); kAcc = 0; knobSteps = 0;
  attachInterrupt(PIN_ROT_A, knobIsr, CHANGE); attachInterrupt(PIN_ROT_B, knobIsr, CHANGE);
#ifdef BOARD_TDECK
  ballBegin();
#endif
  rxFlag = false;                                   // the TX-done interrupt shares the receive pin
  rxApply();
  pstage(24); M.noteTx(millis());
  if (st == RADIOLIB_ERR_NONE) { txBack.sent(); bleForwardFrame(f, len); return 0; }
  txBack.failed(millis()); return 2;
}
// A message or ack from the engine: "CALL>TOCALL,PATH" + the engine's info part.
static int txEngineItem(const msg::TxItem &it) {
  std::string t = msg::tnc2(S.call, TOCALL, it.direct ? "" : S.path, it.info);        // voice call control goes direct: no digipeater repeats it
  unsigned char f[260]; if (t.size() + 3 > sizeof f) return 2;
  f[0] = 0x3C; f[1] = 0xFF; f[2] = 0x01; memcpy(f + 3, t.data(), t.size());
  int r = txFrame(f, t.size() + 3);
  Serial.printf("tx %s (%u bytes): %s\n", r == 0 ? "sent" : (r == 1 ? "BUSY" : "FAILED"), (unsigned)(t.size() + 3), t.c_str());
  return r;
}

// Send one position beacon now. Listens first (channel activity detection, up to 3 tries with a random wait) and gives up if the
// channel stays busy. Returns true if it went out. Blocks about 3 s at SF12, far less at a lower spreading factor.
static bool sendBeacon(bool automatic = false) {
  pstage(19);
  if (demoMode) { say("Demo mode: nothing is sent"); return false; }
  if (!radioOk) { say("No radio"); return false; }
  if (strcmp(S.call, "N0CALL") == 0) { if (!automatic) refuse(REF_NO_CALL); else { say("Set your call sign: press Enter"); haptic.play(H_ERROR); } return false; }
  if (!gps.fix.valid) { blogBeacon('N', 0); if (!automatic) refuse(REF_NO_FIX); else { say("No GPS fix: no beacon"); haptic.play(H_ERROR); } return false; }
  if (!fixGate.beaconOk()) { if (!automatic) { say("GPS not steady yet: try again shortly"); haptic.play(H_ERROR); } return false; }
  unsigned char f[200];
  const char *cmt = commentTurn.withComment(S.commentEvery) ? S.comment : "";
  size_t len;
  if (S.beaconFormat == 1) {                       // compressed: with course and speed when a recent reading says the pager is moving (a still pager's course wanders)
    bool moving = beacon.speedKmh >= 3.0 && smartCourse >= 0;
    len = aprsBuildBeaconCompressed(f, sizeof f, S.call, TOCALL, S.path, gps.fix.lat, gps.fix.lon, S.table, S.sym, moving ? smartCourse : -1, moving ? beacon.speedKmh : -1,
                                    (S.sendAltitude && gps.fix.haveAlt) ? gps.fix.altM : NAN, cmt);
  } else {
    char withAlt[64]; withAlt[0] = 0;
    if (S.sendAltitude && gps.fix.haveAlt) { char al[12]; aprsAltitudeField(al, gps.fix.altM); snprintf(withAlt, sizeof withAlt, "%s%s", al, cmt); cmt = withAlt; }     // the altitude goes in front of the comment
    len = aprsBuildBeacon(f, sizeof f, S.call, TOCALL, S.path, gps.fix.lat, gps.fix.lon, S.table, S.sym, cmt);
  }
  if (!len) { say("Beacon too long"); return false; }
  say("Sending beacon..."); if (!ui.active() && screenState != 2) render();   // never draw while the screen is off: the panel is asleep and its bus was just woken from light sleep
  double sentLat = gps.fix.lat, sentLon = gps.fix.lon;          // newer reports may be read while it is being sent
  int r = txFrame(f, len);
  blogBeacon('B', r);
  if (r == 1) { say("Channel busy: beacon skipped"); return false; }
  if (r != 0) { say("TX failed"); if (!automatic || txBack.buzz()) haptic.play(H_ERROR); return false; }   // you asked: always buzz; on its own: once
  txCount++; beacon.sent(millis(), sentLat, sentLon); lastBeaconUtc = utcNow();
  if (gyroW.active) gyroWakeEnd(gyroW, gyroH, millis()); else gyroRebase(gyroH);       // count turning from this beacon
  turnSent(turnW);
  commentTurn.beaconSent(); statusPlan.beaconSent(millis(), S.status[0] != 0, (uint32_t)S.statusMin * 60000UL);
  pstage(25); haptic.play(H_MESSAGE); pstage(26); say("Beacon sent");
  return true;
}

#ifdef BLE_BENCH
#include "blebench.h"          // measurement build: the BLE TNC service on the bench (never transmits)
#endif
#ifndef BLE_BOARD
static bool bleOn() { return false; } static bool bleConnected() { return false; } static void bleForwardFrame(const unsigned char *, size_t) {} static void bleStop() {} static void bleTick() {} static void bleInfo() {} static void bleTestFrame() {} static void bleSpeedTest() {} static void bleInjectTest() {} static void bleCycleTest(int) {} static void bleLeakStages() {}      // the T-Deck follows the pager
#else
#include "bletnc.h"
#include "phonevoice.h"
#endif
// The digipeater (digipeat.h): the repeat that is due goes out after listening first (txFrame). Nothing wakes the screen, plays a sound or buzzes; the notice
// shows only if the screen is on already.
static void digiTick() {
  if (S.digiMode == dg::OFF) return;
  if (!radioOk || demoMode || vcOnVoice || vcCall.state() != vc::IDLE || strcmp(S.call, "N0CALL") == 0 || (batPct >= 0 && batPct <= 10 && !batCharging)) { digi.clear(); return; }
  if (!txBack.allowed(millis())) return;
  dg::Job *j = digi.due(millis()); if (!j) return;
  const int r = txFrame((const unsigned char *)j->text, j->len);
  Serial.printf("digi: %s (%u bytes): %s\n", r == 0 ? "repeated" : (r == 1 ? "BUSY" : "FAILED"), (unsigned)j->len, j->text + 3);
  if (r == 0) {
    digi.sent(j, millis()); txCount++;
    if (screenState != 2) { static char note[40]; size_t n = 0; while (j->text[3 + n] != '>' && n < 9) n++; snprintf(note, sizeof note, "Repeated %.*s", (int)n, j->text + 3); say(note); }
  } else digi.busy(j, millis(), esp_random() & 0xFFFF);
}

// The status report, a packet of its own, a little after a beacon (see beacontext.h). It needs no position. Quiet: no box on the screen.
static void sendStatus() {
  if (demoMode || !radioOk || strcmp(S.call, "N0CALL") == 0) { statusPlan.cancel(); return; }
  unsigned char f[200];
  size_t len = aprsBuildStatus(f, sizeof f, S.call, TOCALL, S.path, S.status);
  if (!len) { statusPlan.cancel(); return; }
  int r = txFrame(f, len);
  blogBeacon('S', r);
  if (r == 0) statusPlan.sent(millis()); else statusPlan.notSent(millis());
  Serial.printf("status %s (%u bytes)\n", r == 0 ? "sent" : (r == 1 ? "BUSY" : "FAILED"), (unsigned)len);
}

// ---- Power off: the charger disconnects the battery (see boards/tpager/board_chips.h).
static void speechStop();
static void powerOff() {
#ifdef BOARD_TDECK
  say("Use the power switch to switch off"); return;
#endif
  speechStop();
  if (usbPresent()) { refuse(REF_POWER_USB); return; }
  autoBeacon = false;                                   // tidy up first: nothing on the air, messages saved
  if (M.changed) { msgSave(); M.changed = false; }
  if (radioOk) radio->sleep();
  lgfx::LovyanGFX &D = fbOk ? (lgfx::LovyanGFX &)fb : (lgfx::LovyanGFX &)tft;
  D.fillScreen(TFT_BLACK); D.setTextSize(2); D.setTextColor(TFT_WHITE); D.setCursor(150, 98); D.print("Powering off...");
  if (fbOk) fb.pushSprite(0, 0);
  haptic.play(H_CLICK); delay(700);
  int v = boardBatteryDisconnect();                    // battery path off: the pager loses power here
  delay(1500);
  boardBatteryReconnect(v);                            // still running: it did not work; put the battery path back
  if (radioOk) rxApply();
  say("Power off did not work"); haptic.play(H_ERROR); dirty = true;
}
// ---- Low battery (batterywarn.h): a sound, a buzz and a message at "low" and "very low"; at "empty" a last warning, then a clean power off.
static BatteryWatch batWatch;
// The sound for a received message (the setting "msgSound"). It is asked for here and played on the next pass of the loop, so the message
// is on the screen first.
static int refusalWas = 0;                  // the refusal to be spoken (the box may be closed by a key before the speech is made)
static void refuse(int why) {
  refusalWas = why; refusalOn = why; refusalAt = millis(); dirty = true; ui.dirty = true;
  haptic.play(H_ERROR);
  if (S.msgSound == MSND_READ) msgSoundDue = SOUND_REFUSAL;           // played on the next pass, with the box already on the screen
}
static void chirp() { std::vector<int16_t> s; if (makeMsgSound(MSND_ROBOT, SPK_PEAK, s)) spkPlaySamples(xp, s.data(), s.size()); }   // no voice: at least a sound
static void speechStop() { speechFinish(xp, true); }
static void msgSoundTick() {
  if (!msgSoundDue) return;
  if (speechOn && msgSoundDue == MSND_READ) return;                    // the next message waits its turn
  int k = msgSoundDue; msgSoundDue = 0;
  if (screenState != 2 && !setupMode && dirty) {           // whatever the sound is about must be on the screen first: playing takes a second or two
    if (!ui.active()) { render(); dirty = false; }
    else { lgfx::LovyanGFX &D = fbOk ? (lgfx::LovyanGFX &)fb : (lgfx::LovyanGFX &)tft; ui.draw(D); drawBatBox(D); if (fbOk) fb.pushSprite(0, 0); }
  }
  if (getCpuFrequencyMhz() < 80) cpuSet(80);                // the sound clock needs it; screenTick lowers the speed again
  spkVolume = volumeRegister(S.volume);
#ifdef BOARD_TDECK
  if (k == SOUND_LOCKED) { std::vector<int16_t> s; pocketDuh(s, SPK_PEAK); spkPlaySamples(xp, s.data(), s.size()); }
  else if (k == SOUND_LOCK_SAY) { if (!speechBegin(xp, POCKET_HOW)) chirp(); }
  else
#endif
  if (k == MSND_READ || k == SOUND_SAY || k == SOUND_REFUSAL) {   // read aloud, and the spoken refusal: PicoTTS makes the speech now (tts.cpp), then it is played
    std::string text;
    if (k == SOUND_REFUSAL) text = refusalSpeech(refusalWas);               // what the box says; a message waiting to be read is left as it is
    else { text = speakDue.empty() ? speakMessage("N0DEMO-5", "This is how a message is read aloud.") : speakDue; speakDue.clear(); }
    if (!speechBegin(xp, text)) chirp();                                    // plays in the background (speechplay.h)
  }
  else if (k == MSND_VOICE) spkPlaySamples(xp, (const int16_t *)voiceStart, (size_t)(voiceEnd - voiceStart) / 2);
  else { std::vector<int16_t> s; if (makeMsgSound(k, SPK_PEAK, s)) spkPlaySamples(xp, s.data(), s.size()); }
  esp_task_wdt_reset();
}
static bool screenTouch();
static void batteryBox(int level) {
  batBoxLevel = level; batBoxUntil = millis() + BAT_BOX_MS; dirty = true; ui.dirty = true;
  if (setupMode) { drawSetup(); return; }
  if (screenState == 2) return;
  if (!ui.active()) render();
  else { ui.draw(fbOk ? (lgfx::LovyanGFX &)fb : (lgfx::LovyanGFX &)tft); drawBatBox(fbOk ? (lgfx::LovyanGFX &)fb : (lgfx::LovyanGFX &)tft); if (fbOk) fb.pushSprite(0, 0); }
}
static void batteryWarn(int level) {
  batNotice = screenState == 2 ? level : 0;
  batteryBox(level);                                        // on the screen before the sound, which takes a second or two
  plog('B', level, batMv);
  haptic.play(H_ERROR);
  if (S.batSound) {
    if (getCpuFrequencyMhz() < 80) cpuSet(80);              // the sound clock needs it; screenTick lowers the speed again
    spkVolume = volumeRegister(warningVolume(S.volume));
    spkPlay(xp, level);
    esp_task_wdt_reset();
  }
}
static void batteryWatchTick() {
  if (batOff.counting()) {                                  // counting down to the switch-off
    switch (batOff.step(millis(), usbPresent())) {
      case BATOFF_CANCELLED: batBoxLevel = 0; batWatch.reset(); say("USB connected: staying on"); break;
      case BATOFF_NOW:
        powerOff();                                         // if it does not work, the watch will say "empty" again
        break;
      default: {                                            // redraw the countdown once a second
        static uint32_t countAt = 0;
        if (millis() - countAt >= 1000) { countAt = millis(); if (screenState != 2) { if (ui.active()) ui.dirty = true; else dirty = true; } }
      }
    }
    return;
  }
  static uint32_t seen = 0; if (batReads == seen) return; seen = batReads;
#ifdef BOARD_TDECK
  int pct = batPct, mv = 0; bool external = batCharging;     // warnings only, from the estimated percentage: with no voltage given, "empty" is never reached
#else
  int pct = batPct, mv = batMv; bool external = batCharging || usbPresent();
#endif
#ifdef BATTERY_TEST
  // TEST BUILD ONLY (env:battest): on battery the readings are made up, to hear every warning and see the real switch-off in a few minutes.
  static uint32_t unpluggedAt = 0;
  if (external) unpluggedAt = 0; else if (!unpluggedAt) unpluggedAt = millis() | 1;
  uint32_t away = unpluggedAt ? (millis() - unpluggedAt) / 1000 : 0;
  pct = 80; mv = away >= 180 ? 3290 : away >= 120 ? 3480 : away >= 60 ? 3580 : 3900;
#endif
  BatteryEvent e = batWatch.feed(pct, mv, external);
  if (e == BATW_NONE) return;
  if (e == BATW_EMPTY) { screenTouch(); batOff.start(millis()); batteryWarn(3); return; }
  batteryWarn((int)e);
}

static void openMainMenu() {
  stEdit = -1; freqAdj = false; mainMenu.n = 0; mainMenu.sel = 0; mainMenu.on = true; strcpy(mainMenu.title, "Menu");
  mainMenu.info1[0] = mainMenu.info2[0] = mainMenu.info3[0] = 0;                // battery current from the fuel gauge, with words: negative = the battery is giving power
#ifdef BOARD_TDECK
  if (tdBat.usb) strcpy(mainMenu.info1, "Battery: on USB power");
  else if (tdBat.mv) snprintf(mainMenu.info1, sizeof mainMenu.info1, "Battery %d.%02d V; the percentage is an estimate", tdBat.mv / 1000, (tdBat.mv % 1000) / 10);
  else strcpy(mainMenu.info1, "Battery: no reading");
#else
  { int ma; if (boardBatteryMilliamps(ma)) {
      char vt[24] = ""; if (batMv > 2500) snprintf(vt, sizeof vt, ", %d.%02d V", batMv / 1000, (batMv % 1000) / 10);            // the voltage, from the fuel gauge (read every 5 s)
      if (ma < 0) snprintf(mainMenu.info1, sizeof mainMenu.info1, "Battery, screen on:   using %d mA%s", -ma, vt); else snprintf(mainMenu.info1, sizeof mainMenu.info1, "Battery, screen on:   charging %d mA%s", ma, vt);
      if (!asleepHave) { strcpy(mainMenu.info2, "Battery, screen off:  no reading yet"); strcpy(mainMenu.info3, "Let the screen go off for a minute, then wake it."); }
      else if (asleepAvg < 0) snprintf(mainMenu.info2, sizeof mainMenu.info2, "Battery, screen off:  using %d mA (average)", -asleepAvg);
      else snprintf(mainMenu.info2, sizeof mainMenu.info2, "Battery, screen off:  USB was plugged in");
    } else { strcpy(mainMenu.info1, "Battery current: no reading from the gauge"); } }
#endif
  mmAdd("Messages", MA_MESSAGES); mmAdd("Phone setup", MA_SETUP); mmAdd("Beacon now", MA_BEACON);
  if (S.voiceOn) mmAdd("Monitor voice channel", MA_MONITOR);
#ifdef BOARD_TDECK
  mmAdd("Lock screen", MA_LOCK);
#endif
  if (!chase.followingMe()) { char t[32]; snprintf(t, sizeof t, "Following %s: follow me", chase.call); mmAdd(t, MA_FOLLOW_ME); }
  else if (nOrd && selCall[0]) { char t[32]; snprintf(t, sizeof t, "Follow %s", selCall); mmAdd(t, MA_FOLLOW_STATION); }     // the station selected in the list
  mmAdd(chase.keepScreen ? "Screen is kept on: turn off" : "Keep screen on...", chase.keepScreen ? MA_KEEP_OFF : MA_KEEP_ASK);
  mmAdd(autoBeacon ? "Auto-beacon is ON: turn off" : "Auto-beacon is OFF: turn on", MA_AUTO);
  mmAdd("Settings...", MA_MAPOPTS);
  mmAdd("GPS satellites", MA_GPS);
#ifdef BOARD_TDECK
  mmAdd("Help, restart history", MA_HELP); mmAdd("Close menu", MA_CLOSE);      // the T-Deck has a power switch
#else
  mmAdd("Help, restart history", MA_HELP); mmAdd("Power off", MA_POWEROFF_ASK); mmAdd("Close menu", MA_CLOSE);
#endif
  dirty = true;
}
static void toggleHeadingUp() {
  S.headingUp = !S.headingUp; dirty = true;
  { Preferences p; p.begin("pgr-aprs", false); p.putString("headup", S.headingUp ? "1" : "0"); p.end(); }   // only this one: S may hold values a test build forced
  say(!S.headingUp ? "Map: north up" : heading.have ? "Map: heading up" : "Map: heading up once you are moving");
}
// Heading-up, terrain and trail outline. It stays open after a change, so the result of one press is visible in the row.
static void openMapMenu(int sel) {          // "Settings": the groups; everything the phone page sets is reached from here
  stEdit = -1; freqAdj = false; mainMenu.n = 0; mainMenu.on = true; strcpy(mainMenu.title, "Settings");
  mainMenu.info1[0] = mainMenu.info2[0] = mainMenu.info3[0] = 0;
  { char t[40]; snprintf(t, sizeof t, "My station: %s...", S.call); mmAdd(t, MA_STATION); }
  mmAdd("Beacons...", MA_GROUP_BEACON);
  { char t[40]; char rl[8]; loraLabel(rl, sizeof rl); snprintf(t, sizeof t, "Radio: %s %.3f MHz...", rl, radioFreq); mmAdd(t, MA_RADIO); }
  mmAdd("Map...", MA_GROUP_MAP);
  mmAdd("Screen and sound...", MA_GROUP_SCREEN);
  mmAdd("GPS, power and clock...", MA_GROUP_GPS);
  mmAdd("LoRa Voice (experimental)...", MA_GROUP_VOICE);
  mmAdd("Digipeater...", MA_GROUP_DIGI);
#ifdef BLE_BOARD
#ifdef BLE_BOARD
  mmAdd("Bluetooth LE TNC...", MA_GROUP_BLE);                  // the T-Deck follows the pager later (phase 7)
#endif
#endif
  mmAdd("Close menu", MA_CLOSE);
  mainMenu.sel = sel; dirty = true;
}
// ---- One group of settings (menuopts.h): each line shows its value; a press moves it on, keeps it and applies it.
static int optGroup = 0, optRow[11];                       // the group on the screen, and which MENU_OPTS entry each row is
static void openGroup(int g, int sel) {
  stEdit = -1; freqAdj = false; mainMenu.n = 0; mainMenu.on = true; strncpy(mainMenu.title, menuGroupTitle(g), sizeof mainMenu.title - 1); optGroup = g;
  strcpy(mainMenu.info1, "Press a line to change it."); mainMenu.info2[0] = mainMenu.info3[0] = 0;
  if (g == MG_DIGI) {                                          // the digipeater itself is not a saved setting: off at every power-on
    char t[48]; snprintf(t, sizeof t, "Digipeater: %s", S.digiMode == dg::WIDE ? "wide (WIDE1-1, WIDE2-N)" : S.digiMode == dg::FILL_IN ? "fill-in (WIDE1-1)" : "off");
    optRow[mainMenu.n] = -1; mmAdd(t, MA_DIGI_MODE);
    snprintf(mainMenu.info2, sizeof mainMenu.info2, "Repeated %u, skipped %u since power-on.", (unsigned)digi.repeated, (unsigned)(digi.skipped + digi.cancelled));
  }
#ifdef BLE_BOARD
  if (g == MG_BLE) {                                           // the Bluetooth mode is not a saved setting: off at every power-on
    char t[48]; snprintf(t, sizeof t, "Bluetooth: %s%s", bl::startName(S.bleStart), S.bleStart == bl::AT_START && S.bleMode == bl::OFF ? ", now off" : ""); optRow[mainMenu.n] = -1; mmAdd(t, MA_BLE_MODE);
    strcpy(mainMenu.info1, S.bleStart == bl::AT_START ? "Off if no phone in 5 minutes." : S.bleStart == bl::ALWAYS ? "Sleeps with the phone linked." : "Press a line to change it.");
    strcpy(mainMenu.info2, bleConnected() ? "Phone connected." : bleOn() ? "Waiting for a phone." : "Not running.");
    snprintf(mainMenu.info3, sizeof mainMenu.info3, "Out %u, in %u, sent %u, refused %u.", (unsigned)bleToPhone, (unsigned)bleFromPhone, (unsigned)bleSent, (unsigned)bleRefused);
  }
#endif
  for (int i = 0; i < MENU_OPT_COUNT; i++) { const MenuOpt &o = MENU_OPTS[i]; if (o.group != g || mainMenu.n >= 11) continue;
#ifdef BOARD_TDECK
    if (!tdeckHasOpt(o.key)) continue;
#else
    if (!strcmp(o.key, "startsnd")) continue;                 // the pager has no start-up sound
#endif
    char t[40];
    if (o.kind == MO_HEADING) snprintf(t, sizeof t, "Heading up: %s", S.headingUp ? "ON" : "off");
    else if (o.kind == MO_BRIGHT) snprintf(t, sizeof t, "Brightness: %d of %d", brightStep(S.brightness) + 1, BRIGHT_STEPS);
    else if (o.kind == MO_VOLUME) snprintf(t, sizeof t, "Speaker volume: %d of %d", S.volume, VOLUME_MOST);
    else if (o.kind == MO_MSGSOUND) snprintf(t, sizeof t, "Mail: %s", msgSoundName(S.msgSound));
    else snprintf(t, sizeof t, "%s", menuOptText(S, o).c_str());
    optRow[mainMenu.n] = i; mmAdd(t, MA_OPT);
  }
  if (g == MG_BEACON) { optRow[mainMenu.n] = -1; mmAdd("Beacon contents...", MA_GROUP_CONTENT); }
  mmAdd("Back", MA_OPT_BACK); mmAdd("Close menu", MA_CLOSE);
  mainMenu.sel = sel; dirty = true;
}
static void groupPress(int row) {
  const MenuOpt &o = MENU_OPTS[optRow[row]]; int g = optGroup;
  Preferences p;
  if (o.kind == MO_HEADING) toggleHeadingUp();
#ifdef BOARD_TDECK
  else if (o.kind == MO_TOUCHCAL) { touchCalMenuRow = row; touchCalStart(false, true); return; }
#endif
  else if (o.kind == MO_VOLUME) { S.volume = S.volume >= VOLUME_MOST ? 1 : S.volume + 1; p.begin("pgr-aprs", false); p.putString("vol", String(S.volume)); p.end(); msgSoundDue = S.msgSound ? S.msgSound : MSND_ROBOT; }   // each step is heard
  else if (o.kind == MO_MSGSOUND) { S.msgSound = msgSoundNext(S.msgSound); p.begin("pgr-aprs", false); p.putString("msgsnd", String(S.msgSound)); p.end(); msgSoundDue = S.msgSound; }
  else if (o.kind == MO_BRIGHT) { S.brightness = BRIGHT_LEVEL[(brightStep(S.brightness) + 1) % BRIGHT_STEPS]; p.begin("pgr-aprs", false); p.putString("bright", String(S.brightness)); p.end(); tft.setBrightness(S.brightness); }
  else {
    std::string v = menuOptNext(S, o);
    p.begin("pgr-aprs", false); p.putString(o.key, v.c_str());                 // this one only: S may hold values a test build forced
    if (!strcmp(o.key, "movem")) p.putString("move200", "1");                  // chosen by hand: the old-default upgrades leave it alone
    if (!strcmp(o.key, "slow40") || !strcmp(o.key, "gpsoff")) p.putString("pwron", "1");
    if (!strcmp(o.key, "gpsmo")) p.putString("mot1", "1");
    if (!strcmp(o.key, "gpssl") || !strcmp(o.key, "gpsst")) p.putString("tdgp1", "1");        // chosen by hand: the GPS wake upgrade leaves it alone
    p.end();
    if (!strcmp(o.key, "comev")) commentTurn.restart();
    applySettings();
  }
  openGroup(g, row);
}
// ---- Radio: the channel (presets, spreading factor, bandwidth, frequency). Each press changes it at once and keeps it. The frequency is moved with the
// knob in its own small window: it changes by the step, a press of the knob changes the step, Enter keeps it, Back cancels.
static const double FREQ_STEPS_KHZ[] = {2.5, 12.5, 100.0, 1000.0};
static void saveRadioSettings() { Preferences p; p.begin("pgr-aprs", false); p.putString("sf", String(S.sf)); p.putString("bw", String(S.bwKHz, 2)); p.putString("freq", String(S.freqMHz, 4)); p.end(); }   // only these: S may hold values a test build forced
static void openRadioMenu(int sel) {
  stEdit = -1; freqAdj = false; mainMenu.n = 0; mainMenu.on = true; strcpy(mainMenu.title, "Radio");
  snprintf(mainMenu.info1, sizeof mainMenu.info1, "A 70-byte beacon takes %.2f s on the air.", loraAirtimeMs(S.sf, S.bwKHz, 70) / 1000.0);
  strcpy(mainMenu.info2, "You hear only stations on the same settings."); mainMenu.info3[0] = 0;
  char t[32]; int pi = loraPresetIndex(S.sf, S.bwKHz, S.freqMHz);
  snprintf(t, sizeof t, "Preset: %s", pi >= 0 ? LORA_PRESETS[pi].name : "custom"); mmAdd(t, MA_LORA_PRESET);
  snprintf(t, sizeof t, "Spreading factor: SF%d", S.sf); mmAdd(t, MA_LORA_SF);
  snprintf(t, sizeof t, "Bandwidth: %g kHz", (double)S.bwKHz); mmAdd(t, MA_LORA_BW);
  snprintf(t, sizeof t, "Frequency: %.4f MHz...", S.freqMHz); mmAdd(t, MA_LORA_FREQ);
  mmAdd("Close menu", MA_CLOSE);
  mainMenu.sel = sel; dirty = true;
}
static void radioChanged(int sel) { saveRadioSettings(); radioChannelApply(); char rl[8]; loraLabel(rl, sizeof rl); static char note[40]; snprintf(note, sizeof note, "Radio: %s %.4f MHz %g kHz", rl, radioFreq, (double)radioBw); say(note); openRadioMenu(sel); }
static void showFreqWindow() {
  freqAdj = true; mainMenu.n = 0; mainMenu.on = true; strcpy(mainMenu.title, "Frequency");
  snprintf(mainMenu.info1, sizeof mainMenu.info1, "%.4f MHz", freqTry);
  snprintf(mainMenu.info2, sizeof mainMenu.info2, SCREEN_NARROW ? "Roll: %g kHz a step.  Space: other step." : "Turn the knob: %g kHz a step.   Space: other step.", FREQ_STEPS_KHZ[freqStepIdx]);
  strcpy(mainMenu.info3, SCREEN_NARROW ? "Press or Enter: keep.  Back: cancel." : "Press the knob or Enter to keep it.  Back cancels."); dirty = true;
}
static void openFreqWindow() { freqTry = S.freqMHz; showFreqWindow(); }
static void saveFlag(const char *key, bool v) { Preferences p; p.begin("pgr-aprs", false); p.putString(key, v ? "1" : "0"); p.end(); }   // one only: S may hold values a test build forced
// ---- My station: what the phone page's first part sets, typed on the pager (stationedit.h). A knob press or Enter keeps what was typed.
static void openStationMenu(int sel) {
  stEdit = -1; freqAdj = false; mainMenu.n = 0; mainMenu.on = true; strcpy(mainMenu.title, "My station");
  strcpy(mainMenu.info1, "Choose one to change it, then type."); mainMenu.info2[0] = mainMenu.info3[0] = 0;
  char t[40]; static const char *const L[ST_FIELDS] = {"Call sign", "Comment", "Status", "Symbol", "Path"};
  for (int f = 0; f < ST_FIELDS; f++) {
    std::string v = stationText(S, f); if (f == ST_SYMBOL) { int i = stationSymbolIndex(v); if (i >= 0) v += std::string("  ") + STATION_SYMBOLS[i].name; }
    if (v.empty()) v = "(none)";
    snprintf(t, sizeof t, "%s: %s", L[f], v.c_str()); if (strlen(L[f]) + 2 + v.size() > 38) strcpy(t + 35, "..."); mmAdd(t, MA_ST_FIELD);
  }
  mmAdd("Back", MA_ST_BACK); mmAdd("Close menu", MA_CLOSE);
  mainMenu.sel = sel; dirty = true;
}
static void showStationEdit() {
  mainMenu.n = 0; mainMenu.on = true; strncpy(mainMenu.title, stationTitle(stEdit), sizeof mainMenu.title - 1); mainMenu.title[sizeof mainMenu.title - 1] = 0;
  const char *from = stText.len > 48 ? stText.buf + stText.len - 48 : stText.buf;                     // the end of a long text, where the typing is
  int i = stEdit == ST_SYMBOL ? stationSymbolIndex(stText.buf) : -1, w = stEdit == ST_PATH ? stationPathIndex(stText.buf) : -1;
  const char *name = i >= 0 ? STATION_SYMBOLS[i].name : w >= 0 ? STATION_PATHS[w].name : "";
  snprintf(mainMenu.info1, sizeof mainMenu.info1, "%s%s_%s%s", stText.len > 48 ? "..." : "", from, *name ? "   " : "", name);
  #ifdef BOARD_TDECK
  strcpy(mainMenu.info2, stEdit == ST_SYMBOL ? "Roll for common symbols, or type two." : stEdit == ST_PATH ? "Roll for usual paths, or type one." : "Type on the keyboard.");
#else
  strcpy(mainMenu.info2, stEdit == ST_SYMBOL ? "Turn the knob for common symbols, or type two." : stEdit == ST_PATH ? "Turn the knob for usual paths, or type one." : "Type; Alt for digits; tap Shift for a capital.");
#endif
  strncpy(mainMenu.info3, stError[0] ? stError : SCREEN_NARROW ? "Press or Enter: keep.  Hold: cancel." : "Press the knob or Enter: keep.  Hold it: cancel.", sizeof mainMenu.info3 - 1); mainMenu.info3[sizeof mainMenu.info3 - 1] = 0; dirty = true;
}
static void openStationEdit(int f) {
  stEdit = f; stError[0] = 0; stText.clear(); stText.callMode = f == ST_CALL; stText.maxLen = stationMaxLen(f); stText.set(stationText(S, f).c_str()); showStationEdit();
}
static void keepStationEdit() {
  PagerSettings n = S; std::string err; int f = stEdit;
  if (!stationSet(n, f, stText.buf, err)) { strncpy(stError, err.c_str(), sizeof stError - 1); haptic.play(H_ERROR); showStationEdit(); return; }
  bool changed = stationText(n, f) != stationText(S, f);
  if (changed) {
    if (f == ST_COMMENT) commentTurn.restart();
    if (f == ST_STATUS || f == ST_CALL) statusPlan.restart();
    S = n;
    { Preferences p; p.begin("pgr-aprs", false);                          // these only: S may hold values a test build forced
      char t[2] = {S.table, 0}, y[2] = {S.sym, 0};
      p.putString("call", S.call); p.putString("comment", S.comment); p.putString("status", S.status); p.putString("table", t); p.putString("sym", y); p.putString("path", S.path); }
    M.setCall(S.call);
    say("Saved");
  }
  haptic.play(H_CLICK); openStationMenu(f);
}
static void mainMenuAct(MenuAct a) {
  int picked = mainMenu.sel;
  mainMenu.on = false; dirty = true;
  switch (a) {
    case MA_MESSAGES: ui.open(); break;
#ifdef BOARD_TDECK
    case MA_LOCK: pocket.engage(); lastActivity = millis() - 3600000UL; break;      // screenTick turns the screen off at once
#endif
    case MA_MAPOPTS: openMapMenu(0); break;
    case MA_RADIO: openRadioMenu(0); break;
    case MA_STATION: openStationMenu(0); break;
    case MA_ST_FIELD: openStationEdit(picked); break;
    case MA_ST_BACK: openMapMenu(0); break;
    case MA_GROUP_BEACON: openGroup(MG_BEACON, 0); break;
    case MA_GROUP_CONTENT: openGroup(MG_CONTENT, 0); break;
    case MA_GROUP_MAP: openGroup(MG_MAP, 0); break;
    case MA_GROUP_SCREEN: openGroup(MG_SCREEN, 0); break;
    case MA_GROUP_GPS: openGroup(MG_GPS, 0); break;
    case MA_GROUP_VOICE: openGroup(MG_VOICE, 0); break;
    case MA_GROUP_DIGI: openGroup(MG_DIGI, 0); break;
    case MA_DIGI_MODE:
      if (S.digiMode == dg::OFF && strcmp(S.call, "N0CALL") == 0) { refuse(REF_NO_CALL); break; }
      S.digiMode = S.digiMode == dg::OFF ? (int)dg::FILL_IN : S.digiMode == dg::FILL_IN ? (int)dg::WIDE : (int)dg::OFF; digi.clear();
      Serial.printf("digi: %s\n", S.digiMode == dg::WIDE ? "wide" : S.digiMode == dg::FILL_IN ? "fill-in" : "off");
      openGroup(MG_DIGI, 0); break;
    case MA_GROUP_BLE: openGroup(MG_BLE, 0); break;
#ifdef BLE_BOARD
    case MA_BLE_MODE:
      bleChoose((S.bleStart + 1) % 3);                                // 5 min at start -> On -> Off
      openGroup(MG_BLE, 0); break;
#endif
    case MA_OPT: groupPress(picked); break;
    case MA_OPT_BACK: if (optGroup == MG_CONTENT) openGroup(MG_BEACON, 0); else openMapMenu(optGroup == MG_BEACON ? 1 : optGroup == MG_MAP ? 3 : optGroup == MG_SCREEN ? 4 : optGroup == MG_VOICE ? 6 : optGroup == MG_DIGI ? 7 : optGroup == MG_BLE ? 8 : 5); break;
    case MA_LORA_PRESET: { int pi = loraPresetIndex(S.sf, S.bwKHz, S.freqMHz); const LoraPreset &q = LORA_PRESETS[pi < 0 ? 0 : (pi + 1) % LORA_PRESET_COUNT]; S.sf = q.sf; S.bwKHz = q.bwKHz; S.freqMHz = q.mhz; radioChanged(0); } break;
    case MA_LORA_SF: S.sf = S.sf >= LORA_SF_MAX ? LORA_SF_MIN : S.sf + 1; radioChanged(1); break;
    case MA_LORA_BW: { int i = loraBwIndex(S.bwKHz); S.bwKHz = LORA_BW_LIST[(i + 1) % LORA_BW_COUNT]; radioChanged(2); } break;
    case MA_LORA_FREQ: openFreqWindow(); break;
    case MA_GPS: gpsScreenOpen(true); break;
    case MA_HELP: helpOn = true; helpPage = 0; break;
    case MA_MONITOR: if (!S.voiceOn) say("LoRa Voice is off: Settings, LoRa Voice"); else if (demoMode) say("Demo mode: no voice"); else if (!M.callOk()) refuse(REF_NO_CALL); else if (vcCall.state() != vc::IDLE) say("In a call"); else vmMonReq = true; break;
    case MA_SETUP: startSetup(); drawSetup(); break;
    case MA_BEACON: if (beacon.manualOk(millis())) sendBeacon(); else say("Wait: beacon just sent"); break;
    case MA_AUTO: autoBeacon = !autoBeacon; if (autoBeacon) beacon.start(millis()); autoBeaconChanged(); say(autoBeacon ? "Auto beacon ON" : "Auto beacon off"); break;
    case MA_FOLLOW_ME: chaseFollow(chase, nullptr); say(gps.fix.valid ? "Following me" : "Following me: waiting for a GPS fix"); break;
    case MA_FOLLOW_STATION:
      chaseFollow(chase, selCall);
      for (auto &s : stations) if (s.used && !s.noPos && strcmp(s.call, chase.call) == 0) { chase.have = true; chase.lat = s.lat; chase.lon = s.lon; chase.heard = s.heard; }
      { static char note[40]; snprintf(note, sizeof note, "Following %s", chase.call); say(note); } break;
    case MA_KEEP_ASK:
      mainMenu.n = 0; mainMenu.sel = 0; mainMenu.on = true; strcpy(mainMenu.title, "Keep the screen on?");
      strcpy(mainMenu.info1, "It will not dim or switch off."); strcpy(mainMenu.info2, "This uses much more battery."); mainMenu.info3[0] = 0;
      mmAdd("No, cancel", MA_NO); mmAdd("Yes, keep it on", MA_KEEP_YES); break;          // No first: a stray press cannot switch it on
    case MA_KEEP_YES: chaseKeepScreen(chase, true); say("Screen stays on"); break;
    case MA_KEEP_OFF: chaseKeepScreen(chase, false); screenTouch(); say("Screen times out as usual"); break;
    case MA_POWEROFF_ASK:
      mainMenu.n = 0; mainMenu.sel = 0; mainMenu.on = true; strcpy(mainMenu.title, "Power off the pager?");
      mmAdd("No, keep it on", MA_NO); mmAdd("Yes, power off", MA_POWEROFF_YES); break;      // No first: a stray press cannot switch it off
    case MA_POWEROFF_YES: powerOff(); break;
    default: break;
  }
}

static void centerOnGps() {
  if (!gps.fix.valid) { haptic.play(H_ERROR); say("No GPS fix yet"); return; }
  clat = gps.fix.lat; clon = gps.fix.lon; haptic.play(H_CLICK); dirty = true;
  if (chase.followingMe()) chase.paused = false; else chaseLook(chase, millis());
}

// Light sleep while the screen is off: the processor stops until the radio hears a packet (DIO1), a key or the knob moves, the GPS starts talking,
// or one second passes for the timers. Never with USB connected (the serial port would vanish) or in phone setup.
extern volatile int32_t knobSteps; extern volatile uint8_t kLast;
#ifdef BOARD_TDECK
// The T-Deck's light sleep: the processor stops with the screen dark and wakes for a received packet (the radio's line goes high), the
// trackball's press, or every half second to ask the keyboard, which holds a typed key until asked, and to look after the GPS schedule and
// beacons. The rules for when are in ../sleeprule.h. Everything else keeps its state: the lines into the other parts are held as they are.
static const uint32_t TD_NAP_US = 500000;
static uint32_t tdNaps = 0, tdNapRadio = 0, tdNapBall = 0, tdNapMs = 0;
static void tdeckSleepHoldPins() {                          // once: without this, sleep can change pins, and the switched supply or the GPS would notice
  for (int p : {PIN_POWERON, PIN_LORA_CS, PIN_SD_CS, PIN_DISP_CS, PIN_DISP_DC, PIN_DISP_BL, PIN_SCK, PIN_MOSI, PIN_MISO, PIN_LORA_RST, PIN_LORA_BUSY,
                PIN_LORA_IRQ, PIN_SDA, PIN_SCL, PIN_GPS_TX, PIN_GPS_RX, PIN_TOUCH_INT, PIN_BALL_PRESS}) gpio_sleep_sel_dis((gpio_num_t)p);
}
static void tdeckSleepOnce() {
  static bool held = false; if (!held) { held = true; tdeckSleepHoldPins(); detachInterrupt(PIN_BALL_PRESS); }   // the press is polled; a level wake and a handler on one pin do not mix
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  gpio_intr_disable((gpio_num_t)PIN_LORA_IRQ); gpio_intr_disable((gpio_num_t)PIN_BALL_PRESS);
  gpio_wakeup_enable((gpio_num_t)PIN_LORA_IRQ, GPIO_INTR_HIGH_LEVEL);
  gpio_wakeup_enable((gpio_num_t)PIN_BALL_PRESS, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  esp_sleep_enable_timer_wakeup(TD_NAP_US);
  const bool slowClock = getCpuFrequencyMhz() < 80;           // asleep from 40 MHz, the pager's memory stayed slow afterwards: sleep from 80
  if (slowClock) cpuSet(80);
  const uint32_t t0 = millis();
  esp_light_sleep_start();
  tdNapMs += millis() - t0; tdNaps++;
  // the level wake had made these pins level-triggered interrupts: undone at once, or a pin still at its level fires without end
  gpio_wakeup_disable((gpio_num_t)PIN_LORA_IRQ); gpio_wakeup_disable((gpio_num_t)PIN_BALL_PRESS);
  gpio_set_intr_type((gpio_num_t)PIN_BALL_PRESS, GPIO_INTR_DISABLE);
  gpio_set_intr_type((gpio_num_t)PIN_LORA_IRQ, GPIO_INTR_POSEDGE); gpio_intr_enable((gpio_num_t)PIN_LORA_IRQ);       // the radio library uses a rising edge
  if (digitalRead(PIN_LORA_IRQ)) { rxFlag = true; tdNapRadio++; }                          // the edge interrupt may not have run during sleep
  if (ballPressed()) tdNapBall++;
  if (slowClock) cpuSet(40);
}
static bool tdeckMaySleepNow() {
  SleepFacts f = {screenState == 2, !tdBat.usb && tdBat.mv > 0, radioOk, gpsSleeping, speechOn, msgSoundDue != 0, setupMode, demoMode, txOnAir,
                  digitalRead(PIN_LORA_IRQ) == HIGH || rxFlag, keys.queued(), ballPressed()};
  return tdeckMaySleep(f);
}
#endif
static void lightSleepOnce() {
  if (!boardMayLightSleep()) { delay(10); return; }                                                     // charger unreadable or power on VBUS: stay awake
  if (digitalRead(PIN_LORA_IRQ)) { rxFlag = true; delay(1); return; }                                  // a packet is already waiting
  pstage(1);
  detachInterrupt(PIN_ROT_A); detachInterrupt(PIN_ROT_B);                                // no knob handler while the lines are level wake sources: noise on them on battery made a storm of interrupts inside the sleep call
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  // The crash log (panic hook) showed the interrupt watchdog firing inside the GPIO interrupt routine right at wake-up: gpio_wakeup_enable() turns a pin into a LEVEL
  // interrupt, and a pin that still had its processor interrupt enabled (the radio's DIO1, the knob lines) then re-fires without end when the processor wakes, before
  // our code runs. Waking does not need the processor interrupt, so it is switched off for every wake pin first and switched on again after the restore below.
  for (int pin : {PIN_LORA_IRQ, PIN_KB_INT, PIN_ROT_PRESS, PIN_ROT_A, PIN_ROT_B, PIN_GPS_RX}) gpio_intr_disable((gpio_num_t)pin);
  gpio_wakeup_enable((gpio_num_t)PIN_LORA_IRQ, GPIO_INTR_HIGH_LEVEL);
  // Only in the GPS's long sleep is there anything to cut short; otherwise (walking: a report about twice a second) the once-a-second wake reads them.
  bool motionWake = S.gpsMotion && motionOk && aGps && gpsSleeping && gpsAd.still >= gpsAd.need && !digitalRead(PIN_MOTION_INT);      // a line already high is left to the polling
  if (motionWake) { gpio_intr_disable((gpio_num_t)PIN_MOTION_INT); gpio_wakeup_enable((gpio_num_t)PIN_MOTION_INT, GPIO_INTR_HIGH_LEVEL); }
  if (digitalRead(PIN_KB_INT)) gpio_wakeup_enable((gpio_num_t)PIN_KB_INT, GPIO_INTR_LOW_LEVEL);
  if (digitalRead(PIN_ROT_PRESS)) gpio_wakeup_enable((gpio_num_t)PIN_ROT_PRESS, GPIO_INTR_LOW_LEVEL);
  gpio_wakeup_enable((gpio_num_t)PIN_ROT_A, digitalRead(PIN_ROT_A) ? GPIO_INTR_LOW_LEVEL : GPIO_INTR_HIGH_LEVEL);
  gpio_wakeup_enable((gpio_num_t)PIN_ROT_B, digitalRead(PIN_ROT_B) ? GPIO_INTR_LOW_LEVEL : GPIO_INTR_HIGH_LEVEL);
  // no wake on the GPS line: with the GPS talking, its level wake fired in a storm and the interrupt watchdog reset the chip (26 resets overnight, all inside the sleep call)
  esp_sleep_enable_gpio_wakeup();
#ifdef GPS_MODES
  esp_sleep_enable_timer_wakeup(gmNapUs());
#else
  esp_sleep_enable_timer_wakeup(1000000ULL);
#endif
  Serial.flush();
  if (!plogSleepOpen) plog('s', pinBits());                                                  // one entry per stretch of sleeping; plain one-second timer wakes are only counted
  pstage(2); plogRtc.pins = pinBits();
  // Never go to sleep at 40 MHz: after light sleep entered at that speed, the flash and PSRAM stayed at about a third of their speed until the
  // next restart (measured: reading 8 MB of PSRAM took 1104 ms instead of 315; speech came out broken). The processor itself was not affected.
  // So the speed is 80 MHz for the sleep itself, and goes back down afterwards.
  const bool slowClock = getCpuFrequencyMhz() < 80;
  if (slowClock) cpuSet(80);
#ifdef GAUGE_LOG
  const uint32_t glT0 = millis();
#endif
  esp_light_sleep_start();
#ifdef GAUGE_LOG
  glNaps++; glNapMs += millis() - glT0;
#endif
  if (slowClock) cpuSet(40);
  pstage(3); plogRtc.beats++;
  lightSlept = true;
  { int cause = (int)esp_sleep_get_wakeup_cause(), pb = pinBits();
    if (cause == ESP_SLEEP_WAKEUP_TIMER) plogTimerWakes++;
    else if ((pb & 1) == 0 && (pb & 4) && (pb & 8) && (pb & 16) && !(pb & 32)) plogRtc.gpsWakes++;      // only the GPS start bit: counted, not logged
    else if (motionWake && digitalRead(PIN_MOTION_INT) && !(pb & 1) && (pb & 4) && (pb & 8) && (pb & 16)) motionPinWakes++;      // counted, not logged
    else plog('w', cause, pb); }
  // gpio_wakeup_enable() had made these pins level-triggered interrupts: undo that at once, or a pin still at its wake level fires its interrupt forever (watchdog reset)
  for (int pin : {PIN_LORA_IRQ, PIN_KB_INT, PIN_ROT_PRESS, PIN_ROT_A, PIN_ROT_B, PIN_GPS_RX}) gpio_wakeup_disable((gpio_num_t)pin);
  if (motionWake) { gpio_wakeup_disable((gpio_num_t)PIN_MOTION_INT); gpio_set_intr_type((gpio_num_t)PIN_MOTION_INT, GPIO_INTR_DISABLE); }     // no processor interrupt on this pin
  gpio_set_intr_type((gpio_num_t)PIN_LORA_IRQ, GPIO_INTR_POSEDGE);                       // the radio library uses a rising edge
  gpio_intr_enable((gpio_num_t)PIN_LORA_IRQ);
  attachInterrupt(PIN_ROT_A, knobIsr, CHANGE); attachInterrupt(PIN_ROT_B, knobIsr, CHANGE);                                      // the knob uses CHANGE
  for (int pin : {PIN_KB_INT, PIN_ROT_PRESS, PIN_GPS_RX}) gpio_set_intr_type((gpio_num_t)pin, GPIO_INTR_DISABLE);                // these are polled
  pstage(4);
  if (digitalRead(PIN_LORA_IRQ)) rxFlag = true;                                              // the edge interrupt may not have run during sleep
  uint8_t ks = (digitalRead(PIN_ROT_A) << 1) | digitalRead(PIN_ROT_B);
  if (ks != kLast) { kLast = ks; screenTouch(); }                                            // the knob moved: wake the screen, the turn itself is ignored
}
// Development test (serial command PX): which part of switching the SD card off upsets the radio on the shared SPI bus? Takes the steps one
// at a time and asks the radio to run a channel check after each (receive only, nothing is transmitted). Restores the card and radio.
static bool pxRadio(const char *what) {
  int okCount = 0, st = 0; uint32_t flags = 0; bool done = false;
  for (int k = 0; k < 3; k++) {
    st = radio->startChannelScan(); done = false;
    if (st == RADIOLIB_ERR_NONE) { uint32_t t0 = millis(); while (millis() - t0 < 1500) { if (digitalRead(PIN_LORA_IRQ)) { done = true; break; } delay(2); } }
    flags = radio->getIrqFlags();
    if (st == RADIOLIB_ERR_NONE && done && (flags & (RADIOLIB_SX126X_IRQ_CAD_DONE | RADIOLIB_SX126X_IRQ_CAD_DETECTED))) okCount++;
    delay(100); esp_task_wdt_reset();
  }
  Serial.printf("PX  %-52s radio %s (%d/3; start %d, done pin %d, flags 0x%04lx, busy %d)\n", what, okCount == 3 ? "OK  " : (okCount ? "FLAKY" : "FAIL"), okCount, st, done, (unsigned long)flags, digitalRead(PIN_LORA_BUSY));
  return okCount == 3;
}
static void pxPower(bool on) { xp.output(XP_SD_EN, on ? HIGH : LOW); delay(150); esp_task_wdt_reset(); }
static bool pxRestore() {                                    // card powered and mounted, radio set up again
  if (sdParkLines) { sdParkLines = false; busPark(false); }
  sdUnpowered = false; pinMode(PIN_SD_CS, OUTPUT); digitalWrite(PIN_SD_CS, HIGH); pxPower(true); delay(300); SD.end();
  bool card = boardSdMount();
  bool rad = radioSetup(); rxFlag = false; esp_task_wdt_reset();
  Serial.printf("PX  -- restored: card mount %s, radio setup %s\n", card ? "ok" : "FAILED", rad ? "ok" : "FAILED");
  return card && rad;
}
// The fix under test: card off, CS high only during radio exchanges, after a pause. Many checks, with the line left floating for different
// lengths of time in between, then a radio reset (many exchanges back to back).
static void pxSettle(uint32_t us) {
  pxRestore();
  SD.end(); sdSettleUs = us; boardSdPowerOff(xp);
  uint32_t t0 = millis(); while (millis() - t0 < 3000) { delay(20); esp_task_wdt_reset(); }                   // let the card's supply drain
  static const uint32_t GAP[4] = {0, 100, 1000, 5000}; static const int N[4] = {10, 10, 5, 3};
  int good = 0, all = 0; char line[96]; int at = 0;
  for (int g = 0; g < 4; g++) {
    int ok = 0;
    for (int k = 0; k < N[g]; k++) {
      uint32_t w = millis(); while (millis() - w < GAP[g]) { delay(10); esp_task_wdt_reset(); }
      int st = radio->startChannelScan(); bool done = false;
      if (st == RADIOLIB_ERR_NONE) { uint32_t c0 = millis(); while (millis() - c0 < 1500) { if (digitalRead(PIN_LORA_IRQ)) { done = true; break; } delay(2); } }
      uint32_t fl = radio->getIrqFlags();
      if (st == RADIOLIB_ERR_NONE && done && (fl & (RADIOLIB_SX126X_IRQ_CAD_DONE | RADIOLIB_SX126X_IRQ_CAD_DETECTED))) ok++;
      esp_task_wdt_reset();
    }
    at += snprintf(line + at, sizeof line - at, "  gap %lu ms: %d/%d", (unsigned long)GAP[g], ok, N[g]); good += ok; all += N[g];
  }
  Serial.printf("PX pause %5lu us:%s\n", (unsigned long)us, line);
  int resets = 0; for (int k = 0; k < 3; k++) { if (radioSetup()) resets++; esp_task_wdt_reset(); }
  Serial.printf("PX pause %5lu us: radio reset %d/3 -> %s\n", (unsigned long)us, resets, (good == all && resets == 3) ? "ALL PASSED" : "failed");
  sdSettleUs = SD_SETTLE_US;
}
static void pxRun() {
  screenTouch();
  Serial.println("PX start (2 to 4 minutes): card off, CS high only during exchanges, with a pause before each");
  static const uint32_t PAUSE_US[6] = {0, 20, 100, 500, 2000, 10000};
  for (int i = 0; i < 6; i++) pxSettle(PAUSE_US[i]);
  pxRestore();
  pxRadio("end: card powered and mounted");
  rxFlag = false; rxApply(); aSd = false; lastActivity = millis(); dirty = true;
  Serial.println("PX done");
}

#ifdef TDECK_MEASURE
#include "tdeckmeasure.h"
#endif
#ifdef POWER_TEST
#include "powertest.h"
#endif
#ifdef LEAK_TEST
#include "leaktest.h"
#endif
#ifdef GYRO_POWER
#include "gyropower.h"
#endif

#ifdef BOARD_TDECK
// The trackball. On the plain map it pans in both directions. In lists, menus, help and messages, up and down act as the pager's knob.
static void tdeckBall() {
  static BallSteps ball[BALL_DIRS];
  int up = ball[BALL_UP].take(ballEdges[BALL_UP]), down = ball[BALL_DOWN].take(ballEdges[BALL_DOWN]);
  int left = ball[BALL_LEFT].take(ballEdges[BALL_LEFT]), right = ball[BALL_RIGHT].take(ballEdges[BALL_RIGHT]);
  if (pocket.on) return;                                      // locked: rolling does nothing, silently (a pocket rolls the ball all the time)
  if (tcalOn()) return;                                       // the touch screen set-up: rolling does nothing
  if ((up || down || left || right) && screenTouch()) return;              // the screen was off: this roll only wakes it
  bool plainMap = !helpOn && !vcPick && !mainMenu.on && !gpsScreen && !ui.active() && !creditsOn && stView != 3 && mode != M_LIST;
  if (!plainMap) { if (up != down) knobSteps += up - down; return; }      // up on the knob = up the list
  if (up == down && left == right) return;
  chaseLook(chase, millis());                                // looking around pauses following (and the map is then north-up)
  int z = ZOOMS[zi]; double cx, cy; toPx(clat, clon, z, cx, cy);
  cx += 16.0 * (right - left); cy += 16.0 * (down - up);
  fromPx(cx, cy, z, clat, clon);
  dirty = true;
}
#endif

#ifdef BOARD_TDECK
// ---- Touch in use. The controller is awake only while the screen is on (it draws about 1.5 mA more than asleep) and a calibration has been made.
static bool touchAllowed() { return touchCalSaved && !tcalOn() && screenState != 2 && !pocket.on && !speechOn && !vcPick; }
static void touchSelect(int pos, bool panel) {                // a tap on row `pos` of the sorted list of stations heard
  if (pos < 0 || pos >= nOrd) return;
  const Station &st = stations[order[pos]];
  const bool already = strcmp(st.call, selCall) == 0;
  if (already) { if (!panel) { haptic.play(H_CLICK); ui.open(); ui.openCompose(selCall); } return; }   // the selected row again = the trackball press: message that station
  haptic.play(H_TICK); chaseLook(chase, millis()); lastKnobAt = millis();
  strncpy(selCall, st.call, 9); selCall[9] = 0; if (!st.noPos) { clat = st.lat; clon = st.lon; }
  if (panel) mode = M_LIST;
  dirty = true;
}
static TmPt touchAt(float rx, float ry) {                       // a touch in screen pixels. At the sensor's end the finger is somewhere in the strip beyond it
  TmPt p = touchCal.map(rx, ry); const int e = tmEdge(touchCal, rx, ry), ex = tmEdgeX(touchCal, rx, ry);
  if (e != 0) p.y = tmStrip(touchCal, e, (float)SCREEN_H);          // halfway into the strip this unit's sensor does not reach
  if (ex != 0) p.x = tmStripX(touchCal, ex, (float)SCREEN_W);       // and the same on the right (or the left)
  return p;
}
static void touchTap(float rx, float ry) {                    // a finger lifted: where it was, in the controller's units
  const TmPt p = touchAt(rx, ry);
  if (screenTouch()) return;                                  // the screen had gone off: this only wakes it
  Serial.printf("touch: tap at %d,%d  raw %.0f,%.0f\n", (int)p.x, (int)p.y, rx, ry);
  tapMarkSet(p.x, p.y);
  if (creditsOn) { creditsClose(); return; }
  if (refusalOn) { refusalOn = 0; dirty = true; ui.dirty = true; return; }               // a box that any key closes: a touch closes it too
  if (mailOn && !ui.active()) { mailOn = false; dirty = true; return; }
  if (helpOn) { if (helpPage >= 3) helpOn = false; else helpPage++; dirty = true; return; }   // a touch turns the page; on the last one it closes the help
  if (ui.active()) return;                                    // the messages screens: not by touch yet
  if (gpsScreen && !mainMenu.on) { haptic.play(H_CLICK); gpsScreenOpen(false); return; }
  if (!mainMenu.on && stEdit < 0 && !freqAdj) {
    for (int i = 0; i < tzRowN; i++) {                        // a row of a station list
      const TzRow &z = tzRows[i];
      if (p.x >= z.x && p.x < z.x + z.w && p.y >= z.y - z.up && p.y < z.y + z.h + z.down) { touchSelect(z.pos, z.panel); return; }
    }
    int best = -1; float bd = 18.0f * 18.0f;                  // an icon on the map: the nearest one within a fingertip
    for (int i = 0; i < tzMarkN; i++) {
      if (stView == 0 && tzMarks[i].x < LIST_W) continue;     // under the list
      float dx = p.x - tzMarks[i].x, dy = p.y - tzMarks[i].y, d2 = dx * dx + dy * dy; if (d2 < bd) { bd = d2; best = i; }
    }
    if (best >= 0) {
      const Station &st = stations[tzMarks[best].si];
      if (strcmp(st.call, selCall)) { haptic.play(H_TICK); strncpy(selCall, st.call, 9); selCall[9] = 0; lastKnobAt = millis(); dirty = true; }
      return;
    }
  }
  if (mainMenu.on && stEdit < 0 && !freqAdj && !helpOn && !ui.active()) {
    int r = mmRowAt(tft, p.x, p.y);
    if (r >= 0) { mainMenu.sel = r; haptic.play(H_CLICK); mainMenuAct(mainMenu.act[r]); dirty = true; }
  }
}
// Dragging and pinching move the map only where the trackball and I / O would: the map screen, with nothing open on top of it.
static bool touchMapFree() { return !creditsOn && !refusalOn && !pairKind && !(mailOn && !ui.active()) && !helpOn && !ui.active() && !gpsScreen && !mainMenu.on && stEdit < 0 && !freqAdj && stView != 3; }
static void touchPan(const TgEvent &e) {                       // one finger dragging: the map follows the finger
  if (screenTouch() || !touchMapFree()) return;                // the first touch on a dark screen only wakes it
  const TmPt s = touchCal.map(e.at.x, e.at.y);
  if (stView == 0 && s.x < LIST_W) return;                     // a drag that began on the station list does not move the map
  const TmPt f = touchCal.map(e.from.x, e.from.y), t = touchCal.map(e.to.x, e.to.y);
  chaseLook(chase, millis());                                  // like the trackball: panning stops the map following me for a while
  int z = ZOOMS[zi]; double cx, cy; toPx(clat, clon, z, cx, cy);
  cx -= t.x - f.x; cy -= t.y - f.y;                            // the map moves with the finger, so its centre goes the other way
  fromPx(cx, cy, z, clat, clon); dirty = true;
}
static void touchZoom(int steps) {                             // two fingers moving apart / together: one zoom level each time, as I and O
  if (screenTouch() || !touchMapFree()) return;
  int n = constrain(zi + steps, 0, NZ - 1);
  if (n >= NZ_RASTER && !noMaps && !sdUnpowered && !vmCovers(clat, clon)) n = NZ_RASTER - 1;   // no close-up map here
  if (n != zi) { zi = n; haptic.play(H_TICK); dirty = true; }
}
static void touchTick() {                                     // every pass of the main loop
  static uint32_t retryAt = 0;
  const bool want = touchAllowed();
  if (want && !touchLive) { if ((int32_t)(millis() - retryAt) >= 0) { touchLive = touchWake(); if (!touchLive) retryAt = millis() + 5000; } }
  else if (!want && touchLive && !tcalOn()) { boardTouchSleep(); touchLive = false; }
  if (tapMarkOn && millis() - tapMarkAt > 400) { tapMarkOn = false; dirty = true; }       // the ring is over: draw the screen again without it
  if (!touchLive || tcalOn()) return;
  static TgState tg; TgPt a{0, 0}, b{0, 0};
  const TgEvent e = tg.feed(millis(), touchReport(a, b), a, b);
  if (e.kind == TG_TAP) touchTap(e.at.x, e.at.y);
  else if (e.kind == TG_PAN) touchPan(e);
  else if (e.kind == TG_ZOOM) touchZoom(e.steps);
}
#endif
#ifdef UI_DEMO
// MEASUREMENT/SCREENSHOT BUILD ONLY (env:uidemo): sample conversations, all already delivered or received, so that nothing is queued for sending.
static void uiDemoMessages(bool on) {
  while (!M.m.empty()) M.silentRemove(M.m.back().seq);
  if (!on) { dirty = true; return; }
  M.setCall("K6ATV-6");                                              // the screens show "as K6ATV-6" (only in memory; the next settings change puts the real one back)
  struct D { const char *peer; const char *text; bool out; int agoS; int rssi; int snr4; bool unread; };
  static const D rows[] = {
    {"K6ATV-22", "ok 73", false, 10800, -104, 18, false}, {"N0DEMO-5", "Where are you now?", true, 4200, 0, 0, false}, {"N0DEMO-5", "On my way, back in 10 minutes", false, 3600, -88, 26, false},
    {"K6ATV-6", "Are you on the hill today? I can hear you well.", false, 300, -97, 18, true}, {"K6ATV-6", "Yes, up here until about five.", true, 180, 0, 0, false},
    {"K6ATV-6", "Great, I will call you from the trail.", false, 60, -97, 20, true}, {"K6ATV-6", "See you at the top. Bring water, it is hot.", true, 20, 0, 0, false}};
  uint32_t seq = 9000, now = utcNow(); if (!now) now = 1800000000;
  for (const D &r : rows) { msg::Msg x; x.seq = seq++; x.epoch = now - r.agoS; strncpy(x.peer, r.peer, 9); strncpy(x.text, r.text, sizeof x.text - 1); x.out = r.out; x.state = r.out ? msg::S_ACKED : msg::S_RECEIVED; x.read = !r.unread; x.rssi = r.rssi; x.snr4 = r.snr4; M.m.push_back(x); }
  dirty = true;
}
#endif
void loop() {
#ifdef MEMTRACE
  { // a dump 40 s after the start, and again whenever the free memory has changed by 8 KB and stayed changed
    static uint32_t dumped = 0, changedAt = 0; static unsigned last = 0;
    const unsigned f = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    if (millis() > 40000) {
      if (abs((int)f - (int)last) > 8000) { if (!changedAt) changedAt = millis(); }
      else changedAt = 0;
      if (!dumped || (changedAt && millis() - changedAt > 6000 && millis() - dumped > 15000)) { dumped = millis(); changedAt = 0; last = f; memTraceDump("state"); }
    }
  }
#endif
  { // TEMPORARY memory report, never committed
    static uint32_t at = 0;
    if (millis() - at > 3000) { at = millis();
      Serial.printf("HEAP internal free %u largest %u lowest %u psram %u screen %d\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                    (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)ESP.getFreePsram(), (int)screenState); }
  }
  esp_task_wdt_reset(); pstage(5);
  rstHistAlive();
#ifdef GAUGE_LOG
  glTick();
#ifdef GPS_MODES
  gmPoll();
#endif
#ifdef GPS_LEAK
  lkPoll();
#endif
#endif
#if defined(BOARD_TDECK) && KB_LEASE
  kbLeaseTick();                                                  // (-DKB_LEASE=1 only) our keyboard firmware may sleep only while this keeps being said (kbproto.h)
#endif
#ifdef TDECK_MEASURE
  tdMeasureTick();
#endif
#ifdef POWER_TEST
  powerTestTick();
#endif
#ifdef LEAK_TEST
  leakTestTick();
#endif
#ifdef GYRO_POWER
  gyroPowerTick();
#endif
  plogRtc.autoOn = autoBeacon ? 1 : 0; if (millis() > 1800000UL) plogRtc.autoRestores = 0;
  if (!appReady) { delay(1000); return; }
#ifdef BOARD_TDECK
  if (pwrSleep && !bleOn() && tdeckMaySleepNow()) tdeckSleepOnce();           // not while Bluetooth runs: a nap kills the link (automatic sleep in bletnc.h instead)
#else
  if (pwrSleep && !bleOn() && !speechOn && screenState == 2 && !setupMode && !demoMode && radioOk &&
#ifdef GPS_MODES
      gmQuietNow() &&
#else
      millis() - lastGpsByte > 400 &&
#endif
      (gpsSleeping || !S.gpsSleep || !pwrGps)) lightSleepOnce();
#endif
  else delay(bleAutoSleep && screenState == 2 ? 100 : screenState ? 10 : 2);                  // let the processor idle between passes (the radio, GPS and knob are interrupt or buffer driven)

  // GPS characters
  gpsRead();
#ifdef BOARD_TDECK
  if (tcalOn()) touchCalTick(); else touchTick();
#endif

  // Test hooks from the Mac (used to take screenshots): "S" screenshot, "M" open Messages, "G<lat>,<lon>,<zoom>\n" put the map there,
  // "V<0-3>\n" choose the L view, "C<call>\n" select a heard station, "X\n" back to the map.
  {
    static char cmd[40]; static int cmdN = -1;
    while (Serial.available()) {
      int c = Serial.read();
      if (cmdN >= 0) {
        if (c != '\n' && c != '\r') { if (cmdN < (int)sizeof cmd - 1) cmd[cmdN++] = (char)c; continue; }
        cmd[cmdN] = 0; cmdN = -1;
        if (cmd[0] == 'G' || cmd[0] == 'D' || cmd[0] == 'X' || cmd[0] == 'Q' || cmd[0] == 'H') creditsClose();
        if (cmd[0] == 'G') { chaseLook(chase, millis());           // a position set over USB counts as looking around
         
          double la, lo; int z;
          if (sscanf(cmd + 1, "%lf,%lf,%d", &la, &lo, &z) == 3 && fabs(la) < 85 && fabs(lo) <= 180) {
            for (int i = 0; i < NZ; i++) if (ZOOMS[i] == z) zi = i;
            clat = la; clon = lo; dirty = true; Serial.printf("map: %.4f %.4f z%d\n", la, lo, ZOOMS[zi]);
          }
        } else if (cmd[0] == 'V') { int v = atoi(cmd + 1); if (v >= 0 && v <= 3) { stView = v; if (stView != 0 && mode == M_LIST) mode = M_ZOOM; dirty = true; } }
        else if (cmd[0] == 'C') { strncpy(selCall, cmd + 1, 9); selCall[9] = 0; lastKnobAt = millis(); dirty = true; }
        else if (cmd[0] == 'X') { ui.close(); mainMenu.on = false; helpOn = false; gpsScreen = false; dirty = true; }
        else if (cmd[0] == 'Q') gpsScreenOpen(atoi(cmd + 1) != 0);    // Q1 = GPS screen, Q0 = back to the map
#ifdef GYRO_POWER
        else if (cmd[0] == 'Z') gpPrint();
#endif
        else if (cmd[0] == 'Y') {       // Y = print the heading record (what the GPS said and what the screen showed, for each reading)
          Serial.printf("heading record: %lu lines (the last %d kept); gyro-steadied heading %s; GPS courses not used while transmitting: %u; snaps back to the GPS: %u\n", (unsigned long)hdgRecN, HDG_REC_N, S.gyroHeading ? "on" : "off", hdgSkipped, hdgSnaps);
          for (uint32_t i = hdgRecN > (uint32_t)HDG_REC_N ? hdgRecN - HDG_REC_N : 0; i < hdgRecN; i++) { const HdgRec &r = hdgRec[i % HDG_REC_N]; LocalTime t = clockBreak(r.utc);
            Serial.printf("H %02d:%02d:%02d kmh %.1f gps %d shown %d old %d flags %u\n", t.hour, t.min, t.sec, r.kmh10 / 10.0, r.gps10 < 0 ? -1 : r.gps10 / 10, r.shown10 < 0 ? -1 : r.shown10 / 10, r.old10 < 0 ? -1 : r.old10 / 10, r.flags);
            if (!(i % 20)) { Serial.flush(); esp_task_wdt_reset(); } }
          Serial.println("heading record end"); }
        else if (cmd[0] == 'I') {       // I = print the motion record; I9 = restart the GPS receiver now (test)
          if (cmd[1] == '9') { gpsRestartReceiver(); Serial.println("GPS receiver restart sent"); }
          else { Serial.printf("motion record: %lu lines, every 5 s with the screen on; acceleration sensor %s\n", (unsigned long)motionLog.count, laccOn ? "on" : "off now");
            for (uint32_t i = motionLog.first(); i < motionLog.count; i++) { const MotionRec &m = motionLog.at(i); LocalTime t = clockBreak(m.utc);
              Serial.printf("M %02d:%02d:%02d shake %u peak %u n %u turn %d steps %u kmh %u strong %u used %d driving %d gyro %d\n", t.hour, t.min, t.sec, m.shake, m.peak, m.samples, m.turn, m.steps, m.kmh, m.strong, m.flags & 1, (m.flags >> 1) & 1, (m.flags >> 2) & 1);
              if (!(i % 20)) { Serial.flush(); esp_task_wdt_reset(); } }
            Serial.println("motion record end"); } }
        else if (cmd[0] == 'O') { S.terrain = cmd[1] >= '0' && cmd[1] <= '2' ? cmd[1] - '0' : 0; S.trailEdge = cmd[1] && cmd[2] == '1'; dirty = true; }   // test: O<terrain 0..2><outline>, not saved
        else if (cmd[0] == 'K') {   // test: K0 = idle long enough for the screen to go off, K1 = wake, K2 = forget the close-up map's files and tiles, T = print the last draw's times
          if (cmd[1] == '1') screenTouch(); else if (cmd[1] == '2') { vmClose(true); vmWorstMs = 0; vmWorstT = {}; }
          else if (cmd[1] == '3') { for (const VmTimes *t : {&vmT, &vmWorstT}) Serial.printf("%s ms: total %u | opening files %u (%u) | reading card %u (%u reads, %u KB) | unpacking %u | terrain pictures %u (%u) | turning terrain %u | names %u | lines and the rest %u\n",
                                        t == &vmT ? "LAST" : "LONGEST", (unsigned)(t->total / 1000), (unsigned)(t->open / 1000), t->files, (unsigned)(t->read / 1000), t->reads, (unsigned)(t->kb / 1024), (unsigned)(t->unpack / 1000), (unsigned)(t->jpeg / 1000), t->pics, (unsigned)(t->relief / 1000), (unsigned)(t->names / 1000), (unsigned)(t->lines / 1000)); }
          else lastActivity = millis() - 3600000UL; }
        else if (cmd[0] == 'E') { refuse(constrain(atoi(cmd + 1), 1, (int)REF_COUNT - 1)); }   // test: E1..E3 = show that refusal (nothing else happens)
        else if (cmd[0] == 'J') {   // test: show the new message box and play the message sound, as for a received message (nothing is stored or sent)
          screenTouch(); creditsClose(); haptic.play(H_MESSAGE); msgSoundDue = S.msgSound; const char *t = "This is a test of the new message box. It wraps long messages over several lines.";
          if (S.msgSound == MSND_READ) speakDue = speakMessage("N0DEMO-5", t); mailBox("N0DEMO-5", t); }
#ifdef BOARD_TDECK
#endif
        else if (cmd[0] == 'N') {   // test: N1..N5 = play that message sound now (not saved; N5 reads a sample message aloud); N0 = print what has been played
          if (cmd[1] >= '1' && cmd[1] <= '5') msgSoundDue = cmd[1] - '0';
          Serial.printf("message sound setting %d (%s); sounds played %lu, failed %lu; speech made %lu, failed %lu, last %lu ms for %lu samples, free heap %u KB, free PSRAM %u KB\n", S.msgSound, msgSoundName(S.msgSound), (unsigned long)spkPlays, (unsigned long)spkFails,
                        (unsigned long)ttsSays, (unsigned long)ttsFails, (unsigned long)ttsLastMs, (unsigned long)ttsLastSamples, (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getFreePsram() / 1024)); }
        else if (cmd[0] == 'A') { if (cmd[1] && cmd[1] != ',') ttsLetterGap = constrain(atoi(cmd + 1), 0, 500); if (const char *c = strchr(cmd + 1, ',')) ttsSenderPause = constrain(atoi(c + 1), 0, 2000); Serial.printf("letter pause %d ms, after the sender %d ms\n", ttsLetterGap, ttsSenderPause); }   // test: A<ms> = pause between call sign letters (not saved)
        else if (cmd[0] == 'L') {       // L = check the battery gauge's capacity again now, writing it if wrong, and print the steps
          gaugeFix = gaugeCapacityCheck(); Serial.printf("gauge capacity: before %d / %d, after %d / %d mAh, %s %s\n", gaugeFix.designBefore, gaugeFix.fullBefore, gaugeFix.designAfter, gaugeFix.fullAfter, gaugeFix.tried ? (gaugeFix.ok ? "written" : "WRITE FAILED") : "nothing to do", gaugeFix.steps); }
        else if (cmd[0] == 'F') {   // test: F<text> = make the speech and send the samples over USB as hex (not played), to compare with a computer
          speechStop();
          std::vector<int16_t> s; uint32_t ms = 0; int was = (int)getCpuFrequencyMhz(); cpuSet(240); bool ok = ttsSpeak(speakText(cmd + 1).c_str(), 12000, s, &ms); cpuSet(was < 80 ? 80 : was);
          Serial.printf("PCM %u %s %lu\n", (unsigned)s.size(), ok ? "ok" : "FAILED", (unsigned long)ms);
          for (size_t i = 0; i < s.size(); i += 64) { char line[64 * 4 + 1]; int n = 0; for (size_t k = i; k < s.size() && k < i + 64; k++) n += snprintf(line + n, 5, "%04x", (uint16_t)s[k]); Serial.println(line); if (!(i & 1023)) { Serial.flush(); esp_task_wdt_reset(); } }
          Serial.println("PCM end"); }
        else if (cmd[0] == 'T') { speakDue = speakText(cmd + 1); msgSoundDue = SOUND_SAY; }   // test: T<text> = say this text now (up to 38 characters)
        else if (cmd[0] == 'W') {   // test: W1, W2, W3 = give that low battery warning now (nothing is switched off); W0 = print what the watch sees
          if (cmd[1] >= '1' && cmd[1] <= '3') batteryWarn(cmd[1] - '0');
          Serial.printf("battery watch: %d mV, %d%%, told %u; sounds played %lu, failed %lu\n", batMv, batPct, batWatch.told, (unsigned long)spkPlays, (unsigned long)spkFails); }
        else if (cmd[0] == 'U') { int d = atoi(cmd + 1); heading.have = d >= 0; heading.deg = huWrap(d); hdgFilter.reset(); S.headingUp = d >= 0; dirty = true; }   // test: heading up at this course (-1 = off), not saved
        else if (cmd[0] == 'H') { helpOn = true; helpPage = constrain(atoi(cmd + 1), 0, 3); dirty = true; }
        else if (cmd[0] == 'D') { double la, lo; int dz = 0; if (sscanf(cmd + 1, "%lf,%lf,%d", &la, &lo, &dz) >= 2) { for (int i = 0; i < NZ; i++) if (ZOOMS[i] == dz) zi = i;      // optional zoom (G would pause following, and the demo never ends a pause)
           loadDemo(la, lo); clat = la; clon = lo; dirty = true; Serial.println("demo mode on: simulated stations, nothing is transmitted until RST"); } }
        else if (cmd[0] == 'P') {
#ifdef BOARD_TDECK
          if (cmd[1] == 'T') {   // test: PT = print the touch controller's configuration registers and its own words about itself (read only; nothing is written)
          const bool was = touchLive; bool ok = was || touchWake();
          if (!ok) Serial.println("touch: the controller did not answer");
          else {
            uint8_t id[4] = {0}, v[6] = {0}; gtRead(0x8140, id, 4); gtRead(0x8144, v, 6);
            Serial.printf("touch: id %c%c%c%c at 0x%02X, firmware %02X%02X, its own resolution %u x %u, vendor %u\n", id[0], id[1], id[2], id[3], gtAddr, v[1], v[0], v[2] | (v[3] << 8), v[4] | (v[5] << 8), 0);
            for (int off = 0; off < 186; off += 31) {
              uint8_t b[31]; int n = std::min(31, 186 - off);
              if (!gtRead(0x8047 + off, b, n)) { Serial.printf("touch: read failed at 0x%04X\n", 0x8047 + off); break; }
              Serial.printf("touch cfg %04X:", 0x8047 + off); for (int i = 0; i < n; i++) Serial.printf(" %02X", b[i]); Serial.println();
            }
          }
          if (!was && ok) { boardTouchSleep(); touchLive = false; }
        }
#endif
          if (cmd[1] == 'S') { pwrSd = cmd[2] == '1'; }
          else if (cmd[1] == 'D') { pwrPanel = cmd[2] == '1'; }
          else if (cmd[1] == 'G') { pwrGps = cmd[2] == '1'; powerApply(); }
          else if (cmd[1] == 'A') Serial.printf("screen-off current: %d samples, average %d mA, min %d, max %d (most negative = most drawn), %d samples skipped because USB was in\n", asleepN, asleepN ? (int)(asleepSum / asleepN) : 0, asleepMin, asleepMax, asleepUsbSkipped);
          else if (cmd[1] == 'N') {                                               // count what the GPS sends for 12 s, in 1 s steps
            uint32_t t0 = millis(); int sec[12] = {0};
            while (millis() - t0 < 12000) { while (Serial1.available()) { Serial1.read(); int k = (millis() - t0) / 1000; if (k < 12) sec[k]++; } delay(5); }
            Serial.print("GPS bytes per second:"); for (int i = 0; i < 12; i++) Serial.printf(" %d", sec[i]); Serial.println();
          }
          else if (cmd[1] == 'B') {                                               // screen repairs, tried one at a time while the screen is dark
            int m = atoi(cmd + 2); lastActivity = millis();                  // a repair counts as activity: the screen must not time out while we watch
            if (m == 0) { boardBacklightReattach(); tft.setBrightness(S.brightness); }
            else if (m == 1) { tft.wakeup(); delay(130); tft.setBrightness(S.brightness); }
            else if (m == 2) { tft.startWrite(); tft.writeCommand(0x29); tft.endWrite(); }
            else if (m == 3) { tft.init(); tft.setRotation(PAGER_ROTATION); tft.setBrightness(S.brightness); }
            dirty = true;
          }
#ifdef UI_DEMO
          else if (cmd[1] == 'M') { uiDemoMessages(cmd[2] == '1'); }
          else if (cmd[1] == 'I') { demoIcons = (uint8_t)atoi(cmd + 2); dirty = true; }   // PI<n>: show the relay / Bluetooth icons in demo mode (1, 2, 4 added)              // PM1 loads sample conversations for screenshots (nothing is sent), PM0 removes them again
#endif
#ifdef GPS_TIMING
          else if (cmd[1] == 'K') { gtPrint(); }                                  // PK: the GPS timing table
#endif
#ifdef GPS_MODES
          else if (cmd[1] == 'K') { gmPrint(); }                                  // PK: the GPS modes results (PQ: the gauge rows)
#endif
#ifdef GPS_LEAK
          else if (cmd[1] == 'K') { lkPrint(); }                                   // PK: the leak-hunt results, read from flash after a restart too
#endif
#ifdef GAUGE_LOG
          else if (cmd[1] == 'Q') { glPrint(); }                                  // PQ: the gauge log (PG is taken: GPS power)
#endif
          else if (cmd[1] == 'L') { int b = tft.getBrightness(); Serial.printf("backlight: driver holds %d, screen state %d (0 on, 1 dim, 2 off)\n", b, screenState); if (screenState == 2) { tft.setBrightness(0); Serial.println("set to 0 again"); } }
          else if (cmd[1] == 'O') {                                               // PO<seconds>: screen-off time, saved (dim comes at half of it)
            int v = atoi(cmd + 2);
            if (v >= 0 && v <= 3600) { S.offSec = v; if (v && S.dimSec >= v) S.dimSec = v / 2; saveSettings(S); applySettings(); Serial.printf("screen off after %d s, dim after %d s (saved)\n", S.offSec, S.dimSec); }
          }
          else if (cmd[1] == 'W') {                                               // the event log, oldest first
            int n = plogN < 96 ? plogN : 96, first = plogN - n; uint32_t now = millis();
            Serial.printf("event log: %d events, %lu timer wakes this run, now %lu ms; stage %lu set at %lu ms, %lu sleeps, pins at last sleep %d\n", plogN, (unsigned long)plogTimerWakes, (unsigned long)now, (unsigned long)plogRtc.stage, (unsigned long)plogRtc.stageMs, (unsigned long)plogRtc.beats, plogRtc.pins);
            { int rn = plogRtc.rstN < 8 ? plogRtc.rstN : 8, rf = plogRtc.rstN - rn; Serial.printf("restarts (%d): ", plogRtc.rstN); for (int i = 0; i < rn; i++) { PRst &r = plogRtc.rst[(rf + i) % 8]; Serial.printf("[reason %d, stage %d, last stage at %lu ms, battery %d mV, %.1f C] ", r.reason, r.stage, (unsigned long)r.upMs, r.mv, r.tc10 / 10.0); } Serial.printf("\nGPS-only wakes %lu\n", (unsigned long)plogRtc.gpsWakes); 
            Serial.printf("panics recorded %lu; last: pc 0x%08lx, return 0x%08lx, sp 0x%08lx, core %lu, kind %lu (1 interrupt wdt, 2 task wdt, 3 abort, 4 fault) at %lu ms; code addresses on its stack:", (unsigned long)plogRtc.panics, (unsigned long)plogRtc.pPc, (unsigned long)plogRtc.pA0, (unsigned long)plogRtc.pSp, (unsigned long)plogRtc.pCore, (unsigned long)plogRtc.pExc, (unsigned long)plogRtc.pMs);
            for (int i = 0; i < 8; i++) if (plogRtc.pStack[i]) Serial.printf(" 0x%08lx", (unsigned long)plogRtc.pStack[i]);
            Serial.println();
            Serial.printf("stuck channel checks %lu; last at %lu ms: start %d, busy pin %d, irq flags 0x%04lx, radio reset ok %d\n", (unsigned long)plogRtc.cadTimeouts, (unsigned long)plogRtc.cadMs, plogRtc.cadStart, plogRtc.cadBusy, (unsigned long)plogRtc.cadIrq, plogRtc.cadReinit);
            Serial.printf("beacons: %lu sent, %lu busy, %lu failed, %lu held for no fix; GPS windows: %lu with a fix, %lu without\n", (unsigned long)plogRtc.bSent, (unsigned long)plogRtc.bBusy, (unsigned long)plogRtc.bFail, (unsigned long)plogRtc.bNoFix, (unsigned long)plogRtc.gFix, (unsigned long)plogRtc.gNoFix);
            blogPrint("beacon log", plogRtc.blog, BLOG_N, plogRtc.bN); blogPrint("GPS window log", plogRtc.glog, GLOG_N, plogRtc.gN);
#if GPS_HINT_CHECK
            gpsHintReport();
#endif
            Serial.printf("motion wake %s, sensor %s; woke the GPS %lu times; reports:", S.gpsMotion ? "on" : "off", motionOk ? "up" : "not started", (unsigned long)motionWakesTotal());
            Serial.printf(" (processor woken by the sensor %lu times)", (unsigned long)motionPinWakesTotal());
            for (int k = 0; k < MOT_KINDS; k++) Serial.printf(" %s %lu%s,", MOT_NAME[k], (unsigned long)motionCount[k], motionAvail[k] ? "" : " (n/a)");
            Serial.println();
            rstHistPrint();
            Serial.printf("motion reports ignored because of our own buzz: %u\n", (unsigned)motionBuzzIgnored);
            Serial.printf("close-up map: %u draws, last %u ms, longest %u ms; files open %u; read failures %u; terrain %u ms, pictures %u, failed %u; free: loop stack %u bytes at least, PSRAM %u KB, heap %u KB\n", (unsigned)vmDraws, (unsigned)vmDrawMs, (unsigned)vmWorstMs, (unsigned)vmFiles.size(), (unsigned)vmFails, (unsigned)vmReliefMs, (unsigned)vmPics.size(), (unsigned)vmPicFails, (unsigned)uxTaskGetStackHighWaterMark(NULL), (unsigned)(ESP.getFreePsram() / 1024), (unsigned)(ESP.getFreeHeap() / 1024));
            // With the screen on the GPS is read while sending, so the times are good to about a second. With it off the reports are read
            // afterwards, and a loss then looks shorter than it was.
            Serial.printf("GPS fix lost %lu times, %lu of them right after our transmissions (%lu sent)\n",
                          (unsigned long)myFix.losses, (unsigned long)myFix.txLosses, (unsigned long)myFix.sent);
            for (uint32_t i = myFix.logN > HOLD_LOG ? myFix.logN - HOLD_LOG : 0; i < myFix.logN; i++) { const FixLoss &L = myFix.log[i % HOLD_LOG]; LocalTime t = clockBreak(L.utc);
              if (L.afterTxMs >= 0) Serial.printf("  %02d:%02d:%02d UTC  with a transmission: no fix for about %.1f s (began %s)\n", t.hour, t.min, t.sec, L.ms / 1000.0, L.afterTxMs == 0 ? "while sending" : "just after sending");
              else Serial.printf("  %02d:%02d:%02d UTC  not near a transmission: no fix for about %.1f s\n", t.hour, t.min, t.sec, L.ms / 1000.0); }
            Serial.printf("GPS signal: %d satellites at %d dB-Hz or more at the last report; reports used %lu, not used: weak %lu, altitude %lu; rule now %s; receiver restarts %lu\n",
                          fixGate.strongNow, FG_STRONG_CNO, (unsigned long)fixGate.good, (unsigned long)fixGate.weakSkipped, (unsigned long)fixGate.altSkipped,
                          fixGate.driving ? "driving (4)" : "strict (6)", (unsigned long)fixGate.resets);
            Serial.printf("GPS position checks: %lu jumps held; beacons %s\n", (unsigned long)fixGate.jumps, fixGate.beaconOk() ? "allowed" : fixGate.held ? "waiting: checking a jump" : "waiting for a steady fix");
            for (uint32_t i = fixGate.logN > FG_LOG_N ? fixGate.logN - FG_LOG_N : 0; i < fixGate.logN; i++) { const FgLog &L = fixGate.log[i % FG_LOG_N]; LocalTime t = clockBreak(L.utc);
              Serial.printf("  %02d:%02d:%02d UTC  %-28s %2d sats  %2d strong  HDOP %4.1f  %6ld m away  %u s\n", t.hour, t.min, t.sec,
                            L.what == FG_LOG_DRIVE ? "driving: rule eased to 4" : L.what == FG_LOG_STRICT ? "strict rule again (6)" : L.what == FG_LOG_RESET ? "RECEIVER RESTARTED" : L.what == FG_LOG_WEAK ? "weak signals: not used" : L.what == FG_LOG_ALT ? "impossible altitude: not used" : L.what == FG_LOG_GOOD ? "usable again" :
                            L.what == FG_LOG_REGAIN ? "fix again after a long loss" : L.what == FG_LOG_STEADY ? "steady: beacons allowed" : L.what == FG_LOG_JUMP ? "JUMP held back" : L.what == FG_LOG_ACCEPT ? "jump believed after 30 s" : "held jump gone",
                            L.sats, L.strong, L.hdop10 / 10.0, (long)L.metres, L.secs); }
            Serial.printf("smart beaconing: %s; beacons for turns since this start: %u; speed in use %.0f km/h; moving interval now %lu s\n", S.smartBeacon ? "on" : "off", turnBeacons, beacon.speedKmh, (unsigned long)(beacon.movingIntervalMs() / 1000));
            Serial.printf("radio: %.4f MHz, SF%d, %g kHz, preamble %d (settings: %.4f MHz, SF%d, %g kHz); a 70-byte packet takes %.2f s\n", radioFreq, radioSf, (double)radioBw, loraPreamble(radioSf), S.freqMHz, S.sf, (double)S.bwKHz, loraAirtimeMs(radioSf, radioBw, 70) / 1000.0);
#ifndef BOARD_TDECK
            { uint8_t c = 0, t = 0; i2cRead(ADDR_BQ25896, 0x04, &c, 1); i2cRead(ADDR_BQ25896, 0x07, &t, 1); Serial.printf("charger: fast charge %d mA, watchdog %s, set as wanted: %s, registers written since start %u\n", chargerCurrentMa(c), (t & 0x30) ? "ON" : "off", chargerOk ? "yes" : "NO", chargerWrites); }
#endif
            Serial.printf("battery gauge: design capacity %d mAh, full charge %d mAh at start-up%s", gaugeFix.designBefore, gaugeFix.fullBefore, gaugeFix.tried ? "" : "\n");
            if (gaugeFix.tried) Serial.printf("; corrected at this start: %s, now %d / %d mAh\n  steps (numbers in hex): %s\n", gaugeFix.ok ? "yes" : "NO", gaugeFix.designAfter, gaugeFix.fullAfter, gaugeFix.steps);
            Serial.printf("predicted position: %s; lead now %.1f m\n", S.predictPos ? "on" : "off", pred.leadMetres(millis(), (S.gyroHeading && hdgFilter.have) ? hdgFilter.deg : -1.0));
            Serial.printf("gyro-steadied heading: %s; GPS courses not used while transmitting: %u; snaps back to the GPS: %u (USB command Y prints the record)\n", S.gyroHeading ? "on" : "off", hdgSkipped, hdgSnaps);
            Serial.printf("heading-up map: %s; direction %s %.0f; last turn drawn in %u ms\n", S.headingUp ? "on" : "off", heading.have ? "known" : "none", headingShown(), (unsigned)rotMs);
            Serial.printf("turn sensor: %s, %lu readings, turned %.0f, run %lu\n", gyroMissing ? "NOT AVAILABLE" : !gyroOn ? "off" : gyroTurnReady(gyroT, millis()) ? "on, ready" : "on, NO readings",
                          (unsigned long)gyroT.samples, gyroT.deg, (unsigned long)gyroT.run);
            // the last changes of my direction, to explain an arrow that turned oddly
            for (uint32_t i = heading.logN > HU_LOG_N ? heading.logN - HU_LOG_N : 0; i < heading.logN; i++) { const HuLog &L = heading.log[i % HU_LOG_N]; LocalTime t = clockBreak(L.utc);
              Serial.printf("  %02d:%02d:%02d UTC  %-24s %3d km/h  course %4d  shown before %4d  gyro expects %4d\n", t.hour, t.min, t.sec,
                            L.what == HU_LOG_AGREE ? "gyro agrees, turned" : L.what == HU_LOG_OVER ? "GPS won over gyro" : L.what == HU_LOG_STOP ? "stopped, holding" : L.what == HU_LOG_FAR ? "moving again (distance)" : L.what == HU_LOG_FAST ? "moving again (speed)" : L.what == HU_LOG_HELD ? "ignored while stopped" : "turned",
                            L.kmh, L.course, L.held, L.gyro); }
            Serial.printf("GPS power off between searches: %s\n", S.gpsPowerOff ? "on" : "off");
            Serial.printf("slow processor setting %s; GPS lines at 80+ MHz: %lu good, %lu bad; below 80 MHz: %lu good, %lu bad\n", S.slow40 ? "on" : "off",
                          (unsigned long)nmeaOk[0], (unsigned long)nmeaBad[0], (unsigned long)nmeaOk[1], (unsigned long)nmeaBad[1]);
            Serial.printf("auto beacon %s, restored %d time(s) since the last 30 min stable run\n", autoBeacon ? "on" : "off", plogRtc.autoRestores); }
            for (int i = 0; i < n; i++) { PEv &e = plogBuf[(first + i) % 96]; Serial.printf("  %9lu ms  %c  %d %d\n", (unsigned long)e.ms, e.tag, e.a, e.b); }
          }
#ifdef POWER_TEST
          else if (cmd[1] == 'R') ptPrint();
#endif
#ifdef LEAK_TEST
          else if (cmd[1] == 'R') ltPrint();
#endif
          else if (cmd[1] == 'X') { if (radioOk) pxRun(); else Serial.println("PX: no radio"); }
          else if (cmd[1] == 'T') { cadForceTimeout = true; Serial.println("the next channel check will act stuck"); }
          else if (cmd[1] == 'L') { pwrSleep = cmd[2] == '1'; }
#ifdef BOARD_TDECK
            Serial.printf("light sleep: %lu naps, %lu ms asleep in all; woken with a packet waiting %lu times, with the trackball pressed %lu\n", (unsigned long)tdNaps, (unsigned long)tdNapMs, (unsigned long)tdNapRadio, (unsigned long)tdNapBall);
            Serial.printf("touch controller: %s (address 0x%02x)\n", boardTouchSlept ? "put to sleep" : (boardTouchAt ? "did NOT take the sleep command" : "not found"), boardTouchAt);
#endif
          Serial.printf("power: panel sleep %s, SD rail %s, GPS sleep %s, light sleep %s, screen %d, cpu %d MHz\n", pwrPanel ? "on" : "off", pwrSd ? "on" : "off", pwrGps ? "on" : "off", pwrSleep ? "on" : "off", screenState, getCpuFrequencyMhz());
        }
        else if (cmd[0] == 'R') { Serial.println("restarting"); delay(100); esp_restart(); }
        continue;
      }
      if (c == 'S') sendScreenshot();
#ifdef BOARD_TDECK
      else if (c == '&') kbInfo();                             // what is the keyboard's firmware?
      else if (c == '^') kbUpdate();                           // new keyboard firmware (tools/kb_update.py)
      else if (c == '?') { if (!gpsSleeping) gpsIdentify(); else Serial.println("gps: asleep; wake the screen first"); }   // what is the GPS?
#endif
      else if (c == 'B') boardGaugeDump();
#ifdef BLE_BENCH
      else if (c == 'u') { if (bbOn) bbStop(); else bbStart(); }
      else if (c == 'i') bbInfo();
      else if (c == 'j') { pwrSleep = !pwrSleep; Serial.printf("ble: light sleep %s\n", pwrSleep ? "ON" : "OFF"); }
      else if (c == 'h') { bbHold80 = !bbHold80; Serial.printf("ble: holding 80 MHz while Bluetooth runs: %s\n", bbHold80 ? "ON" : "off (40 MHz with the screen dark)"); }
#else
      else if (c == 'i') bleInfo();                                  // Bluetooth LE TNC: state and counters
      else if (c == 'Y') bleSpeedTest();
      else if (c == 'q') bleInjectTest();
#ifdef BLE_TDECK
      else if (c == 'm') { S.voiceOn = true; vmMonReq = true; Serial.println("voice: monitor requested (bench; voice switched on in memory only)"); }   // T-Deck bench: starts the receive-only voice monitor; Backspace ends it
#endif
      else if (c == 'y') bleTestFrame();                             // Bluetooth LE TNC: a test packet to the phone
      else if (c == 'x') bleLeakStages();                            // Bluetooth LE TNC: which start-up step leaks memory
      else if (c == 'z') bleCycleTest(10);                           // Bluetooth LE TNC: stop and start 10 times, memory printed each time
#endif
      else if (c == 'k') { vsDump = !vsDump; Serial.printf("voice: speech dump after each heard transmission %s\n", vsDump ? "ON" : "off"); }   // test: print the speech bytes of a heard call, to make a recording
      else if (c == 'c') { vsConceal = !vsConceal; Serial.printf("voice: concealment of lost packets %s\n", vsConceal ? "ON" : "off"); }   // test: hear it with and without
      else if (c == 'd') { vsDropEvery = vsDropEvery == 0 ? 5 : vsDropEvery == 5 ? 3 : vsDropEvery == 3 ? 2 : 0; Serial.printf("voice: receiving drops every %d-th packet on purpose (0 = off, not saved)\n", vsDropEvery); }   // test: a lossy link
      else if (c == 'b') { if (!vsReceiving) vsBench(); else Serial.println("voice bench: not during a call"); }   // bench check of the voice encoders (voicesession.h)
      else if (c == 'M' && !ui.active() && !setupMode) { ui.open(); Serial.println("ui: opened by serial"); }
      else if (c == 'G' || c == 'V' || c == 'C' || c == 'X' || c == 'D' || c == 'R' || c == 'P' || c == 'H' || c == 'Q' || c == 'O' || c == 'K' || c == 'U' || c == 'Z' || c == 'J' || c == 'N' || c == 'W' || c == 'E' || c == 'I' || c == 'Y' || c == 'T' || c == 'F' || c == 'A' || c == 'L') { cmd[0] = (char)c; cmdN = 1; }   // every cmd[0] handled above must be listed here
    }
  }

  pstage(6);
  // received packets
  if (rxFlag && radioOk && vcOnVoice) rxFlag = false;                   // on the voice channel the session reads the packets, nothing is APRS
  else if (rxFlag && radioOk) {
    rxFlag = false;
    String f; int st = radio->readData(f);
    if (st == RADIOLIB_ERR_NONE) {
      rxIconUntil = millis() + RX_ICON_MS; if (!rxIconUntil) rxIconUntil = 1; dirty = true;     // any packet read, our own digipeated beacon too
      rxCount++;
      { char shown[200]; size_t n = std::min<size_t>(f.length(), sizeof shown - 1); for (size_t i = 0; i < n; i++) shown[i] = (f[i] >= 32 && f[i] < 127) ? f[i] : '.'; shown[n] = 0;
        Serial.printf("rx rssi=%.0f snr=%.1f (%u bytes): %s\n", radio->getRSSI(), radio->getSNR(), (unsigned)f.length(), shown); }
      {   // one of our own packets coming back through a digipeater: list the station that sent us this copy, and say so
        const char *t = f.c_str(); size_t tn = f.length(); if (tn > 3 && (uint8_t)t[0] == 0x3C) { t += 3; tn -= 3; }
        size_t cl = strlen(S.call);
        if (tn > cl && strncasecmp(t, S.call, cl) == 0 && t[cl] == '>') {
          char path[40], via[10], rep[10]; aprsPathInfo(t, tn, path, sizeof path, via, sizeof via);
          if (aprsRepeater(path, rep, sizeof rep) && strcasecmp(rep, S.call) != 0) {
            stationRepeatedUs(rep, radio->getRSSI(), radio->getSNR(), t, tn);
            if (stView == 3 && (lastKnobAt == 0 || millis() - lastKnobAt > FOLLOW_PAUSE_MS)) { strncpy(selCall, rep, 9); selCall[9] = 0; }
            if (!ui.active()) { static char note[64]; snprintf(note, sizeof note, "Repeated by %s  %.0f dBm  SNR %+.0f", rep, radio->getRSSI(), radio->getSNR()); say(note); }
            dirty = true;
          }
        }
      }
      bleForwardFrame((const unsigned char *)f.c_str(), f.length());                  // Bluetooth LE TNC: to the phone, if one is listening
      if (S.digiMode != dg::OFF && !demoMode) {             // the digipeater: a repeat of a packet we hold cancels ours; a new one is queued (3.5 s later)
        digi.heard((const uint8_t *)f.c_str(), f.length());
        AprsPos dp; const bool hasPos = aprsParse((const unsigned char *)f.c_str(), f.length(), dp);
        char me[10]; for (size_t i = 0; i < sizeof me; i++) me[i] = S.call[i] >= 'a' && S.call[i] <= 'z' ? S.call[i] - 32 : S.call[i];
        const dg::Why w = digi.consider((const uint8_t *)f.c_str(), f.length(), me, (dg::Mode)S.digiMode, S.digiMoving, S.moveMetres, hasPos, hasPos ? dp.lat : 0, hasPos ? dp.lon : 0, millis(), esp_random() & 0xFFFF);
        if (w == dg::OK) Serial.printf("digi: queued, repeat in about 3.5 s\n"); else if (w != dg::W_OFF) Serial.printf("digi: not repeated: %s\n", dg::whyText(w));
      }
      AprsPos pos;
      if (aprsParse((const unsigned char *)f.c_str(), f.length(), pos)) {
        if (strcasecmp(pos.call, S.call) != 0) { stationUpdate(pos, radio->getRSSI(), radio->getSNR(), f.c_str() + ((uint8_t)f[0] == 0x3C ? 3 : 0), f.length() - ((uint8_t)f[0] == 0x3C ? 3 : 0));
          // full list: show the station that was just heard (unless the knob was used recently)
          if (stView == 3 && (lastKnobAt == 0 || millis() - lastKnobAt > FOLLOW_PAUSE_MS)) { strncpy(selCall, pos.call, 9); selCall[9] = 0; } dirty = true; haptic.play(H_ACK); }   // our own beacon coming back from a digipeater is not a station
      }
      else if (f.length() > 12 && (uint8_t)f[0] == 0x3C && (uint8_t)f[1] == 0xFF && (uint8_t)f[2] == 0x01) {
        msg::Parsed pm = msg::parse(f.c_str() + 3, f.length() - 3);
        msg::Event ev = M.onRx(pm, millis(), epochNow(), (int)radio->getRSSI(), (int)lroundf(radio->getSNR() * 4.0f));
        vcHost.phoneAnswers = blePhoneCalls;
        const bool vcMsg = vcHost.afterRx(ev, millis(), epochNow()); if (vcMsg) { vcApply(); dirty = true; }       // LoRa Voice control: taken from the list, no sound, no box
        // a message to be read aloud is read at once: the voice is made on core 0 and played from its own task, so the acknowledgement (sent by this loop) is not held up.
        // Not when a connected phone reads it: one of the two says it, never both
        if (ev == msg::EV_NEW && !vcMsg) { screenTouch(); creditsClose(); haptic.play(H_MESSAGE); msgSoundDue = S.msgSound; if (S.msgSound == MSND_READ) { if (blePhoneReads) msgSoundDue = 0; else speakDue = speakMessage(pm.from, pm.text); } ui.onIncoming(pm.from); if (!ui.active()) mailBox(pm.from, pm.text); dirty = true; }
        else if (ev == msg::EV_ACKED) { haptic.play(H_ACK); ui.dirty = true; }
        else if (ev == msg::EV_REJECTED) { haptic.play(H_ERROR); ui.dirty = true; }
      }
    }
    rxApply();
  }

  vcTick();                                                           // LoRa Voice: the call's clock, ring and box
#ifdef BLE_BOARD
  if (pvWant && !pvOn && vcCall.state() == vc::IDLE && !vmMonReq && !vmCqReq) pvRun();     // voice from the phone: until the phone or Backspace ends it
#endif
  if (vcCall.state() != vc::IDLE && vcPick) { vcPick = 0; dirty = true; }
  if (vcInCall()) { bleStop(); voiceSession(); }                                     // LoRa Voice: the call is on the voice channel: run it until it is over
  else if (vmMonReq) { vmMonReq = false; if (vcCall.state() == vc::IDLE) { bleStop(); voiceMonitor(); } }
  else if (vmCqReq) { vmCqReq = false; if (vcCall.state() == vc::IDLE) { bleStop(); voiceMonitor(true); } }      // the monitor: until Backspace
  if (!speechPoll(xp)) chirp();
  msgSoundTick();
  if (setupMode) {   // while the phone setup screen is open, only the battery watch runs besides it (and receiving): nothing is sent
    gyroTick(false, false); setupTick();
    static uint32_t batAt = 0;
    if (millis() - batAt > 1000) { batAt = millis(); clockTick(); batteryWatchTick(); }
    return;
  }

  pstage(7);
  { static FixShow was = FIX_NONE; double la, lo; FixShow now = myFix.show(millis(), la, lo);   // redraw when the marker changes kind or the estimate steps on
    static double wasLat = 0, wasLon = 0; if (now != was || (now != FIX_LIVE && (la != wasLat || lo != wasLon))) { was = now; wasLat = la; wasLon = lo; dirty = true; } }
  { static uint32_t predAt = 0; if (S.predictPos && screenState != 2 && gps.fix.valid && pred.leadMetres(millis(), -1.0) > 0 && millis() - predAt > 250) { predAt = millis(); dirty = true; } }
  pstage(30); screenTick(); pstage(31); gyroTick(screenState != 2 && !setupMode, turnsWanted() && !setupMode); pstage(32);
  if (S.gyroHeading && screenState != 2 && hdgFilter.gyro({gyroTurnReady(gyroT, millis()), gyroT.run, gyroT.deg}, heading.have && !heading.stopped) && fabs(huSigned(hdgFilter.deg, hdgDrawn)) >= HF_REDRAW_DEG) dirty = true;
  pstage(33); gpsHealthTick(); pstage(34); gpsPosSave(); pstage(35); gpsWakeCheck(); pstage(36); motionDuty(); turnWakeTick(); pstage(37); gpsDuty(); pstage(38); chaseTick(); pstage(39); haptic.idle(); pstage(40); gpsScreenTick(); pstage(41); creditsTick(screenState != 2); pstage(42);
  { static uint32_t clkTickAt = 0; static int lastMin = -1, lastPct = -2; static bool lastChg = false;
    if (millis() - clkTickAt > 1000) {
      clkTickAt = millis(); pstage(43); clockTick(); pstage(44); batteryWatchTick(); pstage(45);
      if (refusalOn && millis() - refusalAt >= REFUSAL_BOX_MS) { refusalOn = 0; dirty = true; ui.dirty = true; }
      if (mailOn && (ui.active() || millis() - mailAt >= MAIL_BOX_MS)) { mailOn = false; dirty = true; }
      if (pairKind && millis() - pairAt >= pairBoxMs()) { pairKind = 0; dirty = true; }
      if (batBoxLevel && !batOff.counting() && (int32_t)(millis() - batBoxUntil) >= 0) { batBoxLevel = 0; dirty = true; if (ui.active()) ui.dirty = true; }
      uint32_t u = utcNow(); int mn = u ? (int)(u / 60) : -1;
      if (mn != lastMin || batPct != lastPct || batCharging != lastChg) { lastMin = mn; lastPct = batPct; lastChg = batCharging; if (ui.active()) ui.dirty = true; else dirty = true; }
    } }

  pstage(8);
  // the keyboard chip can lose its setup (a radio transmission right next to it, a power glitch): check once a second and set it up again
  static uint32_t kbChecked = 0; static int kbResets = 0;
  if (millis() - kbChecked > 1000) {
    kbChecked = millis();
    if (!keys.configured()) { bool ok = keys.begin(); kbResets++; Serial.printf("keyboard: setup was lost or the chip did not answer, set up again (%s), %d time(s)\n", ok ? "ok" : "no answer", kbResets); }
  }

  // keyboard: C centres on my GPS position, L steps the station view (list + map / map only / hidden), S changes the list order
  if (uint8_t e = keyFiltered()) {
    Serial.printf("key raw=%u %s char='%c' ui=%d\n", e & 0x7F, (e & 0x80) ? "down" : "up", keyLookup(e & 0x7F).ch ? keyLookup(e & 0x7F).ch : '?', (int)ui.scr);
#ifdef BOARD_TDECK
    if (tcalOn()) touchCalKey(e);
    else
#endif
    if (creditsOn) { if (e & 0x80) creditsClose(); }
    else if (vcUiActive()) vcKey(e);
    else if (vcPick) vcPickKey(e);                               // a voice box: Enter accepts, Backspace declines or ends
    else if (refusalOn && (e & 0x80)) { refusalOn = 0; dirty = true; ui.dirty = true; }   // any key closes the box
    else if (pairKind && (e & 0x80)) { pairKind = 0; dirty = true; }                         // any key closes the pairing box
    else if (mailOn && (e & 0x80) && keyLookup(e & 0x7F).ch != 'm') { mailOn = false; dirty = true; }   // so does any key on the message box; M goes on and opens the messages
    else if (ui.active()) { ui.key(e & 0x7F, e & 0x80); if (!ui.active()) dirty = true; }
    else if (helpOn) { if (e & 0x80) { if ((e & 0x7F) == KEY_ENTER || (e & 0x7F) == KEY_BACKSPACE) helpOn = false; else helpPage = (helpPage + 1) % 4; dirty = true; } }
    else if (mainMenu.on && stEdit >= 0) {                        // typing a "My station" field
      TextEdit::R r = stText.feed(e & 0x7F, e & 0x80);
      if (r == TextEdit::CHANGED) { stError[0] = 0; showStationEdit(); }
      else if (r == TextEdit::ENTER) keepStationEdit();
      else if (r == TextEdit::BACK_EMPTY) { haptic.play(H_CLICK); openStationMenu(stEdit); }
    }
    else if (mainMenu.on && freqAdj) {                            // the frequency window
      if (e & 0x80) { if ((e & 0x7F) == KEY_ENTER) { haptic.play(H_CLICK); S.freqMHz = freqTry; freqAdj = false; radioChanged(3); }
        else if ((e & 0x7F) == KEY_BACKSPACE) { haptic.play(H_CLICK); openRadioMenu(3); }
        else if ((e & 0x7F) == KEY_SPACE) { haptic.play(H_CLICK); freqStepIdx = (freqStepIdx + 1) % 4; showFreqWindow(); } }
    }
    else if (mainMenu.on) {
      if (e & 0x80) { if ((e & 0x7F) == KEY_ENTER) mainMenuAct(mainMenu.act[mainMenu.sel]); else if ((e & 0x7F) == KEY_BACKSPACE) { mainMenu.on = false; dirty = true; } }
    }
    else if (e & 0x80) {
      char ch = keyLookup(e & 0x7F).ch;
      if (gpsScreen && ch != 'm' && ch != 't' && ch != 'b' && ch != 'p') {     // the GPS screen: G, Backspace or Enter goes back; map keys do nothing here
        if (ch == 'g' || (e & 0x7F) == KEY_BACKSPACE || (e & 0x7F) == KEY_ENTER) { haptic.play(H_CLICK); gpsScreenOpen(false); }
      }
      else if (ch == 'g') { haptic.play(H_CLICK); gpsScreenOpen(true); }
      else if ((e & 0x7F) == KEY_BACKSPACE) { haptic.play(H_CLICK); openMainMenu(); }
      else if (ch == 'm') { ui.open(); haptic.play(H_CLICK); }
      else if (ch == 'v') voiceCallKey();                                       // LoRa Voice: call the selected station
#ifdef BOARD_TDECK
      else if (ch == 'i' || ch == 'o') { mode = M_ZOOM; knobSteps += ch == 'i' ? 1 : -1; }     // zoom in / out
#endif
      else if (e == 0x80 + KEY_ENTER) { haptic.play(H_CLICK); startSetup(); drawSetup(); }
      else if (ch == 'p') sendScreenshot();
      else if (ch == 't') { autoBeacon = !autoBeacon; if (autoBeacon) beacon.start(millis()); autoBeaconChanged(); haptic.play(H_CLICK); say(autoBeacon ? "Auto beacon ON" : "Auto beacon off"); }
      else if (ch == 'b') { if (beacon.manualOk(millis())) sendBeacon(); else say("Wait: beacon just sent"); }
      else if (ch == 'c') centerOnGps();
      else if (ch == 'h') { haptic.play(H_CLICK); toggleHeadingUp(); }
      // L: next view; entering the full list starts on the latest station and follows new packets
      else if (ch == 'l') { stView = (stView + 1) % 4; if (stView == 3) { lastKnobAt = 0; if (lastHeardCall[0]) { strncpy(selCall, lastHeardCall, 9); selCall[9] = 0; } } if (stView != 0 && mode == M_LIST) mode = M_ZOOM; haptic.play(H_CLICK); say(VIEW_NAME[stView]); }
      else if (ch == 's') { sortByDistance = !sortByDistance; haptic.play(H_TICK); say(sortByDistance ? "list: nearest first" : "list: most recent first"); }
    }
  }

  // knob press: short = next knob mode, long (>= 600 ms) = centre on my GPS position
  static bool wasPressed = false; static uint32_t pressedAt = 0; static bool longDone = false;
  bool pressed = digitalRead(PIN_ROT_PRESS) == LOW;
#ifdef BOARD_TDECK
  { static bool lockPress = false;                          // locked: the trackball press does nothing, until it is let go
    if (pressed && pocket.on) { if (!lockPress) lockedPress(); lockPress = true; }
    if (lockPress) { if (!pressed) lockPress = false; pressed = false; } }
#endif
  { static bool stopPress = false;                         // while the pager talks, a press only stops it
    if (pressed && !wasPressed && speechOn) { stopPress = true; speechStop(); haptic.play(H_CLICK); }
    if (stopPress) { if (!pressed) stopPress = false; pressed = false; } }
#ifdef BOARD_TDECK
  { static bool calPress = false; if (pressed && !calPress && tcalOn()) { calPress = true; touchCalEnter(); } if (calPress) { if (!pressed) calPress = false; pressed = false; } }     // the set-up on the screen: a press is Start or Done
#endif
  { static bool creditsPress = false; if (pressed && creditsOn) { creditsPress = true; creditsClose(); } if (creditsPress) { if (!pressed) creditsPress = false; pressed = false; } }
  { static bool ignorePress = false;                       // a press that only woke the screen is ignored until the knob is let go
    if (pressed && !wasPressed && screenTouch()) ignorePress = true;
    if (ignorePress) { if (!pressed) ignorePress = false; pressed = false; } }
  if (pressed && !wasPressed) { pressedAt = millis(); longDone = false; }
  if (pressed && !longDone && millis() - pressedAt >= 600) { longDone = true; if (helpOn) { helpOn = false; dirty = true; } else if (gpsScreen && !mainMenu.on && !ui.active()) { haptic.play(H_CLICK); gpsScreenOpen(false); } else if (mainMenu.on) { mainMenu.on = false; dirty = true; haptic.play(H_CLICK); } else if (ui.active()) { ui.press(true); haptic.play(H_CLICK); if (!ui.active()) dirty = true; } else if (stView == 3) { stView = 0; haptic.play(H_CLICK); say(VIEW_NAME[0]); dirty = true; } else centerOnGps(); }
  // a short press in the frequency window keeps the frequency, as a press does for every other menu choice
  if (!pressed && wasPressed && !longDone) { if (vcPick) vcPickChoose(); else if (helpOn) { helpOn = false; dirty = true; } else if (gpsScreen && !mainMenu.on && !ui.active()) { haptic.play(H_CLICK); gpsScreenOpen(false); } else if (mainMenu.on && stEdit >= 0) { keepStationEdit(); } else if (mainMenu.on && freqAdj) { haptic.play(H_CLICK); S.freqMHz = freqTry; freqAdj = false; radioChanged(3); } else if (mainMenu.on) { haptic.play(H_CLICK); mainMenuAct(mainMenu.act[mainMenu.sel]); } else if (ui.active()) { ui.press(false); haptic.play(H_TICK); if (!ui.active()) dirty = true; } else if (stView == 3) { haptic.play(H_CLICK); ui.open(); ui.openCompose(selCall); } else { if (chase.paused) chaseLook(chase, millis()); mode = nextMode(mode); haptic.play(H_TICK); dirty = true; } }
  wasPressed = pressed;

#ifdef BOARD_TDECK
  tdeckBall();
#endif
  int32_t d; noInterrupts(); d = knobSteps; knobSteps = 0; interrupts();
  if (d && screenTouch()) d = 0;
  if (d && tcalOn()) d = 0;
  if (d && creditsOn) { creditsClose(); d = 0; }
  if (d && helpOn) { helpPage = (helpPage + (d > 0 ? 1 : 3)) % 4; haptic.play(H_TICK); dirty = true; }
  else if (d && vcPick) vcPickMove(d);
  else if (d && mainMenu.on && stEdit >= 0) { if (stEdit == ST_SYMBOL || stEdit == ST_PATH) { stText.set((stEdit == ST_SYMBOL ? stationSymbolMove(stText.buf, d) : stationPathMove(stText.buf, d)).c_str()); stError[0] = 0; haptic.play(H_TICK); showStationEdit(); } }
  else if (d && mainMenu.on && freqAdj) { freqTry = loraFreqMove(freqTry, d, FREQ_STEPS_KHZ[freqStepIdx]); haptic.play(H_TICK); showFreqWindow(); }     // up on the knob = higher
  else if (d && mainMenu.on) { mainMenu.sel = constrain(mainMenu.sel + (d > 0 ? -1 : 1), 0, mainMenu.n - 1); haptic.play(H_TICK); dirty = true; }
  else if (d && gpsScreen && !ui.active()) { }
  else if (d && ui.active()) { for (int i = 0, n = abs(d); i < n; i++) ui.knob(d > 0 ? 1 : -1); haptic.play(H_TICK); }
  else if (d) {
    haptic.play(H_TICK);
    if (stView == 3 || mode != M_ZOOM) chaseLook(chase, millis());          // zooming keeps following
    if (stView == 3) {                               // full list: the knob moves the selection (up on the knob = up the list)
      lastKnobAt = millis();                         // and stops it following new packets for a while
      if (nOrd) {
        int i = constrain(selIndex() + (d > 0 ? -1 : 1), 0, nOrd - 1);
        const Station &st = stations[order[i]];
        strncpy(selCall, st.call, 9); selCall[9] = 0; if (!st.noPos) { clat = st.lat; clon = st.lon; }
      }
    } else if (mode == M_ZOOM) {
      int n = constrain(zi + (d > 0 ? 1 : -1), 0, NZ - 1);
      if (n >= NZ_RASTER && !noMaps && !sdUnpowered && !vmCovers(clat, clon)) n = NZ_RASTER - 1;
      if (n != zi) zi = n;
    } else if (mode == M_LIST) {
      if (nOrd) {                                    // up on the knob = up the list; the map follows the selection
        int i = constrain(selIndex() + (d > 0 ? -1 : 1), 0, nOrd - 1);
        const Station &st = stations[order[i]];
        strncpy(selCall, st.call, 9); selCall[9] = 0; if (!st.noPos) { clat = st.lat; clon = st.lon; }
      }
    } else {
      int z = ZOOMS[zi]; double cx, cy; toPx(clat, clon, z, cx, cy);
      double step = 64.0 * d;
      if (mode == M_PANX) cx += step; else cy -= step;   // up on the knob = north
      fromPx(cx, cy, z, clat, clon);
    }
    dirty = true;
  }
  pstage(9);
  // auto beacon
  static uint32_t nextTry = 0;
  static bool noFixNoted = false, firstFixNoted = false;
  if (gps.fix.valid && !firstFixNoted && !demoMode) { firstFixNoted = true; blogBeacon('F', 0); }
  if (!autoBeacon || gps.fix.valid) noFixNoted = false;
  else if (!noFixNoted && !gyroW.active && beacon.due(millis(), true, gps.fix.lat, gps.fix.lon)) { noFixNoted = true; blogBeacon('N', 1); }   // would be due if there were a fix (not while a gyro wake is still getting one)
  // a speed is relied on for as long as the GPS may sleep while moving, and half a minute more
  beacon.speedKmh = (smartKmh >= 0 && millis() - smartKmhAt <= (uint32_t)S.gpsMoveSec * 1000UL + 30000UL) ? smartKmh : -1;
  if (autoBeacon && (int32_t)(millis() - nextTry) >= 0 && txBack.allowed(millis()) && !vcOnVoice && vcCall.state() == vc::IDLE) {     // no beacon from the first ring to the end of a call: it takes the channel the call's own messages need
    bool fixOk = gps.fix.valid && fixGate.beaconOk();
    bool timed = beacon.due(millis(), fixOk, gps.fix.lat, gps.fix.lon);
    bool turn = !timed && fixOk && !demoMode && turnDue(turnW, millis()) && beacon.turnAllowed(millis(), gps.fix.lat, gps.fix.lon);
    if (timed || turn) {
      int deg = (int)turnW.angle;
      if (!sendBeacon(true)) nextTry = millis() + 10000;
      else if (turn) { turnBeacons++; blogBeacon('T', deg); }             // in the log the beacon's 'B' line is followed by 'T' with the size of the turn
    }
  }
  if (txBack.allowed(millis()) && !vcOnVoice && vcCall.state() == vc::IDLE && statusPlan.ready(millis(), S.status[0] != 0)) sendStatus();

  pstage(10);
  // messages and acks waiting to go out
  if (radioOk && M.callOk() && txBack.allowed(millis()) && !vcOnVoice) {            // while the radio is failing, queued messages wait without using up tries
    msg::TxItem it;
    if (M.nextTx(millis(), it)) {
      if (it.isAck && bleInbox.leaveAcks()) M.txDone(true, millis());        // the connected app answers itself
      else {
      if (!ui.active() && !it.direct) { say(it.isAck ? "Sending ack..." : "Sending message..."); if (screenState != 2) render(); }      // voice call control is quiet
      int r = txEngineItem(it); M.txDone(r == 0, millis());
      if (r == 0 && it.isAck) { vcHost.ackSent(it.to, millis()); vcApply(); }          // LoRa Voice: our ack of their "VOICE OK" is out
      if (r == 2) { if (txBack.buzz()) haptic.play(H_ERROR); } else if (r == 0 && !it.isAck) haptic.play(H_TICK);
      ui.dirty = true; dirty = true;
      }
    }
  }
  digiTick();
  bleTick();
#ifdef BLE_BENCH
  bbTick();
#endif
  // save the messages a few seconds after the last change (flash, not the SD card)
  static uint32_t chgAt = 0;
  if (M.changed) { if (!chgAt) chgAt = millis(); if (millis() - chgAt > 3000) { msgSave(); M.changed = false; chgAt = 0; } }

  pstage(11);
  // the messages screens replace the map while they are open
  if (ui.active()) {
    static uint32_t uiDrawn = 0;
    if (screenState != 2 && (ui.dirty || millis() - uiDrawn > 1000)) {
      uiDrawn = millis(); ui.draw(fbOk ? (lgfx::LovyanGFX &)fb : (lgfx::LovyanGFX &)tft); drawBatBox(fbOk ? (lgfx::LovyanGFX &)fb : (lgfx::LovyanGFX &)tft); if (fbOk) fb.pushSprite(0, 0);
    }
    return;
  }

  // keep the "age" column current: refresh every 15 s while the list is showing
  if (rxIconUntil && (int32_t)(millis() - rxIconUntil) >= 0) { rxIconUntil = 0; dirty = true; }     // antenna back to green or grey
  static uint32_t chaseDrawn = 0;
  if (!chase.followingMe() && millis() - chaseDrawn > 1000) { chaseDrawn = millis(); dirty = true; }
  static uint32_t lastAge = 0;
  if ((stView == 0 || stView == 3) && millis() - lastAge > 15000) { lastAge = millis(); dirty = true; }
  static uint32_t lastFade = 0;
  if (stView == 3 && millis() - lastHeardAt < FRESH_MS + 1500 && millis() - lastFade > 1000) { lastFade = millis(); dirty = true; }     // let the green highlight fade out
  pstage(12);
  // redraw at most every 300 ms (stations and GPS arrive in bursts)
  if (dirty && screenState != 2 && millis() - lastDraw > 300) { dirty = false; lastDraw = millis(); render();
#ifdef BOARD_TDECK
    if (tapMarkOn) tapMarkDraw();                              // the ring stays over the redraw while it lasts
#endif
  }
  else if (notice && millis() > noticeUntil && !dirty) { notice = nullptr; dirty = true; }
  // once, with the first screen (the map credits) up: list the map files, so that the first map that needs them does not wait. The credits'
  // clock starts again afterwards, so that none of the text goes by unseen.
  { static bool listed = false; if (!listed && lastDraw && haveVector) { listed = true; vmListFiles(); if (creditsOn && (!creditsOnSplash || creditTextPx() > creditViewPx())) creditsAt = millis(); } }
}
