// T-Deck bring-up test: screen, SD card, keyboard, trackball and battery voltage. Build: pio run -e tdeck_test
// The radio, GPS, Wi-Fi and Bluetooth are not started, so nothing is transmitted. The SD card is only read.
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>               // named here so that PlatformIO finds the libraries the board headers use
#include <SD.h>
#include "pins.h"
#include "board.h"
#include "display.h"
#include "inputs.h"

static TDeckDisplay tft;
static TDeckKeys keys;
static bool cardOk = false, showingTile = false;
static String tilePath;
static String typed;
static int lastCode = -1;
static uint32_t keyCount = 0, presses = 0;

// One text line, 8 x 16 pixel characters at size 1 of the built-in font 2
static void line(int y, uint16_t colour, const char *fmt, ...) {
  char b[96]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
  tft.fillRect(2, y, tft.width() - 4, 16, TFT_BLACK);
  tft.setTextColor(colour, TFT_BLACK); tft.setTextDatum(lgfx::top_left); tft.drawString(b, 6, y, &fonts::Font2);
}

// ---- The first map tile on the card: /LoRa_Tracker/Maps/<region>/<zoom>/<x>/<y>.jpg|png
static String firstEntry(const String &dir, bool wantDir) {
  File d = SD.open(dir); if (!d) return "";
  while (true) {
    File e = d.openNextFile(); if (!e) break;
    String n = e.name(); bool isDir = e.isDirectory(); e.close();
    if (isDir == wantDir && !n.startsWith(".")) { d.close(); return n; }
  }
  d.close(); return "";
}
static String region, zoomDir;
static void findTile() {
  String base = "/LoRa_Tracker/Maps";
  region = firstEntry(base, true); if (region == "") return;
  String r = base + "/" + region;
  zoomDir = firstEntry(r, true); if (zoomDir == "") return;
  String x = firstEntry(r + "/" + zoomDir, true); if (x == "") return;
  String y = firstEntry(r + "/" + zoomDir + "/" + x, false);
  if (y != "") tilePath = r + "/" + zoomDir + "/" + x + "/" + y;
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
  tft.setTextDatum(lgfx::top_center);   tft.drawString("T-Deck test  (radio off)", tft.width() / 2, 3, &fonts::Font2);
  const struct { uint16_t c; const char *n; } BARS[3] = {{TFT_RED, "RED"}, {TFT_GREEN, "GREEN"}, {TFT_BLUE, "BLUE"}};
  for (int i = 0; i < 3; i++) {
    tft.fillRect(8 + i * 102, 24, 100, 22, BARS[i].c);
    tft.setTextColor(TFT_WHITE, BARS[i].c); tft.setTextDatum(lgfx::middle_center); tft.drawString(BARS[i].n, 58 + i * 102, 35, &fonts::Font2);
  }
}
static void drawStatus() {
  line(52, TFT_WHITE, "screen %d x %d    memory (PSRAM) %u KB", tft.width(), tft.height(), (unsigned)(ESP.getPsramSize() / 1024));
  if (!cardOk) line(70, TFT_RED, "SD card: not found");
  else line(70, TFT_GREEN, "SD card: %llu MB", SD.cardSize() / (1024 * 1024));
  if (tilePath != "") line(88, TFT_GREEN, "map: %s, zoom %s  (press ball)", region.c_str(), zoomDir.c_str());
  else line(88, TFT_YELLOW, "map: no tile found");
  line(106, keys.ok() ? TFT_GREEN : TFT_RED, "keyboard: %s", keys.ok() ? "found" : "NOT found");
}
static void drawKeys() {
  if (lastCode < 0) line(124, TFT_WHITE, "type something");
  else line(124, TFT_WHITE, "last key: %d '%c'   keys: %lu", lastCode, (lastCode >= 32 && lastCode < 127) ? lastCode : ' ', (unsigned long)keyCount);
  line(142, TFT_CYAN, "> %s", typed.c_str());
}
static void drawBall() {
  line(164, TFT_WHITE, "ball up %lu  down %lu", (unsigned long)ballEdges[BALL_UP], (unsigned long)ballEdges[BALL_DOWN]);
  line(182, TFT_WHITE, "ball left %lu  right %lu", (unsigned long)ballEdges[BALL_LEFT], (unsigned long)ballEdges[BALL_RIGHT]);
  line(200, ballPressed() ? TFT_YELLOW : TFT_WHITE, "ball button: %s  presses: %lu", ballPressed() ? "DOWN" : "up", (unsigned long)presses);
}
static void drawBattery() {
  int mv = boardBatteryMillivolts();
  line(218, TFT_WHITE, "      battery %d.%02d V (with USB: charging)", mv / 1000, (mv % 1000) / 10);
}
static void drawAll() { drawScreen(); drawStatus(); drawKeys(); drawBall(); drawBattery(); }

