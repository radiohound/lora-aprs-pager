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
  puts("kbproto ok");
}
