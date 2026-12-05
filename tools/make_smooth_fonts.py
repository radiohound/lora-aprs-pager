#!/usr/bin/env python3
"""Makes src/smoothfonts_data.h: DejaVu Sans as smoothed (anti-aliased) fonts in the .vlw layout LovyanGFX reads.
Needs Pillow.  Usage:  python3 tools/make_smooth_fonts.py /path/to/DejaVuSans.ttf   (DejaVuSans-Bold.ttf must be beside it)
The font's licence is docs/DejaVu-LICENSE.txt."""
import struct, sys, os
from PIL import Image, ImageDraw, ImageFont

SIZES = ((18, ""), (13, ""), (12, ""), (11, ""), (15, "-Bold"), (20, "-Bold"), (10, ""), (12, "-Bold"))     # (px, which face)
CODES = list(range(0x21, 0x7F)) + [0xB0, 0xB7]      # printable ASCII, the degree sign and a middle dot (in rising order); the space's width is worked out by the graphics library

def vlw(path, size):
    font = ImageFont.truetype(path, size)
    table, bitmaps, up, down = b"", b"", 0, 0
    for code in CODES:
        ch = chr(code)
        x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")          # from the left end of the base line
        w, h = x1 - x0, y1 - y0
        img = Image.new("L", (w, h), 0)
        ImageDraw.Draw(img).text((-x0, -y0), ch, font=font, fill=255, anchor="ls")
        table += struct.pack(">7i", code, h, w, round(font.getlength(ch)), -y0, x0, 0)
        bitmaps += img.tobytes()
        up, down = max(up, -y0), max(down, y1)
    return struct.pack(">6i", len(CODES), 11, size, 0, up, down) + table + bitmaps, up + down

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    out = ["// Made by tools/make_smooth_fonts.py from DejaVu Sans (licence: docs/DejaVu-LICENSE.txt). Do not edit.", "#pragma once", "#include <stdint.h>", ""]
    for size, face in SIZES:
        data, tall = vlw(sys.argv[1].replace(".ttf", face + ".ttf"), size)
        name = "SMOOTH%d%s_VLW" % (size, "B" if face else "")
        out.append("// %d px%s: %d bytes, %d px from the highest letter top to the lowest tail" % (size, face.replace("-", " "), len(data), tall))
        out.append("static const uint8_t %s[] = {" % name)
        out += ["  " + ",".join(str(b) for b in data[i:i + 32]) + "," for i in range(0, len(data), 32)]
        out.append("};")
        print(size, len(data), "bytes,", tall, "px tall")
    open(os.path.join(os.path.dirname(__file__), "..", "src", "smoothfonts_data.h"), "w").write("\n".join(out) + "\n")

main()
