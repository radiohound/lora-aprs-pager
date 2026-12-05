// Speech played in the background: the speech is made on one task (tts.cpp) and played on another, so the pager's loop goes on reading the
// GPS, drawing the map, listening to the radio and taking keys while it talks. The speaker is brought up and put down by the loop (it shares
// the I2C bus); the playing task only feeds samples. Included once, by app.cpp, after speaker.h, tts.h and speechtext.h.
#pragma once
#include <atomic>

static bool speechOn = false;                  // from the moment speech is asked for until the speaker is down again
static bool speechSpeakerUp = false;
static std::atomic<bool> speechPlayed{false}, speechStopAsked{false};
static bool speechSoundOk = true;
static uint32_t speechAskedAt = 0, speechFirstAt = 0, speechWaits = 0;
static std::string speechWords;
#ifdef BOARD_TDECK
static const int16_t *clipData = nullptr; static size_t clipCount = 0;     // a recorded sound played the same way as speech (the start-up sound)
static void clipTask(void *) {
  SpkSend send(speechSoundOk); send.feedDog = false;
  send(nullptr, 960);
  for (size_t at = 0; at < clipCount && !speechStopAsked.load() && speechSoundOk; at += 512) send(clipData + at, clipCount - at < 512 ? clipCount - at : 512);
  if (!speechStopAsked.load()) { send(nullptr, 960); vTaskDelay(pdMS_TO_TICKS(120)); }
  speechPlayed.store(true);
  vTaskDelete(nullptr);
}
#endif

static void speechTask(void *) {
  SpkSend send(speechSoundOk); send.feedDog = false;
  static int16_t piece[512]; size_t played = 0;
  send(nullptr, 960);
  while (!speechStopAsked.load() && speechSoundOk) {
    bool finished = ttsDone(); size_t have = ttsMade();                    // in this order: after "done" nothing more is added
    if (played < have) { size_t n = have - played; if (n > 512) n = 512; speechScale(ttsData() + played, n, SPK_PEAK, piece); send(piece, n); played += n; }
    else if (finished) break;
    else { speechWaits++; vTaskDelay(pdMS_TO_TICKS(5)); }                   // the speaker is silent while it waits for the engine
  }
  if (!speechStopAsked.load()) { send(nullptr, 960); vTaskDelay(pdMS_TO_TICKS(120)); }   // let the last of it out of the buffers
  speechPlayed.store(true);
  vTaskDelete(nullptr);
}
// Puts everything away. Also stops speech that is still being made or played; safe to call when nothing is.
template <class Expander> static void speechFinish(Expander &xp, bool stopped) {
  if (!speechOn) return;
  speechStopAsked.store(true);
  if (speechSpeakerUp) { while (!speechPlayed.load()) { delay(5); esp_task_wdt_reset(); } spkEnd(xp, speechSoundOk); speechSpeakerUp = false; }
#ifdef BOARD_TDECK
  if (clipData) { clipData = nullptr; speechOn = false; return; }
#endif
  bool made = ttsEnd();
  speechOn = false;
  Serial.printf("tts: \"%s\" %s, first sound after %lu ms, made %.1f s in %lu ms, waited for the engine %lu times%s\n", speechWords.c_str(), made ? "said" : "FAILED",
                (unsigned long)speechFirstAt, made ? ttsLastSamples / 16000.0 : 0.0, (unsigned long)ttsLastMs, (unsigned long)speechWaits, stopped ? ", stopped" : "");
}
// Begins to say `text` and returns at once. false: no speech (the caller may chirp instead). Speech already going is stopped first.
template <class Expander> static bool speechBegin(Expander &xp, const std::string &text) {
  speechFinish(xp, true);
  if (!ttsStart(text.c_str())) return false;
  speechWords = text; speechAskedAt = millis(); speechFirstAt = 0; speechWaits = 0; speechSoundOk = true; speechPlayed.store(false); speechStopAsked.store(false);
  speechOn = true;
  return true;
}
#ifdef BOARD_TDECK
// Begins to play recorded samples (they must stay where they are) and returns at once. Anything else that takes the speaker stops them.
template <class Expander> static bool clipBegin(Expander &xp, const int16_t *samples, size_t count) {
  speechFinish(xp, true);
  if (!count || !spkBegin(xp)) return false;
  clipData = samples; clipCount = count; speechSoundOk = true; speechPlayed.store(false); speechStopAsked.store(false);
  speechOn = true; speechSpeakerUp = true;
  if (xTaskCreatePinnedToCore(clipTask, "clip", 4 * 1024, nullptr, 3, nullptr, 0) != pdPASS) { speechPlayed.store(true); speechFinish(xp, false); return false; }
  return true;
}
#endif
// Every pass of the loop. Returns false when speech that was asked for could not be made or played.
template <class Expander> static bool speechPoll(Expander &xp) {
  if (!speechOn) return true;
#ifdef BOARD_TDECK
  if (clipData) { if (speechPlayed.load()) speechFinish(xp, false); return true; }
#endif
  if (!speechSpeakerUp) {
    if (!ttsDone() && ttsMade() < SPEECH_LEAD) { if (ttsOverdue()) speechFinish(xp, true); return true; }   // (ttsEnd then waits, and the watchdog acts)
    if (!ttsMade() || !spkBegin(xp)) { speechFinish(xp, false); return false; }
    speechSpeakerUp = true; speechFirstAt = millis() - speechAskedAt;
    if (xTaskCreatePinnedToCore(speechTask, "say", 4 * 1024, nullptr, 3, nullptr, 0) != pdPASS) { speechPlayed.store(true); speechFinish(xp, false); return false; }
    return true;
  }
  if (speechPlayed.load() || ttsOverdue()) speechFinish(xp, false);
  return true;
}
