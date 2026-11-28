// MEASUREMENT BUILD ONLY (env:leaktest, -DLEAK_TEST). Where does the sleep current go? Radio and GPS asleep, processor in light sleep, one
// change at a time, compared in a power analyser's recording (tools/analyze_leaktest.py). Runs once, 60 s after start-up, ONLY without USB
// power. After the end marker it deep-sleeps for 30 s (a reference with the processor's pins released), wakes, and says it has finished.
//
// ROUND 3: what is left of the sleep current. (Rounds 1 and 2 are in git history; their results are in docs/low-power.md: with the radio
// and GPS asleep and the GPS supply off, about 5.5 mA remained untraced.) Throughout: radio asleep, GPS supply off, haptic disabled.
// Not tried before:
//  - the motion chip with NO firmware running (round 2 only switched its detectors off),
//  - the five audio lines (LilyGO's pin map: I2S word clock 18, bit clock 11, master clock 10, data out 45, data in 17), which this
//    firmware never sets up, so they float into and out of the always-powered audio chip,
//  - the clock chip's 32.768 kHz output, ON at power-up by its datasheet (PCF85063A, COF bits); the app never changes it,
//  - the display's chip-select and data/command lines, the shared MISO line, the clock and NFC interrupt lines, the unused UART0 pins.
// Pins are only ever PULLED up or down (the processor's weak resistors), never driven, so nothing can fight another chip's output.
//
// Every step shows its own number with the backlight: a long flash counts 5, a short flash counts 1.
#pragma once
#include <driver/gpio.h>
#include <esp_rom_gpio.h>
#include <esp_sleep.h>

enum { LTA_NONE, LTA_MOTION_RESET, LTA_I2S_DOWN, LTA_I2S_UP, LTA_CLKOUT_OFF, LTA_DCS_UP, LTA_DCS_DOWN, LTA_DDC_UP, LTA_DDC_DOWN, LTA_MISO_DOWN, LTA_MISO_UP,
       LTA_INT_UP, LTA_UART_UP, LTA_COMBINED };
struct LtStep { const char *name; uint8_t action; };
// tools/analyze_leaktest.py reads this table from this file
static const LtStep LT_PLAN[] = {
  {"BASE (radio asleep, GPS supply off)",              LTA_NONE},
  {"motion chip reset: no firmware running",           LTA_MOTION_RESET},
  {"BASE repeat (motion firmware loaded again)",       LTA_NONE},
  {"five audio lines pulled low",                      LTA_I2S_DOWN},
  {"five audio lines pulled high",                     LTA_I2S_UP},
  {"BASE repeat",                                      LTA_NONE},
  {"clock chip 32 kHz output switched off",            LTA_CLKOUT_OFF},
  {"BASE repeat",                                      LTA_NONE},
  {"display chip-select pulled high",                  LTA_DCS_UP},
  {"display chip-select pulled low",                   LTA_DCS_DOWN},
  {"display data/command pulled high",                 LTA_DDC_UP},
  {"display data/command pulled low",                  LTA_DDC_DOWN},
  {"BASE repeat",                                      LTA_NONE},
  {"shared MISO line pulled low",                      LTA_MISO_DOWN},
  {"shared MISO line pulled high",                     LTA_MISO_UP},
  {"clock and NFC interrupt lines pulled high",        LTA_INT_UP},
  {"unused UART0 pins pulled high",                    LTA_UART_UP},
  {"BASE repeat",                                      LTA_NONE},
  {"motion chip reset again (repeat of step 2)",       LTA_MOTION_RESET},
  {"BASE repeat (motion firmware loaded again)",       LTA_NONE},
  {"together: motion reset, audio low, clock out off", LTA_COMBINED},
  {"BASE at the end",                                  LTA_NONE},
};
static const int LT_N = sizeof LT_PLAN / sizeof LT_PLAN[0];
static const uint32_t LT_STEP_S = 28;                    // each step, including its number flashes and any set-up at the start
#define LT_NOTE 64

