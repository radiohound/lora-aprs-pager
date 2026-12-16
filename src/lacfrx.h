// LACF 3.0.0-dev.2 (a draft, frame type 3C FF 03), RECEIVE ONLY. A frame is turned into the ordinary 3C FF 01 text frame, so the map, the
// station list, messages and the phone link treat it like any other. The codec is lib/LacfFrame. Host test: test/host/test_lacfrx.cpp.
#pragma once
#include <stdint.h>
#include <string.h>
#include "hb3.h"
#include "tocall_dev2.h"

namespace lacfrx {

inline bool isLacf(const uint8_t *f, size_t n) { return n >= 4 && f[0] == 0x3C && f[1] == 0xFF && f[2] == 0x03; }

// Writes "<\xff\x01" and the packet text into out. Returns the length, or a negative HB3_ERR_* (the frame is dropped; hb3_reason says why).
inline int toText(const uint8_t *f, size_t n, char *out, size_t cap, hb3_info_t *info = nullptr) {
  static bool listed = false;
  if (!listed) listed = hb3_set_list(DEV2_DESTINATIONS, DEV2_COUNT) == DEV2_COUNT;
  if (cap < 8) return HB3_ERR_SIZE;
  const int len = hb3_decode(f, n, out + 3, cap - 3, info);
  if (len <= 0) return len ? len : HB3_ERR_SIZE;
  memcpy(out, "\x3c\xff\x01", 3);
  return len + 3;
}

}  // namespace lacfrx
