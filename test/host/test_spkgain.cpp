#include <assert.h>
#include <stdio.h>
#include "boards/tdeck/spkgain.h"
#include "levels.h"

int main() {
  assert(spkGain256(volumeRegister(VOLUME_DEFAULT)) == 256);
  assert(spkGain256(volumeRegister(5)) > 505 && spkGain256(volumeRegister(5)) < 515);     // +6 dB: about twice
  assert(spkGain256(volumeRegister(3)) > 125 && spkGain256(volumeRegister(3)) < 132);     // -6 dB: about half
  assert(spkGain256(volumeRegister(1)) < spkGain256(volumeRegister(2)));
  assert(spkScaled(12000, 256) == 12000 && spkScaled(-12000, 128) == -6000);
  assert(spkScaled(30000, 512) == 32767 && spkScaled(-30000, 512) == -32768);              // clipped, never wrapped round
  puts("spkgain ok");
}
