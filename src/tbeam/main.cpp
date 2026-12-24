// First build for the T-Beam 1W: menu screens and the two buttons. There is no radio code; the radio is held powered off.
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_SH110X.h>
#include "buttons.h"
#include "screens.h"

static const int PIN_SDA = 8, PIN_SCL = 9, PIN_BOOT = 0, PIN_SEL = 17;
static const int PIN_RADIO_LDO = 40, PIN_RADIO_LNA = 21, PIN_FAN = 41, PIN_GPS_EN = 16, PIN_LED = 18;

static Adafruit_SH1106G oled(128, 64, &Wire, -1, 400000, 400000);
static GFXcanvas1 oldFrame(128, 64), newFrame(128, 64);
static Menu menu;
static Button boot, sel;
static int slideStep = 16;                  // pixels per redraw; serial 's' changes it
static const uint32_t DEMO_POPUP_MS = 30000, TOAST_MS = 2000;

static void push(GFXcanvas1 &c) {
  oled.clearDisplay(); oled.drawBitmap(0, 0, c.getBuffer(), 128, 64, SH110X_WHITE); oled.display();
}
// The header changes at once; the content below it slides in from the right.
static void slide() {
  uint32_t t0 = millis(); int frames = 0;
  for (int off = slideStep; off < 128; off += slideStep, frames++) {
    oled.clearDisplay();
    for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++) {
      bool on = y < 12 ? newFrame.getPixel(x, y) : x + off < 128 ? oldFrame.getPixel(x + off, y) : newFrame.getPixel(x + off - 128, y);
      if (on) oled.drawPixel(x, y, SH110X_WHITE);
    }
    oled.display();
  }
  push(newFrame);
  Serial.printf("slide: step %d px, %d redraws, %lu ms\n", slideStep, frames + 1, (unsigned long)(millis() - t0));
}
static uint32_t toastAt = 0;
static void redraw() { drawScreen(newFrame, menu); push(newFrame); }
static void act(Input in, bool animate) {
  drawScreen(oldFrame, menu);
  bool moved = menu.input(in);
  if (menu.sc == SC_TOAST) toastAt = millis();
  drawScreen(newFrame, menu);
  if (moved && animate) slide(); else push(newFrame);
}
static void dumpScreen() {                  // for screenshots: 1024 bytes as hex
  Serial.print("SCREEN ");
  for (int i = 0; i < 1024; i++) Serial.printf("%02x", newFrame.getBuffer()[i]);
  Serial.println();
}

void setup() {
  const int low[] = {PIN_RADIO_LDO, PIN_RADIO_LNA, PIN_FAN, PIN_GPS_EN, PIN_LED};   // radio off, fan off, GPS in standby
  for (int p : low) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  pinMode(PIN_BOOT, INPUT_PULLUP); pinMode(PIN_SEL, INPUT_PULLUP);
  setCpuFrequencyMhz(80);
  Serial.begin(115200);
  Wire.begin(PIN_SDA, PIN_SCL);
  delay(100);
  if (!oled.begin(0x3C, false)) Serial.println("display not found");
  redraw();
}

void loop() {
  uint32_t now = millis();
  switch (boot.update(digitalRead(PIN_BOOT) == LOW, now)) {
    case BTN_CLICK: act(IN_NEXT, true); break;
    case BTN_HOLD: case BTN_REPEAT: case BTN_LONG: act(IN_NEXT, false); break;   // held: keep moving, no animation
    default: break;
  }
  switch (sel.update(digitalRead(PIN_SEL) == LOW, now)) {
    case BTN_CLICK: act(IN_SELECT, false); break;
    case BTN_HOLD: act(IN_BACK, false); break;
    case BTN_LONG: act(IN_HOME, false); break;
    default: break;
  }
  if (menu.sc == SC_TOAST && millis() - toastAt >= TOAST_MS) { menu.sc = menu.from; redraw(); }

  static bool popped = false;
  if (!popped && now >= DEMO_POPUP_MS) { popped = true; menu.popup(); redraw(); }
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'm') { menu.popup(); redraw(); }
    else if (c == 'p') dumpScreen();
    else if (c == 's') { slideStep = slideStep >= 32 ? 4 : slideStep * 2; Serial.printf("slide step %d px\n", slideStep); }
  }
  delay(5);
}
