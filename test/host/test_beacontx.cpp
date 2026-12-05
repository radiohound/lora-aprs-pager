#include <assert.h>
#include <stdio.h>
#include "boards/tdeck/beacontx.h"

int main() {
  BeaconTx tx; assert(!tx.open);                                     // shut from the start
  { BeaconTx::Permit p(tx); assert(tx.open); } assert(!tx.open);     // open only while the permit lives
  puts("beacontx ok");
}
