// Low-power firmware for the T-Deck's keyboard processor (an ESP32-C3), in place of LilyGO's. Build: pio run -e tdeck_keyboard
//
// Based on LilyGO's Keyboard_ESP32C3 example (MIT licence, Copyright (c) 2023 Shenzhen Xin Yuan Electronic Technology Co., Ltd): the same key
// table, shifting, Alt+B backlight, Alt+C, commands and one-byte reads. What is different:
//   * (Built with -DKB_LEASE=1 only; without it this one light-sleeps whenever it is idle, version 1, and the lease commands below are not compiled in.)
//   * LilyGO's scans the keys without end. This one can light-sleep while no key is down, and a key wakes it, BUT ONLY WHEN THE MAIN PROCESSOR
//     HAS ALLOWED IT: the command KB_CMD_SLEEP (kbproto.h) is a lease of KB_SLEEP_LEASE_MS that the main program renews. Without it, or once it has
//     run out, this firmware scans the keys all the time and always answers on I2C, as LilyGO's does. Allowed, it stays awake until the typed
//     character has been read (or 3 s), while a key is held, while the keyboard backlight is on, in raw mode, and for 20 s after power-on
//     (so a program that looks for the keyboard at start-up finds it). While asleep it does not answer on I2C; it wakes briefly once a
//     second by itself.
//   * It can be updated over I2C by the main processor (../boards/tdeck/kbproto.h; tools/kb_update.py), so the header need not be wired again.
//     A first install, or recovery from a bad one, is over the serial header in download mode.
#include <Arduino.h>
#include <Wire.h>
#include <Update.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include "boards/tdeck/kbproto.h"

#define PIN_BL 9
#define PIN_SDA_KB 2
#define PIN_SCL_KB 10
static const uint8_t ROWS[] = {0, 3, 19, 12, 18, 6, 7};      // LilyGO's names: read with pull-ups
static const uint8_t COLS[] = {1, 4, 5, 11, 13};             // driven low one at a time
static const int NR = sizeof ROWS, NC = sizeof COLS;

static const char KEYS[NC][NR] = {{'q', 'w', 0, 'a', 0, ' ', 0}, {'e', 's', 'd', 'p', 'x', 'z', 0}, {'r', 'g', 't', 0, 'v', 'c', 'f'},
                                  {'u', 'h', 'y', 0, 'b', 'n', 'j'}, {'o', 'l', 'i', 0, '$', 'm', 'k'}};
static const char SYMS[NC][NR] = {{'#', '1', 0, '*', 0, 0, '0'}, {'2', '4', '5', '@', '8', '7', 0}, {'3', '/', '(', 0, '?', '9', '6'},
                                  {'_', ':', ')', 0, '!', ',', ';'}, {'+', '"', '-', 0, 0, '.', '\''}};
static bool down[NC][NR], was[NC][NR];

static volatile char typed = 0; static volatile bool typedWaiting = false; static uint32_t typedAt = 0;
static bool rawMode = false, backlight = false; static uint8_t brightness = 0, altBLevel = 127;
static volatile uint32_t commandAt = 0;                      // millis() of the last command heard
static volatile uint32_t sleepOkAt = 0;                      // millis() when the main processor last allowed sleep (0 = never, or cancelled): see kbSleepAllowed
static uint32_t sleeps = 0; static volatile bool infoAsked = false;

// ---- update over I2C
static volatile bool updating = false; static volatile uint8_t upState = KB_UP_READY; static volatile uint16_t upNext = 0;
static uint8_t inbox[KB_DATA_MOST]; static volatile size_t inboxLen = 0;     // one command, handled by loop()
static uint32_t upSize = 0, upGot = 0, upAt = 0;

