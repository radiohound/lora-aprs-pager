// Which of the application's on-screen settings (src/menuopts.h) the T-Deck offers. Left out: those for parts it lacks (gyro, haptics), for
// power saving and the battery (stage 4), and for the GPS supply, which cannot be switched or commanded here. Plain C++, tested in
// test/host/test_tdeckmenu.cpp.
#pragma once
#include <string.h>

static const char *const TDECK_HIDDEN_OPTS[] = {"auto", "hgyro", "dim", "off", "baticon", "haptic", "batsnd", "gpssl", "gpsmv", "gpsst", "gpsmo", "gpsoff", "rxd", "slow40"};
static const int TDECK_HIDDEN_COUNT = sizeof TDECK_HIDDEN_OPTS / sizeof TDECK_HIDDEN_OPTS[0];
inline bool tdeckHasOpt(const char *key) { for (int i = 0; i < TDECK_HIDDEN_COUNT; i++) if (!strcmp(key, TDECK_HIDDEN_OPTS[i])) return false; return true; }
