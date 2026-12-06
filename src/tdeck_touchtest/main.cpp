// T-Deck / T-Deck Plus touch-screen hit-counting test. Build: pio run -e tdeck_touchtest. It REPLACES the firmware on the T-Deck: back up the flash
// first (the settings, with the password, are kept only if the flash is not erased). Nothing is transmitted: no radio, no Wi-Fi, no Bluetooth.
//
// What it does, with the screen's own pixels as the ruler:
//   1. wakes the touch controller (our application puts it to sleep) and reads what it says about itself;
//   2. calibration: touch four crosses, near the screen's corners. It works out the controller's axes (swapped, mirrored, scale), and shows
//      how far off the four touches landed after that;
//   3. SIZE test: squares of 10, 14, 18, 24, 32 and 48 px, 8 of each, at the same places on every run. Touch the middle of each.
//      A hit is a first contact inside the square.
//   4. NEIGHBOURS test: two marks 12, 16, 20, 24, 32 or 40 px apart (like two stations on a map), 8 pairs of each; touch the highlighted one.
//      Right: the touch fell nearer to it. Wrong: nearer to the other. Neither: farther than the spacing from both.
//   5. the results, on the screen and on USB serial (115200); key p shows and prints them again, key r restarts.
// A press of the trackball (or key s) skips a target: "no response" (a touch that the screen never reported, which a program cannot see).
// Every touch is also logged on serial as  T,<test>,<size or spacing>,<number>,<target x>,<y>,<first x>,<y>,<mean x>,<y>,<last x>,<y>,<reports>,<ms>.
// The calibration removes any steady offset of the touch screen, so the errors shown are the scatter that is left, which is what matters
// for choosing a target size.
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include "pins.h"
#include "board.h"
#include "display.h"
#include "inputs.h"
#include "../touchmath.h"

static TDeckDisplay tft;
static TDeckKeys keys;
static uint8_t gtAt = 0;

// ---- the Goodix GT911
static bool gtRead(uint16_t reg, uint8_t *b, size_t n) {
  Wire.beginTransmission(gtAt); Wire.write((uint8_t)(reg >> 8)); Wire.write((uint8_t)reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((int)gtAt, (int)n) != (int)n) return false;
  for (size_t i = 0; i < n; i++) b[i] = Wire.read();
  return true;
}
static bool gtWrite(uint16_t reg, uint8_t v) { Wire.beginTransmission(gtAt); Wire.write((uint8_t)(reg >> 8)); Wire.write((uint8_t)reg); Wire.write(v); return Wire.endTransmission() == 0; }
static bool gtFind() { for (uint8_t a : {0x5D, 0x14}) { Wire.beginTransmission(a); if (Wire.endTransmission() == 0) { gtAt = a; return true; } } return false; }
static void gtWake() {                      // our application leaves it asleep, with the interrupt line held low: a few ms high wakes it
  pinMode(PIN_TOUCH_INT, OUTPUT); digitalWrite(PIN_TOUCH_INT, HIGH); delay(8); pinMode(PIN_TOUCH_INT, INPUT); delay(80);
}

struct Touch { TmPt first, mean, last; int reports; uint32_t ms; };     // raw controller units until mapped
static TmCal cal;

