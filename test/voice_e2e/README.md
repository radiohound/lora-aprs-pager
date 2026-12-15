# 2400 EC end-to-end check (computer only)

Runs real speech through the whole 2400 EC path with the same code the devices use (`voicefec.h`, `voicefill.h`): Codec2 encode, packets in the sliding order,
whole packets lost, packets damaged, the receiver's repair and hole-filling, decode. Needs the pinned Codec2 sources and a speech file (8 kHz, 16-bit raw,
for example `raw/hts1a.raw` of github.com/pschatzmann/codec-codec2).

Build: compile the Codec2 `.c` files of the pinned library (as in the simulator's build.sh) into objects, with `sine.c` copied and one line added
(`void host_rand_reset(void) { next = 1; }`, host only: Codec2's random phase is a hidden global, so without it two decodes of the same frames differ),
then `g++ -std=c++17 -I src -I <codec2/src> -I <gen> e2e.cpp <objects> -lm -o e2e && ./e2e speech.raw`.
Two checks must say YES (no loss, and damage inside the protected words only: output identical to a direct decode); the table compares repair on and off.
