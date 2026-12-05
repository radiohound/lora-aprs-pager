#!/usr/bin/env python3
"""Makes src/boards/tdeck/startup.pcm, the T-Deck's start-up sound (16 kHz, 16 bit, mono): "HELLO" in Morse code. Heard on the speaker only;
nothing is transmitted.  Usage:  python3 tools/make_startup_sound.py [WORD [words-per-minute]]"""
import math, os, struct, sys, wave
R = 16000
PITCH = 700            # Hz
WPM = 22               # one unit (a dot) lasts 1.2 / WPM seconds
PEAK = 3750            # quiet: a quarter of the other sounds' strength, as it is heard at every start
EDGE = 0.005           # seconds each tone takes to rise and fall, so there is no click
CODE = {"A": ".-", "B": "-...", "C": "-.-.", "D": "-..", "E": ".", "F": "..-.", "G": "--.", "H": "....", "I": "..", "J": ".---", "K": "-.-",
        "L": ".-..", "M": "--", "N": "-.", "O": "---", "P": ".--.", "Q": "--.-", "R": ".-.", "S": "...", "T": "-", "U": "..-", "V": "...-",
        "W": ".--", "X": "-..-", "Y": "-.--", "Z": "--..", "0": "-----", "1": ".----", "2": "..---", "3": "...--", "4": "....-",
        "5": ".....", "6": "-....", "7": "--...", "8": "---..", "9": "----."}

def morse(word, wpm):
    unit = 1.2 / wpm
    out = []
    def quiet(units): out.extend([0] * int(round(units * unit * R)))
    def tone(units):
        n = int(round(units * unit * R)); e = int(EDGE * R)
        for i in range(n):
            k = min(1.0, i / e, (n - 1 - i) / e)
            out.append(int(round(PEAK * 0.5 * (1 - math.cos(math.pi * k)) * math.sin(2 * math.pi * PITCH * i / R))))
    for a, letter in enumerate(word.upper()):
        if a: quiet(3)                                   # between letters
        for b, mark in enumerate(CODE[letter]):
            if b: quiet(1)                               # within a letter
            tone(1 if mark == "." else 3)
    return out

def main():
    word = sys.argv[1] if len(sys.argv) > 1 else "HELLO"
    wpm = int(sys.argv[2]) if len(sys.argv) > 2 else WPM
    samples = morse(word, wpm)
    data = struct.pack("<%dh" % len(samples), *samples)
    here = os.path.dirname(os.path.abspath(__file__))
    open(os.path.join(here, "..", "src", "boards", "tdeck", "startup.pcm"), "wb").write(data)
    print(word, "at", wpm, "words a minute:", len(data), "bytes,", round(len(samples) / R, 2), "s")

main()
