// What goes to a paired phone, chosen when Bluetooth is switched on. Plain C++, tested in test/host/test_tbeam_menu.cpp.
#pragma once
#include <string.h>
#include "../ax25kiss.h"

enum BtMode : int { BT_OFF = 0, BT_ALL = 1, BT_MINE = 2 };

// t: a packet as TNC2 text ("SRC>DST,PATH:info"). BT_ALL: every packet. BT_MINE: only messages (and their acks) addressed to my call
// sign, with any SSID, so that a message sent from the phone still gets its answer.
inline bool btToPhone(int mode, const char *myCall, const char *t, size_t n) {
  if (mode == BT_ALL) return true;
  if (mode != BT_MINE) return false;
  const char *colon = (const char *)memchr(t, ':', n);
  if (!colon) return false;
  const size_t left = n - (size_t)(colon + 1 - t);
  if (left < 11 || colon[1] != ':' || colon[11] != ':') return false;       // ":ADDRESSEE:" , the addressee padded to 9
  size_t an = 9; while (an && colon[1 + an] == ' ') an--;
  return an && ax::sameBase(colon + 2, an, myCall);
}
