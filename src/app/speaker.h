// The speaker: an ES8311 sound chip (I2C 0x18, sound data over I2S) and an amplifier switched by the I/O expander. Everything is set up to
// play one sound and is then put away again: the amplifier off, the sound chip suspended, the I2S pins left floating as they are when the
// application never touches them (pulling them cost about 0.2 mA in the leak test). The call returns when the sound has been played.
// The chip's register values follow es8311.c in LilyGO's LilyGoLib (from Espressif's esp_codec_dev, SPDX Apache-2.0, (c) 2023 Espressif
// Systems), for playback only: 16 kHz, 16 bit, the processor supplying a 4.096 MHz master clock.
#pragma once
#include <Wire.h>
#include <driver/i2s.h>
#include <esp_task_wdt.h>
#include "../tones.h"
#include "../pins.h"

static const int SPK_MCLK = 10, SPK_BCLK = 11, SPK_WS = 18, SPK_DOUT = 45, SPK_DIN = 17;   // LilyGO's pin map
static uint8_t spkVolume = 0xBF;                            // the sound chip's volume register (levels.h): 0xBF = 0 dB, each count 0.5 dB
static const int16_t SPK_PEAK = 12000;                      // how high the samples swing (32767 is the most)
static uint32_t spkPlays = 0, spkFails = 0;

static bool spkWrite(uint8_t reg, uint8_t v) { Wire.beginTransmission(ADDR_ES8311); Wire.write(reg); Wire.write(v); return Wire.endTransmission() == 0; }
static int spkWriteAll(const uint8_t (*seq)[2], size_t n) { int bad = 0; for (size_t i = 0; i < n; i++) if (!spkWrite(seq[i][0], seq[i][1])) bad++; return bad; }
static int spkCodecOn() {                                   // LilyGoLib's open, sample rate, start, volume, unmute. Returns the writes not answered.
  static const uint8_t SEQ[][2] = {
    {0x44, 0x08}, {0x44, 0x08}, {0x01, 0x30}, {0x02, 0x00}, {0x03, 0x10}, {0x16, 0x24}, {0x04, 0x10}, {0x05, 0x00}, {0x0B, 0x00}, {0x0C, 0x00},
    {0x10, 0x1F}, {0x11, 0x7F}, {0x00, 0x80}, {0x01, 0x3F}, {0x06, 0x00}, {0x13, 0x10}, {0x1B, 0x0A}, {0x1C, 0x6A}, {0x44, 0x08},
    {0x09, 0x0C}, {0x0A, 0x0C},                                                                          // 16 bit, I2S format
    {0x02, 0x00}, {0x05, 0x00}, {0x03, 0x10}, {0x04, 0x20}, {0x07, 0x00}, {0x08, 0xFF}, {0x06, 0x03},    // 4.096 MHz to 16 kHz
    {0x00, 0x80}, {0x01, 0x3F}, {0x09, 0x0C}, {0x0A, 0x4C}, {0x17, 0xBF}, {0x0E, 0x02}, {0x12, 0x00}, {0x14, 0x1A}, {0x0D, 0x01},   // start: playback only
    {0x15, 0x40}, {0x37, 0x08}, {0x45, 0x00}};
  int bad = spkWriteAll(SEQ, sizeof SEQ / sizeof SEQ[0]);
  if (!spkWrite(0x32, spkVolume)) bad++;                     // volume, then unmute
  if (!spkWrite(0x31, 0x00)) bad++;
  return bad;
}
static int spkCodecOff() {                                  // LilyGoLib's es8311_suspend(), same registers in the same order
  static const uint8_t SEQ[][2] = {{0x32, 0x00}, {0x17, 0x00}, {0x0E, 0xFF}, {0x12, 0x02}, {0x14, 0x00}, {0x0D, 0xFA}, {0x15, 0x00}, {0x02, 0x10},
                                   {0x00, 0x00}, {0x00, 0x1F}, {0x01, 0x30}, {0x01, 0x00}, {0x45, 0x00}, {0x0D, 0xFC}, {0x02, 0x00}};
  return spkWriteAll(SEQ, sizeof SEQ / sizeof SEQ[0]);
}
// Plays 16 kHz 16 bit mono samples. The processor must be at 80 MHz or more (the sound clock needs it). false = something did not answer.
// Hands samples to the sound hardware, a piece at a time (left and right together); from == nullptr: n samples of silence.
struct SpkSend {
  bool &ok; bool (*stop)() = nullptr; bool feedDog = true;      // feedDog: false on a task the watchdog does not watch
  SpkSend(bool &okRef) : ok(okRef) {}
  void operator()(const int16_t *from, size_t n) {
    static int16_t both[512];
      while (ok && n) {
        if (feedDog) esp_task_wdt_reset();                     // long sounds must not look like a stuck pager
        if (from && stop && stop()) return;
        size_t k = n < 256 ? n : 256;
        for (size_t i = 0; i < k; i++) both[2 * i] = both[2 * i + 1] = from ? from[i] : 0;
        size_t done = 0; ok = i2s_write(I2S_NUM_0, both, k * 4, &done, pdMS_TO_TICKS(2000)) == ESP_OK && done == k * 4;
        if (from) from += k;
        n -= k;
      }
  }
};
static void (*spkBeforeUse)() = nullptr;          // called before any other sound takes the speaker (speech playing in the background stops)
// Brings the speaker up (16 kHz); false: it did not start or did not answer. spkEnd must follow a spkBegin that returned true.
template <class Expander> static bool spkEnd(Expander &xp, bool ok) {
  xp.output(XP_AMP_EN, LOW); xp.input(XP_AMP_EN);               // back as the application otherwise leaves it: pulled down by the board, off
  spkCodecOff();
  i2s_driver_uninstall(I2S_NUM_0);
  for (int pin : {SPK_MCLK, SPK_BCLK, SPK_WS, SPK_DOUT, SPK_DIN}) pinMode(pin, INPUT);
  if (ok) spkPlays++; else spkFails++;
  return ok;
}
template <class Expander> static bool spkBegin(Expander &xp) {
  i2s_config_t c = {};
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX); c.sample_rate = TONE_RATE; c.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT; c.communication_format = I2S_COMM_FORMAT_STAND_I2S; c.dma_buf_count = 6; c.dma_buf_len = 256;
  c.tx_desc_auto_clear = true; c.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  if (i2s_driver_install(I2S_NUM_0, &c, 0, nullptr) != ESP_OK) { spkFails++; return false; }
  i2s_pin_config_t p = {}; p.mck_io_num = SPK_MCLK; p.bck_io_num = SPK_BCLK; p.ws_io_num = SPK_WS; p.data_out_num = SPK_DOUT; p.data_in_num = I2S_PIN_NO_CHANGE;
  if (i2s_set_pin(I2S_NUM_0, &p) != ESP_OK) { spkEnd(xp, false); return false; }
  delay(5);
  if (spkCodecOn() != 0) { spkEnd(xp, false); return false; }
  xp.output(XP_AMP_EN, HIGH); delay(30);
  return true;
}
template <class Expander, class Body> static bool spkSession(Expander &xp, Body body, bool (*stop)()) {
  if (spkBeforeUse) spkBeforeUse();
  if (!spkBegin(xp)) return false;
  bool ok = true; SpkSend send(ok); send.stop = stop;
  send(nullptr, 960); body(send); send(nullptr, 960);           // a little silence before and after, so nothing is cut off
  delay(120);                                                   // let the last of it out of the buffers
  return spkEnd(xp, ok);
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
