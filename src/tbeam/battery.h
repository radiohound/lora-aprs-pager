// The battery figure from the pack's voltage (7.4 V, two Li-ion cells). An estimate: the usual resting curve of a cell, so it reads
// low under load and high while charging. Plain C++, host-tested.
#pragma once

static const float BATT_NONE_V = 5.0f;          // below this there is no pack (USB power only)
static const int BATT_LOW_PCT = 15;

// Percent, or -1 when there is no battery.
static inline int battPercent(float pack) {
  if (!(pack >= BATT_NONE_V)) return -1;
  static const float V[] = {3.30f, 3.60f, 3.70f, 3.75f, 3.79f, 3.83f, 3.87f, 3.92f, 3.98f, 4.08f, 4.18f};   // per cell, 0..100 in tens
  const float c = pack / 2;
  if (c <= V[0]) return 0;
  for (int i = 1; i < 11; i++) if (c < V[i]) return (int)(10 * (i - 1) + 10 * (c - V[i - 1]) / (V[i] - V[i - 1]) + 0.5f);
  return 100;
}
// The home screen's top right: time and battery take turns of 5 s. A low battery stays, blinking by the second.
enum BattShow { SHOW_TIME, SHOW_BATT, SHOW_NOTHING };
static inline BattShow battShow(int pct, unsigned long ms) {
  if (pct < 0) return SHOW_TIME;
  if (pct <= BATT_LOW_PCT) return (ms / 1000) % 2 ? SHOW_NOTHING : SHOW_BATT;
  return (ms / 5000) % 2 ? SHOW_BATT : SHOW_TIME;
}