// One touch from finger down to finger up. Returns false when nothing came within the time (or it was skipped with the trackball or 's').
static bool waitTouch(Touch &t, uint32_t timeoutMs, bool &skipped) {
  uint32_t start = millis(), lastReport = 0, t0 = 0; bool in = false; float sx = 0, sy = 0; skipped = false;
  while (true) {
    uint32_t now = millis();
    if (!in && ballPressed()) { while (ballPressed()) delay(5); skipped = true; return false; }
    uint8_t k = keys.poll(); if (!in && k == 's') { skipped = true; return false; }
    if (!in && now - start > timeoutMs) return false;
    uint8_t st = 0; bool got = false;
    if (gtRead(0x814E, &st, 1) && (st & 0x80)) {
      got = true; int n = st & 0x0F; uint8_t b[8] = {0};
      if (n > 0 && n <= 5 && gtRead(0x814F, b, 8)) {
        float x = b[1] | (b[2] << 8), y = b[3] | (b[4] << 8);
        if (!in) { in = true; t0 = now; t.first = {x, y}; sx = sy = 0; t.reports = 0; }
        sx += x; sy += y; t.reports++; t.last = {x, y}; lastReport = now;
      } else if (in) { gtWrite(0x814E, 0); break; }          // a report of no touch: the finger is up
      gtWrite(0x814E, 0);
    }
    if (in && !got && now - lastReport > 90) break;          // reports stopped
    delay(3);
  }
  t.mean = {sx / t.reports, sy / t.reports}; t.ms = millis() - t0; return true;
}
static TmPt scr(TmPt raw) { return cal.map(raw.x, raw.y); }

// ---- drawing
static void say(int y, uint16_t col, const char *fmt, ...) {
  char b[100]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
  tft.fillRect(0, y, 320, 16, TFT_BLACK); tft.setTextColor(col, TFT_BLACK); tft.setTextDatum(lgfx::top_left); tft.drawString(b, 4, y, &fonts::Font2);
}
static void cross(int x, int y, int r, uint16_t c) { tft.drawFastHLine(x - r, y, 2 * r + 1, c); tft.drawFastVLine(x, y - r, 2 * r + 1, c); }

// ---- results
static const int SIZES[6] = {10, 14, 18, 24, 32, 48}, GAPS[6] = {12, 16, 20, 24, 32, 40}, PER = 8;
struct SizeRes { int tries = 0, hits = 0, none = 0; std::vector<float> err, slide; };
struct GapRes { int tries = 0, right = 0, wrong = 0, neither = 0, none = 0; };
static SizeRes sres[6]; static GapRes gres[6];
static float calErr[4];

static bool calibrate() {
  const TmPt at[4] = {{20, 36}, {300, 36}, {300, 220}, {20, 220}}; TmPt raw[4];
  for (int i = 0; i < 4; i++) {
    tft.fillScreen(TFT_BLACK); say(2, TFT_WHITE, "Calibration %d of 4: touch the cross", i + 1);
    cross((int)at[i].x, (int)at[i].y, 12, TFT_YELLOW); tft.drawCircle((int)at[i].x, (int)at[i].y, 5, TFT_YELLOW);
    Touch t; bool sk;
    if (!waitTouch(t, 60000, sk)) { say(120, TFT_RED, "no touch seen - starting again"); delay(1500); return false; }
    raw[i] = t.mean; Serial.printf("cal %d raw %.0f,%.0f first %.0f,%.0f reports %d\n", i, t.mean.x, t.mean.y, t.first.x, t.first.y, t.reports);
    delay(300);
  }
  cal = tmFit(raw, at); if (!cal.ok) { tft.fillScreen(TFT_BLACK); say(100, TFT_RED, "four touches in the same place - again"); delay(1500); return false; }
  for (int i = 0; i < 4; i++) { TmPt m = cal.map(raw[i].x, raw[i].y); calErr[i] = tmDist(m, at[i]); }
  Serial.printf("calibration: axes %s, x = %.2f + %.3f*raw, y = %.2f + %.3f*raw; corner errors %.1f %.1f %.1f %.1f px\n", cal.swap ? "swapped" : "straight", cal.ax, cal.bx, cal.ay, cal.by, calErr[0], calErr[1], calErr[2], calErr[3]);
  return true;
}

static void feedback(TmPt p, uint16_t c) { cross((int)p.x, (int)p.y, 4, c); delay(350); }

