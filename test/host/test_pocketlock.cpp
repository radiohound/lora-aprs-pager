#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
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
  { uint8_t sh = KEY_SHIFT | 0x80, al = KEY_ALT | 0x80; bool uu; assert(p.key(sh, uu) && !uu && p.on && p.key(al, uu) && !uu && p.on); }   // Shift or Alt alone: nothing
  assert(through(p, 'm', u) == 0 && u && !p.on);                  // any typing key unlocks and does nothing else
  for (char c : "Q5!\r") if (c) { p.engage(); through(p, c, u); assert(u && !p.on); }      // capitals, digits, symbols, Enter: the shift or alt part alone does not unlock, the key itself does
  p.engage(); assert(through(p, ' ', u) == 0 && u && !p.on);      // Space too
  assert(through(p, 'b', u) == 2);
  p.engage();
  assert(through(p, '\b', u) == 0 && u && !p.on);                 // so does Backspace: no menu opens
  assert(through(p, '\b', u) == 2 && !u);                         // the next one is an ordinary Backspace
  // the answers: DUH duh, DUH duh, then spoken; then round again
  p.engage();
  assert(p.refused(1000) == POCKET_DUH && p.refused(1200) == POCKET_QUIET);      // close on one another: one answer
  assert(p.refused(2000) == POCKET_DUH && p.refused(3000) == POCKET_SPEAK && p.refused(4000) == POCKET_DUH);
  assert(p.refused(5000) == POCKET_DUH && p.refused(5000 + POCKET_FORGET_MS) == POCKET_DUH);     // forgotten after a quiet while
  // a capital or a symbol is one press, though it sends Shift or Alt too
  for (char c : "aQ5!") if (c) { uint8_t ev[TYPED_MOST]; int n = typedKeys((uint8_t)c, ev), k = 0; for (int i = 0; i < n; i++) k += pocketCounts(ev[i]); assert(k == 1); }
  std::vector<int16_t> s; pocketDuh(s, 20000); int top = 0; for (int16_t v : s) top = abs(v) > top ? abs(v) : top;
  assert(s.size() == (150 + 60 + 190) * MSND_RATE / 1000 && top > 10000 && top <= 20000);
  puts("pocketlock ok");
}
