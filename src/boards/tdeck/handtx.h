// Beacon by hand only: while the T-Deck's transmitting is being proven, the radio sends nothing unless the permit is open, and only
// "Beacon now" opens it, for that one beacon. Automatic beacons, status reports, messages and acks all find it shut. Plain C++, tested in
// test/host/test_handtx.cpp.
#pragma once

struct HandTx {
  bool open = false;
  // Holds the permit open for as long as it lives; `byHand` false leaves it shut.
  struct Permit {
    HandTx &t;
    Permit(HandTx &tx, bool byHand) : t(tx) { t.open = byHand; }
    ~Permit() { t.open = false; }
  };
};
