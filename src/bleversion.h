// The version query over the Bluetooth link (KISS command 6, docs/ble-protocol.md): a phone app asks 'Q' and is told the protocol
// version, which radio this is, its firmware and what it can do, so that it need not guess from the advertised name.
// Plain C++, tested in test/host/test_bleversion.cpp.
#pragma once
#include <string>
#ifndef FW_VERSION
#define FW_VERSION ""
#endif

static const int BLE_PROTO = 1;          // goes up only when something an app relies on changes its meaning; new abilities are new caps
// What each radio can do: get/set settings, beacon on request, voice, gate (accepts messages passed on from the internet, bletx 3),
// inbox (shared messages), battery, position (wants the phone's), station (fixed station settings).
static const char *const CAPS_PAGER = "get,set,beacon,voice,gate,inbox,battery";          // the T-Deck too
static const char *const CAPS_TBEAM = "get,set,beacon,voice,gate,inbox,battery";
static const char *const CAPS_T3 = "get,set,beacon,voice,gate,battery,position,station";

inline std::string bleVersionText(const char *radio, const char *caps, const char *fw = FW_VERSION) {
  return "proto=" + std::to_string(BLE_PROTO) + "\nradio=" + radio + "\nfw=" + fw + "\ncaps=" + caps + "\n";
}
