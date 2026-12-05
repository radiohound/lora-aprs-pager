// MEASUREMENT BUILD ONLY (env:tdeck_power), for a current analyser on the battery connector: not for normal use. Once per start, 20 s after the
// screen has gone off on battery, it works through the steps below by itself, 30 s each, with the GPS asleep throughout. Each step begins with a
// short flash of the backlight (a spike in the recording); the first step with three. At the end the T-Deck restarts, quietly, and stays normal.
// Included once, by app.cpp, under TDECK_MEASURE.
#pragma once
#include <driver/gpio.h>
#include <esp_sleep.h>

static const uint32_t TDM_STEP_MS = 30000, TDM_AFTER_OFF_MS = 20000;
static void tdmWait(uint32_t ms) { uint32_t t0 = millis(); while (millis() - t0 < ms) { delay(20); esp_task_wdt_reset(); } }
static void tdmFlash(int n) { for (int i = 0; i < n; i++) { tft.setBrightness(255); delay(300); tft.setBrightness(0); delay(300); } esp_task_wdt_reset(); }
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
// With the switched supply off, nothing may be driven high into the unpowered parts. low = true: the lines into them are driven low; false: left
// as inputs. The I2C lines are inputs either way: they reach the always-on microphone converter through level shifters, and driving them low
// would draw current from that side.
static void tdmRailOffLines(bool low) {
  for (int p : {PIN_LORA_CS, PIN_SD_CS, PIN_DISP_CS, PIN_DISP_DC, PIN_SCK, PIN_MOSI, PIN_MISO, PIN_LORA_RST, PIN_GPS_TX, PIN_TOUCH_INT}) {
    if (low) { pinMode(p, OUTPUT); digitalWrite(p, LOW); } else pinMode(p, INPUT);
  }
  for (int p : {PIN_SDA, PIN_SCL, PIN_LORA_BUSY, PIN_LORA_IRQ, PIN_GPS_RX}) pinMode(p, INPUT);
}
static void tdmRun() {
  if (!gpsSleeping) gpsBackup(false);                         // asleep for the whole run: its wake-ups would blur the steps
  tdmWait(5000);
  tdmHoldInSleep();
  cpuSet(80);
  tdmFlash(3); tdmWait(TDM_STEP_MS);                                            // 1: as now: 80 MHz, radio listening, GPS asleep
  tdmFlash(1); cpuSet(40); tdmWait(TDM_STEP_MS); cpuSet(80);                    // 2: 40 MHz
  tdmFlash(1); tdmMicOff(); tdmWait(TDM_STEP_MS);                               // 3: microphone converter powered down (stays down)
  tdmFlash(1); radio->standby(); radio->setRxBoostedGainMode(false); radio->startReceive(); tdmWait(TDM_STEP_MS);   // 4: radio listening without boost
  tdmFlash(1); radio->standby(); radio->setRxBoostedGainMode(true); radio->sleep(); tdmWait(TDM_STEP_MS);           // 5: radio asleep
  tdmFlash(1); radio->standby(); radio->startReceive(); tdmSleep(TDM_STEP_MS);                                      // 6: light sleep, radio listening
  tdmFlash(1); radio->standby(); radio->sleep(); tdmSleep(TDM_STEP_MS);                                             // 7: light sleep, radio asleep
  tdmFlash(1); SD.end(); SPI.end(); Wire.end(); tdmRailOffLines(true); digitalWrite(PIN_POWERON, LOW); tdmHoldInSleep(); tdmSleep(TDM_STEP_MS);   // 8: supply off, lines low
  tdmFlash(1); tdmRailOffLines(false); tdmHoldInSleep(); tdmSleep(TDM_STEP_MS);                                     // 9: supply off, lines as inputs
  tdmFlash(3);
  ESP.restart();
}
static void tdMeasureTick() {
  static uint32_t offAt = 0;
  if (screenState != 2 || tdBat.usb || setupMode || (int)esp_reset_reason() == (int)ESP_RST_SW) { offAt = 0; return; }
  if (!offAt) offAt = millis() | 1;
  if (millis() - offAt >= TDM_AFTER_OFF_MS) tdmRun();
}
