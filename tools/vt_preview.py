#!/usr/bin/env python3
"""Puts the names and markers from tools/vt_preview.cpp onto its picture and writes a PNG, twice the size. Needs Pillow.

Usage: tools/vt_preview.py picture.ppm labels.txt out.png
"""
import sys
from PIL import Image, ImageDraw, ImageFont

S = 2
im = Image.open(sys.argv[1]).convert('RGB').resize((480 * S, 222 * S), Image.NEAREST)
d = ImageDraw.Draw(im)
try:
    font = ImageFont.truetype('/System/Library/Fonts/Menlo.ttc', 10 * S)
except OSError:
    font = ImageFont.load_default()
for line in open(sys.argv[2], encoding='utf-8'):
    p = line.rstrip('\n').split('\t')
    if p[0] == 'place':
        x, y, big, text = int(p[1]) * S, int(p[2]) * S, p[3] == '1', p[4]
        d.text((x, y), text, font=font, fill=(30, 30, 30) if big else (75, 75, 75), anchor='mm', stroke_width=S, stroke_fill=(250, 249, 244))
        continue
    if p[0] == 'shield':
        x, y, blue, text = int(p[1]) * S, int(p[2]) * S, p[3] == '1', p[4]
        half = (3 * len(text) + 3) * S
        d.rounded_rectangle((x - half, y - 7 * S, x + half, y + 7 * S), radius=4 * S, fill=(30, 70, 160) if blue else 'white', outline='white' if blue else (40, 40, 40), width=S)
        d.text((x, y), text, font=font, fill='white' if blue else 'black', anchor='mm')
        continue
    if p[0] == 'mark':
        x, y, peak = int(p[1]) * S, int(p[2]) * S, p[3] == '1'
        if peak:
            d.line((x - 3 * S, y - 3 * S, x + 3 * S, y + 3 * S), fill='black', width=S)
            d.line((x - 3 * S, y + 3 * S, x + 3 * S, y - 3 * S), fill='black', width=S)
        else:
            d.ellipse((x - 7 * S, y - 7 * S, x + 7 * S, y + 7 * S), fill='#' + p[5], outline='white', width=S)
            d.text((x, y), p[4], font=font, fill='white', anchor='mm')
    else:
        x, y, angle, kind, prio, text = int(p[1]), int(p[2]), float(p[3]), int(p[4]), int(p[5]), p[6]
        w = int(d.textlength(text, font=font))
        if kind <= 1:
            bg = (236, 214, 170) if kind == 1 else (255, 200, 90) if prio >= 56 else (255, 225, 130) if prio >= 52 else (255, 255, 255)
            t = Image.new('RGBA', (w + 4 * S, 12 * S), bg + (255,))
            ImageDraw.Draw(t).text((2 * S, 6 * S), text, font=font, fill=(130, 10, 10) if kind == 1 else (20, 20, 20), anchor='lm')
            t = t.rotate(-angle, expand=True, resample=Image.BICUBIC)
            im.paste(t, (x * S - t.width // 2, y * S - t.height // 2), t)
        else:
            d.text((x * S, y * S), text, font=font, fill=(20, 60, 140) if kind == 2 else (20, 20, 20), stroke_width=S, stroke_fill=(250, 249, 244))
cx, cy = 240 * S, 111 * S
d.line((cx - 6 * S, cy, cx + 6 * S, cy), fill=(220, 0, 0), width=S)
d.line((cx, cy - 6 * S, cx, cy + 6 * S), fill=(220, 0, 0), width=S)
im.save(sys.argv[3])
