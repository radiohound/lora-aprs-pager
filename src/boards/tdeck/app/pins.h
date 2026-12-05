// T-Deck pins as the application (src/app/app.cpp) names them. This folder holds the T-Deck's versions of the board files the application
// includes; where the T-Deck lacks a part, or support is not built yet, the version here says "not there".
#pragma once
#include "../pins.h"

#define BOARD_TDECK 1
#define BOARD_TX_BEACONS_ONLY 1         // the application transmits only beacons and status reports (../beacontx.h; see radioSend in app.cpp)

#undef PIN_GPS_TX
#define PIN_GPS_TX (-1)                 // listen only. The GPS serial port gets no transmit pin, so nothing the application writes reaches it

// The application's knob: its press is the trackball's press. There is no quadrature knob: with both lines on one pin its decoder never
// counts a step, and the trackball is read separately (app.cpp, tdeckBall).
#define PIN_ROT_PRESS PIN_BALL_PRESS
#define PIN_ROT_A PIN_BALL_PRESS
#define PIN_ROT_B PIN_BALL_PRESS
#define PIN_KB_INT PIN_BALL_PRESS       // only read by the light sleep and its log, which this board never enters
#define XP_SD_EN 0                      // used by a pager radio test only
