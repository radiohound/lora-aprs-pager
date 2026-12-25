// BLE TNC, the parts that need no hardware (tested on a PC in test/host/test_blelink.cpp): when Bluetooth should be running, the byte buffer between the
// Bluetooth task and the main loop, and the limit on what a phone may have transmitted. The Bluetooth service itself is src/app/bletnc.h.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <atomic>

namespace bl {

enum Mode : int { OFF = 0, ON = 1 };
// ON: Bluetooth runs until switched off. `blocked` = a voice call, low battery, demo mode... On battery the pager sleeps with the link up (automatic light
// sleep, see bletnc.h); on USB it stays awake.
inline bool wanted(int mode, bool blocked) { return mode == ON && !blocked; }
inline const char *modeName(int m) { return m == ON ? "On" : "Off"; }

// What happens to Bluetooth at power-on (saved). AT_START, the default: on for 5 minutes, so a phone can connect without a visit to the
// menu; off if none did; once one has, off only when it has been gone for 30 minutes.
enum Start : int { NEVER = 0, AT_START = 1, ALWAYS = 2 };
static const uint32_t START_WINDOW_MS = 5UL * 60000, GONE_WINDOW_MS = 30UL * 60000;
inline const char *startName(int s) { return s == AT_START ? "5 min at start" : s == ALWAYS ? "On" : "Off"; }
class Window {
 public:
  void begin(uint32_t now) { timing_ = true; linked_ = false; from_ = now; span_ = START_WINDOW_MS; }
  void stop() { timing_ = linked_ = false; }
  // Every pass while Bluetooth is wanted. true, once: the time is up, switch it off.
  bool expired(uint32_t now, bool connected) {
    if (connected) { if (timing_) { timing_ = false; linked_ = true; } return false; }
    if (linked_) { linked_ = false; timing_ = true; from_ = now; span_ = GONE_WINDOW_MS; }
    if (!timing_ || now - from_ < span_) return false;
    timing_ = false; return true;
  }
 private:
  bool timing_ = false, linked_ = false; uint32_t from_ = 0, span_ = 0;
};

// One writer (the Bluetooth task) and one reader (the main loop): a byte ring. push() takes the whole block or nothing.
template <size_t N> class ByteRing {
 public:
  bool push(const uint8_t *d, size_t n) {
    const size_t h = head_.load(std::memory_order_relaxed), t = tail_.load(std::memory_order_acquire);
    if (n > N - 1 - ((h + N - t) % N)) { dropped_++; return false; }
    for (size_t i = 0; i < n; i++) buf_[(h + i) % N] = d[i];
    head_.store((h + n) % N, std::memory_order_release); return true;
  }
  size_t pop(uint8_t *out, size_t max) {
    const size_t t = tail_.load(std::memory_order_relaxed), h = head_.load(std::memory_order_acquire);
    size_t avail = (h + N - t) % N, n = avail < max ? avail : max;
    for (size_t i = 0; i < n; i++) out[i] = buf_[(t + i) % N];
    tail_.store((t + n) % N, std::memory_order_release); return n;
  }
  size_t size() const { return (head_.load() + N - tail_.load()) % N; }
  uint32_t dropped() const { return dropped_; }
  void clear() { tail_.store(head_.load()); }
 private:
  uint8_t buf_[N]; std::atomic<size_t> head_{0}, tail_{0}; uint32_t dropped_ = 0;
};

// At most MAX_PER_MIN packets a minute from the phone go on the air.
class SendLimiter {
 public:
  static constexpr int MAX_PER_MIN = 8;
  bool allow(uint32_t now) const { int n = 0; for (int i = 0; i < MAX_PER_MIN; i++) if (used_[i] && now - at_[i] < 60000UL) n++; return n < MAX_PER_MIN; }
  void note(uint32_t now) { int k = 0; for (int i = 1; i < MAX_PER_MIN; i++) if (!used_[i] || at_[i] < at_[k]) k = i; if (used_[k] && now - at_[k] >= 60000UL) {} used_[k] = true; at_[k] = now; }
 private:
  bool used_[MAX_PER_MIN] = {}; uint32_t at_[MAX_PER_MIN] = {};
};

// Packets from the phone waiting for the radio (text as "SRC>DST,PATH:info").
class PhoneQueue {
 public:
  static constexpr int N = 4; static constexpr size_t CAP = 260;
  bool push(const char *t, size_t n) { if (n > CAP || cnt_ >= N) return false; const int i = (head_ + cnt_) % N; memcpy(t_[i], t, n); len_[i] = (uint16_t)n; cnt_++; return true; }
  bool peek(const char *&t, size_t &n) const { if (!cnt_) return false; t = t_[head_]; n = len_[head_]; return true; }
  void pop() { if (cnt_) { head_ = (head_ + 1) % N; cnt_--; } }
  int count() const { return cnt_; }
  void clear() { head_ = cnt_ = 0; }
 private:
  char t_[N][CAP]; uint16_t len_[N] = {}; int head_ = 0, cnt_ = 0;
};

}  // namespace bl
