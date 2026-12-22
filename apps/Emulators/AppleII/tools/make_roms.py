#!/usr/bin/env python3
"""
Writes main/roms.h (system ROM, boot ROM of the disk controller) and main/font.h (characters).

usage: python3 make_roms.py [openii-iie-enhanced.rom]

The system ROM is OpenII (MIT license, see programs/README.md), downloaded when the file is not given: a free replacement
of the ROM of the enhanced Apple IIe. The ROM of the disk controller is assembled from diskrom.s and the characters are
drawn below: nothing here comes from the original ROMs.
"""

import hashlib
import os
import sys
import urllib.request

from asm65 import assemble

HERE = os.path.dirname(os.path.abspath(__file__))
MAIN = os.path.join(HERE, "..", "main")

OPENII_URL    = "https://raw.githubusercontent.com/cshepherd/openii/HEAD/releases/v1.0.5/openii-iie-enhanced.rom"
OPENII_SHA256 = "5aba9d4b0bf699423453269bc7df92fdebd8fe0fe4e089fe075ce5c95fa47a3e"

# 5x7 characters, $20-$7E: 5 columns, bit 0 = top
COLUMNS = """
0000000000 00005F0000 0007000700 147F147F14 242A7F2A12 2313086462 3649552250 0005030000
001C224100 0041221C00 14083E0814 08083E0808 0050300000 0808080808 0060600000 2010080402
3E5149453E 00427F4000 4261514946 2141454B31 1814127F10 2745454539 3C4A494930 0171090503
3649494936 064949291E 0036360000 0056360000 0814224100 1414141414 0041221408 0201510906
3E415D551E 7E1111117E 7F49494936 3E41414122 7F4141221C 7F49494941 7F09090901 3E4149497A
7F0808087F 00417F4100 2040413F01 7F08142241 7F40404040 7F020C027F 7F0408107F 3E4141413E
7F09090906 3E4151215E 7F09192946 4649494931 01017F0101 3F4040403F 1F2040201F 3F4038403F
6314081463 0708700807 6151494543 007F414100 0204081020 0041417F00 0402010204 4040404040
0001020400 2054545478 7F48444438 3844444420 384444487F 3854545418 087E090102 18A4A4A47C
7F08040478 00447D4000 4080847D00 7F10284400 00417F4000 7C04180478 7C08040478 3844444438
FC24242418 18242418FC 7C08040408 4854545420 043F444020 3C4040207C 1C2040201C 3C4030403C
4428102844 1CA0A0A07C 4464544C44 0008364100 00007F0000 0041360800 0804081008 7F7F7F7F7F
""".split()