static void onReceive(int len) {
  uint8_t f[128]; size_t n = 0; while (Wire.available()) { int c = Wire.read(); if (n < sizeof f) f[n++] = (uint8_t)c; }
  if (!n) return;
  commandAt = millis();
  switch (f[0]) {
    case KB_CMD_BRIGHT: if (n >= 2) { brightness = f[1]; ledcWrite(0, brightness); backlight = brightness > 0; } break;
    case KB_CMD_ALT_B_BRIGHT: if (n >= 2 && f[1] > 30) altBLevel = f[1]; break;
    case KB_CMD_RAW: rawMode = true; break;
    case KB_CMD_KEYS: rawMode = false; break;
    case KB_CMD_INFO: infoAsked = true; break;
#if KB_LEASE
    case KB_CMD_SLEEP: { uint32_t g; if (kbSleepParse(f, n, millis(), g)) sleepOkAt = g; break; }
#endif
    case KB_CMD_UP_BEGIN: case KB_CMD_UP_DATA: case KB_CMD_UP_END: case KB_CMD_UP_ABORT:
      if (!inboxLen && n <= sizeof inbox && (updating || f[0] == KB_CMD_UP_BEGIN)) { if (f[0] == KB_CMD_UP_BEGIN) updating = true; memcpy(inbox, f, n); upState = KB_UP_BUSY; inboxLen = n; }
      break;
  }
}
static void onRequest() {
  if (updating) { uint8_t s[KB_STATUS_LEN] = {'U', upState, (uint8_t)upNext, (uint8_t)(upNext >> 8)}; Wire.write(s, sizeof s); return; }
  if (infoAsked) { infoAsked = false; uint8_t s[KB_INFO_LEN] = {'L', 'P', KB_VERSION, (uint8_t)(KB_LEASE && kbSleepAllowed(sleepOkAt, millis()) ? 1 : 0), (uint8_t)sleeps, (uint8_t)(sleeps >> 8), (uint8_t)(sleeps >> 16), (uint8_t)(sleeps >> 24)}; Wire.write(s, sizeof s); return; }
  if (rawMode) { for (int c = 0; c < NC; c++) { uint8_t v = 0; for (int r = 0; r < NR; r++) v |= was[c][r] << r; Wire.write(v); } return; }
  if (typedWaiting) { Wire.write((uint8_t)typed); typedWaiting = false; } else Wire.write((uint8_t)0);
}
static void updateStep() {
  if (inboxLen) {
    upAt = millis();
    if (inbox[0] == KB_CMD_UP_BEGIN) {
      char md5[33];
      Update.abort(); upGot = 0; upNext = 0;
      if (kbBeginParse(inbox, inboxLen, upSize, md5) && Update.begin(upSize)) { Update.setMD5(md5); upState = KB_UP_READY; Serial.printf("update: %lu bytes\n", (unsigned long)upSize); }
      else upState = KB_UP_FAILED;
    } else if (inbox[0] == KB_CMD_UP_DATA) {
      uint16_t b; const uint8_t *d; int n;
      if (!kbDataParse(inbox, inboxLen, b, d, n) || b != upNext) upState = KB_UP_READY;      // damaged or out of turn: ask again for upNext
      else if (Update.write((uint8_t *)d, n) != (size_t)n) upState = KB_UP_FAILED;
      else { upGot += n; upNext = b + 1; upState = KB_UP_READY; }
    } else if (inbox[0] == KB_CMD_UP_END) {
      if (upGot == upSize && Update.end()) { upState = KB_UP_DONE; Serial.println("update: good, restarting"); inboxLen = 0; delay(1500); ESP.restart(); }
      upState = KB_UP_FAILED; Serial.printf("update: refused (%lu of %lu bytes, error %d)\n", (unsigned long)upGot, (unsigned long)upSize, (int)Update.getError());
    } else { Update.abort(); updating = false; }
    inboxLen = 0;
  }
  if (updating && millis() - upAt > 30000) { Update.abort(); updating = false; Serial.println("update: given up"); }
}

