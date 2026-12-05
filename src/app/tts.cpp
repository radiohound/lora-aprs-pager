// Text to speech with PicoTTS (tts.h).
#include <Arduino.h>
#include <esp_task_wdt.h>
#include <esp_heap_caps.h>
#include <atomic>
#include <string>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
extern "C" {
#include "picoapi.h"
}
#include "esp_picorsrc.h"
#include "tts.h"
#include "../speechtext.h"

extern const uint8_t picoTaStart[] asm("_binary_lib_picotts_lang_en_ta_bin_start"), picoTaEnd[] asm("_binary_lib_picotts_lang_en_ta_bin_end");
extern const uint8_t picoSgStart[] asm("_binary_lib_picotts_lang_en_sg_bin_start"), picoSgEnd[] asm("_binary_lib_picotts_lang_en_sg_bin_end");

uint32_t ttsSays = 0, ttsFails = 0, ttsLastMs = 0, ttsLastSamples = 0;
int ttsLetterGap = SPEECH_LETTER_GAP_MS, ttsSenderPause = SPEECH_SENDER_PAUSE_MS;

namespace {
const uint32_t TTS_DEADLINE_MS = 20000;
const size_t PICO_MEM = 1100000;
pico_System sys = nullptr; pico_Resource ta = nullptr, sg = nullptr; pico_Engine engine = nullptr;
bool started = false, startFailed = false;

// The engine reads the voice data where it lies, which must be on a 4 byte boundary; if the firmware's copy is not, it is copied to PSRAM.
const void *aligned(const uint8_t *from, const uint8_t *to) {
  if (!((uintptr_t)from & 3)) return from;
  void *c = heap_caps_aligned_alloc(8, to - from, MALLOC_CAP_SPIRAM); if (c) memcpy(c, from, to - from); return c;
}
bool start() {
  void *mem = heap_caps_aligned_alloc(8, PICO_MEM, MALLOC_CAP_SPIRAM); if (!mem) return false;
  const void *taData = aligned(picoTaStart, picoTaEnd), *sgData = aligned(picoSgStart, picoSgEnd); if (!taData || !sgData) return false;
  static const pico_Char VOICE[] = "v"; pico_Retstring name;
  return pico_initialize(mem, PICO_MEM, &sys) == PICO_OK && esp_pico_loadResource(sys, taData, &ta) == PICO_OK && esp_pico_loadResource(sys, sgData, &sg) == PICO_OK &&
         pico_createVoiceDefinition(sys, VOICE) == PICO_OK &&
         pico_getResourceName(sys, ta, name) == PICO_OK && pico_addResourceToVoiceDefinition(sys, VOICE, (const pico_Char *)name) == PICO_OK &&
         pico_getResourceName(sys, sg, name) == PICO_OK && pico_addResourceToVoiceDefinition(sys, VOICE, (const pico_Char *)name) == PICO_OK &&
         pico_newEngine(sys, VOICE, &engine) == PICO_OK;
}

std::vector<int16_t> raw;                 // room for the longest speech, so it never moves while it is being played
std::string say, sayAfter; int silenceMs = 0; uint32_t startedAt = 0; bool running = false, result = false;
std::atomic<size_t> made{0}; std::atomic<bool> done{true}, stopAsked{false};

// Feeds the text in and takes the sound out, until the text is spoken, the sound is as long as allowed, a stop is asked for, or too much
// time has passed.
bool synthesize(const std::string &words) {
  const char *p = words.c_str(); int left = (int)words.size() + 1; bool cut = false;
  while (left > 0 && !cut) {
    pico_Int16 put = 0; if (pico_putTextUtf8(engine, (const pico_Char *)p, (pico_Int16)left, &put) != PICO_OK) return false;
    p += put; left -= put;
    pico_Status st;
    do {
      int16_t buf[256]; pico_Int16 got = 0, type = 0;
      st = pico_getData(engine, buf, sizeof buf, &got, &type);
      size_t n = got > 0 ? got / 2 : 0, room = SPEECH_MAX_SAMPLES - raw.size(); if (n > room) n = room;
      if (n) { raw.insert(raw.end(), buf, buf + n); made.store(raw.size(), std::memory_order_release); }
      cut = raw.size() >= SPEECH_MAX_SAMPLES || stopAsked.load() || millis() - startedAt > TTS_DEADLINE_MS;
    } while (st == PICO_STEP_BUSY && !cut);
    if (!cut && st != PICO_STEP_IDLE) return false;
  }
  if (cut) pico_resetEngine(engine, PICO_RESET_SOFT);              // what was left unsaid is thrown away
  return true;
}
// What comes before the pause, the silence, and what comes after it (nothing after: just the first).
bool synthesizeAll() {
  if (!synthesize(say)) return false;
  if (sayAfter.empty() || stopAsked.load()) return true;
  size_t n = (size_t)silenceMs * (SPEECH_RATE_HZ / 1000), room = SPEECH_MAX_SAMPLES - raw.size(); if (n > room) n = room;
  if (n) { raw.insert(raw.end(), n, 0); made.store(raw.size(), std::memory_order_release); }
  return raw.size() >= SPEECH_MAX_SAMPLES || synthesize(sayAfter);
}
void work(void *) {
  if (!started && !startFailed) { started = start(); startFailed = !started; }
  if (started) { result = synthesizeAll(); if (!result) pico_resetEngine(engine, PICO_RESET_SOFT); }
  ttsLastMs = millis() - startedAt;
  done.store(true, std::memory_order_release);
  vTaskDelete(nullptr);
}
}  // namespace

