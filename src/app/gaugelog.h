// MEASUREMENT BUILD ONLY (env:gaugelog, -DGAUGE_LOG): what does the pager draw while it sleeps with the screen off, as the battery's own gauge (BQ27220) sees it?
// The normal application runs unchanged. Without USB power, every 30 s a row is kept in RAM: the gauge's instantaneous current (0x0C), its averaged current
// (0x14), the remaining capacity (0x10, mAh), the voltage, the screen state, and the light-sleep totals (how many naps, how many ms asleep).
// Unplug USB, let the screen go dark, wait 20 minutes or more, plug in and send  PQ  over USB: it prints the table and a summary for the screen-off rows.
// How to read it: the instantaneous current is read while the processor is AWAKE (it has just woken to read it), so it is higher than the average
// over time; the averaged current covers the gauge's own averaging window; the change in remaining capacity over the whole stretch is a coulomb count
// (1 mAh steps: about 3 mAh per 20 minutes at 10 mA, so only good to roughly +-15 %). The gauge wanders about +-3 mA: compare builds with each other, not
// with a lab figure. The rows live in RAM: a restart loses them. Nothing is transmitted differently from the normal application.
#pragma once
#include <stdint.h>

static const int GL_MOST = 160;                             // 160 rows of 30 s = 80 minutes
static const uint32_t GL_EVERY_MS = 30000, GL_SETTLE_S = 120;   // rows within 2 minutes of the screen going dark are left out of the summary
struct GlRow { uint32_t sec, naps, napMs; int16_t inst, avg, rem; uint16_t mv; uint8_t pct, screen, gps; };
static uint8_t glGpsState();                                // defined in app.cpp: 0 = GPS awake without a fix, 1 = awake with a fix, 2 = asleep (sleeping, last fix valid or not: +4 if the last fix was valid)
static GlRow glRows[GL_MOST];
#ifdef GPS_LEAK
static void lkSample(uint32_t now, int inst, int avg, int rem);   // env:gpsleak: running totals per block, kept beyond the 160-row limit
#endif
static int glN = 0; static uint32_t glNext = 0, glOnUsb = 0, glNaps = 0, glNapMs = 0, glNoAnswer = 0;

static void glTick() {                                       // called every time round loop()
  uint32_t now = millis(); if ((int32_t)(now - glNext) < 0) return;
  glNext = now + GL_EVERY_MS;
  if (usbPresent()) { glOnUsb++; return; }                    // on USB the gauge reads the charger, not the sleep
  int inst = 0, avg = 0, rem = 0, mv = 0, pct = 0;
  if (!boardBatteryMilliamps(inst) || !gaugeRead16(0x14, avg) || !gaugeRead16(0x10, rem) || !boardBatteryPercent(pct)) { glNoAnswer++; return; }
  mv = boardBatteryMillivolts();
#ifdef GPS_LEAK
  lkSample(now, inst, avg, rem);
#endif
  if (glN >= GL_MOST) return;
  GlRow &r = glRows[glN++];
  r.sec = now / 1000; r.naps = glNaps; r.napMs = glNapMs; r.inst = (int16_t)inst; r.avg = (int16_t)(int16_t)avg; r.rem = (int16_t)rem; r.mv = (uint16_t)mv; r.pct = (uint8_t)pct; r.screen = (uint8_t)screenState; r.gps = glGpsState();
}

static void glPrint() {                                       // serial command PQ
  Serial.printf("gauge log: %d rows, one every %lu s; %lu readings skipped on USB, %lu with no answer; run %lu s, naps %lu, %lu ms asleep\n", glN, (unsigned long)(GL_EVERY_MS / 1000), (unsigned long)glOnUsb, (unsigned long)glNoAnswer, (unsigned long)(millis() / 1000), (unsigned long)glNaps, (unsigned long)glNapMs);
  Serial.println("  sec  screen  inst mA  avg mA  remaining mAh  mV   %   naps  asleep ms  gps");
  for (int i = 0; i < glN; i++) { const GlRow &r = glRows[i]; Serial.printf("%5lu  %d  %7d  %6d  %13d  %4u  %3u  %5lu  %lu  %s\n", (unsigned long)r.sec, r.screen, r.inst, r.avg, r.rem, r.mv, r.pct, (unsigned long)r.naps, (unsigned long)r.napMs, r.gps == 0 ? "on,nofix" : r.gps == 1 ? "on,fix" : r.gps == 2 ? "asleep" : "asleep,fixed"); }
  int first = -1, last = -1, n = 0; long si = 0, sa = 0;
  for (int i = 0; i < glN; i++) if (glRows[i].screen == 2) { if (first < 0) first = i; last = i; }   // the first row with the screen dark
  if (first < 0) { Serial.println("summary: the screen was never dark in these rows"); return; }
  int from = -1;
  for (int i = first; i <= last; i++) if (glRows[i].screen == 2 && glRows[i].sec >= glRows[first].sec + GL_SETTLE_S) { if (from < 0) from = i; si += glRows[i].inst; sa += glRows[i].avg; n++; }
  if (from < 0 || n < 3) { Serial.println("summary: too few rows with the screen dark for 2 minutes or more"); return; }
  const GlRow &a = glRows[from], &b = glRows[last];
  float secs = (float)(b.sec - a.sec);
  Serial.printf("summary (screen dark, USB unplugged, %d rows over %.0f s): instantaneous mean %.1f mA, averaged-register mean %.1f mA\n", n, secs, si / (float)n, sa / (float)n);
  Serial.printf("  remaining capacity %d -> %d mAh: coulomb count %.1f mA (1 mAh steps: rough)\n", a.rem, b.rem, secs > 0 ? (a.rem - b.rem) * 3600.0f / secs : 0.0f);
  Serial.printf("  light sleep: %lu naps, %.1f %% of the time asleep (%.2f s per nap)\n", (unsigned long)(b.naps - a.naps), secs > 0 ? (b.napMs - a.napMs) / (secs * 10.0f) : 0.0f, (b.naps - a.naps) ? (b.napMs - a.napMs) / 1000.0f / (b.naps - a.naps) : 0.0f);
}