static bool drawTile() {
  File f = SD.open(tilePath); if (!f) return false;
  size_t len = f.size();
  uint8_t *buf = (len && len < 400 * 1024) ? (uint8_t *)ps_malloc(len) : nullptr;
  bool ok = buf && f.read(buf, len) == len;
  f.close();
  if (ok) {
    tft.fillScreen(TFT_BLACK);
    ok = tilePath.endsWith(".png") ? tft.drawPng(buf, len, 32, 0) : tft.drawJpg(buf, len, 32, 0);   // 256 px wide, centred; the bottom 16 px are cut off
  }
  free(buf);
  return ok;
}

void setup() {
  Serial.begin(115200); delay(500);
  boardPowerOn();
  tft.init(); tft.setRotation(TDECK_ROTATION); tft.setBrightness(160);
  drawScreen(); line(52, TFT_WHITE, "starting...");
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  keys.begin();
  ballBegin();
  cardOk = boardSdMount();
  if (cardOk) findTile();
  drawAll();
}

void loop() {
  // Once every 5 s on USB serial, so a monitor opened late still sees the results
  static uint32_t reportAt = 0;
  if (millis() - reportAt > 5000) {
    reportAt = millis();
    Serial.printf("psram %u KB, sd %s %llu MB, tile %s, keyboard %s, keys %lu, ball u%lu d%lu l%lu r%lu press %lu, battery %d mV\n",
                  (unsigned)(ESP.getPsramSize() / 1024), cardOk ? "ok" : "NONE", cardOk ? SD.cardSize() / (1024 * 1024) : 0ULL,
                  tilePath == "" ? "none" : tilePath.c_str(), keys.ok() ? "ok" : "NONE", (unsigned long)keyCount,
                  (unsigned long)ballEdges[0], (unsigned long)ballEdges[1], (unsigned long)ballEdges[2], (unsigned long)ballEdges[3],
                  (unsigned long)presses, boardBatteryMillivolts());
    if (!showingTile) drawBattery();
  }

  uint8_t k = keys.poll();
  if (k) {
    lastCode = k; keyCount++;
    if (k == 8) { if (typed.length()) typed.remove(typed.length() - 1); }
    else if (k == 13) typed = "";
    else if (k >= 32 && k < 127) { if (typed.length() >= 34) typed.remove(0, 1); typed += (char)k; }
    Serial.printf("key %u\n", k);
    if (!showingTile) drawKeys();
  }

  // The ball button, debounced: a press switches between this screen and the map tile
  static bool was = false; static uint32_t changedAt = 0;
  bool down = ballPressed();
  if (down != was && millis() - changedAt > 30) {
    was = down; changedAt = millis();
    if (down) {
      presses++;
      if (showingTile) { showingTile = false; drawAll(); }
      else if (tilePath != "" && drawTile()) showingTile = true;
      else line(88, TFT_RED, "map: the tile could not be drawn");
    }
    if (!showingTile) drawBall();
  }

  static uint32_t seen = 0, ballAt = 0;
  uint32_t total = ballEdges[0] + ballEdges[1] + ballEdges[2] + ballEdges[3];
  if (!showingTile && total != seen && millis() - ballAt > 100) { seen = total; ballAt = millis(); drawBall(); }
  delay(10);
}
