// Big zeroed tables kept in the external memory (PSRAM), leaving the internal memory for what must be there. They cannot be claimed while
// the program's static objects are built: the PSRAM is not switched on yet then (tried: they land in internal memory). So each is a
// pointer, with a PsClaim that notes it down, and setup() claims them all with psClaimAll() before anything uses one. Without PSRAM they
// land in internal memory. Only for things used from ordinary tasks: not from interrupts, not handed to hardware (DMA).
#pragma once
#include <new>
#include <stdlib.h>
#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif
inline void *psZeroed(size_t bytes) {
  void *p = nullptr;
#ifdef ESP_PLATFORM
  p = heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
  if (!p) p = calloc(1, bytes);
  return p;
}
template <class T> T *psNew() { return new (psZeroed(sizeof(T))) T(); }            // an object
template <class T> T *psArray() { return static_cast<T *>(psZeroed(sizeof(T))); }  // an array type: psArray<int[8]>()

struct PsClaim {
  void (*claim)(); PsClaim *next;
  static PsClaim *&head() { static PsClaim *h = nullptr; return h; }
  explicit PsClaim(void (*f)()) : claim(f), next(head()) { head() = this; }
};
inline void psClaimAll() { for (PsClaim *c = PsClaim::head(); c; c = c->next) c->claim(); }
