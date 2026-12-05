// The pager's vector map code (src/app/vecmap.h, used unchanged) on the T-Deck's screen. It reads /LoRa_Tracker/Vector on the SD card.
#pragma once
#include <esp_task_wdt.h>
#include <algorithm>
#include <vector>

// What vecmap.h expects from the application around it:
static bool sdUnpowered = false;                     // this test never switches the card off
static const int ROT_SZ = 404;                       // at least the diagonal of the 320 x 240 screen: terrain tiles are put together in it
static lgfx::LGFX_Sprite rotMap(&tft);
static bool rotMapReady() {                          // made the first time it is needed
  static bool tried = false, ok = false;
  if (!tried) { tried = true; rotMap.setPsram(true); rotMap.setColorDepth(16); ok = rotMap.createSprite(ROT_SZ, ROT_SZ) != nullptr; }
  return ok;
}
#include "../app/vecmap.h"
#include "panturn.h"

static const int MAP_ZOOM_MIN = 6, MAP_ZOOM_MAX = 17;
static const int MAP_PAN_PX = 16;                    // how far one trackball step moves the map
static const double MAP_HOME_LAT = 37.45, MAP_HOME_LON = -122.15;      // where the pager's map starts: the San Francisco Bay Area
static double mapLat = MAP_HOME_LAT, mapLon = MAP_HOME_LON;
static int mapZoom = 14;
static int mapHeading = 0;                           // the compass direction at the top of the screen
static const int MAP_TURN_KEY = 15, MAP_TURN_AUTO = 5;     // degrees per key press, and per redraw while turning by itself
static bool mapTurning = false;
// While turning by itself: redraws so far, their drawing time and their whole time (with sending the picture to the screen)
static uint32_t turnN = 0, turnDrawSum = 0, turnFrameSum = 0, turnWorst = 0;
static uint32_t mapFrameMs = 0;
static void mapTurnBy(int deg) { mapHeading = (mapHeading + deg + 360) % 360; }
static void mapTurnStart(bool on) { mapTurning = on; if (on) turnN = turnDrawSum = turnFrameSum = turnWorst = 0; }
static lgfx::LGFX_Sprite fb(&tft);                   // the map is drawn here, then shown in one go

static bool mapFollow = true;                        // keep my position in the middle while there is a fix; panning ends it
static const int MAP_FOLLOW_PX = 8;                  // redraw when I am this far from the middle
// Where a place is on the screen, in pixels
static void mapScreenXY(double lat, double lon, int &sx, int &sy) {
  double x, y, cx, cy, r, d; vt::worldPx(lat, lon, mapZoom, x, y); vt::worldPx(mapLat, mapLon, mapZoom, cx, cy);
  screenTurned(x - cx, y - cy, mapHeading, r, d);
  sx = tft.width() / 2 + (int)lround(r); sy = tft.height() / 2 + (int)lround(d);
}
// true: the map has to be drawn again to keep up with me
static bool mapFollowStep() {
  if (!mapFollow || !gpsHasFix()) return false;
  static uint32_t at = 0;
  int sx, sy; mapScreenXY(gpsLastLat, gpsLastLon, sx, sy);
  if (abs(sx - tft.width() / 2) < MAP_FOLLOW_PX && abs(sy - tft.height() / 2) < MAP_FOLLOW_PX) return false;
  if (millis() - at < 1000) return false;
  at = millis(); mapLat = gpsLastLat; mapLon = gpsLastLon;
  return true;
}
// The GPS line on the map (also written straight to the screen once a second, without drawing the map again)
static void mapGpsLine(lgfx::LovyanGFX &D) {
  char a[64], b[64]; gpsText(a, sizeof a, b, sizeof b);
  char t[96]; snprintf(t, sizeof t, "%s, %d used  %s", gpsHasFix() ? "GPS fix" : gpsEverFix ? "GPS fix lost" : "GPS no fix", gsvUsedCount(gsv, millis()), mapFollow ? "following" : "not following");
  D.fillRect(0, 12, D.width(), 11, TFT_BLACK); D.setTextSize(1); D.setTextColor(gpsHasFix() ? TFT_GREEN : TFT_ORANGE, TFT_BLACK); D.setCursor(3, 14); D.print(t);
  D.setTextColor(TFT_WHITE, TFT_BLACK);
}
static void mapPan(int right, int down) {            // in screen pixels, as seen on the screen
  double east, south; panTurned(right, down, mapHeading, east, south);
  double x, y; vt::worldPx(mapLat, mapLon, mapZoom, x, y);
  double n = 256.0 * (double)(1UL << mapZoom);
  x += east; y += south;
  mapLon = x / n * 360.0 - 180.0;
  mapLat = atan(sinh(M_PI * (1.0 - 2.0 * y / n))) * 180.0 / M_PI;
}