bool ttsStart(const char *text) {
  if (!text || !*text || startFailed || running) { ttsFails++; return false; }
  // without enough free memory, no speech rather than a crash
  if (raw.capacity() < SPEECH_MAX_SAMPLES) {
    if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < SPEECH_MAX_SAMPLES * 2 || heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < SPEECH_MAX_SAMPLES * 4 + (started ? 0 : 2700000)) { ttsFails++; return false; }
    raw.reserve(SPEECH_MAX_SAMPLES);
  }
  std::string head, tail; sayAfter.clear(); silenceMs = ttsSenderPause;
  if (SPEECH_REAL_SILENCE && silenceMs > 0 && speechSplit(text, head, tail)) { say = speakMarked(head.c_str(), ttsLetterGap, 0); sayAfter = speakMarked(tail.c_str(), ttsLetterGap, 0); }
  else say = speakMarked(text, ttsLetterGap, ttsSenderPause);
  raw.clear(); startedAt = millis(); result = false; made.store(0); stopAsked.store(false); done.store(false);
  if (xTaskCreatePinnedToCore(work, "tts", 16 * 1024, nullptr, 1, nullptr, 0) != pdPASS) { done.store(true); ttsFails++; return false; }
  running = true; return true;
}
const int16_t *ttsData() { return raw.data(); }
size_t ttsMade() { return made.load(std::memory_order_acquire); }
bool ttsDone() { return done.load(std::memory_order_acquire); }
bool ttsOverdue() { return !ttsDone() && millis() - startedAt > TTS_DEADLINE_MS + 5000; }
bool ttsEnd() {
  if (!running) return false;
  stopAsked.store(true);
  // The task stops by itself; if it is stuck inside the engine, the watchdog is no longer fed and restarts the pager.
  while (!ttsDone()) { if (!ttsOverdue()) esp_task_wdt_reset(); delay(10); }
  running = false; ttsLastSamples = made.load();
  bool ok = result && ttsLastSamples > 0; if (ok) ttsSays++; else ttsFails++;
  return ok;
}
bool ttsSpeak(const char *text, int16_t peak, std::vector<int16_t> &out, uint32_t *ms) {
  if (!ttsStart(text)) return false;
  while (!ttsDone()) { if (!ttsOverdue()) esp_task_wdt_reset(); delay(10); }
  bool ok = ttsEnd(); if (ms) *ms = ttsLastMs;
  if (ok) speechLevel(ttsData(), ttsLastSamples, peak, out);
  return ok;
}
