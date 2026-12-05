// When the T-Deck's processor may light-sleep between events. Plain C++, tested in test/host/test_sleeprule.cpp.
#pragma once

struct SleepFacts {
  bool screenOff, onBattery, radioOk, gpsAsleep, speaking, soundWaiting, setup, demo, transmitting, packetWaiting, keyQueued, ballPressed;
};
// Only with the screen dark on battery and nothing in hand. Not while the GPS is awake: its sentences arrive all the time and would be lost.
// Not with USB there: the USB link does not survive sleep.
inline bool tdeckMaySleep(const SleepFacts &f) {
  return f.screenOff && f.onBattery && f.radioOk && f.gpsAsleep && !f.speaking && !f.soundWaiting && !f.setup && !f.demo && !f.transmitting
      && !f.packetWaiting && !f.keyQueued && !f.ballPressed;
}
