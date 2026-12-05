// The sounds for a received message, made as 16 kHz 16 bit samples. The robot chirps, the sonar ping and the pager beeps are made here; the
// voice ("You've got packet!") is a recording built into the firmware (src/voice_packet.pcm, made with PicoTTS, the pause before "packet" shortened by hand).
// Plain C++, tested in test/host/test_msgsounds.cpp; tools/make_sound_samples.cpp writes them as .wav files to listen to on a computer.
#pragma once
#include <math.h>
#include <stdint.h>
#include <vector>

// The values of the "message sound" setting.
enum MsgSound : uint8_t { MSND_OFF = 0, MSND_ROBOT = 1, MSND_VOICE = 2, MSND_SONAR = 3, MSND_PAGER = 4, MSND_READ = 5, MSND_COUNT = 6 };   // MSND_READ: the message read aloud (speechtext.h, src/app/tts.cpp)
// The order they are offered in (the saved numbers do not change): the chirps, the speech, the other sounds, then off.
inline int msgSoundNext(int k) {
  static const int ORDER[MSND_COUNT] = {MSND_ROBOT, MSND_READ, MSND_VOICE, MSND_SONAR, MSND_PAGER, MSND_OFF};
  for (int i = 0; i < MSND_COUNT; i++) if (ORDER[i] == k) return ORDER[(i + 1) % MSND_COUNT];
  return MSND_ROBOT;
}
inline const char *msgSoundName(int k) { static const char *N[MSND_COUNT] = {"Off", "Robot chirps", "\"You've got packet!\"", "Sonar ping", "Classic pager", "Text to Speech (read aloud)"}; return (k >= 0 && k < MSND_COUNT) ? N[k] : "?"; }

static const uint32_t MSND_RATE = 16000;

// A glide from one pitch to another with a wobble, 4 ms faded in and out. f0 = f1 = 0: silence.
inline void soundGlide(std::vector<int16_t> &out, float f0, float f1, int ms, float peak, float wobbleHz = 0, float wobble = 0) {
  int n = (int)((uint32_t)ms * MSND_RATE / 1000); float phase = 0; const int fade = 64;
  for (int i = 0; i < n; i++) {
    if (f0 <= 0) { out.push_back(0); continue; }
    float t = (float)i / n, hz = f0 * powf(f1 / f0, t) + wobble * sinf(6.2831853f * wobbleHz * i / MSND_RATE);
    phase += 6.2831853f * hz / MSND_RATE;
    float env = i < fade ? (float)i / fade : (n - 1 - i < fade ? (float)(n - 1 - i) / fade : 1.0f);
    out.push_back((int16_t)lroundf(sinf(phase) * peak * env));
  }
}
// A message sound made by code (not the voice, which is a recording). Samples are appended to `out`. False: no such made sound.
inline bool makeMsgSound(int kind, int16_t peak, std::vector<int16_t> &out) {
  float p = (float)peak;
  if (kind == MSND_ROBOT) {            // our own little robot: swoops, blips and a falling whistle with a wobble
    soundGlide(out, 900, 2600, 110, p); soundGlide(out, 0, 0, 25, 0); soundGlide(out, 3100, 3100, 40, p * 0.8f); soundGlide(out, 0, 0, 20, 0);
    soundGlide(out, 1400, 1400, 45, p); soundGlide(out, 2300, 2300, 45, p); soundGlide(out, 0, 0, 55, 0);
    soundGlide(out, 700, 1900, 170, p, 38, 220); soundGlide(out, 0, 0, 40, 0); soundGlide(out, 2800, 950, 230, p, 24, 150);
    soundGlide(out, 0, 0, 30, 0); soundGlide(out, 1800, 3300, 70, p);
    return true;
  }
  if (kind == MSND_SONAR) {            // one ringing ping that dies away, and its fainter echo
    const int n = MSND_RATE * 13 / 10, echoAt = MSND_RATE * 55 / 100; size_t from = out.size(); out.resize(from + n, 0);
    for (int i = 0; i < n; i++) {
      auto ping = [&](int k, float level) { if (k < 0) return 0.0f; float t = (float)k / MSND_RATE, rise = k < 48 ? (float)k / 48 : 1.0f;
        return level * rise * expf(-t * 7.0f) * (sinf(6.2831853f * 1480 * t) * 0.85f + sinf(6.2831853f * 2960 * t) * 0.15f); };
      float v = ping(i, 1.0f) + ping(i - echoAt, 0.28f);
      if (n - 1 - i < 160) v *= (float)(n - 1 - i) / 160;
      out[from + i] = (int16_t)lroundf(v * p * 0.95f);
    }
    return true;
  }
  if (kind == MSND_PAGER) {            // the old pagers: three quick high beeps, twice
    for (int group = 0; group < 2; group++) {
      for (int b = 0; b < 3; b++) { soundGlide(out, 2730, 2730, 85, p * 0.9f); soundGlide(out, 0, 0, 65, 0); }
      if (!group) soundGlide(out, 0, 0, 230, 0);
    }
    return true;
  }
  return false;
}
