#include <cassert>
#include <cstdio>
#include "../../src/tbeam/msgtext.h"
int main() {
  char l[WRAP_LINES][WRAP_COLS + 1];
  assert(wrapText("", l) == 0);
  assert(wrapText("Where are you?", l) == 1 && !strcmp(l[0], "Where are you?"));
  assert(wrapText("Running about 20 min late, meet at the north gate by the water tank", l) == 4);
  assert(!strcmp(l[0], "Running about 20 min") && !strcmp(l[3], "water tank"));
  assert(wrapText("ABCDEFGHIJKLMNOPQRSTUVWXYZ", l) == 2 && !strcmp(l[1], "VWXYZ"));
  char big[200]; memset(big, 'a', 199); big[199] = 0;
  assert(wrapText(big, l) == 4 && strlen(l[3]) == WRAP_COLS && !strcmp(l[3] + WRAP_COLS - 2, ".."));
  puts("message text tests passed");
}
