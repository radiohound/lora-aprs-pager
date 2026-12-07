// Playing sound, the same on every board: 16 kHz 16 bit mono samples over I2S. The processor must be at 80 MHz or more (the sound clock
// needs it). A board's speaker.h includes this after defining SPK_PEAK, spkPlays, spkFails, SPK_SAMPLE(v) (a sample as it is handed to the
// hardware) and spkBegin(xp) / spkEnd(xp, ok). false from the functions here = something did not answer.
#pragma once
#include <driver/i2s.h>
#include <esp_task_wdt.h>
#include <vector>
#include "tones.h"

// Hands samples to the sound hardware, a piece at a time (left and right together); from == nullptr: n samples of silence.
struct SpkSend {
  bool &ok; bool (*stop)() = nullptr; bool feedDog = true;      // feedDog: false on a task the watchdog does not watch
  SpkSend(bool &okRef) : ok(okRef) {}
  void operator()(const int16_t *from, size_t n) {
    static int16_t both[512];
    while (ok && n) {
      if (feedDog) esp_task_wdt_reset();                        // long sounds must not look like a stuck pager
      if (from && stop && stop()) return;
      size_t k = n < 256 ? n : 256;
      for (size_t i = 0; i < k; i++) both[2 * i] = both[2 * i + 1] = from ? SPK_SAMPLE(from[i]) : 0;
      size_t done = 0; ok = i2s_write(I2S_NUM_0, both, k * 4, &done, pdMS_TO_TICKS(2000)) == ESP_OK && done == k * 4;
      if (from) from += k;
      n -= k;
    }
  }
};
static SemaphoreHandle_t spkI2cLock = nullptr;      // LoRa Voice: playback runs on the other core, and the speaker's set-up and tear-down use the I2C bus the keys also use; null = not in use
static void (*spkBeforeUse)() = nullptr;          // called before any other sound takes the speaker (speech playing in the background stops)
template <class Expander, class Body> static bool spkSession(Expander &xp, Body body, bool (*stop)()) {
  if (spkBeforeUse) spkBeforeUse();
  if (spkI2cLock) xSemaphoreTake(spkI2cLock, portMAX_DELAY);
  const bool began = spkBegin(xp);
  if (spkI2cLock) xSemaphoreGive(spkI2cLock);
  if (!began) return false;
  bool ok = true; SpkSend send(ok); send.stop = stop;
  send(nullptr, 960); body(send); send(nullptr, 960);           // a little silence before and after, so nothing is cut off
  delay(120);                                                   // let the last of it out of the buffers
  if (spkI2cLock) xSemaphoreTake(spkI2cLock, portMAX_DELAY);
  const bool ended = spkEnd(xp, ok);
  if (spkI2cLock) xSemaphoreGive(spkI2cLock);
  return ended;
}
template <class Expander> static bool spkPlaySamples(Expander &xp, const int16_t *samples, size_t count, bool (*stop)() = nullptr) {
  if (!samples || !count) return false;
  return spkSession(xp, [&](SpkSend &send) { send(samples, count); }, stop);
}
// Plays sound that is still being made: `next(send)` sends what is ready and returns false when there is no more (it may wait a little).
template <class Expander, class Next> static bool spkPlayStream(Expander &xp, Next next, bool (*stop)() = nullptr) {
  return spkSession(xp, [&](SpkSend &send) { while (!(stop && stop()) && next(send)) {} }, stop);
}
// Warning sound `kind` (tones.h).
template <class Expander> static bool spkPlay(Expander &xp, int kind) {
  int n = 0; const Tone *t = warningTones(kind, n); if (!n) return false;
  std::vector<int16_t> s; for (int i = 0; i < n; i++) makeTone(t[i], SPK_PEAK, s);
  return spkPlaySamples(xp, s.data(), s.size());
}