static void ltPinHold(int pin, int how) {                 // 0 float, 1 low, 2 high (weak drive)
  gpio_num_t p = (gpio_num_t)pin;
  esp_rom_gpio_connect_out_signal(p, SIG_GPIO_OUT_IDX, false, false);
  gpio_set_pull_mode(p, GPIO_FLOATING);
  if (how == 0) gpio_set_direction(p, GPIO_MODE_INPUT);
  else { gpio_set_level(p, how == 2); gpio_set_direction(p, GPIO_MODE_INPUT_OUTPUT); gpio_set_drive_capability(p, GPIO_DRIVE_CAP_0); }
}
// A pin only pulled (up or down) by the processor's weak resistor, and kept so through light sleep.
static void ltPull(int pin, bool up) {
  gpio_num_t p = (gpio_num_t)pin;
  gpio_sleep_sel_dis(p);
  gpio_set_direction(p, GPIO_MODE_INPUT);
  gpio_set_pull_mode(p, up ? GPIO_PULLUP_ONLY : GPIO_PULLDOWN_ONLY);
}
// Back as it was before the pull: the usual sleep setting again, no pull.
static void ltUnpull(int pin) { gpio_num_t p = (gpio_num_t)pin; gpio_set_pull_mode(p, GPIO_FLOATING); gpio_sleep_sel_en(p); }
static const int LT_I2S[5] = {18, 11, 10, 45, 17};
// The display's two lines are normally driven by the display code: note their level, pull, and afterwards drive them again as before.
static void ltDisplayPin(int pin, bool on, bool up) {
  static int level[2] = {1, 1}; int k = pin == PIN_DISP_CS ? 0 : 1;
  if (on) { level[k] = pin < 32 ? (GPIO.out >> pin) & 1 : (GPIO.out1.val >> (pin - 32)) & 1; ltPull(pin, up); }
  else { gpio_num_t p = (gpio_num_t)pin; gpio_set_pull_mode(p, GPIO_FLOATING); gpio_set_level(p, level[k]); gpio_set_direction(p, GPIO_MODE_OUTPUT); gpio_sleep_sel_en(p); }
}
static bool ltI2cWrite(uint8_t addr, uint8_t reg, uint8_t v) { Wire.beginTransmission(addr); Wire.write(reg); Wire.write(v); return Wire.endTransmission() == 0; }
// LilyGoLib bsp_codec/device/es8311/es8311.c, es8311_suspend(), same registers in the same order. Returns how many writes were not answered.
static int ltCodecSleep() {
  static const uint8_t SEQ[][2] = {{0x32, 0x00}, {0x17, 0x00}, {0x0E, 0xFF}, {0x12, 0x02}, {0x14, 0x00}, {0x0D, 0xFA}, {0x15, 0x00}, {0x02, 0x10},
                                   {0x00, 0x00}, {0x00, 0x1F}, {0x01, 0x30}, {0x01, 0x00}, {0x45, 0x00}, {0x0D, 0xFC}, {0x02, 0x00}};
  int bad = 0; for (auto &w : SEQ) if (!ltI2cWrite(ADDR_ES8311, w[0], w[1])) bad++;
  return bad;
}
static int ltReg(uint8_t addr, uint8_t reg) { uint8_t b; return i2cRead(addr, reg, &b, 1) == 0 ? b : -1; }
#define LT_MOTION_ADDR 0x28
// The motion chip's reset request (BHY2_REG_RESET_REQ 0x14): it restarts into its boot loader and waits for firmware that is not sent.
static void ltMotionReset(char *note) {
  bool ok = ltI2cWrite(LT_MOTION_ADDR, 0x14, 0x01); delay(200);
  if (note) snprintf(note, LT_NOTE, "reset %s; boot status 0x%02x, kernel version %d", ok ? "sent" : "NOT answered", ltReg(LT_MOTION_ADDR, 0x25), ltReg(LT_MOTION_ADDR, 0x20));
  motionOk = false;
}
static void ltMotionReload(char *note) { bool ok = motionBegin(); if (note) snprintf(note, LT_NOTE, "motion firmware loaded again: %s", ok ? "ok" : "FAILED"); }
// The clock chip's control register 2 (0x01): bits 2..0 pick the output frequency; 111 = off (the pin stays low).
static void ltClockOut(bool off, char *note) {
  static int was = -1;
  if (off) {
    was = ltReg(ADDR_PCF85063, 0x01);
    if (was < 0) { if (note) strlcpy(note, "clock chip did not answer: nothing changed", LT_NOTE); return; }
    ltI2cWrite(ADDR_PCF85063, 0x01, (uint8_t)((was & ~0x07 & ~0x48) | 0x07));          // (writing 0 to the flag bits 6 and 3 only clears them)
    if (note) snprintf(note, LT_NOTE, "control 2 was 0x%02x, now 0x%02x", was, ltReg(ADDR_PCF85063, 0x01));
  } else if (was >= 0) ltI2cWrite(ADDR_PCF85063, 0x01, (uint8_t)was);
}
// Apply (on = true) or undo one change. `note` receives what could be checked.
static void ltDo(uint8_t a, bool on, char *note) {
  switch (a) {
    case LTA_MOTION_RESET: if (on) ltMotionReset(note); else ltMotionReload(nullptr); break;
    case LTA_I2S_DOWN: case LTA_I2S_UP: for (int p : LT_I2S) { if (on) ltPull(p, a == LTA_I2S_UP); else ltUnpull(p); } break;
    case LTA_CLKOUT_OFF: ltClockOut(on, note); break;
    case LTA_DCS_UP: case LTA_DCS_DOWN: ltDisplayPin(PIN_DISP_CS, on, a == LTA_DCS_UP); break;
    case LTA_DDC_UP: case LTA_DDC_DOWN: ltDisplayPin(PIN_DISP_DC, on, a == LTA_DDC_UP); break;
    case LTA_MISO_DOWN: case LTA_MISO_UP: if (on) ltPull(PIN_MISO, a == LTA_MISO_UP); else { gpio_set_pull_mode((gpio_num_t)PIN_MISO, GPIO_FLOATING); gpio_sleep_sel_en((gpio_num_t)PIN_MISO); } break;
    case LTA_INT_UP:  for (int p : {1, 5})   { if (on) ltPull(p, true); else ltUnpull(p); } break;      // RTC_INT, NFC_INT
    case LTA_UART_UP: for (int p : {43, 44}) { if (on) ltPull(p, true); else ltUnpull(p); } break;
    case LTA_COMBINED:
      if (on) { ltMotionReset(note); for (int p : LT_I2S) ltPull(p, false); ltClockOut(true, nullptr); }
      else { ltClockOut(false, nullptr); for (int p : LT_I2S) ltUnpull(p); ltMotionReload(nullptr); }
      break;
    default: break;
  }
}
static void ltFlash(uint32_t onMs) { tft.setBrightness(255); for (uint32_t k = 0; k < onMs / 10; k++) delay(10); tft.setBrightness(0); delay(200); esp_task_wdt_reset(); }
static void ltNumber(int n) { for (int i = 0; i < n / 5; i++) ltFlash(600); for (int i = 0; i < n % 5; i++) ltFlash(200); }
static void ltMarker() { for (int i = 0; i < 3; i++) { tft.setBrightness(255); for (int k = 0; k < 100; k++) delay(10); tft.setBrightness(0); for (int k = 0; k < 100; k++) delay(10); esp_task_wdt_reset(); } }
static char ltNotes[LT_N][LT_NOTE];

