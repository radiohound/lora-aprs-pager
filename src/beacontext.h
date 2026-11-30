// What text goes out, and when. Plain C++, tested in test/host/test_beacontext.cpp.
// The position comment goes with the first beacon and then with every Nth one. Only beacons that were really sent count.
// The status report is a packet of its own (">text"). It only ever follows a beacon: the first after the pager has run for 10 minutes, then
// after the first beacon once the chosen time has passed. It waits 20 s after the beacon, so that digipeaters can repeat that first. If the
// channel is busy or the radio fails it is tried again, 3 times in all; after that it waits for the next beacon.
#pragma once
#include <cstdint>

class CommentTurn {
public:
  bool withComment(int every) const { return every <= 1 || _sent % (uint32_t)every == 0; }
  void beaconSent() { _sent++; }
  void restart() { _sent = 0; }                       // the next beacon carries the comment again
private:
  uint32_t _sent = 0;
};

class StatusSchedule {
public:
  static constexpr uint32_t FIRST_AFTER_MS = 10UL * 60000UL, AFTER_BEACON_MS = 20000, RETRY_MS = 10000;
  static constexpr int TRIES = 3;
  // call after each beacon that was sent; `uptime` is the same millisecond clock as `now`, counted from the start of the pager
  void beaconSent(uint32_t now, bool haveText, uint32_t everyMs) {
    bool due = _have ? (uint32_t)(now - _last) >= everyMs : (_longEnough || now >= FIRST_AFTER_MS);
    if (now >= FIRST_AFTER_MS) _longEnough = true;                                  // stays true when the millisecond clock wraps round
    if (_waiting || (haveText && due)) { _waiting = true; _at = now + AFTER_BEACON_MS; _tries = 0; }
  }
  bool ready(uint32_t now, bool haveText) const { return _waiting && haveText && (int32_t)(now - _at) >= 0; }
  void sent(uint32_t now) { _waiting = false; _have = true; _last = now; }
  void notSent(uint32_t now) { if (++_tries >= TRIES) _waiting = false; else _at = now + RETRY_MS; }
  void cancel() { _waiting = false; }
  void restart() { _waiting = false; _have = false; }  // new text: it goes after the next beacon (once 10 minutes have passed since the start)
  bool waiting() const { return _waiting; }
private:
  bool _waiting = false, _have = false, _longEnough = false;
  uint32_t _at = 0, _last = 0;
  int _tries = 0;
};
