// The list of stations heard (map screen, key L). It uses the 6 x 8 font: 53 characters a line.
#pragma once
#include "../app/symbols.h"

static void listDraw(lgfx::LovyanGFX &D) {
  D.fillScreen(TFT_BLACK); D.setTextSize(1);
  D.setTextColor(TFT_CYAN, TFT_BLACK); D.setCursor(2, 2);
  D.printf("433.775 SF12, receive only.  %lu packets, %lu bad", (unsigned long)loraPackets, (unsigned long)loraBadCrc);
  D.setTextColor(TFT_DARKGREY, TFT_BLACK); D.setCursor(2, 14); D.print("call        RSSI   SNR   age  distance  via");
  int order[HEARD_MAX]; uint32_t now = millis(); int n = heard.newestFirst(order, now);
  D.setTextColor(TFT_WHITE, TFT_BLACK);
  for (int r = 0; r < n && r < 16; r++) {
    const Heard &h = heard.s[order[r]];
    char age[8], dist[16] = "-";
    geoFmtAge(age, sizeof age, (now - h.at) / 1000);
    if (h.havePos && gpsEverFix) {
      char d[10]; geoFmtDist(d, sizeof d, geoDistKm(gpsLastLat, gpsLastLon, h.lat, h.lon));
      snprintf(dist, sizeof dist, "%s %s", d, geoCompass(geoBearing(gpsLastLat, gpsLastLon, h.lat, h.lon)));
    } else if (!h.havePos) snprintf(dist, sizeof dist, "no pos");
    D.setCursor(2, 26 + r * 11);
    D.printf("%-10.10s %5.0f %+5.1f %5s  %-9.9s %-9.9s", h.call, h.rssi, h.snr, age, dist, h.via);
  }
  if (!n) { D.setCursor(2, 30); D.print(loraState == RADIOLIB_ERR_NONE ? "no stations heard yet" : "the radio did not start"); }
  D.setTextColor(TFT_YELLOW, TFT_BLACK);                    // the last packet, on up to three lines
  for (int k = 0; k < 3 && (int)strlen(loraLast) > k * 52; k++) { D.setCursor(2, 204 + k * 9); D.printf("%.52s", loraLast + k * 52); }
  D.setTextColor(TFT_WHITE, TFT_BLACK); D.setCursor(2, 231); D.print("l = back to the map    press ball: test screen");
}
// The stations with a position, on the map
static void mapStations(lgfx::LovyanGFX &D) {
  for (const Heard &h : heard.s) {
    if (!h.used || !h.havePos) continue;
    int x, y; mapScreenXY(h.lat, h.lon, x, y);
    if (x < -ICON || y < -ICON || x > D.width() + ICON || y > D.height() + ICON) continue;
    bool icon = drawSymbol(D, x, y, h.table, h.sym);       // an orange dot where there is no icon, or at the screen's edge
    if (!icon) { D.fillCircle(x, y, 5, TFT_BLACK); D.fillCircle(x, y, 3, D.color565(255, 140, 0)); }
    int tx = x + (icon ? ICON / 2 + 3 : 9);
    D.setTextSize(1); D.fillRect(tx - 2, y - 5, 6 * (int)strlen(h.call) + 3, 11, TFT_BLACK);
    D.setTextColor(TFT_WHITE); D.setCursor(tx, y - 3); D.print(h.call);
  }
  D.setTextColor(TFT_WHITE, TFT_BLACK);
}
