// The radio's channel: spreading factor, bandwidth and frequency. The limits, the two standard presets, the preamble, and how long a packet
// is on the air. Plain C++, tested in test/host/test_loraparams.cpp.
// Frequency: the pager is the 433 MHz version, so the choice is kept to the 70 cm band, in steps of 2.5 kHz (which includes 433.775, 434.855 and
// 439.9125 MHz). Bandwidth: the usual ones for LoRa APRS and a few narrower; the very narrow ones (under 31 kHz) are left out.
#pragma once
#include <cmath>
#include <cstdint>

static const double LORA_FREQ_MIN = 420.0, LORA_FREQ_MAX = 450.0, LORA_FREQ_STEP_KHZ = 2.5;
static const float LORA_BW_LIST[] = {31.25f, 62.5f, 125.0f, 250.0f, 500.0f};
static const int LORA_BW_COUNT = 5, LORA_SF_MIN = 5, LORA_SF_MAX = 12;

inline int loraBwIndex(double bw) { for (int i = 0; i < LORA_BW_COUNT; i++) if (fabs(bw - LORA_BW_LIST[i]) < 0.01) return i; return -1; }
inline bool loraFreqOk(double mhz) {
  if (!(mhz >= LORA_FREQ_MIN - 1e-9 && mhz <= LORA_FREQ_MAX + 1e-9)) return false;
  double steps = mhz * 1000.0 / LORA_FREQ_STEP_KHZ; return fabs(steps - floor(steps + 0.5)) < 1e-3;       // a whole number of 2.5 kHz steps
}
inline double loraFreqSnap(double mhz) {                                  // the nearest allowed frequency
  double s = floor(mhz * 1000.0 / LORA_FREQ_STEP_KHZ + 0.5) * LORA_FREQ_STEP_KHZ / 1000.0;
  return s < LORA_FREQ_MIN ? LORA_FREQ_MIN : s > LORA_FREQ_MAX ? LORA_FREQ_MAX : s;
}
inline double loraFreqMove(double mhz, int steps, double stepKHz) { return loraFreqSnap(mhz + steps * stepKHz / 1000.0); }

// SF5 and SF6 want a longer preamble (12 symbols, Semtech's advice); the others use the 8 that LoRa APRS stations send.
inline int loraPreamble(int sf) { return sf < 7 ? 12 : 8; }
inline double loraSymbolMs(int sf, double bwKHz) { return (double)(1UL << sf) / bwKHz; }
// Time on the air of one packet: explicit header, CRC on, coding rate 4/5 (as the pager sends), low data rate optimisation when a symbol lasts over 16 ms.
inline double loraAirtimeMs(int sf, double bwKHz, int payloadBytes) {
  double ts = loraSymbolMs(sf, bwKHz); int de = ts > 16.0 ? 1 : 0;
  double num = 8.0 * payloadBytes - 4.0 * sf + 28.0 + 16.0;                 // + CRC, explicit header
  double sym = 8.0 + fmax(ceil(num / (4.0 * (sf - 2 * de))) * 5.0, 0.0);
  double pre = (loraPreamble(sf) + (sf < 7 ? 6.25 : 4.25)) * ts;
  return pre + sym * ts;
}

struct LoraPreset { const char *name; int sf; float bwKHz; double mhz; };
static const LoraPreset LORA_PRESETS[] = {{"SF12 standard", 12, 125.0f, 433.775}, {"SF7 standard", 7, 125.0f, 433.775}};
static const int LORA_PRESET_COUNT = 2;
inline int loraPresetIndex(int sf, double bwKHz, double mhz) {            // -1 = custom
  for (int i = 0; i < LORA_PRESET_COUNT; i++) if (LORA_PRESETS[i].sf == sf && fabs(LORA_PRESETS[i].bwKHz - bwKHz) < 0.01 && fabs(LORA_PRESETS[i].mhz - mhz) < 1e-6) return i;
  return -1;
}
