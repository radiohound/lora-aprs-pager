// Writes the battery capacity into the BQ27220 fuel gauge when it is wrong (src/gaugecap.h).
#pragma once
struct GaugeFix {
  int designBefore = -1, fullBefore = -1, designAfter = -1, fullAfter = -1; bool tried = false, ok = false;
  char steps[200] = "";                    // what each step found, for the report: operation status words and the values read back
};
GaugeFix gaugeCapacityCheck();             // with the I2C bus already running
