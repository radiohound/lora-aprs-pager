// The pager's microphone (the ES8311 sound chip, as LilyGO's es8311.c sets it up) and its keys, for LoRa Voice.
// The microphone is the speaker's start-up (speaker.h, spkCodecOn) with the chip's microphone data output on (register 0x0A = 0x0C) and the microphone
// gain set (register 0x16, 6 dB a step); the sound goes in over I2S port 0, which the speaker also uses, so the two are never on at the same time.
// The keys report presses and releases (the TCA8418), so a held SPACE is plain.
#pragma once
#include <driver/i2s.h>
static int vmGain = 3; static bool vmRunning = false;
static bool vmStart(int gainDb) {
  vmGain = constrain(gainDb / 6, 0, 7);
  i2s_config_t c = {};
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX); c.sample_rate = 16000; c.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT; c.communication_format = I2S_COMM_FORMAT_STAND_I2S; c.dma_buf_count = 8; c.dma_buf_len = 256;
  c.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  if (i2s_driver_install(I2S_NUM_0, &c, 0, nullptr) != ESP_OK) return false;
  i2s_pin_config_t p = {}; p.mck_io_num = SPK_MCLK; p.bck_io_num = SPK_BCLK; p.ws_io_num = SPK_WS; p.data_out_num = I2S_PIN_NO_CHANGE; p.data_in_num = SPK_DIN;
  if (i2s_set_pin(I2S_NUM_0, &p) != ESP_OK) { i2s_driver_uninstall(I2S_NUM_0); return false; }
  delay(5);
  int bad = spkCodecOn();                            // the playback start-up (the amplifier stays off)...
  bad += !spkWrite(0x0A, 0x0C);                      // ...and the microphone data output on
  bad += !spkWrite(0x16, (uint8_t)vmGain);
  vmRunning = bad == 0;
  if (!vmRunning) { spkCodecOff(); i2s_driver_uninstall(I2S_NUM_0); return false; }
  int16_t st[512]; size_t got = 0; for (int i = 0; i < 6; i++) i2s_read(I2S_NUM_0, st, sizeof st, &got, pdMS_TO_TICKS(200));      // let the first blocks go
  return true;
}
static void vmStop() {
  if (!vmRunning) return;
  spkCodecOff(); i2s_driver_uninstall(I2S_NUM_0);
  for (int pin : {SPK_MCLK, SPK_BCLK, SPK_WS, SPK_DOUT, SPK_DIN}) pinMode(pin, INPUT);
  vmRunning = false;
}
static bool vmBlock(int16_t *m256) {                 // 256 mono samples (the left slot, the average taken out)
  static int16_t st[512]; size_t got = 0;
  if (i2s_read(I2S_NUM_0, st, sizeof st, &got, pdMS_TO_TICKS(500)) != ESP_OK || got != sizeof st) return false;
  double sum = 0; for (int i = 0; i < 256; i++) sum += st[2 * i];
  const float mean = sum / 256;
  for (int i = 0; i < 256; i++) m256[i] = (int16_t)constrain((int)(st[2 * i] - mean), -32768, 32767);
  return true;
}
struct VmKeys { bool space = false, back = false, enter = false; };
static bool vmKeysStart() { return true; }
static void vmKeysStop() {}
static void vmKeysPoll(VmKeys &k) {                  // press: bit 7 set; release: clear. Keeps what it saw between calls (k is the caller's state)
  uint8_t e = keys.poll();
  if (!e) return;
  const uint8_t code = e & 0x7F; const bool down = (e & 0x80) != 0;
  if (code == KEY_SPACE) k.space = down; else if (code == KEY_BACKSPACE) k.back = down; else if (code == KEY_ENTER) k.enter = down;
}
