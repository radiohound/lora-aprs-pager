#!/usr/bin/env python3
"""Makes src/boards/tpager/splash.png, the pager's start-up picture (480 x 222): the ridge with a station calling from its summit at the left, the maker's name,
the tag line and the web address at the right. The firmware writes the version between the tag line and the web address, and the map credits window sits over
the bottom (src/app/app.cpp, drawSplash). Same artwork as the T-Deck's (tools/make_splash.py). Needs Pillow.
Usage:  python3 tools/make_splash_pager.py /path/to/DejaVuSans.ttf      (DejaVuSans-Bold.ttf must be beside it; the licence is docs/DejaVu-LICENSE.txt)"""
import os, sys
from PIL import Image, ImageDraw, ImageFont
K = 4                                              # drawn four times larger, then reduced: smooth edges
W, H = 480, 222
BG, ROCK, RIDGE, CALL = (6, 14, 28), (28, 90, 72), (90, 220, 150), (255, 190, 60)

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    im = Image.new("RGB", (W * K, H * K), BG); d = ImageDraw.Draw(im)
    S, ox, oy = 0.6, 64, 40                        # the ridge keeps to the top half, at the left: its arcs start level with the top of "K6ATV Labs" (y 26) and its base ends at y=100, level with the web address (the credits window covers y 105 and below). Lowered from 16 at Walter's request, and moved right (ox 10 -> 64) so that its right end is 30 px from the name
    X, Y = (lambda x: ox + (x - 20) * S), (lambda y: oy + (y - 40) * S)
    P = lambda pts: [(X(x) * K, Y(y) * K) for x, y in pts]
    ridge = [(20, 140), (95, 80), (125, 102), (175, 48), (240, 118), (262, 100), (300, 140)]
    d.polygon(P(ridge), fill=ROCK)
    d.line(P(ridge), fill=RIDGE, width=2 * K, joint="curve")
    cx, cy = X(175), Y(48)
    d.ellipse([(cx - 4) * K, (cy - 4) * K, (cx + 4) * K, (cy + 4) * K], fill=CALL)
    for r in (10, 17):
        for a0, a1 in ((200, 250), (290, 340)):
            d.arc([(cx - r) * K, (cy - r) * K, (cx + r) * K, (cy + r) * K], a0, a1, fill=CALL, width=int(2.5 * K))
    im = im.resize((W, H), Image.LANCZOS); d = ImageDraw.Draw(im)
    reg = lambda n: ImageFont.truetype(sys.argv[1], n)
    bold = lambda n: ImageFont.truetype(sys.argv[1].replace(".ttf", "-Bold.ttf"), n)
    d.text((262, 44), "K6ATV Labs", font=bold(30), fill=(255, 255, 255), anchor="ls")
    d.text((264, 66), "LoRa APRS everything", font=reg(13), fill=(150, 170, 190), anchor="ls")
    d.text((264, 101), "lora-aprs.org", font=reg(11), fill=(110, 130, 150), anchor="ls")
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "boards", "tpager", "splash.png")
    im.save(out, optimize=True); print("wrote", os.path.normpath(out), os.path.getsize(out), "bytes")

if __name__ == "__main__":
    main()
