# LacfFrame: LACF 3.0.0-dev.2 codec (a draft, experimental)

MIT (see LICENSE). LACF is co-developed with Fabrice Morel, F4MLV (moricef), who wrote the native frame it builds on and the dev.2 changes.

Copied from `lib/LacfFrame` in moricef/LoRa_APRS_Tracker, branch experiment/lacf-3-dev2. One change: `src/hb3.c` also has the relay fix
for last-used-star paths (moricef/aprs-compression-proposal pull request 1). The pager uses it for receive only so far (`src/lacfrx.h`).
