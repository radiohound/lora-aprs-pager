// Text to speech on the pager: PicoTTS (SVOX Pico, Apache 2.0, in lib/picotts), American English voice, its data built into the firmware.
#pragma once
#include <stdint.h>
#include <vector>

// Speaks `text` into 16 kHz 16 bit mono samples, appended to `out`, with their peak at `peak` (ready for spkPlaySamples, speaker.h).
// The first call also starts the engine and takes about 1.1 MB of PSRAM, which is kept. The work is done on a task of its own; this call
// waits for it, keeping the watchdog fed. The sound never exceeds SPEECH_MAX_S. false: the engine could not start or made no sound.
bool ttsSpeak(const char *text, int16_t peak, std::vector<int16_t> &out, uint32_t *ms = nullptr);
// The same in pieces, so that playing can begin while the rest is being made. ttsStart begins (false: no speech); ttsMade() samples of
// ttsData() are ready (as the engine made them: speechScale in speechtext.h) and grow until ttsDone(); ttsEnd() stops the work if it is still
// going and must be called before the next ttsStart. The data stays where it is until then.
bool ttsStart(const char *text);
const int16_t *ttsData();
size_t ttsMade();
bool ttsDone();
bool ttsOverdue();                        // the engine should long have finished: stop feeding the watchdog
bool ttsEnd();                            // true if speech was made
extern int ttsSenderPause;                // pause after the sender's call sign, ms; USB command A<letter ms>,<this> tries another
extern int ttsLetterGap;                  // pause between call sign letters, ms (speechtext.h); USB command A<n> tries another, not saved
// Counters for the serial "N0" report.
extern uint32_t ttsSays, ttsFails, ttsLastMs, ttsLastSamples;
