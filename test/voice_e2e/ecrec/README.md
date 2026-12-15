# 2400 EC recordings on a computer

After each 2400 EC transmission a device prints, on the USB serial port, a record of what it received (`voice: ecrec begin ... end`): for every packet how it came in
(good, repaired from a damaged one, or missing) and its signal, and for every block of speech the frames the receiver holds.

1. Save the serial output to a file (any serial logger that does not set DTR/RTS; opening the port resets the board).
2. Build `ecplay` (see `../README.md`: it needs the Codec2 objects built the same way): `g++ -std=c++17 -I src -I <codec2/src> -I <gen> test/voice_e2e/ecrec/ecplay.cpp <objects> -lm -o ecplay`
3. `python3 test/voice_e2e/ecrec/ecreport.py serial.log outdir ./ecplay` writes, for each transmission, a `.wav`, a `.csv` and one `report.html`.

`mkframes.cpp` makes a fake record from a speech file with a chosen loss, to try the tools without a radio.
