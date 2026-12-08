// The T-Deck's microphone (an ES7210 chip, four channels in TDM mode, as LilyGO's own code reads it) and its keys in raw mode, for LoRa Voice.
// The chip must be read in TDM mode with all four inputs on; the two real
// microphones are the first two channels in memory. Raw mode (the keyboard's command 0x03) makes every keyboard read return the key matrix as it
// is now, so a held key can be told from a pressed one; it keeps the keyboard processor awake, so it is on only for the call.
#pragma once
#include <driver/i2s.h>
#include <Wire.h>
#include "../kbproto.h"
namespace vmic {
static const int MIC_MCLK = 48, MIC_BCLK = 47, MIC_WS = 21, MIC_DIN = 14;
static const uint8_t ES7210 = 0x40;
static const int RATE = 16000;                       // what the microphone chip delivers; the voice codec wants 8000
static bool esW(uint8_t reg, uint8_t v) { Wire.beginTransmission(ES7210); Wire.write(reg); Wire.write(v); return Wire.endTransmission() == 0; }
static int esR(uint8_t reg) { Wire.beginTransmission(ES7210); Wire.write(reg); if (Wire.endTransmission(false) != 0) return -1; if (Wire.requestFrom((int)ES7210, 1) != 1) return -1; return Wire.read(); }
static bool esU(uint8_t reg, uint8_t mask, uint8_t v) { int r = esR(reg); if (r < 0) return false; return esW(reg, (uint8_t)((r & ~mask) | (v & mask))); }

static int micSel = 3, gainStep = 6, slot = 0;     // (micSel and slot are no longer used)       // input 1..4, gain = 3 dB x step (0..10), slot 0 = left, 1 = right
static bool lossOn = false;
static int volDb = 0;                                  // speaker volume in dB (keys n quieter, b louder), applied to the samples; 0 = as recorded

// The ES7210 as Espressif's driver (Apache-2.0, as in LilyGO's library) sets it up in slave mode: we supply MCLK (256 x 16 kHz), BCLK and WS.
static bool esSelect() {
  // As LilyGO's own T-Deck code does it: TDM mode (register 0x12 = 0x02) with the inputs enabled; the four channels come in four 16 bit slots of
  // each frame. All four are enabled here, and the program picks one by its slot (key m). (Two-slot mode gave a real sample only on every second
  // frame, the others zero.)
  bool ok = true;
  ok &= esU(0x01, 0x1F, 0x00); ok &= esW(0x4B, 0x00); ok &= esW(0x4C, 0x00);
  for (int i = 0; i < 4; i++) { ok &= esU(0x43 + i, 0x10, 0x10); ok &= esU(0x43 + i, 0x0F, (uint8_t)gainStep); }
  ok &= esW(0x12, 0x02);
  return ok;
}
static bool esStart() {
  bool ok = true;
  ok &= esW(0x00, 0xFF); ok &= esW(0x00, 0x41); ok &= esW(0x01, 0x3F);
  ok &= esW(0x09, 0x30); ok &= esW(0x0A, 0x30);
  ok &= esW(0x23, 0x2A); ok &= esW(0x22, 0x0A); ok &= esW(0x20, 0x0A); ok &= esW(0x21, 0x2A);
  ok &= esU(0x08, 0x01, 0x00);                       // slave mode
  ok &= esW(0x40, 0x43); ok &= esW(0x41, 0x70); ok &= esW(0x42, 0x70);
  ok &= esW(0x07, 0x20); ok &= esW(0x02, 0xC1);
  ok &= esSelect();
  const int off = esR(0x01);
  ok &= esU(0x11, 0xFC, 0x00);                       // I2S format
  ok &= esU(0x11, 0xE0, 0x60);                       // 16 bits
  ok &= esW(0x01, (uint8_t)(off < 0 ? 0 : off)); ok &= esW(0x06, 0x00); ok &= esW(0x40, 0x43);
  for (int r = 0x47; r <= 0x4A; r++) ok &= esW(r, 0x08);
  ok &= esSelect();
  ok &= esW(0x40, 0x43); ok &= esW(0x00, 0x71); ok &= esW(0x00, 0x41);
  return ok;
}
static int cfgRate = RATE, cfgBits = 32, cfgFmt = 0, cfgMult = 256, cfgApll = 0, cfgChan = 0;   // test settings (serial C command)
static bool micI2s() {
  i2s_config_t c = {};
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX); c.sample_rate = cfgRate;
  c.bits_per_sample = cfgBits == 32 ? I2S_BITS_PER_SAMPLE_32BIT : I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format = cfgChan ? I2S_CHANNEL_FMT_ONLY_LEFT : I2S_CHANNEL_FMT_RIGHT_LEFT;
  c.communication_format = cfgFmt == 1 ? I2S_COMM_FORMAT_STAND_MSB : I2S_COMM_FORMAT_STAND_I2S; c.dma_buf_count = 8; c.dma_buf_len = 256;
  c.use_apll = cfgApll != 0; c.fixed_mclk = cfgRate * cfgMult; c.mclk_multiple = cfgMult == 384 ? I2S_MCLK_MULTIPLE_384 : I2S_MCLK_MULTIPLE_256;
  if (i2s_driver_install(I2S_NUM_1, &c, 0, nullptr) != ESP_OK) return false;
  i2s_pin_config_t p = {}; p.mck_io_num = MIC_MCLK; p.bck_io_num = MIC_BCLK; p.ws_io_num = MIC_WS; p.data_out_num = I2S_PIN_NO_CHANGE; p.data_in_num = MIC_DIN;
  return i2s_set_pin(I2S_NUM_1, &p) == ESP_OK;
}


