// Panning a turned map: a move given on the screen (right and down positive) as a move on the north-up map (east and south positive).
// headingDeg is the compass direction at the top of the screen. Plain C++, tested in test/host/test_panturn.cpp.
#pragma once
#include <math.h>

inline void panTurned(double right, double down, double headingDeg, double &east, double &south) {
  double h = headingDeg * 3.14159265358979323846 / 180.0;
  east = right * cos(h) - down * sin(h);
  south = right * sin(h) + down * cos(h);
}
