// The battery gauge (BQ27220) has to be told the battery's capacity. It keeps that only while it has power: after the battery has been
// disconnected (or has gone completely flat) it is back at the chip's own default, 3000 mAh, and then the percentage and the low battery
// warnings are wrong for the pager's 1500 mAh battery. So the pager looks at start-up and writes it when it is wrong. Plain C++, tested in
// test/host/test_gaugecap.cpp; the writing is in src/app/gaugefix.cpp.
#pragma once
#include <stdint.h>

static const int BATTERY_MAH = 1500;                 // the T-LoRa Pager's battery (its label)
// designMah: what the gauge now says its design capacity is. Only a believable reading of something else leads to writing: an unread
// register (0 or all ones) does not. The "full charge capacity" is not looked at: the gauge learns that one by itself and it drifts.
inline bool gaugeNeedsCapacity(int designMah) { return designMah != BATTERY_MAH && designMah >= 100 && designMah <= 20000; }
