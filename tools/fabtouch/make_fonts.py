#!/usr/bin/env python3
"""Builds components/fabgl/src/touch/ftfontsdata.h: fonts and icons of FabTouch, antialiased (4 bits per pixel).

    python3 tools/fabtouch/make_fonts.py        (requires Pillow)

Letters: Barlow Semi Condensed (tools/fabtouch/fonts, SIL Open Font License, see fonts/OFL.txt).
Icons: drawn here, on a 24x24 grid.
"""
import math
import os
from PIL import Image, ImageChops, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "components", "fabgl", "src", "touch", "ftfontsdata.h")
MEDIUM = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")
BOLD = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")

TEXT = list(range(0x20, 0x7F)) + list(range(0xA0, 0x100)) + [ord(c) for c in "–—‘’“”„•…€‹›"]
DIGITS = [ord(c) for c in " 0123456789:.,+-–%/°"]

FONTS = [("Text", MEDIUM, TEXT, (13, 15, 17, 20)),
         ("Bold", BOLD, TEXT, (15, 18, 21, 28)),
         ("Digits", BOLD, DIGITS, (32, 44, 60))]

ICON_SIZES = (18, 24, 30, 36)


def arc(cx, cy, r, a0, a1, n=40):
    """points of an arc, degrees clockwise from 3 o'clock"""
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
             cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def blade(a):
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
    p = arc(4.6, 0, 3.6, 180, 540)
    return [(12 + x * c - y * 1.0 * s, 12 + x * s + y * 1.0 * c) for x, y in p]


