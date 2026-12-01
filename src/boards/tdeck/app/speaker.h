// Sound is not built for the T-Deck yet: every sound reports that it did not play.
#pragma once
#include <Arduino.h>
#include "pins.h"
#include "../../../tones.h"
static uint8_t spkVolume = 0xBF;
static const int16_t SPK_PEAK = 12000;
static uint32_t spkPlays = 0, spkFails = 0;
template <class Expander> static bool spkPlaySamples(Expander &, const int16_t *, size_t) { return false; }
template <class Expander> static bool spkPlay(Expander &, int) { return false; }
