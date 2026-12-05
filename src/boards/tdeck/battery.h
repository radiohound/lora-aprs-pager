// The T-Deck has no fuel gauge: only the voltage, on a pin through a divider by 2. The percentage is an ESTIMATE from that voltage, using a
// usual curve for a one-cell lithium battery under a light load (not measured on this battery). With USB connected the pin reads about 4.8 V,
// which says nothing about the battery: then it is "on USB", and the last estimate is kept. Plain C++, tested in
// test/host/test_tdeckbattery.cpp.
#pragma once

static const int TDECK_USB_MV = 4400;       // above any lithium cell's voltage: the USB supply (4.80 V seen on a T-Deck; 4.07 to 4.14 V unplugged)
static const int TDECK_NONE_MV = 2500;      // below this there is no sensible reading

inline int cellPercent(int mv) {
  static const int MV[] = {3300, 3500, 3600, 3700, 3750, 3790, 3830, 3870, 3920, 3980, 4060, 4150};
  static const int PC[] = {0, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
  const int n = sizeof MV / sizeof MV[0];
  if (mv <= MV[0]) return 0;
  for (int i = 1; i < n; i++) if (mv <= MV[i]) return PC[i - 1] + (PC[i] - PC[i - 1]) * (mv - MV[i - 1]) / (MV[i] - MV[i - 1]);
  return 100;
}

struct TDeckBattery {
  bool usb = false;
  int mv = 0;                               // the battery's voltage, smoothed; 0 = not known now (on USB, or no reading)
  int pct = -1;                             // -1 = never known since the start
  void feed(int reading) {
    usb = reading >= TDECK_USB_MV;
    if (usb || reading < TDECK_NONE_MV) { mv = 0; return; }
    mv = mv ? (mv * 3 + reading + 2) / 4 : reading;        // a short load, such as the screen or the speaker, hardly moves the figure
    pct = cellPercent(mv);
  }
};
