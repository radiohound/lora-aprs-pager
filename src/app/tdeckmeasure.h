// MEASUREMENT BUILD ONLY (env:tdeck_power), for a current analyser on the battery connector: not for normal use. Once per start, 20 s after the
// screen has gone off on battery, it works through the steps below by itself, 30 s each, with the processor in light sleep throughout. Each step
// begins with a short burst at full processor speed (a spike in the recording; the backlight cannot mark, as it is on the switched supply); the
// first with three. At the end the T-Deck restarts, quietly, and stays normal. Second run: the first one (2026-12-05) gave 40 MHz 44.4 mA against
// 51.9 at 80, light sleep 32.4, and 19.4 with the switched supply off, but there it had moved the GPS's receive line, which wakes the GPS.
//
// The supplies (schematic): the SWITCHED one (PIN_POWERON) feeds the keyboard's processor, radio, SD card, microphone converter, trackball
// sensors and backlight; the ALWAYS-ON one feeds the main processor, the screen's logic, the touch controller and the GPS.
// Included once, by app.cpp, under TDECK_MEASURE.
#pragma once
#include <driver/gpio.h>
#include <esp_sleep.h>

static const uint32_t TDM_STEP_MS = 30000, TDM_AFTER_OFF_MS = 20000;
static void tdmWait(uint32_t ms) { uint32_t t0 = millis(); while (millis() - t0 < ms) { delay(20); esp_task_wdt_reset(); } }
static void tdmMark(int n) { for (int i = 0; i < n; i++) { cpuSet(240); uint32_t t0 = millis(); volatile uint32_t x = 0; while (millis() - t0 < 400) x++; cpuSet(80); delay(300); } esp_task_wdt_reset(); }
// Light sleep for ms, woken only by the timer (every 5 s, to feed the watchdog).
static void tdmSleep(uint32_t ms) {
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  for (uint32_t done = 0; done < ms; done += 5000) { esp_sleep_enable_timer_wakeup(5000000ULL); esp_light_sleep_start(); esp_task_wdt_reset(); }
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
}
// Keep these pins as they are set while the processor light-sleeps (otherwise sleep can change them, and the switched supply could drop).
static void tdmHoldInSleep() {
  for (int p : {PIN_POWERON, PIN_LORA_CS, PIN_SD_CS, PIN_DISP_CS, PIN_DISP_DC, PIN_DISP_BL, PIN_SCK, PIN_MOSI, PIN_MISO, PIN_LORA_RST, PIN_LORA_BUSY, PIN_LORA_IRQ,
                PIN_SDA, PIN_SCL, PIN_GPS_TX, PIN_GPS_RX, PIN_TOUCH_INT}) gpio_sleep_sel_dis((gpio_num_t)p);
}
// The microphone converter (ES7210) is on the always-on supply and is never used: its power-down registers (as Espressif's driver stops it).
static bool tdmMicOff() {
  static const uint8_t R[][2] = {{0x47, 0xFF}, {0x48, 0xFF}, {0x49, 0xFF}, {0x4A, 0xFF}, {0x4B, 0xFF}, {0x4C, 0xFF}, {0x40, 0xC0}, {0x01, 0x7F}, {0x06, 0x07}};
  bool ok = true;
  for (auto &w : R) { Wire.beginTransmission(0x40); Wire.write(w[0]); Wire.write(w[1]); ok = Wire.endTransmission() == 0 && ok; }
  return ok;
}
// The switched supply off: the lines into the parts on it are left as inputs (driving them low measured the same). The GPS's lines are NOT
// touched (it is on the always-on supply, and a change on its receive line wakes it), nor the screen's chip-select (its logic stays powered).
static void tdmSupplyOff() {
  SD.end(); SPI.end(); Wire.end();
  for (int p : {PIN_LORA_CS, PIN_SD_CS, PIN_SCK, PIN_MOSI, PIN_MISO, PIN_LORA_RST, PIN_LORA_BUSY, PIN_LORA_IRQ, PIN_SDA, PIN_SCL}) pinMode(p, INPUT);
  pinMode(PIN_DISP_CS, OUTPUT); digitalWrite(PIN_DISP_CS, HIGH);
  digitalWrite(PIN_POWERON, LOW);
}
static void tdmRun() {
  if (!gpsSleeping) gpsBackup(false);                         // asleep except in step E
  tdmWait(5000);
  tdmHoldInSleep();
  cpuSet(80);
  tdmMark(3); radio->standby(); radio->startReceive(); tdmSleep(TDM_STEP_MS);       // A: light sleep, radio listening
  tdmMark(1); radio->standby(); radio->sleep(); tdmSleep(TDM_STEP_MS);              // B: radio asleep
  tdmMark(1); tdmMicOff(); tdmSleep(TDM_STEP_MS);                                   // C: microphone converter powered down too
  tdmMark(1); tdmSupplyOff(); tdmHoldInSleep(); tdmSleep(TDM_STEP_MS);              // D: switched supply off, GPS asleep and undisturbed
  tdmMark(1); gpsWake(); tdmWait(200); tdmHoldInSleep(); tdmSleep(TDM_STEP_MS);     // E: the same with the GPS awake
  tdmMark(1); gpsBackup(false); tdmWait(500); tdmHoldInSleep(); tdmSleep(TDM_STEP_MS);      // F: GPS asleep again (should match D)
  tdmMark(1); pinMode(PIN_TOUCH_INT, OUTPUT); digitalWrite(PIN_TOUCH_INT, HIGH); delay(5); pinMode(PIN_TOUCH_INT, INPUT); tdmHoldInSleep(); tdmSleep(TDM_STEP_MS);    // G: touch controller woken
  tdmMark(3);
  ESP.restart();
}
static void tdMeasureTick() {
  static uint32_t offAt = 0;
  if (screenState != 2 || tdBat.usb || setupMode || (int)esp_reset_reason() == (int)ESP_RST_SW) { offAt = 0; return; }
  if (!offAt) offAt = millis() | 1;
  if (millis() - offAt >= TDM_AFTER_OFF_MS) tdmRun();
}