# MouseText ($40-$5F of the alternate character set of the enhanced IIe)
MOUSETEXT = """
...#... ..##... .##.##. ####### ######. ######. ####### .##.##.
...#... ..#.#.. .#.#.#. #.....# #....#. #....#. #.....# .#####.
#...... ##..... ###.... ####... #####.. ###.... #.##... ..##...
####### .#...#. ..#.#.. ...#... ..#.#.. .#.#.#. ####### .......
......# .....#. .....#. #...#.. .#..#.. ..#.#.. ...#... .......
######. #####.# #####.# .###.## #.##.## ##.#.## ###.### #######
#####.# ##.##.# #..##.# .......  #..#### ##.#### ####### #######
####### ....... ####### ....... ####### ....... ....... #######
...#... ..#.... .#..... ####### .#..... ..#.... ...#... .......
....... ....... ....... ....... ....... ....... #..#..# .......
...#... ...#... ...#... ...#... #..#..# .#.#.#. ..###.. ...#...
...#... ..###.. .#.#.#. #..#..# ...#... ...#... ...#... ...#...
####### ....... ....... ....... ....... ....... ....... .......
......# ......# ..#...# .#....# ####### .#..... ..#.... .......
####### ####### ####### ####### ####### ####### ####### #######
#...... #..#... #.##... #.##### #.##### #.##... #..#... #......
......# ...#..# ...##.# #####.# #####.# ...##.# ...#..# ......#
####### ..###.. ..###.. ..###.. ####### .#####. ..###.. ...#...
...#... ..###.. .#####. ####### ..###.. ..###.. ..###.. #######
....... ....... ....... ####### ....... ....... ....... .......
#...... #...... #...... #...... #...... #...... #...... #######
...#... ....#.. .....#. ####### .....#. ....#.. ...#... .......
#.#.#.. .#.#.#. #.#.#.. .#.#.#. #.#.#.. .#.#.#. #.#.#.. .#.#.#.
.#.#.#. #.#.#.# .#.#.#. #.#.#.# .#.#.#. #.#.#.# .#.#.#. #.#.#.#
.#####. #.....# #...... #...... #...... #...... #...... #######
....... ....... ######. ......# ......# ......# ......# #######
......# ......# ......# ......# ......# ......# ......# ......#
...#... ..###.. .#####. ####### .#####. ..###.. ...#... .......
####### ....... ....... ....... ....... ....... ....... #######
..#.#.. ..#.#.. ###.### ....... ###.### ..#.#.. ..#.#.. .......
####### ......# ..##..# .####.# .####.# ..##..# ......# #######
#...... #...... #...... #...... #...... #...... #...... #......
"""


def rows(data, columns=16):
    out = ""
    for i in range(0, len(data), columns):
        out += "  " + " ".join("0x%02x," % b for b in data[i:i + columns]) + "\n"
    return out


def font():
    out = bytearray()
    lines = [l.split() for l in MOUSETEXT.strip().split("\n")]
    assert len(lines) == 32
    for l in lines:
        assert len(l) == 8, l
        for r in l:
            assert len(r) == 7, l
            out.append(sum(1 << i for i, c in enumerate(r) if c == "#"))
    assert len(COLUMNS) == 96
    for c in COLUMNS:
        assert len(c) == 10, c
        cols = bytes.fromhex(c)
        for y in range(8):
            out.append(sum(2 << x for x in range(5) if cols[x] >> y & 1))
    return out


def main():
    if len(sys.argv) > 1:
        rom = open(sys.argv[1], "rb").read()
    else:
        rom = urllib.request.urlopen(OPENII_URL).read()
    assert len(rom) == 16384 and hashlib.sha256(rom).hexdigest() == OPENII_SHA256, "not the expected OpenII ROM"

    org, disk = assemble(open(os.path.join(HERE, "diskrom.s")).read())
    disk = disk[:256] + disk[512:]
    disk += bytes(-len(disk) % 256)

    with open(os.path.join(MAIN, "roms.h"), "w") as f:
        f.write("// Written by tools/make_roms.py\n\n#pragma once\n\n#include <stdint.h>\n\n\nnamespace a2 {\n\n\n")
        f.write("// OpenII 1.0.5, enhanced Apple IIe: $C000-$FFFF. MIT license, see programs/README.md\n")
        f.write("inline const uint8_t OpenIIROM[%d] = {\n%s};\n\n\n" % (len(rom), rows(rom, 32)))
        f.write("// FabGL2 disk controller, tools/diskrom.s: $C600-$C6FF and the expansion ROM ($C800...)\n")
        f.write("inline const uint8_t DiskROM[%d] = {\n%s};\n\n\n}  // namespace a2\n" % (len(disk), rows(disk)))
    with open(os.path.join(MAIN, "font.h"), "w") as f:
        f.write("// Written by tools/make_roms.py\n\n#pragma once\n\n#include <stdint.h>\n\n\nnamespace a2 {\n\n\n")
        f.write("// 128 characters of 7x8 dots, bit 0 = left: 32 of MouseText, then ASCII $20-$7F\n")
        f.write("inline const uint8_t Font[1024] = {\n%s};\n\n\n}  // namespace a2\n" % rows(font(), 8))


if __name__ == "__main__":
    main()
