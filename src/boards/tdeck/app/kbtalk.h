// Talking to our keyboard firmware (src/tdeck_keyboard) over I2C: what it is, and updating it with an image sent from a computer over USB
// (tools/kb_update.py). LilyGO's original firmware answers neither; nothing happens to it. Included once, by app.cpp, on the T-Deck.
#pragma once
#include <Wire.h>
#include "../kbproto.h"

// Our firmware sleeps and wakes by itself for a moment each second: the frame is offered until it is taken, for up to 3 s.
static bool kbSend(const uint8_t *f, size_t n) {
  uint32_t t0 = millis();
  do { Wire.beginTransmission(KB_I2C_ADDR); Wire.write(f, n); if (Wire.endTransmission() == 0) return true; delay(3); esp_task_wdt_reset(); } while (millis() - t0 < 3000);
  return false;
}
static bool kbStatus(uint8_t &state, uint16_t &next) {
  if (Wire.requestFrom((uint8_t)KB_I2C_ADDR, (uint8_t)KB_STATUS_LEN) != KB_STATUS_LEN) return false;
  uint8_t s[KB_STATUS_LEN]; for (auto &b : s) b = Wire.read();
  if (s[0] != 'U') return false;
  state = s[1]; next = (uint16_t)(s[2] | s[3] << 8); return true;
}
static void kbInfo() {                                       // serial command &
  const uint8_t ask = KB_CMD_INFO;
  if (!kbSend(&ask, 1)) { Serial.println("keyboard: no answer"); return; }
  delay(2);
  uint8_t s[KB_INFO_LEN]; if (Wire.requestFrom((uint8_t)KB_I2C_ADDR, (uint8_t)KB_INFO_LEN) != KB_INFO_LEN) { Serial.println("keyboard: no answer to the question"); return; }
  for (auto &b : s) b = Wire.read();
  if (s[0] != 'L' || s[1] != 'P') { Serial.println("keyboard: not our low-power firmware"); return; }
#if KB_LEASE
  Serial.printf("keyboard: low-power firmware version %u, sleep %s, slept %lu times\n", s[2], s[3] ? "allowed now" : "not allowed", (unsigned long)(s[4] | s[5] << 8 | s[6] << 16 | (uint32_t)s[7] << 24));
#else
  Serial.printf("keyboard: low-power firmware version %u, slept %lu times\n", s[2], (unsigned long)(s[4] | s[5] << 8 | s[6] << 16 | (uint32_t)s[7] << 24));
#endif
}
#if KB_LEASE
// The permission to sleep (KB_CMD_SLEEP) is a lease the keyboard firmware gives up by itself, so it is said again every KB_SLEEP_RESEND_MS. One try a
// call and no waiting: while it sleeps the chip answers only for a moment each second, so a try it does not take is made again on the next pass.
// LilyGO's own keyboard firmware does not know the command and ignores it.
static void kbLeaseTick() {
  static uint32_t at = 0; static bool have = false;
  const uint32_t now = millis();
  if (have && now - at < KB_SLEEP_RESEND_MS) return;
  uint8_t f[2]; const size_t n = kbSleepFrame(true, f);
  Wire.beginTransmission(KB_I2C_ADDR); Wire.write(f, n);
  if (Wire.endTransmission() == 0) { at = now; have = true; }
}
#endif
static bool kbWaitFor(uint16_t wantNext, uint8_t &state, uint16_t &next, uint32_t most) {
  uint32_t t0 = millis();
  while (millis() - t0 < most) { delay(2); esp_task_wdt_reset(); if (kbStatus(state, next) && state != KB_UP_BUSY) return state != KB_UP_FAILED && next == wantNext; }
  return false;
}
// Throws away whatever is still arriving from the computer (until 300 ms of quiet): image bytes left over must not be taken as commands.
static void kbDrain() { uint32_t t0 = millis(); while (millis() - t0 < 300) { if (Serial.available()) { Serial.read(); t0 = millis(); } else delay(1); esp_task_wdt_reset(); } }
// Serial command ^, then "<size> <md5>\n", then each block of the image, as its number (2, low first), its bytes and a check byte (kbCheck) over both, when asked for with
// "KBU next <n>". The number matters: a held-back copy of the last block must not pass for the next one.
// The USB link has been seen to hold a block back (88 to 174 blocks in): a block that does not arrive whole is cleared away and asked for again.
static void kbUpdate() {
  Serial.setTimeout(5000);
  char line[64]; size_t at = Serial.readBytesUntil('\n', line, sizeof line - 1); line[at] = 0;
  unsigned long size = 0; char md5[40] = "";
  if (sscanf(line, "%lu %32s", &size, md5) != 2 || strlen(md5) != 32 || size < 10000 || size > 0x140000) { Serial.println("KBU fail: bad request"); return; }
  uint8_t f[KB_DATA_MOST], state = 0; uint16_t next = 0;
  if (!kbSend(f, kbBeginFrame((uint32_t)size, md5, f)) || !kbWaitFor(0, state, next, 15000)) { Serial.println("KBU fail: the keyboard did not start the update"); kbDrain(); return; }
  uint8_t d[KB_BLOCK]; uint32_t sent = 0; uint16_t block = 0;
  while (sent < size) {
    int n = size - sent > KB_BLOCK ? KB_BLOCK : (int)(size - sent);
    bool have = false;
    for (int k = 0; k < 8 && !have; k++) {
      Serial.printf("KBU next %u\n", block);
      uint8_t in[KB_BLOCK + 3]; Serial.setTimeout(600);
      have = Serial.readBytes(in, n + 3) == (size_t)(n + 3) && kbCheck(in, n + 2) == in[n + 2] && (uint16_t)(in[0] | in[1] << 8) == block;
      if (have) memcpy(d, in + 2, n); else kbDrain();
      esp_task_wdt_reset();
    }
    if (!have) { Serial.println("KBU fail: the computer stopped sending"); const uint8_t stop = KB_CMD_UP_ABORT; kbSend(&stop, 1); kbDrain(); return; }
    size_t len = kbDataFrame(block, d, n, f); bool ok = false;
    for (int k = 0; k < 6 && !ok; k++) { ok = kbSend(f, len) && kbWaitFor((uint16_t)(block + 1), state, next, 3000); if (state == KB_UP_FAILED) break; }
    if (!ok) { Serial.printf("KBU fail: block %u was not taken\n", block); const uint8_t stop = KB_CMD_UP_ABORT; kbSend(&stop, 1); kbDrain(); return; }
    sent += n; block++;
  }
  const uint8_t end = KB_CMD_UP_END;
  if (!kbSend(&end, 1)) { Serial.println("KBU fail: the end was not taken"); return; }
  uint32_t t0 = millis();
  while (millis() - t0 < 10000) { delay(20); esp_task_wdt_reset(); if (kbStatus(state, next)) { if (state == KB_UP_DONE) { Serial.println("KBU done"); return; } if (state == KB_UP_FAILED) { Serial.println("KBU fail: the keyboard refused the image"); return; } } }
  Serial.println("KBU fail: no final answer");
}
