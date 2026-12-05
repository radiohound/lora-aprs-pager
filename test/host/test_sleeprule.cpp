#include <assert.h>
#include <stdio.h>
#include "boards/tdeck/sleeprule.h"

int main() {
  const SleepFacts quiet = {true, true, true, true, false, false, false, false, false, false, false, false};
  assert(tdeckMaySleep(quiet));
  bool SleepFacts::*need[] = {&SleepFacts::screenOff, &SleepFacts::onBattery, &SleepFacts::radioOk, &SleepFacts::gpsAsleep};
  for (auto m : need) { SleepFacts f = quiet; f.*m = false; assert(!tdeckMaySleep(f)); }
  bool SleepFacts::*busy[] = {&SleepFacts::speaking, &SleepFacts::soundWaiting, &SleepFacts::setup, &SleepFacts::demo, &SleepFacts::transmitting,
                              &SleepFacts::packetWaiting, &SleepFacts::keyQueued, &SleepFacts::ballPressed};
  for (auto m : busy) { SleepFacts f = quiet; f.*m = true; assert(!tdeckMaySleep(f)); }
  puts("sleeprule ok");
}
