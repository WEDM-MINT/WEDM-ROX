#!/usr/bin/env python3
"""Generuje font8x16.h: ASCII 32..126, komorka 8x16, 1 bit/px, wiersz = 1 bajt (bit7 = lewy).
Dlaczego: czcionka z DejaVu Sans Mono przez PIL zamiast recznie
przepisywanej tablicy - mniej pomylek, czytelna na 128x160."""
from PIL import Image, ImageDraw, ImageFont
f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 13)
out = ["/* wygenerowane przez gen_font.py - nie edytowac */", "#include <stdint.h>",
       "static const uint8_t FONT8X16[95][16] = {"]
for c in range(32, 127):
    im = Image.new("1", (8, 16), 0)
    ImageDraw.Draw(im).text((0, -2), chr(c), font=f, fill=1)
    rows = []
    for y in range(16):
        b = 0
        for x in range(8):
            if im.getpixel((x, y)): b |= 0x80 >> x
        rows.append("0x%02X" % b)
    out.append("  {%s}, /* %r */" % (",".join(rows), chr(c)))
out.append("};")
open("font8x16.h", "w").write("\n".join(out) + "\n")
