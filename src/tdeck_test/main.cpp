// T-Deck bring-up test: screen, SD card, keyboard, trackball, battery voltage, vector map, GPS (listen only), LoRa APRS (receive only). Build: pio run -e tdeck_test
// Test screen: type; roll the trackball left and right to move the cursor. Press the trackball for the map.
// Map: l = list of stations heard; roll to move it, i / o = zoom in / out, r / t = turn 15 degrees, a = keep turning (again: stop), c = start place and north up,
// press the trackball to return. With a GPS fix the map follows you; panning ends that, c brings it back.
// Nothing is transmitted: the radio only receives, Wi-Fi and Bluetooth are not started. Nothing is sent to the GPS. The SD card is only read.
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>               // named here so that PlatformIO finds the libraries the board headers use
#include <SD.h>
#include <RadioLib.h>
#include "pins.h"
#include "board.h"
#include "display.h"
#include "inputs.h"
#include "ballsteps.h"

static TDeckDisplay tft;
static TDeckKeys keys;
#include "gps.h"
#include "map.h"
#include "lora.h"
#include "list.h"
SET_LOOP_TASK_STACK_SIZE(16 * 1024);          // drawing the map needs more than the usual 8 KB
static bool cardOk = false, mapOk = false, showingMap = false, showingList = false;   // the list is a view of the map screen
static String typed;
static unsigned cursorAt = 0;                 // where the next character goes
static BallSteps ballStep[BALL_DIRS];
static int lastCode = -1;
static uint32_t keyCount = 0, presses = 0;

// One text line in the built-in font 2 (16 pixels high)
static void line(int y, uint16_t colour, const char *fmt, ...) {
  char b[96]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
  tft.fillRect(2, y, tft.width() - 4, 16, TFT_BLACK);
  tft.setTextColor(colour, TFT_BLACK); tft.setTextDatum(lgfx::top_left); tft.drawString(b, 6, y, &fonts::Font2);
}

static void drawScreen() {
  tft.fillScreen(TFT_BLACK);
  // A frame on the outermost pixels and a mark in each corner: shows rotation, offset and that nothing is cut off
  tft.drawRect(0, 0, tft.width(), tft.height(), TFT_WHITE);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(lgfx::top_left);     tft.drawString("TL", 3, 3, &fonts::Font2);
  tft.setTextDatum(lgfx::top_right);    tft.drawString("TR", tft.width() - 3, 3, &fonts::Font2);
  tft.setTextDatum(lgfx::bottom_left);  tft.drawString("BL", 3, tft.height() - 3, &fonts::Font2);
  tft.setTextDatum(lgfx::bottom_right); tft.drawString("BR", tft.width() - 3, tft.height() - 3, &fonts::Font2);
  tft.setTextDatum(lgfx::top_center);   tft.drawString("T-Deck test  (receive only)", tft.width() / 2, 3, &fonts::Font2);
  const struct { uint16_t c; const char *n; } BARS[3] = {{TFT_RED, "RED"}, {TFT_GREEN, "GREEN"}, {TFT_BLUE, "BLUE"}};
  for (int i = 0; i < 3; i++) {
    tft.fillRect(8 + i * 102, 24, 100, 22, BARS[i].c);
    tft.setTextColor(TFT_WHITE, BARS[i].c); tft.setTextDatum(lgfx::middle_center); tft.drawString(BARS[i].n, 58 + i * 102, 35, &fonts::Font2);
  }
}
static void drawStatus() {
  line(50, TFT_WHITE, "screen %d x %d    memory (PSRAM) %u KB", tft.width(), tft.height(), (unsigned)(ESP.getPsramSize() / 1024));
  if (!cardOk) line(66, TFT_RED, "SD card: not found");
  else line(66, TFT_GREEN, "SD card: %llu MB", SD.cardSize() / (1024 * 1024));
  if (mapOk) line(82, TFT_GREEN, "vector map folder: found (press ball)");
  else line(82, TFT_YELLOW, "no /LoRa_Tracker/Vector folder");
  line(98, keys.ok() ? TFT_GREEN : TFT_RED, "keyboard: %s", keys.ok() ? "found" : "NOT found");
}
static void drawKeys() {
  if (lastCode < 0) line(116, TFT_WHITE, "type, then roll left / right");
  else line(116, TFT_WHITE, "last key: %d '%c'   keys: %lu", lastCode, (lastCode >= 32 && lastCode < 127) ? lastCode : ' ', (unsigned long)keyCount);
  line(132, TFT_CYAN, "> %s", typed.c_str());
  // the cursor: a bar under the place where the next character goes
  String before = "> " + typed.substring(0, cursorAt);
  tft.fillRect(6 + tft.textWidth(before, &fonts::Font2), 146, 7, 2, TFT_YELLOW);
}
static void drawRadio() {
  char b[80]; loraText(b, sizeof b);
  line(150, loraState != RADIOLIB_ERR_NONE ? TFT_RED : loraPackets ? TFT_GREEN : TFT_WHITE, "%s", b);
}
static void drawGps() {
  char a[64], b[64]; gpsText(a, sizeof a, b, sizeof b);
  line(168, gpsHasFix() ? TFT_GREEN : TFT_ORANGE, "%s", a);
  line(184, TFT_WHITE, "%s", b);
}
static void drawBattery() {                    // the row above the bottom corner labels
  int mv = boardBatteryMillivolts();
  line(200, TFT_WHITE, "battery %d.%02d V", mv / 1000, (mv % 1000) / 10);
}
static void drawAll() { drawScreen(); drawStatus(); drawKeys(); drawRadio(); drawGps(); drawBattery(); }
static void ballForget() { for (int d = 0; d < BALL_DIRS; d++) ballStep[d].skip(ballEdges[d]); }