static void sizeTest() {
  TmRand rnd;
  for (int s = 0; s < 6; s++) for (int i = 0; i < PER; i++) {
    int sz = SIZES[s]; TmPt c = {(float)rnd.range(10 + sz / 2, 310 - sz / 2), (float)rnd.range(34 + sz / 2, 230 - sz / 2)};
    tft.fillScreen(TFT_BLACK); say(2, TFT_WHITE, "SIZE %d px   %d of %d   touch the middle", sz, i + 1, PER);
    tft.fillRect((int)c.x - sz / 2, (int)c.y - sz / 2, sz, sz, TFT_ORANGE); cross((int)c.x, (int)c.y, 2, TFT_BLACK);
    Touch t; bool sk; SizeRes &r = sres[s]; r.tries++;
    if (!waitTouch(t, 20000, sk)) { r.none++; Serial.printf("T,size,%d,%d,%.0f,%.0f,none\n", sz, i, c.x, c.y); say(2, TFT_RED, "no response noted"); delay(500); continue; }
    TmPt f = scr(t.first), m = scr(t.mean), l = scr(t.last);
    bool hit = tmInSquare(f, c, (float)sz); if (hit) r.hits++; r.err.push_back(tmDist(f, c)); r.slide.push_back(tmDist(f, l));
    Serial.printf("T,size,%d,%d,%.0f,%.0f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%d,%u\n", sz, i, c.x, c.y, f.x, f.y, m.x, m.y, l.x, l.y, t.reports, (unsigned)t.ms);
    feedback(f, hit ? TFT_GREEN : TFT_RED);
  }
}

static void gapTest() {
  TmRand rnd; rnd.s = 777;
  for (int g = 0; g < 6; g++) for (int i = 0; i < PER; i++) {
    int d = GAPS[g]; bool horiz = (i % 2) == 0; bool first = rnd.range(0, 1) == 0;
    float cx = (float)rnd.range(30 + d / 2, 290 - d / 2), cy = (float)rnd.range(60 + d / 2, 210 - d / 2);
    TmPt a = {cx - (horiz ? d / 2.0f : 0), cy - (horiz ? 0 : d / 2.0f)}, b = {cx + (horiz ? d / 2.0f : 0), cy + (horiz ? 0 : d / 2.0f)};
    TmPt want = first ? a : b, other = first ? b : a;
    tft.fillScreen(TFT_BLACK); say(2, TFT_WHITE, "NEIGHBOURS %d px   %d of %d   touch the yellow one", d, i + 1, PER);
    tft.fillCircle((int)other.x, (int)other.y, 4, 0x7BEF);
    tft.fillCircle((int)want.x, (int)want.y, 4, TFT_YELLOW); tft.drawCircle((int)want.x, (int)want.y, 7, TFT_WHITE);
    Touch t; bool sk; GapRes &r = gres[g]; r.tries++;
    if (!waitTouch(t, 20000, sk)) { r.none++; Serial.printf("T,gap,%d,%d,%.0f,%.0f,none\n", d, i, want.x, want.y); say(2, TFT_RED, "no response noted"); delay(500); continue; }
    TmPt f = scr(t.first), m = scr(t.mean), l = scr(t.last);
    TmPick p = tmPick(f, want, other); if (p == TM_RIGHT) r.right++; else if (p == TM_WRONG) r.wrong++; else r.neither++;
    Serial.printf("T,gap,%d,%d,%.0f,%.0f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%d,%u,%s\n", d, i, want.x, want.y, f.x, f.y, m.x, m.y, l.x, l.y, t.reports, (unsigned)t.ms, p == TM_RIGHT ? "right" : p == TM_WRONG ? "wrong" : "neither");
    feedback(f, p == TM_RIGHT ? TFT_GREEN : TFT_RED);
  }
}

