// What the T-Deck's main processor and its keyboard processor (src/tdeck_keyboard, our low-power keyboard firmware) say to each other over I2C
// beyond the typed characters. A plain one-byte read gives the typed character (0 = none), as with LilyGO's keyboard firmware.
// Plain C++, tested in test/host/test_kbproto.cpp.
#pragma once
#include <stdint.h>
#include <stddef.h>

static const uint8_t KB_I2C_ADDR = 0x55;
// LilyGO's commands, kept: backlight, its Alt+B level, raw mode, key mode
static const uint8_t KB_CMD_BRIGHT = 0x01, KB_CMD_ALT_B_BRIGHT = 0x02, KB_CMD_RAW = 0x03, KB_CMD_KEYS = 0x04;
// Ours
static const uint8_t KB_CMD_INFO = 0x24;      // the next read gives KB_INFO_LEN bytes: 'L','P', version, 1 if sleep is allowed now (a valid lease) else 0, sleeps (4, low first)
static const uint8_t KB_CMD_UP_BEGIN = 0x20;  // 'K','B','U','P', image size (4, low first), its MD5 as 32 hex characters
static const uint8_t KB_CMD_UP_DATA = 0x21;   // block number (2, low first), length (1..KB_BLOCK), the bytes, their check byte
static const uint8_t KB_CMD_UP_END = 0x22;    // check the whole image and, if it is right, start it
static const uint8_t KB_CMD_UP_ABORT = 0x23;
// Permission to sleep. The keyboard chip scans the keys all the time, as LilyGO's firmware does, unless the main processor has told it that it may sleep:
// the command is KB_CMD_SLEEP, then 1 (you may sleep) or 0 (stop sleeping now). Permission is a lease: it lasts KB_SLEEP_LEASE_MS from the last "1", so the
// main processor says it again every KB_SLEEP_RESEND_MS. If it stops (a crash, another main program, an update) the lease runs out and the keys are scanned
// again, so a keyboard can never be left asleep with nobody who knows how to wake it.
static const uint8_t KB_CMD_SLEEP = 0x05;
static const uint32_t KB_SLEEP_LEASE_MS = 60000, KB_SLEEP_RESEND_MS = 20000;
// KB_LEASE is OFF by default (a normal build and every release): the keyboard firmware then sleeps whenever it is idle, as the published one does (version 1),
// and the app says nothing about sleeping. -DKB_LEASE=1 (the envs tdeck_app_lease and tdeck_keyboard_lease) gives the lease described above (version 2). Both
// halves have to be built the same way for the lease to work; a lease app with a plain keyboard (or the other way round) just leaves the keyboard as it was.
#ifndef KB_LEASE
#define KB_LEASE 0
#endif
static const uint8_t KB_VERSION = KB_LEASE ? 2 : 1;       // 1: slept whenever idle, no command; 2: sleeps only on a lease (KB_CMD_SLEEP)
inline size_t kbSleepFrame(bool allow, uint8_t *out) { out[0] = KB_CMD_SLEEP; out[1] = allow ? 1 : 0; return 2; }
// The chip's side: `grantedAt` is millis() when the last "1" arrived (0 = none, or cancelled); true while the lease lasts. Safe when millis() wraps.
inline bool kbSleepAllowed(uint32_t grantedAt, uint32_t now) { return grantedAt != 0 && (uint32_t)(now - grantedAt) < KB_SLEEP_LEASE_MS; }
// What to store when a frame arrives: the time of a grant (never 0, which means none), or 0 for a cancel. Returns false if it is not a sleep frame.
inline bool kbSleepParse(const uint8_t *f, size_t len, uint32_t now, uint32_t &grantedAt) {
  if (len < 2 || f[0] != KB_CMD_SLEEP) return false;
  grantedAt = f[1] ? (now ? now : 1) : 0; return true;
}
static const int KB_BLOCK = 64, KB_INFO_LEN = 8, KB_STATUS_LEN = 4;
static const int KB_BEGIN_LEN = 1 + 4 + 4 + 32, KB_DATA_HEAD = 4, KB_DATA_MOST = KB_DATA_HEAD + KB_BLOCK + 1;
// During an update a read gives: 'U', state, next block wanted (2, low first)
enum KbState : uint8_t { KB_UP_READY = 0, KB_UP_BUSY = 1, KB_UP_FAILED = 2, KB_UP_DONE = 3 };

inline uint8_t kbCheck(const uint8_t *p, size_t n) { uint8_t c = 0x5A; for (size_t i = 0; i < n; i++) c = (uint8_t)((c << 1 | c >> 7) ^ p[i]); return c; }
inline size_t kbBeginFrame(uint32_t size, const char *md5, uint8_t *out) {
  out[0] = KB_CMD_UP_BEGIN; out[1] = 'K'; out[2] = 'B'; out[3] = 'U'; out[4] = 'P';
  for (int i = 0; i < 4; i++) out[5 + i] = (uint8_t)(size >> (8 * i));
  for (int i = 0; i < 32; i++) out[9 + i] = (uint8_t)md5[i];
  return KB_BEGIN_LEN;
}
inline size_t kbDataFrame(uint16_t block, const uint8_t *data, int n, uint8_t *out) {
  out[0] = KB_CMD_UP_DATA; out[1] = (uint8_t)block; out[2] = (uint8_t)(block >> 8); out[3] = (uint8_t)n;
  for (int i = 0; i < n; i++) out[KB_DATA_HEAD + i] = data[i];
  out[KB_DATA_HEAD + n] = kbCheck(out + 1, 3 + n);
  return KB_DATA_HEAD + n + 1;
}
// A received data frame: true if it is whole and its check byte fits.
inline bool kbDataParse(const uint8_t *f, size_t len, uint16_t &block, const uint8_t *&data, int &n) {
  if (len < KB_DATA_HEAD + 2 || f[0] != KB_CMD_UP_DATA) return false;
  n = f[3]; if (n < 1 || n > KB_BLOCK || len != (size_t)(KB_DATA_HEAD + n + 1)) return false;
  if (kbCheck(f + 1, 3 + n) != f[KB_DATA_HEAD + n]) return false;
  block = (uint16_t)(f[1] | f[2] << 8); data = f + KB_DATA_HEAD; return true;
}
inline bool kbBeginParse(const uint8_t *f, size_t len, uint32_t &size, char md5[33]) {
  if (len != KB_BEGIN_LEN || f[0] != KB_CMD_UP_BEGIN || f[1] != 'K' || f[2] != 'B' || f[3] != 'U' || f[4] != 'P') return false;
  size = 0; for (int i = 0; i < 4; i++) size |= (uint32_t)f[5 + i] << (8 * i);
  for (int i = 0; i < 32; i++) { char c = (char)f[9 + i]; if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false; md5[i] = c; }
  md5[32] = 0; return size > 0;
}
