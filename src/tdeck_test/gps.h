// The T-Deck's GPS, LISTEN ONLY: the serial port is opened with no transmit pin, so nothing is sent to the receiver.
// Sentences are read with the pager's code (src/nmea.h, src/gsv.h).
#pragma once
#include "../nmea.h"
#include "../gsv.h"
#include "gpshunt.h"

static NmeaParser gps;
static GsvTable gsv;
static GpsHunt gpsHunt;
static uint32_t gpsBytes = 0, gpsFirstFixMs = 0;      // gpsFirstFixMs: time from start-up to the first fix, 0 = none yet
static bool gpsEverFix = false;
static double gpsLastLat = 0, gpsLastLon = 0;

static uint32_t gpsGood() { return (uint32_t)(gps.lines - gps.bad); }
static void gpsOpen() {
  static const int PINS[2] = {PIN_GPS_RX, PIN_GPS_TX};
  Serial1.end();
  for (int p : PINS) pinMode(p, INPUT);                            // neither GPS line is driven
  Serial1.setRxBufferSize(8192);                                   // at 38400 baud about 2 s: drawing the map keeps the loop busy
  Serial1.begin(gpsHunt.now().baud, SERIAL_8N1, gpsHunt.now().rxPin, -1);
}
static void gpsBegin() { gpsOpen(); gpsHunt.start(millis(), gpsGood()); }
static void gpsPoll() {
  static char line[128]; static size_t n = 0;
  while (Serial1.available()) {
    char c = (char)Serial1.read(); gpsBytes++;
    if (c == '\n') { line[n] = 0; n = 0; if (NmeaParser::checksumOk(line)) { gsvFeedLine(gsv, line, millis()); gsaFeedLine(gsv, line, millis()); } }
    else if (c != '\r' && n < sizeof line - 1) line[n++] = c;
    if (gps.feed(c) && gps.fix.valid) {
      if (!gpsEverFix) { gpsEverFix = true; gpsFirstFixMs = millis(); }
      gpsLastLat = gps.fix.lat; gpsLastLon = gps.fix.lon;
    }
  }
  if (gpsHunt.step(millis(), gpsGood())) gpsOpen();
}
// A fix is only "now" while sentences keep coming
static bool gpsHasFix() {
  static uint32_t seen = 0, at = 0;
  if (gpsGood() != seen) { seen = gpsGood(); at = millis(); }
  return gps.fix.valid && millis() - at < 3000;
}
// Two short texts: what the receiver is doing, and what it hears
static void gpsText(char *a, size_t an, char *b, size_t bn) {
  if (!gpsHunt.found) snprintf(a, an, "GPS: listening, pin %d at %lu%s", gpsHunt.now().rxPin, (unsigned long)gpsHunt.now().baud, gpsHunt.rounds ? " (nothing yet)" : "");
  else if (gpsHasFix()) snprintf(a, an, "GPS: FIX (first after %lu s)  pin %d, %lu", (unsigned long)(gpsFirstFixMs / 1000), gpsHunt.now().rxPin, (unsigned long)gpsHunt.now().baud);
  else snprintf(a, an, "GPS: %s %lu s  pin %d, %lu", gpsEverFix ? "fix lost, up" : "no fix yet, up", (unsigned long)(millis() / 1000), gpsHunt.now().rxPin, (unsigned long)gpsHunt.now().baud);
  GsvSummary s = gsvSummary(gsv, millis());
  snprintf(b, bn, "satellites: used %d, heard %d, in view %d", gsvUsedCount(gsv, millis()), s.heard, s.inView);
}
