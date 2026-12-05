#!/usr/bin/env python3
"""Makes src/boards/tdeck/splash.png, the T-Deck's start-up picture (320 x 240): a ridge with a station calling from its summit and the
maker's name. The version is written under it by the firmware. Needs Pillow.  Usage:  python3 tools/make_splash.py /path/to/DejaVuSans.ttf
(DejaVuSans-Bold.ttf must be beside it)"""
import os, sys
from PIL import Image, ImageDraw, ImageFont
K = 4                                              # drawn four times larger, then reduced: smooth edges
BG, ROCK, RIDGE, CALL = (6, 14, 28), (28, 90, 72), (90, 220, 150), (255, 190, 60)

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    im = Image.new("RGB", (320*K, 240*K), BG); d = ImageDraw.Draw(im)
    S = .55                                        # the ridge and the name keep to the top half: the map credits go below
    X, Y = (lambda x: 160 + (x - 160)*S), (lambda y: 4 + (y - 19)*S)
    P = lambda pts: [(X(x)*K, Y(y)*K) for x, y in pts]
    ridge = [(20, 140), (95, 80), (125, 102), (175, 48), (240, 118), (262, 100), (300, 140)]
    d.polygon(P(ridge), fill=ROCK)
    d.line(P(ridge), fill=RIDGE, width=2*K, joint="curve")
    cx, cy = X(175), Y(48)
    d.ellipse([(cx-4)*K, (cy-4)*K, (cx+4)*K, (cy+4)*K], fill=CALL)
    for r in (10, 17):
        for a0, a1 in ((200, 250), (290, 340)):
            d.arc([(cx-r)*K, (cy-r)*K, (cx+r)*K, (cy+r)*K], a0, a1, fill=CALL, width=int(2.5*K))
    im = im.resize((320, 240), Image.LANCZOS); d = ImageDraw.Draw(im)
    bold = lambda n: ImageFont.truetype(sys.argv[1].replace(".ttf", "-Bold.ttf"), n)
    d.text((160, 82), "K6ATV Labs", font=bold(24), fill=(255, 255, 255), anchor="mm")
    d.text((160, 99), "LoRa APRS everything", font=ImageFont.truetype(sys.argv[1], 11), fill=(150, 170, 190), anchor="mm")
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "boards", "tdeck", "splash.png")
    im.save(out, optimize=True); print(os.path.getsize(out), "bytes")

main()
