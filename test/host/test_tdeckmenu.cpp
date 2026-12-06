#include <assert.h>
#include <stdio.h>
#include "boards/tdeck/menu.h"
#include "menuopts.h"

int main() {
  for (int h = 0; h < TDECK_HIDDEN_COUNT; h++) {                     // every hidden name is a real setting, so a rename cannot unhide it unnoticed
    bool found = false; for (int i = 0; i < MENU_OPT_COUNT; i++) if (!strcmp(MENU_OPTS[i].key, TDECK_HIDDEN_OPTS[h])) found = true;
    assert(found);
  }
  for (int g = 0; g < MG_COUNT; g++) {                               // and no group is left empty
    int n = 0; for (int i = 0; i < MENU_OPT_COUNT; i++) if (MENU_OPTS[i].group == g && tdeckHasOpt(MENU_OPTS[i].key)) n++;
    assert(n > 0);
  }
  for (int g = 0; g < MG_COUNT; g++) {                               // and each menu still fits its eleven rows (plus "Beacon contents...", Back and Close)
    int n = 0; for (int i = 0; i < MENU_OPT_COUNT; i++) if (MENU_OPTS[i].group == g && tdeckHasOpt(MENU_OPTS[i].key)) n++;
    assert(n + 2 + (g == MG_BEACON ? 1 : 0) <= 11);
  }
  assert(tdeckHasOpt("") && tdeckHasOpt("tz") && !tdeckHasOpt("hgyro"));
  puts("tdeckmenu ok");
}