# name: list of strokes (lists of points) or ("dot", x, y, radius)
ICONS = [
    ("Home",     [[(3, 11.5), (12, 3.5), (21, 11.5)], [(5.5, 9.5), (5.5, 20), (18.5, 20), (18.5, 9.5)]]),
    ("Sliders",  [[(4, 7), (11, 7)], [(18, 7), (20, 7)], arc(14.5, 7, 3, 0, 360),
                  [(4, 17), (6, 17)], [(13, 17), (20, 17)], arc(9.5, 17, 3, 0, 360)]),
    ("Lamp",     [arc(12, 9.5, 6, 125, 415) + [(15, 17.5), (9, 17.5), arc(12, 9.5, 6, 125, 126, 1)[0]], [(10, 21), (14, 21)]]),
    ("Fan",      [blade(0), blade(90), blade(180), blade(270)]),
    ("Lock",     [[(6, 11), (18, 11), (18, 20), (6, 20), (6, 11)], [(8.5, 11)] + arc(12, 7.5, 3.5, 180, 360) + [(15.5, 11)]]),
    ("Music",    [[(9, 18), (9, 5.5), (19, 3.5), (19, 16)], arc(6.3, 18, 2.7, 0, 360), arc(16.3, 16, 2.7, 0, 360)]),
    ("Wifi",     [arc(12, 19, 14, 225, 315), arc(12, 19, 9, 225, 315), arc(12, 19, 4, 225, 315), ("dot", 12, 19, 1.4)]),
    ("Check",    [[(4.5, 12.5), (10, 18), (20, 6.5)]]),
    ("Close",    [[(6, 6), (18, 18)], [(18, 6), (6, 18)]]),
    ("Plus",     [[(12, 5), (12, 19)], [(5, 12), (19, 12)]]),
    ("Minus",    [[(5, 12), (19, 12)]]),
    ("Back",     [[(14.5, 5), (7.5, 12), (14.5, 19)]]),
    ("Forward",  [[(9.5, 5), (16.5, 12), (9.5, 19)]]),
    ("Menu",     [[(4, 6.5), (20, 6.5)], [(4, 12), (20, 12)], [(4, 17.5), (20, 17.5)]]),
    ("Sun",      [arc(12, 12, 4, 0, 360)] + [[(12 + 7 * math.cos(a), 12 + 7 * math.sin(a)),
                                              (12 + 9 * math.cos(a), 12 + 9 * math.sin(a))]
                                             for a in (i * math.pi / 4 for i in range(8))]),
    ("Up",       [[(5, 15.5), (12, 8.5), (19, 15.5)]]),
    ("Down",     [[(5, 8.5), (12, 15.5), (19, 8.5)]]),
    ("Gear",     [arc(12, 12, 3, 0, 360), [(12 + r * math.cos(math.radians(a * 45 + d)), 12 + r * math.sin(math.radians(a * 45 + d)))
                                           for a in range(8) for d, r in ((-14, 7), (-9, 9.3), (9, 9.3), (14, 7))] + [(12 + 7 * math.cos(math.radians(-14)), 12 + 7 * math.sin(math.radians(-14)))]]),
    ("Bell",     [arc(12, 10, 6, 180, 360) + [(18, 14), (20, 17), (4, 17), (6, 14), (6, 10)], arc(12, 18.5, 2.2, 20, 160)]),
    ("Search",   [arc(10.5, 10.5, 6, 0, 360), [(15, 15), (20, 20)]]),
    ("Heart",    [[(12, 20), (4.2, 11.8)] + arc(7.8, 8.6, 4.4, 140, 317) + arc(16.2, 8.6, 4.4, 223, 400) + [(12, 20)]]),
    ("Star",     [[(12 + r * math.sin(math.radians(a * 36)), 12.6 - r * math.cos(math.radians(a * 36))) for a, r in ((i, 9 if i % 2 == 0 else 3.9) for i in range(11))]]),
    ("Trash",    [[(4, 6.5), (20, 6.5)], [(9, 6.5), (9.5, 3.5), (14.5, 3.5), (15, 6.5)], [(6, 6.5), (7, 20.5), (17, 20.5), (18, 6.5)], [(10, 10.5), (10, 16.5)], [(14, 10.5), (14, 16.5)]]),
    ("Edit",     [[(4, 20), (5, 15.5), (15.5, 5), (19, 8.5), (8.5, 19), (4, 20)], [(13, 7.5), (16.5, 11)]]),
    ("User",     [arc(12, 8, 4, 0, 360), arc(12, 20.5, 7.5, 180, 360)]),
    ("Power",    [arc(12, 12.5, 7.5, -50, 230), [(12, 3.5), (12, 12)]]),
    ("Play",     [[(7, 4.5), (19, 12), (7, 19.5), (7, 4.5)]]),
    ("Pause",    [[(8, 5), (8, 19)], [(16, 5), (16, 19)]]),
    ("Stop",     [[(6, 6), (18, 6), (18, 18), (6, 18), (6, 6)]]),
    ("Clock",    [arc(12, 12, 8.5, 0, 360), [(12, 7), (12, 12), (15.5, 14)]]),
    ("Calendar", [[(4, 6), (20, 6), (20, 20), (4, 20), (4, 6)], [(4, 10.5), (20, 10.5)], [(8, 3.5), (8, 7.5)], [(16, 3.5), (16, 7.5)]]),
    ("Info",     [arc(12, 12, 8.5, 0, 360), [(12, 11.5), (12, 16)], ("dot", 12, 8, 1.3)]),
    ("Warning",  [[(12, 4), (21, 20), (3, 20), (12, 4)], [(12, 10), (12, 14.5)], ("dot", 12, 17.2, 1.2)]),
    ("Moon",     [arc(12, 12, 8.5, 60, 290) + arc(16.5, 8.5, 6.6, 222, 97)]),
    ("Drop",     [[(12, 3.5)] + arc(12, 14, 6.5, -32, 212) + [(12, 3.5)]]),
    ("Palette",  [arc(12, 12, 8.5, 60, 360) + [(18.5, 15), (14.5, 15), (14, 17.5), (16.2, 19.3)], ("dot", 8, 10.5, 1.4), ("dot", 12, 7.5, 1.4), ("dot", 16, 10, 1.4)]),
    ("Shift",    [[(12, 4), (20, 12.5), (15.5, 12.5), (15.5, 19.5), (8.5, 19.5), (8.5, 12.5), (4, 12.5), (12, 4)]]),
    ("Backspace", [[(8.5, 5.5), (21, 5.5), (21, 18.5), (8.5, 18.5), (3, 12), (8.5, 5.5)], [(11.5, 9.5), (16.5, 14.5)], [(16.5, 9.5), (11.5, 14.5)]]),
    ("Return",   [[(19.5, 5.5), (19.5, 13), (5, 13)], [(9.5, 8.5), (5, 13), (9.5, 17.5)]]),
    ("Eye",      [arc(12, 19.2, 11.5, 218, 322) + arc(12, 4.8, 11.5, 38, 142), arc(12, 12, 2.8, 0, 360)]),
    ("KeyboardDown", [[(3, 4), (21, 4), (21, 14), (3, 14), (3, 4)], [(8, 11), (16, 11)], ("dot", 7.5, 7.5, 1.1), ("dot", 12, 7.5, 1.1), ("dot", 16.5, 7.5, 1.1), [(9, 17.5), (12, 20.5), (15, 17.5)]]),
    ("Microphone", [arc(12, 7, 3.5, 180, 360) + arc(12, 11, 3.5, 0, 180) + [(8.5, 7)], arc(12, 11, 7, 0, 180), [(12, 18), (12, 21)], [(8.5, 21), (15.5, 21)]]),
    ("Record",   [arc(12, 12, 8.5, 0, 360), ("dot", 12, 12, 4.2)]),
    ("Previous", [[(6, 5), (6, 19)], [(18.5, 5), (9.5, 12), (18.5, 19), (18.5, 5)]]),
    ("Next",     [[(18, 5), (18, 19)], [(5.5, 5), (14.5, 12), (5.5, 19), (5.5, 5)]]),
    ("List",     [("dot", 4.5, 6, 1.5), ("dot", 4.5, 12, 1.5), ("dot", 4.5, 18, 1.5), [(9.5, 6), (20, 6)], [(9.5, 12), (20, 12)], [(9.5, 18), (20, 18)]]),
    ("Notes",    [[(3.5, 18), (8.5, 18)], [(8, 13), (13, 13)], [(13, 8), (18, 8)], [(3.5, 5), (7.5, 5)], [(16, 15.5), (20.5, 15.5)]]),
    ("Mixer",    [[(5.5, 4), (5.5, 11)], [(5.5, 17), (5.5, 20)], [(3, 14), (8, 14)], [(12, 4), (12, 6)], [(12, 12), (12, 20)], [(9.5, 9), (14.5, 9)],
                  [(18.5, 4), (18.5, 12)], [(18.5, 18), (18.5, 20)], [(16, 15), (21, 15)]]),
    ("Folder",   [[(3.5, 19), (3.5, 5), (9.5, 5), (12, 8), (20.5, 8), (20.5, 19), (3.5, 19)]]),
    ("Spectrum", [[(4, 19), (4, 13)], [(8, 19), (8, 6)], [(12, 19), (12, 10)], [(16, 19), (16, 4)], [(20, 19), (20, 14)]]),
    ("TuningFork", [[(7.5, 3.5)] + arc(12, 9, 4.5, 180, 0) + [(16.5, 3.5)], [(12, 13.5), (12, 20.5)]]),
    ("Wave",     [[(3 + i * .45, 12 - 7 * math.sin(i * math.pi / 20)) for i in range(41)]]),
]


