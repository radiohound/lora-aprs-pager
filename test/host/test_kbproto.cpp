#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <initializer_list>
#include "boards/tdeck/kbproto.h"

int main() {
  uint8_t d[KB_BLOCK], f[128]; for (int i = 0; i < KB_BLOCK; i++) d[i] = (uint8_t)(i * 7 + 3);
  for (int n : {1, 17, KB_BLOCK}) {
    size_t len = kbDataFrame(0x1234, d, n, f); uint16_t b; const uint8_t *p; int m;
    assert(len <= 128 && kbDataParse(f, len, b, p, m) && b == 0x1234 && m == n && !memcmp(p, d, n));     // fits the keyboard's receive buffer
    for (size_t i = 1; i < len; i++) { f[i] ^= 0x10; assert(!kbDataParse(f, len, b, p, m)); f[i] ^= 0x10; }   // any damaged byte is refused
    assert(!kbDataParse(f, len - 1, b, p, m));
  }
  const char *md5 = "0123456789abcdef0123456789abcdef"; uint32_t size; char got[33];
  size_t len = kbBeginFrame(345678, md5, f);
  assert(kbBeginParse(f, len, size, got) && size == 345678 && !strcmp(got, md5));
  f[2] = 'X'; assert(!kbBeginParse(f, len, size, got)); f[2] = 'B';
  f[9] = 'G'; assert(!kbBeginParse(f, len, size, got));
  // ---- the permission to sleep is a lease
  static_assert(KB_SLEEP_RESEND_MS * 2 <= KB_SLEEP_LEASE_MS, "the lease must outlast at least one missed renewal");
  static_assert(KB_SLEEP_LEASE_MS > 20000, "the 20 s a freshly started chip stays awake is not what decides");
  uint32_t at = 0; uint8_t sf[4];
  assert(kbSleepFrame(true, sf) == 2 && sf[0] == KB_CMD_SLEEP && sf[1] == 1 && kbSleepFrame(false, sf) == 2 && sf[1] == 0);
  assert(!kbSleepAllowed(0, 123456));                                              // never told: scans all the time, like LilyGO's firmware
  uint8_t grant[2] = {KB_CMD_SLEEP, 1}, cancel[2] = {KB_CMD_SLEEP, 0};
  assert(kbSleepParse(grant, 2, 5000, at) && at == 5000);
  assert(kbSleepAllowed(at, 5000) && kbSleepAllowed(at, 5000 + KB_SLEEP_LEASE_MS - 1) && !kbSleepAllowed(at, 5000 + KB_SLEEP_LEASE_MS));   // runs out by itself
  assert(kbSleepParse(grant, 2, 0, at) && at != 0 && kbSleepAllowed(at, 1));       // a grant at millis() == 0 must not look like "none" (it is kept as 1)
  assert(kbSleepParse(grant, 2, 0xFFFFFFF0u, at) && kbSleepAllowed(at, 0x10) && !kbSleepAllowed(at, 0xFFFFFFF0u + KB_SLEEP_LEASE_MS));    // across the wrap
  assert(kbSleepParse(cancel, 2, 9000, at) && at == 0 && !kbSleepAllowed(at, 9001));                                                      // cancel
  assert(!kbSleepParse(grant, 1, 9000, at));                                       // too short
  uint8_t other[2] = {KB_CMD_RAW, 1}; assert(!kbSleepParse(other, 2, 9000, at));   // another command
  assert(KB_VERSION == (KB_LEASE ? 2 : 1));                                        // the lease is a switch, off in a normal build and every release
  puts("kbproto ok");
}
