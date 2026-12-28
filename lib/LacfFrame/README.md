# LacfFrame: LACF 3.0.0-dev.2 codec (a draft, experimental)

MIT (see LICENSE). LACF is co-developed with Fabrice Morel, F4MLV (moricef), who wrote the native frame it builds on and the dev.2 changes.

Copied from `lib/LacfFrame` in moricef/LoRa_APRS_Tracker, branch experiment/lacf-3-dev2. One change: `src/hb3.c` also has the relay fix
for last-used-star paths (moricef/aprs-compression-proposal pull request 1). All four radios use it through `src/lacfrx.h`. The C code is the same as at
moricef/aprs-compression-proposal 5b48f23 (branch proposal-3.0.0-dev.2).
