#!/usr/bin/env python3
"""Draws docs/tdeck-keyboard/header.png: the T-Deck Plus keyboard processor's six holes and how a USB-serial adapter connects to them.
A diagram, not a photograph, and not to scale. Needs Pillow.  Usage: python3 tools/make_keyboard_header_diagram.py /path/to/DejaVuSans.ttf"""
import os, sys
from PIL import Image, ImageDraw, ImageFont

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    K = 2; W, H = 900, 520
    im = Image.new("RGB", (W*K, H*K), (255, 255, 255)); d = ImageDraw.Draw(im)
    F = lambda n, b=False: ImageFont.truetype(sys.argv[1].replace(".ttf", "-Bold.ttf") if b else sys.argv[1], n*K)
    def box(x0, y0, x1, y1, r, fill, line=None, w=2): d.rounded_rectangle([x0*K, y0*K, x1*K, y1*K], r*K, fill=fill, outline=line, width=w*K)
    def text(x, y, s, n=16, c=(30, 30, 30), b=False, a="lm"): d.text((x*K, y*K), s, font=F(n, b), fill=c, anchor=a)
    def line(pts, c, w=4): d.line([(x*K, y*K) for x, y in pts], fill=c, width=w*K, joint="curve")
    text(W/2, 28, "T-Deck Plus: the keyboard processor's six holes", 22, b=True, a="mm")
    text(W/2, 54, "a diagram, not to scale", 13, (110, 110, 110), a="mm")
    # the board's edge with the processor beside the holes
    box(60, 80, 400, 470, 14, (28, 36, 44))
    text(76, 102, "T-Deck board (edge on the right)", 14, (200, 210, 220))
    box(78, 215, 174, 315, 6, (12, 14, 18), (90, 100, 112)); text(126, 252, "ESP32-C3", 15, (220, 225, 232), True, "mm"); text(126, 276, "keyboard", 13, (160, 170, 182), a="mm")
    text(366, 118, "reset button end", 13, (255, 210, 90), a="rm"); text(366, 446, "far end", 13, (255, 210, 90), a="rm")
    # the adapter
    box(660, 130, 850, 420, 14, (32, 90, 160)); text(755, 154, "USB-serial adapter", 15, (255, 255, 255), True, "mm"); text(755, 176, "3.3 V", 14, (205, 225, 250), a="mm")
    holes = [("1  TX", "RXD", (30, 140, 70)), ("2  RX", "TXD", (220, 130, 20)), ("3  BOOT", None, (150, 60, 170)),
             ("4  RST", None, None), ("5  GND", "GND", (40, 40, 40)), ("6  VCC", None, None)]
    adapter_y = {"RXD": 215, "TXD": 265, "GND": 365}
    for i, (name, pin, colour) in enumerate(holes):
        y = 150 + i*54
        box(352, y-14, 380, y+14, 14, (225, 185, 90)); d.ellipse([(360)*K, (y-6)*K, (372)*K, (y+6)*K], fill=(28, 36, 44))
        text(340, y, name, 15, (255, 255, 255), True, "rm")
        if pin:
            ay = adapter_y[pin]; line([(380, y), (470 + i*12, y), (590 + i*6, ay), (660, ay)], colour)
            box(660, ay-15, 722, ay+15, 6, (240, 244, 250)); text(691, ay, pin, 14, b=True, a="mm")
    # BOOT to ground, only while switching on
    by = 150 + 2*54; gy = 150 + 4*54
    line([(380, by), (474, by), (474, gy), (470 + 4*12, gy)], (150, 60, 170), 3)
    text(486, (by+gy)/2 + 4, "jumper to GND while", 13, (150, 60, 170), True); text(486, (by+gy)/2 + 24, "switching on, then off", 13, (150, 60, 170), True)
    text(412, 150 + 3*54 + 2, "leave", 13, (120, 120, 120)); text(412, 150 + 5*54, "leave: no power wire", 14, (190, 40, 40), True)
    text(W/2, 496, "Adapter RXD goes to the board's TX, adapter TXD to the board's RX. Never connect the adapter's 3.3 V or 5 V.", 14, a="mm")
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "tdeck-keyboard", "header.png")
    im.resize((W, H), Image.LANCZOS).save(out, optimize=True); print(os.path.getsize(out), "bytes")

main()
