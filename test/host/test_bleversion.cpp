// g++ -std=c++17 -I../../src test_bleversion.cpp
#include <cassert>
#include <cstdio>
#include "bleversion.h"

int main() {
  assert(bleVersionText("t3", CAPS_T3, "t3 0.5") == "proto=1\nradio=t3\nfw=t3 0.5\ncaps=get,set,beacon,voice,gate,battery,position,station\n");
  assert(bleVersionText("pager", CAPS_PAGER).find("\nfw=\n") != std::string::npos);
  puts("bleversion: ok");
}
