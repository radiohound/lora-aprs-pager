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

static const int MAP_ZOOM_MIN = 6, MAP_ZOOM_MAX = 17;
static const int MAP_PAN_PX = 16;                    // how far one trackball step moves the map
static const double MAP_HOME_LAT = 37.45, MAP_HOME_LON = -122.15;      // where the pager's map starts: the San Francisco Bay Area
static double mapLat = MAP_HOME_LAT, mapLon = MAP_HOME_LON;
static int mapZoom = 14;
static lgfx::LGFX_Sprite fb(&tft);                   // the map is drawn here, then shown in one go

static void mapPan(int dx, int dy) {                 // in screen pixels, east and south positive
  double x, y; vt::worldPx(mapLat, mapLon, mapZoom, x, y);
  double n = 256.0 * (double)(1UL << mapZoom);
  x += dx; y += dy;
  mapLon = x / n * 360.0 - 180.0;
  mapLat = atan(sinh(M_PI * (1.0 - 2.0 * y / n))) * 180.0 / M_PI;
}

static void mapNote(const char *text) {              // a line in a box at the top left
  tft.fillRect(0, 0, 6 * (int)strlen(text) + 6, 12, TFT_BLACK);
  tft.setTextSize(1); tft.setTextColor(TFT_WHITE, TFT_BLACK); tft.setCursor(3, 2); tft.print(text);
}

static void mapDraw() {
  static bool tried = false, fbOk = false;
  if (!tried) { tried = true; fb.setPsram(true); fb.setColorDepth(16); fbOk = fb.createSprite(tft.width(), tft.height()) != nullptr; }
  lgfx::LovyanGFX &D = fbOk ? (lgfx::LovyanGFX &)fb : (lgfx::LovyanGFX &)tft;
  const int W = D.width(), H = D.height();
  std::vector<vt::Box> keep = {{W / 2 - 8, H / 2 - 8, W / 2 + 8, H / 2 + 8}, {0, 0, 150, 12}, {0, H - 12, W, H}};
  vmDraw(D, 0, W, H, mapLat, mapLon, mapZoom, 0.0, keep, 0, false);
  D.drawFastHLine(W / 2 - 7, H / 2, 15, TFT_RED); D.drawFastVLine(W / 2, H / 2 - 7, 15, TFT_RED);
  char b[64];
  snprintf(b, sizeof b, "zoom %d   drawn in %lu ms", mapZoom, (unsigned long)vmDrawMs);
  D.fillRect(0, 0, 6 * (int)strlen(b) + 6, 12, TFT_BLACK);
  D.setTextSize(1); D.setTextColor(TFT_WHITE, TFT_BLACK); D.setCursor(3, 2); D.print(b);
  D.fillRect(0, H - 11, W, 11, TFT_BLACK); D.setCursor(3, H - 9); D.print("i/o zoom  c home  press ball: back  (c) OSM");
  if (fbOk) fb.pushSprite(0, 0);
  Serial.printf("map %.5f %.5f %s, read failures %u, free PSRAM %u KB, loop stack left %u\n", mapLat, mapLon, b, (unsigned)vmFails,
                (unsigned)(ESP.getFreePsram() / 1024), (unsigned)uxTaskGetStackHighWaterMark(NULL));
}
