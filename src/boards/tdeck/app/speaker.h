// The T-Deck's speaker: a MAX98357A amplifier fed over I2S, powered with everything else (boardPowerOn). It has nothing to set up over I2C.
// The I2S pins are the ones the CA2RXU firmware uses on this board. Between sounds the pins are held low, with no clock.
#pragma once
#include <Arduino.h>
#include <driver/i2s.h>
#include "pins.h"
#include "../../../tones.h"
#include "../spkgain.h"

static const int SPK_BCLK = 7, SPK_WS = 5, SPK_DOUT = 6;
static uint8_t spkVolume = 0xBF;                            // levels.h: 0xBF = 0 dB, each count 0.5 dB (applied to the samples, spkgain.h)
static int32_t spkGain = 256;
static const int16_t SPK_PEAK = 12000;
static uint32_t spkPlays = 0, spkFails = 0;

static void spkPinsLow() { for (int pin : {SPK_BCLK, SPK_WS, SPK_DOUT}) { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); } }
template <class Expander> static bool spkEnd(Expander &, bool ok) {
  i2s_driver_uninstall(I2S_NUM_0); spkPinsLow();
  if (ok) spkPlays++; else spkFails++;
  return ok;
}
template <class Expander> static bool spkBegin(Expander &xp) {
  spkGain = spkGain256(spkVolume);
  i2s_config_t c = {};
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX); c.sample_rate = TONE_RATE; c.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT; c.communication_format = I2S_COMM_FORMAT_STAND_I2S; c.dma_buf_count = 6; c.dma_buf_len = 256;
  c.tx_desc_auto_clear = true;
  if (i2s_driver_install(I2S_NUM_0, &c, 0, nullptr) != ESP_OK) { spkFails++; return false; }
  i2s_pin_config_t p = {}; p.mck_io_num = I2S_PIN_NO_CHANGE; p.bck_io_num = SPK_BCLK; p.ws_io_num = SPK_WS; p.data_out_num = SPK_DOUT; p.data_in_num = I2S_PIN_NO_CHANGE;
  if (i2s_set_pin(I2S_NUM_0, &p) != ESP_OK) { spkEnd(xp, false); return false; }
  delay(5);
  return true;
}
#define SPK_SAMPLE(v) spkScaled((v), spkGain)
#include "../../../spkplay.h"