// One block from the microphone: BLK frames of four 16 bit channels (two 32 bit words per frame). Gives the chosen channel (slot) at 16 kHz in mono[]
// and the RMS of all four. A 32 bit word holds two slots, the first one sent in its upper half, so in memory a frame is slot1, slot0, slot3, slot2;
// LilyGO's order of the four channels in the slots is MIC1, MIC3, MIC2, MIC4.
static const int BLK = 256;
static int chosen = 0;                               // 0..3: which memory position is used as the voice (key m)
static float chanRms[4];
static bool readBlock(int16_t *mono, float *rms4) {
  static int16_t st[BLK * 4]; size_t got = 0;
  if (i2s_read(I2S_NUM_1, st, sizeof st, &got, pdMS_TO_TICKS(500)) != ESP_OK || got != sizeof st) return false;
  double sum[4] = {0, 0, 0, 0}, sq[4] = {0, 0, 0, 0};
  for (int i = 0; i < BLK; i++) for (int c = 0; c < 4; c++) { float v = st[4 * i + c]; sum[c] += v; sq[c] += v * v; }
  for (int c = 0; c < 4; c++) { double mean = sum[c] / BLK; double var = sq[c] / BLK - mean * mean; rms4[c] = sqrtf(var > 0 ? var : 0); }
  const double mean = sum[chosen] / BLK;
  for (int i = 0; i < BLK; i++) mono[i] = (int16_t)constrain((int)(st[4 * i + chosen] - mean), -32768, 32767);
  return true;
}

static const char *CH_NAME[4] = {"A", "B", "C", "D"};              // memory positions 0..3 of a frame (see readBlock)

// A live converter always shows a little noise; samples that are exactly zero in both slots mean it is not delivering anything.
static bool micAlive() {
  int16_t m[BLK]; float rr[4];
  for (int i = 0; i < 4; i++) { if (!readBlock(m, rr)) return false; if (rr[0] + rr[1] + rr[2] + rr[3] > 0.01f) return true; }
  return false;
}
// Start the microphone, and if it is silent, write the settings again, then restart the chip and the clock, a few times.
static bool micEnsure() {
  bool ok = micI2s(); delay(50); ok &= esStart();
  for (int tries = 1; tries <= 6; tries++) {
    delay(120); esSelect(); delay(120);                       // the settings again, once the chip's own reset is over
    if (micAlive()) { Serial.printf("microphone alive after %d tries\n", tries); return true; }
    Serial.printf("microphone silent (try %d): restarting it\n", tries);
    i2s_driver_uninstall(I2S_NUM_1); delay(80); micI2s(); delay(80); esStart();
  }
  return false;
}



static void esStop() { esW(0x47, 0xFF); esW(0x48, 0xFF); esW(0x49, 0xFF); esW(0x4A, 0xFF); esW(0x4B, 0xFF); esW(0x4C, 0xFF); esW(0x40, 0xC0); esW(0x01, 0x7F); esW(0x06, 0x07); }
static bool kbRaw = false;
}  // namespace vmic

static bool vmStart(int gainDb) {
  vmic::gainStep = constrain(gainDb / 3, 0, 10);
  if (!vmic::micEnsure()) return false;
  int16_t m[vmic::BLK]; for (int i = 0; i < 12; i++) if (!vmic::readBlock(m, vmic::chanRms)) return false;        // what built up while it was not read
  return true;
}
static void vmStop() { i2s_driver_uninstall(I2S_NUM_1); vmic::esStop(); }
static bool vmBlock(int16_t *m256) { return vmic::readBlock(m256, vmic::chanRms); }
struct VmKeys { bool space = false, back = false, enter = false; };
static uint32_t vmKeysOkAt = 0;                    // when the keyboard chip last answered a read (the voice session ends itself if it stops answering)
static bool vmKeysStart() {
  for (int i = 0; i < 700 && !vmic::kbRaw; i++) { Wire.beginTransmission(KB_I2C_ADDR); Wire.write(KB_CMD_RAW); vmic::kbRaw = Wire.endTransmission() == 0; if (!vmic::kbRaw) delay(5); }     // it may be asleep: it answers only for a moment once a second, so look often
  return vmic::kbRaw;
}
static void vmKeysStop() { if (vmic::kbRaw) { Wire.beginTransmission(KB_I2C_ADDR); Wire.write(KB_CMD_KEYS); Wire.endTransmission(); vmic::kbRaw = false; } }
static void vmKeysPoll(VmKeys &k) {                // space is column 0 row 5, Enter column 3 row 3, Backspace column 4 row 3 (tdeck_keyboard/main.cpp); the trackball press counts as space
  if (vmic::kbRaw) { uint8_t b[5]; if (Wire.requestFrom((uint8_t)KB_I2C_ADDR, (uint8_t)5) == 5) { for (int i = 0; i < 5; i++) b[i] = Wire.read(); k.space = (b[0] & 0x20) != 0; k.enter = (b[3] & 0x08) != 0; k.back = (b[4] & 0x08) != 0; vmKeysOkAt = millis(); }
    else k.space = false; }                        // no answer: never go on with a space press that was only remembered
  if (ballPressed()) k.space = true;
}