static void results() {
  tft.fillScreen(TFT_BLACK); say(0, TFT_CYAN, "SIZE  hits/tries  none  err mean / 90%% px");
  Serial.println("RESULTS size: px, tries, hits, none, mean error, 90th percentile error, mean slide");
  for (int s = 0; s < 6; s++) {
    SizeRes &r = sres[s]; float me = tmMean(r.err), p90 = tmPercentile(r.err, 0.9f), sl = tmMean(r.slide);
    say(16 + s * 15, r.hits == r.tries ? TFT_GREEN : r.hits * 2 >= r.tries ? TFT_YELLOW : TFT_RED, "%2d px  %d/%d  none %d   %.1f / %.1f", SIZES[s], r.hits, r.tries, r.none, me, p90);
    Serial.printf("RESULTS size,%d,%d,%d,%d,%.2f,%.2f,%.2f\n", SIZES[s], r.tries, r.hits, r.none, me, p90, sl);
  }
  say(108, TFT_CYAN, "NEIGHBOURS  right/wrong/neither/none");
  Serial.println("RESULTS gap: px, tries, right, wrong, neither, none");
  for (int g = 0; g < 6; g++) {
    GapRes &r = gres[g];
    say(124 + g * 15, r.right == r.tries ? TFT_GREEN : r.right * 2 >= r.tries ? TFT_YELLOW : TFT_RED, "%2d px  %d / %d / %d / %d", GAPS[g], r.right, r.wrong, r.neither, r.none);
    Serial.printf("RESULTS gap,%d,%d,%d,%d,%d,%d\n", GAPS[g], r.tries, r.right, r.wrong, r.neither, r.none);
  }
  say(221, TFT_WHITE, "calibration error px: %.0f %.0f %.0f %.0f", calErr[0], calErr[1], calErr[2], calErr[3]);
}

void setup() {
  Serial.begin(115200); delay(500);
  boardPowerOn();
  tft.init(); tft.setRotation(TDECK_ROTATION); tft.setBrightness(200);
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  keys.begin(); ballBegin();
  tft.fillScreen(TFT_BLACK); say(2, TFT_WHITE, "T-Deck touch hit-counting test");
  gtWake();
  bool found = gtFind();
  for (int tries = 0; !found && tries < 5; tries++) { delay(300); gtWake(); found = gtFind(); }
  if (!found) { say(30, TFT_RED, "touch controller: NOT found"); Serial.println("touch controller not found at 0x5D or 0x14"); while (true) delay(1000); }
  uint8_t id[4] = {0}, rs[5] = {0}; gtRead(0x8140, id, 4); gtRead(0x8048, rs, 5);
  char ids[5] = {(char)id[0], (char)id[1], (char)id[2], (char)id[3], 0};
  say(30, TFT_GREEN, "controller %s at 0x%02X", ids, gtAt);
  say(46, TFT_WHITE, "it says: %u x %u, up to %u touches", rs[0] | (rs[1] << 8), rs[2] | (rs[3] << 8), rs[4] & 15);
  Serial.printf("GT911 id %s at 0x%02X; its own resolution %u x %u, max touches %u\n", ids, gtAt, rs[0] | (rs[1] << 8), rs[2] | (rs[3] << 8), rs[4] & 15);
  say(70, TFT_WHITE, "Use the tip of a finger, as you would on a map.");
  say(88, TFT_WHITE, "Trackball press or key s: skip a target");
  say(106, TFT_WHITE, "(a touch the screen ignored).");
  say(140, TFT_YELLOW, "Touch the screen to begin.");
  Touch t; bool sk; waitTouch(t, 600000, sk);
  while (!calibrate()) {}
  tft.fillScreen(TFT_BLACK); say(100, TFT_GREEN, "Calibrated. Size test next: touch to start."); Touch t2; waitTouch(t2, 600000, sk);
  sizeTest();
  tft.fillScreen(TFT_BLACK); say(100, TFT_GREEN, "Neighbour test next: touch to start."); waitTouch(t2, 600000, sk);
  gapTest();
  results();
}
void loop() { uint8_t k = keys.poll(); if (k == 'r') ESP.restart(); if (k == 'p') results(); delay(20); }       // p: show and print the results again
