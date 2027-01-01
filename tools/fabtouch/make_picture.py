#!/usr/bin/env python3
"""Converts a picture (PNG, JPEG...) to a C++ header with a fabgl::touch::Picture

Use: make_picture.py <picture> <name> [width [height]] > picture.h
"""

import sys
from PIL import Image


def convert(image, name):
    image = image.convert("RGBA")
    w, h = image.size
    data = list(image.get_flattened_data() if hasattr(image, "get_flattened_data") else image.getdata())
    pixels = [(r * 31 + 127) // 255 << 11 | (g * 63 + 127) // 255 << 5 | (b * 31 + 127) // 255 for r, g, b, _ in data]
    alpha = [(a * 32 + 127) // 255 for *_, a in data]
    opaque = all(a == 32 for a in alpha)

    def rows(values, form):
        return "\n".join("  " + " ".join(form % v + "," for v in values[i:i + w]) for i in range(0, len(values), w))

    out = ["// made by tools/fabtouch/make_picture.py", "", "#pragma once", "", '#include "touch/ftrender.h"', "", ""]
    out += [f"static const fabgl::touch::RGB565 {name}_pixels[] = {{", rows(pixels, "0x%04x"), "};", "", ""]
    if not opaque:
        out += [f"static const uint8_t {name}_alpha[] = {{", rows(alpha, "%d"), "};", "", ""]
    out += [f"static const fabgl::touch::Picture {name} = {{ {w}, {h}, {name}_pixels, {'nullptr' if opaque else name + '_alpha'} }};"]
    return "\n".join(out)


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    picture = Image.open(sys.argv[1]).convert("RGBA")
    if len(sys.argv) > 3:
        width = int(sys.argv[3])
        height = int(sys.argv[4]) if len(sys.argv) > 4 else round(picture.height * width / picture.width)
        picture = picture.resize((width, height), Image.LANCZOS)
    print(convert(picture, sys.argv[2]))