static void ltRun() {
  if (!motionOk) motionBegin();                                 // running in every step except where it is reset, whatever the setting
  S.gpsPowerOff = true;                                        // not saved: the GPS supply is off in every step
  lastActivity = millis() - 3600000UL; screenState = 2; powerApply(); tft.setBrightness(0);      // screen-off state: panel asleep, SD card off
  if (!gpsSleeping) gpsBackup(false);
  xp.output(XP_DRV_EN, LOW);                                   // the haptic driver disabled, as the app leaves it between buzzes
  gpsAd.still = 0;                                             // so that the movement line is not a wake source in any step
  radio->sleep(); rxFlag = false;
  setCpuFrequencyMhz(80);
  memset(ltNotes, 0, sizeof ltNotes);
  ltMarker();
  uint32_t t0 = millis(); uint8_t active = LTA_NONE;
  for (int i = 0; i < LT_N; i++) {
    uint32_t until = t0 + (uint32_t)(i + 1) * LT_STEP_S * 1000UL;
    ltNumber(i + 1);                                                            // "this is step i+1" (first, so it is always on time)
    if (active != LTA_NONE) ltDo(active, false, nullptr);                         // undo the previous change, then make this one
    esp_task_wdt_reset();
    active = LT_PLAN[i].action;
    if (active != LTA_NONE) ltDo(active, true, ltNotes[i]);
    while ((int32_t)(millis() - until) < 0) { esp_task_wdt_reset(); lightSleepOnce(); rxFlag = false; }
  }
  if (active != LTA_NONE) ltDo(active, false, nullptr);
  ltMarker();
  { Preferences p; p.begin("pgr-leak", false); p.putBytes("lv3", ltNotes, sizeof ltNotes); p.putUChar("done3", LT_N); p.end(); }
  radio->sleep();
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_sleep_enable_timer_wakeup(30ULL * 1000000ULL);
  esp_deep_sleep_start();                                                       // reference; wakes as a restart
}
static void ltPrint() {
  static char n[LT_N][LT_NOTE]; Preferences p; p.begin("pgr-leak", true); bool have = p.getBytes("lv3", n, sizeof n) == sizeof n; p.end();
  if (!have) { Serial.println("leak test: no results saved"); return; }
  for (int i = 0; i < LT_N; i++) Serial.printf("  step %2d  %-52s %s\n", i + 1, LT_PLAN[i].name, n[i]);
}
static void leakTestTick() {
  static bool done = false;
  if (done || millis() < 60000UL) return;
  static uint32_t next = 0; if (millis() < next) return; next = millis() + 2000;
  if (usbPresent() || !radioOk) return;
  Preferences p; p.begin("pgr-leak", true); bool ran = p.getUChar("done3", 0) != 0; p.end();
  done = true;
  if (ran && (int)esp_reset_reason() == ESP_RST_DEEPSLEEP) { screenTouch(); say("Leak test finished. Stop the recording."); return; }
  ltRun();
}
