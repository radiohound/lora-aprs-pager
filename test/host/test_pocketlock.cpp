#include <assert.h>
#include <stdio.h>
#include "boards/tdeck/pocketlock.h"
#include "boards/tdeck/typedkeys.h"

// How many of one typed character's events reach the application, and whether it unlocked.
static int through(PocketLock &p, char c, bool &unlocked) {
  uint8_t ev[TYPED_MOST]; int n = typedKeys((uint8_t)c, ev), got = 0; unlocked = false;
  for (int i = 0; i < n; i++) { bool u; if (!p.key(ev[i], u)) got++; unlocked |= u; }
  return got;
}
int main() {
  PocketLock p; bool u;
  assert(through(p, 'm', u) == 2 && !u);                          // not locked: everything passes
  p.engage();
  for (char c : "mbtQ5!\r") if (c) { assert(through(p, c, u) == 0 && !u && p.on); }     // no key but the two does anything
  assert(through(p, ' ', u) == 0 && u && !p.on);                  // Space unlocks and does nothing else
  assert(through(p, 'b', u) == 2);
  p.engage();
  assert(through(p, '\b', u) == 0 && u && !p.on);                 // so does Backspace: no menu opens
  assert(through(p, '\b', u) == 2 && !u);                         // the next one is an ordinary Backspace
  puts("pocketlock ok");
}