static void mapNote(const char *text) {              // a line in a box at the top left
  tft.fillRect(0, 0, 6 * (int)strlen(text) + 6, 12, TFT_BLACK);
  tft.setTextSize(1); tft.setTextColor(TFT_WHITE, TFT_BLACK); tft.setCursor(3, 2); tft.print(text);
}

static void mapStations(lgfx::LovyanGFX &D);        // list.h
static void mapDraw() {
  uint32_t frameAt = millis();
  static bool tried = false, fbOk = false;
  if (!tried) { tried = true; fb.setPsram(true); fb.setColorDepth(16); fbOk = fb.createSprite(tft.width(), tft.height()) != nullptr; }
  lgfx::LovyanGFX &D = fbOk ? (lgfx::LovyanGFX &)fb : (lgfx::LovyanGFX &)tft;
  const int W = D.width(), H = D.height();
  std::vector<vt::Box> keep = {{W / 2 - 8, H / 2 - 8, W / 2 + 8, H / 2 + 8}, {0, 0, W, 36}, {0, H - 12, W, H}};
  vmDraw(D, 0, W, H, mapLat, mapLon, mapZoom, (double)mapHeading, keep, 0, false);
  if (!(mapFollow && gpsHasFix())) { D.drawFastHLine(W / 2 - 7, H / 2, 15, TFT_RED); D.drawFastVLine(W / 2, H / 2 - 7, 15, TFT_RED); }
  mapStations(D);
  if (gpsEverFix) {                                          // my position: blue with a fix, grey for the last one known
    int sx, sy; mapScreenXY(gpsLastLat, gpsLastLon, sx, sy);
    if (sx > -8 && sy > -8 && sx < W + 8 && sy < H + 8) { D.fillCircle(sx, sy, 7, TFT_WHITE); D.fillCircle(sx, sy, 5, gpsHasFix() ? D.color565(20, 90, 220) : D.color565(130, 130, 130)); }
  }
  char b[64];
  snprintf(b, sizeof b, "zoom %d  top %d deg  drawn %lu ms", mapZoom, mapHeading, (unsigned long)vmDrawMs);
  D.fillRect(0, 0, 6 * (int)strlen(b) + 6, 12, TFT_BLACK);
  D.setTextSize(1); D.setTextColor(TFT_WHITE, TFT_BLACK); D.setCursor(3, 2); D.print(b);
  mapGpsLine(D);
  char t[64] = "";
  if (turnN) snprintf(t, sizeof t, "%s %lu: draw %lu, all %lu, worst %lu ms", mapTurning ? "turning" : "turned", (unsigned long)turnN,
                      (unsigned long)(turnDrawSum / turnN), (unsigned long)(turnFrameSum / turnN), (unsigned long)turnWorst);
  if (turnN) { D.fillRect(0, 23, 6 * (int)strlen(t) + 6, 11, TFT_BLACK); D.setTextColor(TFT_YELLOW, TFT_BLACK); D.setCursor(3, 25); D.print(t); D.setTextColor(TFT_WHITE, TFT_BLACK); }
  D.fillRect(0, H - 11, W, 11, TFT_BLACK); D.setCursor(3, H - 9); D.print("i/o zoom r/t turn a auto c me l list (c) OSM");
  if (fbOk) fb.pushSprite(0, 0);
  mapFrameMs = millis() - frameAt;
  if (mapTurning) { turnN++; turnDrawSum += vmDrawMs; turnFrameSum += mapFrameMs; if (mapFrameMs > turnWorst) turnWorst = mapFrameMs; }
  Serial.printf("map %.5f %.5f %s, with screen %lu ms, read failures %u, free PSRAM %u KB, loop stack left %u\n", mapLat, mapLon, b, (unsigned long)mapFrameMs, (unsigned)vmFails,
                (unsigned)(ESP.getFreePsram() / 1024), (unsigned)uxTaskGetStackHighWaterMark(NULL));
}
