// Big fixed tables live in PSRAM (the pager's internal RAM is scarce: Bluetooth, voice and the map all want it). PSRAM can only be used once the Arduino core has started
// it (not in a static initialiser), so a table is a pointer set in psTablesInit() at the start of setup(); a macro makes the name an array again, so every use
// (indexing, range-for, sizeof) stays as it was:   static T (*nameP)[N]; #define name (*nameP)
// The memory is zeroed. If there is no PSRAM it falls back to the ordinary heap.
#pragma once
#include <Arduino.h>
#include <new>
inline void *psTable(size_t n) { void *p = ps_calloc(1, n); return p ? p : calloc(1, n); }