// ---- keys
static void scan() {
  for (int c = 0; c < NC; c++) {
    pinMode(COLS[c], OUTPUT); digitalWrite(COLS[c], LOW);
    for (int r = 0; r < NR; r++) { pinMode(ROWS[r], INPUT_PULLUP); delay(1); was[c][r] = down[c][r]; down[c][r] = digitalRead(ROWS[r]) == LOW; pinMode(ROWS[r], INPUT); }
    pinMode(COLS[c], INPUT);
  }
}
static bool pressed(int c, int r) { return down[c][r] && !was[c][r]; }
static bool anyDown() { for (int c = 0; c < NC; c++) for (int r = 0; r < NR; r++) if (down[c][r]) return true; return false; }
static void type(char ch) { typed = ch; typedWaiting = true; typedAt = millis(); }
static void keys() {
  scan();
  for (int r = 0; r < NR; r++) for (int c = 0; c < NC; c++) {
    if (!pressed(c, r) || (!KEYS[c][r] && !SYMS[c][r])) continue;
    char ch = down[0][2] ? SYMS[c][r] : KEYS[c][r];
    if (down[1][6] || down[2][3]) ch = (char)(ch - 32);       // either Shift
    type(ch);
  }
  if (pressed(3, 3)) type(0x0D);
  if (pressed(4, 3)) type(0x08);
  if (down[0][4] && pressed(3, 4)) { backlight = !backlight; ledcWrite(0, backlight ? (brightness ? brightness : altBLevel) : 0); typedWaiting = false; }   // Alt+B
  if (down[0][4] && pressed(2, 5)) type(0x0C);                // Alt+C
  // raw mode reads the keys as they are now
  if (rawMode) memcpy(was, down, sizeof was);
}

// ---- sleep
static void holdThroughSleep() {      // without this, sleep can change pins: the I2C lines are shared, and must stay released
  for (int p : {PIN_SDA_KB, PIN_SCL_KB, PIN_BL}) gpio_sleep_sel_dis((gpio_num_t)p);
  for (uint8_t p : ROWS) gpio_sleep_sel_dis((gpio_num_t)p);
  for (uint8_t p : COLS) gpio_sleep_sel_dis((gpio_num_t)p);
}
static void nap() {
  // every column low, every row pulled up: any key pressed pulls its row low, which wakes
  for (uint8_t p : COLS) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  for (uint8_t p : ROWS) pinMode(p, INPUT_PULLUP);
  delayMicroseconds(200);
  bool quiet = true; for (uint8_t p : ROWS) if (digitalRead(p) == LOW) quiet = false;
  if (quiet && digitalRead(PIN_SDA_KB) && digitalRead(PIN_SCL_KB)) {          // not in the middle of an exchange on the bus
    Serial.flush();
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    for (uint8_t p : ROWS) gpio_wakeup_enable((gpio_num_t)p, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    esp_sleep_enable_timer_wakeup(1000000ULL);
    esp_sleep_pd_config(ESP_PD_DOMAIN_VDDSDIO, ESP_PD_OPTION_ON);       // one column is on the flash supply's pin (GPIO11): it must stay driven
    esp_light_sleep_start();
    sleeps++;
    for (uint8_t p : ROWS) gpio_wakeup_disable((gpio_num_t)p);
    bool key = false; for (uint8_t p : ROWS) if (digitalRead(p) == LOW) key = true;       // looked at too, in case a wake was missed
    if (!key && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) {
      for (uint8_t p : ROWS) pinMode(p, INPUT); for (uint8_t p : COLS) pinMode(p, INPUT);
      delay(15);                                              // a moment in which the main processor can reach us
      return;
    }
  }
  for (uint8_t p : ROWS) pinMode(p, INPUT); for (uint8_t p : COLS) pinMode(p, INPUT);
  keys();                                                     // a key: read it at once
}

void setup() {
  setCpuFrequencyMhz(80);
  Serial.begin(115200);
  Wire.onRequest(onRequest); Wire.onReceive(onReceive);
  Wire.setBufferSize(128);
  Wire.begin((uint8_t)KB_I2C_ADDR, PIN_SDA_KB, PIN_SCL_KB, 100000UL);
  ledcSetup(0, 1000, 8); ledcAttachPin(PIN_BL, 0); ledcWrite(0, 0);
  for (uint8_t p : ROWS) pinMode(p, INPUT);
  for (uint8_t p : COLS) pinMode(p, INPUT);
  holdThroughSleep();
  Serial.printf("Starting keyboard work! low power, version %d\n", KB_VERSION);
}
void loop() {
  if (updating) { updateStep(); delay(1); return; }
  const uint32_t now = millis();
  const bool wanted = (KB_LEASE && !kbSleepAllowed(sleepOkAt, now)) || now < 20000 || anyDown() || backlight || rawMode || (typedWaiting && now - typedAt < 3000) || now - commandAt < 300 || inboxLen;
  if (wanted) { keys(); if (updating) upAt = millis(); }
  else { typedWaiting = false; nap(); }
}
