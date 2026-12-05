// Host tests for src/msgsounds.h.  Run:  c++ -std=c++17 -I src test/host/test_msgsounds.cpp -o /tmp/test_msgsounds && /tmp/test_msgsounds
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "msgsounds.h"
static int fails = 0;
static void expect(bool ok, const char *what) { if (!ok) { fails++; printf("FAIL: %s\n", what); } }
int main() {
  for (int k : {MSND_ROBOT, MSND_SONAR, MSND_PAGER}) {
    std::vector<int16_t> s; expect(makeMsgSound(k, 12000, s), "made");
    int top = 0; for (int16_t v : s) top = abs(v) > top ? abs(v) : top;
    expect(s.size() > MSND_RATE / 2 && s.size() <= MSND_RATE * 3 / 2, "between half a second and 1.5 s");
    expect(top > 7000 && top <= 12000, "loud enough, and within the limit asked for");
    expect(abs(s.front()) < 300 && abs(s.back()) < 300, "starts and ends quietly: no click");
  }
  std::vector<int16_t> a, b; makeMsgSound(MSND_ROBOT, 12000, a); makeMsgSound(MSND_PAGER, 12000, b); expect(a != b, "they differ");
  { std::vector<int16_t> s; expect(!makeMsgSound(MSND_OFF, 12000, s) && !makeMsgSound(MSND_VOICE, 12000, s) && !makeMsgSound(MSND_READ, 12000, s) && !makeMsgSound(99, 12000, s) && s.empty(), "off, the voices and unknown numbers make nothing here"); }
  { int k = MSND_ROBOT, want[] = {MSND_READ, MSND_VOICE, MSND_SONAR, MSND_PAGER, MSND_OFF, MSND_ROBOT}; bool ok = true; for (int w : want) { k = msgSoundNext(k); ok = ok && k == w; }
    expect(ok, "the order offered: the speech right after the chirps, off last"); expect(msgSoundNext(99) == MSND_ROBOT && msgSoundNext(-1) == MSND_ROBOT, "anything else: the chirps"); }
  expect(!strcmp(msgSoundName(MSND_ROBOT), "Robot chirps") && !strcmp(msgSoundName(7), "?"), "names");
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
