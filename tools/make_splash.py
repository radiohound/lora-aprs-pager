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
    P = lambda pts: [(x*K, y*K) for x, y in pts]
    ridge = [(20, 140), (95, 80), (125, 102), (175, 48), (240, 118), (262, 100), (300, 140)]
    d.polygon(P(ridge), fill=ROCK)
    d.line(P(ridge), fill=RIDGE, width=3*K, joint="curve")
    d.ellipse([(175-6)*K, (48-6)*K, (175+6)*K, (48+6)*K], fill=CALL)
    for r in (17, 29):
        for a0, a1 in ((200, 250), (290, 340)):
            d.arc([(175-r)*K, (48-r)*K, (175+r)*K, (48+r)*K], a0, a1, fill=CALL, width=4*K)
    im = im.resize((320, 240), Image.LANCZOS); d = ImageDraw.Draw(im)
    bold = lambda n: ImageFont.truetype(sys.argv[1].replace(".ttf", "-Bold.ttf"), n)
    d.text((160, 172), "K6ATV Labs", font=bold(32), fill=(255, 255, 255), anchor="mm")
    d.text((160, 204), "LoRa APRS everything", font=ImageFont.truetype(sys.argv[1], 13), fill=(150, 170, 190), anchor="mm")
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "boards", "tdeck", "splash.png")
    im.save(out, optimize=True); print(os.path.getsize(out), "bytes")

main()
