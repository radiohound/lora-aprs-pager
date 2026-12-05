#include <assert.h>
#include <stdio.h>
#include "boards/tdeck/handtx.h"

int main() {
  HandTx tx; assert(!tx.open);                                       // shut from the start
  { HandTx::Permit p(tx, true); assert(tx.open); } assert(!tx.open); // open only while the permit lives
  { HandTx::Permit p(tx, false); assert(!tx.open); } assert(!tx.open);
  puts("handtx ok");
}
