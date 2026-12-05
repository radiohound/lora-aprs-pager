#!/usr/bin/env python3
"""Sends new firmware to the T-Deck's keyboard processor through the T-Deck's own USB (no wires), for a keyboard that already runs our
low-power firmware and a T-Deck that runs this application. Build first: pio run -e tdeck_keyboard.
Usage:  python tools/kb_update.py <port> [firmware.bin]      (needs pyserial)"""
import hashlib, os, sys, time
import serial

def check(data):                                       # kbCheck in src/boards/tdeck/kbproto.h
    c = 0x5A
    for b in data: c = (((c << 1) | (c >> 7)) & 0xFF) ^ b
    return c

def main():
    if len(sys.argv) < 2: sys.exit(__doc__)
    path = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), "..", ".pio", "build", "tdeck_keyboard", "firmware.bin")
    image = open(path, "rb").read()
    s = serial.Serial(sys.argv[1], 115200, timeout=1)           # DTR and RTS left alone: changing them restarts the T-Deck
    time.sleep(0.5); s.reset_input_buffer()
    s.write(b"^"); s.flush(); time.sleep(0.05)
    s.write(("%d %s\n" % (len(image), hashlib.md5(image).hexdigest())).encode()); s.flush()
    quiet = time.time(); last = -1; asked = -1; again = 0
    while time.time() - quiet < 25:
        line = s.readline().decode("latin1").strip()
        if not line.startswith("KBU"): continue
        quiet = time.time()
        if line.startswith("KBU next "):
            n = int(line.split()[2]); block = image[n*64:(n+1)*64]; again += n == asked; asked = n
            data = bytes([n & 255, n >> 8]) + block
            data += bytes([check(data)])
            s.write(data[:32]); s.flush(); time.sleep(0.001); s.write(data[32:]); s.flush()
            pct = n*64*100//len(image)
            if pct >= last + 10: last = pct; print("%d%%" % pct, flush=True)
        else:
            print(line, "(%d blocks had to be sent again)" % again); sys.exit(0 if line == "KBU done" else 1)
    sys.exit("no answer from the T-Deck")

main()
