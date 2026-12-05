// Beacons only: while the T-Deck's transmitting is being proven, the radio sends nothing unless the permit is open, and only sending a
// position beacon (by hand or automatic) or the status report that follows one opens it, for that one frame. Messages and acks find it shut.
// Plain C++, tested in test/host/test_beacontx.cpp.
#pragma once

struct BeaconTx {
  bool open = false;
  struct Permit {                           // holds the permit open for as long as it lives
    BeaconTx &t;
    explicit Permit(BeaconTx &tx) : t(tx) { t.open = true; }
    ~Permit() { t.open = false; }
    Permit(const Permit &) = delete;
  };
};