def icon(strokes, size):
    S = 8
    k = size * S / 24
    img = Image.new("L", (size * S, size * S), 0)
    d = ImageDraw.Draw(img)
    r = k                       # stroke width 2
    for s in strokes:
        if s[0] == "dot":
            _, x, y, q = s
            d.ellipse([(x - q) * k, (y - q) * k, (x + q) * k, (y + q) * k], fill=255)
            continue
        p = [(x * k, y * k) for x, y in s]
        d.line(p, fill=255, width=round(2 * r))
        for x, y in p:
            d.ellipse([x - r, y - r, x + r, y + r], fill=255)
    return img.resize((size, size), Image.BOX)


data = bytearray()
glyphs = []
fonts = []


def add(img, code, left, top, advance):
    """img = coverage; top = rows from the top of the line"""
    box = img.getbbox()
    if box:
        img = img.crop(box)
        left += box[0]
        top += box[1]
        w, h = img.size
    else:
        w = h = left = top = 0
    glyphs.append((code, len(data), w, h, left, top, advance))
    px = img.tobytes() if w else b""
    for y in range(h):
        row = [(v * 15 + 127) // 255 for v in px[y * w:y * w + w]]
        if w & 1:
            row.append(0)
        for x in range(0, len(row), 2):
            data.append(row[x] << 4 | row[x + 1])


for family, path, codes, sizes in FONTS:
    for size in sizes:
        f = ImageFont.truetype(path, size)
        ascent, descent = f.getmetrics()
        first = len(glyphs)
        for c in sorted(set(codes)):
            ch = chr(c)
            img = Image.new("L", (size * 3, ascent + descent + size), 0)
            ImageDraw.Draw(img).text((size, size // 2), ch, fill=255, font=f)
            add(img, c, -size, -(size // 2), round(f.getlength(ch)))
        fonts.append((family, size, ascent, ascent + descent, first, len(glyphs) - first))
for size in ICON_SIZES:
    first = len(glyphs)
    for i, (name, strokes) in enumerate(ICONS):
        add(icon(strokes, size), i, 0, 0, size)
    fonts.append(("Icons", size, size, size, first, len(glyphs) - first))

with open(OUT, "w") as o:
    o.write("// Generated by tools/fabtouch/make_fonts.py: don't edit\n"
            "// Letters: Barlow Semi Condensed, Copyright 2017 The Barlow Project Authors, SIL Open Font License 1.1\n\n")
    o.write("static const uint8_t FontData[] = {\n")
    for i in range(0, len(data), 24):
        o.write(",".join(map(str, data[i:i + 24])) + ",\n")
    o.write("};\n\n// code, offset, width, height, left, top, advance\nstatic const Glyph FontGlyphs[] = {\n")
    for g in glyphs:
        o.write("{%d,%d,%d,%d,%d,%d,%d},\n" % g)
    o.write("};\n\n")
    for family in ("Text", "Bold", "Digits", "Icons"):
        o.write("static const Font Font%s[] = {\n" % family)
        for f in fonts:
            if f[0] == family:
                o.write("  { %d, %d, %d, %d, FontGlyphs + %d, FontData },\n" % (f[1], f[2], f[3], f[5], f[4]))
        o.write("};\n")
print("%d glyphs, %d bytes" % (len(glyphs), len(data)))
print("enum class Icon : uint8_t { " + ", ".join(n for n, _ in ICONS) + " };")
