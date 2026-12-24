// When the fan runs and when the transmit power is held back, from the board thermistor. Plain C++, host-tested.
// The fan only runs at full speed (lower PWM duty did not turn it), so it is on or off. The limits are judgment figures: where the
// thermistor sits relative to the amplifier is not documented.
#pragma once

static const float FAN_ON_C = 45, FAN_OFF_C = 40;        // the gap stops it switching on and off around one figure
static const float HOT_ON_C = 65, HOT_OFF_C = 60;        // above this, High is sent as Medium

struct Thermal { bool fan = false, hot = false; };

// A reading that makes no sense (NAN) leaves things as they were.
static inline void thermalStep(Thermal &t, float c) {
  if (c != c) return;
  if (c >= FAN_ON_C) t.fan = true; else if (c <= FAN_OFF_C) t.fan = false;
  if (c >= HOT_ON_C) t.hot = true; else if (c <= HOT_OFF_C) t.hot = false;
}
// Power level 0 Low, 1 Medium, 2 High: what to send with now.
static inline int thermalLevel(const Thermal &t, int level) { return t.hot && level > 1 ? 1 : level; }
