#!/usr/bin/env python3
"""Makes src/boards/tdeck/startup.pcm, the T-Deck's start-up "ta-da" (16 kHz, 16 bit, mono): a short C major chord and then a long, full one,
synthesized here from scratch: detuned voices for each note (an ensemble), brass that brightens as it starts, strings under it, a little
hall echo.  Needs numpy.  Usage:  python3 tools/make_startup_sound.py"""
import math, os, random
import numpy as np
R = 16000
PEAK = 3750          # a quarter of full strength (12 dB down) below the other sounds: at their level it grated, heard at every start
random.seed(7)

def env(n, attack, release):
    t = np.arange(n)/R
    return np.minimum(1.0, t/attack) * np.minimum(1.0, (n-1-np.arange(n))/(release*R))

def voice(hz, n, bright, detune, vib):
    t = np.arange(n)/R
    f = hz*(1+detune) * (1 + vib*np.sin(2*math.pi*(5.2+random.random())*t + random.random()*6)*np.minimum(1, t/0.35))
    ph = 2*math.pi*np.cumsum(f)/R + random.random()*6
    out = np.zeros(n); opening = np.minimum(1.0, 0.35 + t/0.07)          # the upper partials come in just after the start
    for k in range(1, 12):
        if hz*k > 6500: break
        out += (1.0/k**bright) * (opening**((k-1)*0.7)) * np.sin(k*ph)
    return out

def section(notes, ms, bright, spread, vib, attack, release):
    n = R*ms//1000; out = np.zeros(n)
    for hz, level in notes:
        for d in (-spread, 0.0, spread*0.8):
            out += level*voice(hz, n, bright, d, vib)
    return out*env(n, attack, release)/len(notes)

def hall(x, wet):
    out = x.copy()
    for ms, g in ((29, .55), (41, .50), (53, .45), (71, .38)):
        d = R*ms//1000; y = np.zeros_like(x)
        for i in range(d, len(x)): y[i] = x[i-d] + g*y[i-d]
        out += wet*y/4
    return out

G3, C4, E4, G4, C5, E5, G5, C6 = 196.0, 261.6, 329.6, 392.0, 523.3, 659.3, 784.0, 1046.5
LOW = [(G3, .75), (C4, .85), (G4, .35), (C5, .5), (E5, .55), (G5, .7)]
HIGH = [(C6, .45), (E5*2, .8), (G5*2, .35), (C6*2, .45), (G5*4, .22)]       # the shimmer on top
STRINGS = [(C4, .7), (E4, .5), (G4, .5), (C5, .7), (E5, .6)]

def chord(ms, swell, release):
    brass = section(LOW, ms, 0.95, .0045, .005, .018, release)
    top = section(HIGH, ms, 1.6, .003, .006, .025, release)
    strings = section(STRINGS, ms, 1.6, .009, .008, .035, release)
    s = np.arange(len(brass))/R
    return (0.85*brass + 0.75*top + 0.55*strings)*(1.0 + swell*np.exp(-((s-0.8)/0.35)**2))

def main():
    for _ in range(1584): random.random()       # the same starting point as the version that was chosen by ear
    mix = np.zeros(int(R*2.4))
    for sig, at, level in ((chord(170, 0.0, .045), 0.02, .75), (chord(1450, 0.22, .35), 0.21, 1.0)):     # "ta", "DAAA"
        i = int(at*R); mix[i:i+len(sig)] += level*sig[:len(mix)-i]
    mix = hall(mix, .6); mix = np.tanh(1.4*mix/np.max(np.abs(mix)))
    mix *= np.minimum(1, (len(mix)-np.arange(len(mix)))/(0.3*R))
    data = (mix/np.max(np.abs(mix))*PEAK).astype("<i2").tobytes()
    open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "boards", "tdeck", "startup.pcm"), "wb").write(data)
    print(len(data), "bytes,", len(data)/2/R, "s")

main()