void setup() {
  Serial.begin(115200); delay(500);
  boardPowerOn();
  tft.init(); tft.setRotation(TDECK_ROTATION); tft.setBrightness(160);
  drawScreen(); line(52, TFT_WHITE, "starting...");
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  keys.begin();
  ballBegin();
  gpsBegin();
  loraBegin();
  cardOk = boardSdMount();
  mapOk = cardOk && SD.exists(VM_DIR);
  drawAll();
}

void loop() {
  // Once every 5 s on USB serial, so a monitor opened late still sees the results
  static uint32_t reportAt = 0;
  if (millis() - reportAt > 5000) {
    reportAt = millis();
    Serial.printf("gps pin %d baud %lu %s, bytes %lu, good %lu bad %lu, fix %d, used %d\n", gpsHunt.now().rxPin, (unsigned long)gpsHunt.now().baud,
                  gpsHunt.found ? "found" : "listening", (unsigned long)gpsBytes, (unsigned long)gpsGood(), (unsigned long)gps.bad, gpsHasFix(), gsvUsedCount(gsv, millis()));
    Serial.printf("psram %u KB, sd %s %llu MB, vector folder %s, keyboard %s, keys %lu, ball u%lu d%lu l%lu r%lu press %lu, battery %d mV\n",
                  (unsigned)(ESP.getPsramSize() / 1024), cardOk ? "ok" : "NONE", cardOk ? SD.cardSize() / (1024 * 1024) : 0ULL,
                  mapOk ? "ok" : "NONE", keys.ok() ? "ok" : "NONE", (unsigned long)keyCount,
                  (unsigned long)ballEdges[0], (unsigned long)ballEdges[1], (unsigned long)ballEdges[2], (unsigned long)ballEdges[3],
                  (unsigned long)presses, boardBatteryMillivolts());
    if (!showingMap) drawBattery();
  }

  gpsPoll();
  loraPoll();
  static uint32_t newsShown = 0, listAt = 0;
  bool news = loraNews != newsShown; newsShown = loraNews;
  if (news && !showingMap) drawRadio();
  if (showingList && (news || millis() - listAt > 5000)) { listAt = millis(); listDraw(tft); }     // also so that the ages move on
  static uint32_t gpsShownAt = 0;
  if (!showingMap && millis() - gpsShownAt > 1000) { gpsShownAt = millis(); drawGps(); }

  bool redraw = false;                           // the map has to be drawn again
  uint8_t k = keys.poll();
  if (k) {
    lastCode = k; keyCount++;
    Serial.printf("key %u\n", k);
    if (showingList) {
      if (k == 'l') { showingList = false; redraw = true; }
    } else if (showingMap) {
      if (k == 'l') { showingList = true; mapTurning = false; listDraw(tft); }
      else if (k == 'i' && mapZoom < MAP_ZOOM_MAX) { mapZoom++; redraw = true; }
      else if (k == 'o' && mapZoom > MAP_ZOOM_MIN) { mapZoom--; redraw = true; }
      else if (k == 'r') { mapTurnBy(MAP_TURN_KEY); redraw = true; }
      else if (k == 't') { mapTurnBy(-MAP_TURN_KEY); redraw = true; }
      else if (k == 'a') { mapTurnStart(!mapTurning); redraw = true; }
      else if (k == 'c') {                          // north up, and back to me; without any fix yet, to the start place
        mapTurnStart(false); turnN = 0; mapHeading = 0; mapFollow = true;
        mapLat = gpsEverFix ? gpsLastLat : MAP_HOME_LAT; mapLon = gpsEverFix ? gpsLastLon : MAP_HOME_LON; redraw = true;
      }
    } else {
      if (k == 8) { if (cursorAt) { typed.remove(cursorAt - 1, 1); cursorAt--; } }
      else if (k == 13) { typed = ""; cursorAt = 0; }
      else if (k >= 32 && k < 127 && typed.length() < 34) { typed = typed.substring(0, cursorAt) + (char)k + typed.substring(cursorAt); cursorAt++; }
      drawKeys();
    }
  }

  // The ball button, debounced: a press switches between this screen and the map
  static bool was = false; static uint32_t changedAt = 0;
  bool down = ballPressed();
  if (down != was && millis() - changedAt > 30) {
    was = down; changedAt = millis();
    if (down) {
      presses++;
      if (showingMap) { showingMap = showingList = false; mapTurning = false; ballForget(); drawAll(); }
      else if (mapOk) { showingMap = true; ballForget(); mapNote("reading the map files..."); redraw = true; }
    }
  }

  // Trackball steps (ballsteps.h). Counts that arrive while the map is being drawn are used on the next pass.
  int up = ballStep[BALL_UP].take(ballEdges[BALL_UP]), dn = ballStep[BALL_DOWN].take(ballEdges[BALL_DOWN]);
  int left = ballStep[BALL_LEFT].take(ballEdges[BALL_LEFT]), right = ballStep[BALL_RIGHT].take(ballEdges[BALL_RIGHT]);
  if (showingList) {
    ballForget();                               // the list does not scroll
    if (redraw) redraw = false;
  } else if (showingMap) {
    if (news) redraw = true;                    // a station may have appeared or moved
    if (right != left || dn != up) { mapFollow = false; mapPan((right - left) * MAP_PAN_PX, (dn - up) * MAP_PAN_PX); redraw = true; }
    if (mapFollowStep()) redraw = true;
    if (mapTurning) { mapTurnBy(MAP_TURN_AUTO); redraw = true; }
    if (redraw) mapDraw();
    static uint32_t gpsLineAt = 0;
    if (!redraw && millis() - gpsLineAt > 1000) { gpsLineAt = millis(); mapGpsLine(tft); }
  } else if (right != left) {
    int to = constrain((int)cursorAt + right - left, 0, (int)typed.length());
    if (to != (int)cursorAt) { cursorAt = to; drawKeys(); }
  }

  delay(10);
}
