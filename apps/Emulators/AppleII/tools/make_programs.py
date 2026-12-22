#!/usr/bin/env python3
"""
Builds the programs included in the Apple II emulator.

  tools/make_programs.py [--disks <dir>]

programs/*.bas (Applesoft) and programs/*.s (6502 assembly) become bootable disks without operating system (there is no
free DOS): main/programs/<id>.h, the first sectors of a disk image in DOS 3.3 order. programs/*.dsk (disks of other
authors, see programs/README.md) are included unchanged. main/programs.h is the list.
--disks also writes the complete disk images (.dsk), for a real Apple II or another emulator.

Header of a source: "#title:", "#desc:", "#kind:", "#year:" (BASIC) or ";title:" (assembly). For a .dsk: <id>.txt.
"""

import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import asm65    # noqa: E402

APP      = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
AUTHOR   = "Fabrizio Di Vittorio"
DOSORDER = [0x0, 0x7, 0xe, 0x6, 0xd, 0x5, 0xc, 0x4, 0xb, 0x3, 0xa, 0x2, 0x9, 0x1, 0x8, 0xf]    # physical -> DOS
READORDER = [0, 2, 4, 6, 8, 10, 12, 14, 1, 3, 5, 7, 9, 11, 13, 15]                             # of bootloader.s

TOKENS = """END FOR NEXT DATA INPUT DEL DIM READ GR TEXT PR# IN# CALL PLOT HLIN VLIN HGR2 HGR HCOLOR= HPLOT DRAW XDRAW HTAB
HOME ROT= SCALE= SHLOAD TRACE NOTRACE NORMAL INVERSE FLASH COLOR= POP VTAB HIMEM: LOMEM: ONERR RESUME RECALL STORE SPEED=
LET GOTO RUN IF RESTORE & GOSUB RETURN REM STOP ON WAIT LOAD SAVE DEF POKE PRINT CONT LIST CLEAR GET NEW TAB( TO FN SPC(
THEN AT NOT STEP + - * / ^ AND OR > = < SGN INT ABS USR FRE SCRN( PDL POS SQR RND LOG EXP COS SIN TAN ATN PEEK LEN STR$
VAL ASC CHR$ LEFT$ RIGHT$ MID$""".split()
assert len(TOKENS) == 107


def tokenizeLine(text, where):
    """a BASIC line without number -> bytes. Spaces are removed, like the ROM does"""
    out = bytearray()
    i = 0
    previous = ""      # last character of a name or of a number
    while i < len(text):
        c = text[i]
        if c == " ":
            i += 1
            previous = ""
            continue
        if c == '"':
            j = text.find('"', i + 1)
            j = len(text) if j < 0 else j + 1
            out += text[i:j].encode("ascii")
            i = j
            previous = ""
            continue
        if c == "?":
            out.append(0x80 + TOKENS.index("PRINT"))
            i += 1
            previous = ""
            continue
        for t, token in enumerate(TOKENS):
            # spaces are allowed before the last character of "HCOLOR=", "SPEED=", "HIMEM:"
            m = re.match(re.escape(token[:-1]) + " *" + re.escape(token[-1]) if token[-1] in "=:" and len(token) > 1 else re.escape(token), text[i:])
            if m:
                break
        else:
            if not (c.isalnum() or c in "$%(),.:;"):
                sys.exit("%s: unexpected character %r" % (where, c))
            out.append(ord(c))
            previous = c
            i += 1
            continue
        if token[0].isalpha() and previous.isalpha():
            sys.exit("%s: a name contains the word %s" % (where, token))
        out.append(0x80 + t)
        i += m.end()
        previous = ""
        if token == "REM":
            out += text[i:].encode("ascii")
            break
        if token == "DATA":
            j = i
            quote = False
            while j < len(text) and (quote or text[j] != ":"):
                quote ^= text[j] == '"'
                j += 1
            out += text[i:j].lstrip().encode("ascii")
            i = j
    return bytes(out)


def tokenize(source, name):
    """a BASIC program -> its image in memory at $0801"""
    out = bytearray()
    addr = 0x801
    last = -1
    for text in source.split("\n"):
        text = text.rstrip()
        if not text or text[0] == "#":
            continue
        m = re.match(r"(\d+)\s*(.*)$", text)
        if not m or int(m.group(1)) <= last:
            sys.exit("%s: wrong line number: %s" % (name, text))
        last = int(m.group(1))
        body = tokenizeLine(m.group(2), "%s, line %d" % (name, last))
        if len(body) > 250:
            sys.exit("%s: line %d too long" % (name, last))
        addr += len(body) + 5
        out += bytes([addr & 0xff, addr >> 8, last & 0xff, last >> 8]) + body + b"\0"
    return bytes(out) + b"\0\0"


def fontTable():
    """characters 32..95 of the character generator of the emulator (main/font.h): 8 bytes each"""
    text = open(os.path.join(APP, "main", "font.h")).read()
    data = [int(v, 16) for v in re.findall(r"0x[0-9a-fA-F]{2}\b", text[text.index("Font["):])]
    assert len(data) == 1024
    return data[32 * 8:96 * 8]


def expandArt(source, name):
    """directives for the assembly sources:
       .font                    the character table
       .div7 n: the tables div7 (n / 7 * 2) and mod7 (n % 7), for positions in units of 2 dots
       .art hi, "..XX", ...     rows of pixels -> bytes of 7 pixels, hi = bit 7 (0: violet/green, 1: blue/orange)
       .shifted hi, width, "..", ...   the rows moved right by 0, 2, 4... 12 pixels, width bytes each"""
    out = []
    for line in source.split("\n"):
        m = re.match(r"^(\w+:)?\s*\.(font|div7|art|shifted)\b\s*(.*)$", line)
        if not m:
            out.append(line)
            continue
        label, kind, arg = m.group(1) or "", m.group(2), m.group(3)
        if kind == "font":
            data = fontTable()
        elif kind == "div7":
            count = int(arg)
            out.append("mod7:")
            out += [" .byte %d" % (n % 7) for n in range(count)]
            out.append("div7:")
            data = [n // 7 * 2 for n in range(count)]
        else:
            rows  = re.findall(r'"([^"]*)"', arg)
            nums  = [int(v) for v in re.findall(r"\d+", arg[:arg.index('"')])]
            hi    = nums[0] << 7
            width = nums[1] if kind == "shifted" else (len(rows[0]) + 6) // 7
            data  = []
            for shift in range(0, 14 if kind == "shifted" else 2, 2):
                for row in rows:
                    bits = "." * shift + row
                    bits += "." * (width * 7 - len(bits))
                    assert len(bits) == width * 7, name + ": " + line
                    for b in range(width):
                        v = sum(1 << i for i in range(7) if bits[b * 7 + i] != ".")
                        data.append(v | (hi if v else 0))
        if label:
            out.append(label)
        for i in range(0, len(data), 16):
            out.append(" .byte " + ",".join(str(v) for v in data[i:i + 16]))
    return "\n".join(out)


def readFile(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def makeDisk(content, dest, start):
    """the content (loaded at dest) with the boot sector -> disk image, as long as needed"""
    count = (len(content) + 255) // 256
    boot = asm65.assemble(readFile(os.path.join(APP, "tools", "bootloader.s")), 0,
                          dict(COUNT=count, DEST=dest, START=start))[1]
    assert len(boot) <= 256
    sectors = [boot] + [content[i:i + 256] for i in range(0, len(content), 256)]
    size = 0
    image = bytearray(143360)
    for n, data in enumerate(sectors):
        pos = (n // 16) * 4096 + DOSORDER[READORDER[n % 16]] * 256
        image[pos:pos + len(data)] = data
        size = max(size, pos + 256)
    return bytes(image), size


def basicDisk(source, name):
    program = tokenize(source, name)
    dest = 0x4000
    text = readFile(os.path.join(APP, "tools", "basicstart.s"))
    start = asm65.assemble(text, 0, dict(DEST=dest, SIZE=len(program)))[1]
    assert len(program) < 0x2000 - 0x801, name + ": the program overlaps the hi-res page"
    return makeDisk(start + program, dest, dest)


def asmDisk(source, name):
    start, code = asm65.assemble(expandArt(source, name))
    print("  %s: $%04X-$%04X" % (name, start, start + len(code) - 1))
    return makeDisk(code, start, start)


def header(source, mark):
    r = {}
    for line in source.split("\n"):
        m = re.match(re.escape(mark) + r"(\w+):\s*(.*)$", line)
        if m:
            r[m.group(1)] = m.group(2).strip()
    return r


def cString(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    p = argparse.ArgumentParser(description="Builds the included programs")
    p.add_argument("--disks", metavar="DIR", help="also writes the complete disk images")
    args = p.parse_args()

    folder = os.path.join(APP, "programs")
    items = []
    for file in sorted(os.listdir(folder)):
        name, ext = os.path.splitext(file)
        path = os.path.join(folder, file)
        if ext == ".bas":
            source = readFile(path)
            info = header(source, "#")
            image, size = basicDisk(source, file)
        elif ext == ".s":
            source = readFile(path)
            info = header(source, ";")
            image, size = asmDisk(source, file)
        elif ext == ".dsk":
            info = header(readFile(os.path.join(folder, name + ".txt")), "#")
            with open(path, "rb") as f:
                image = f.read()
            assert len(image) == 143360
            size = (len(image.rstrip(b"\0")) + 255) & ~255
        else:
            continue
        id = re.sub(r"^\d+_", "", name)
        items.append((id, info, size))
        if args.disks:
            os.makedirs(args.disks, exist_ok=True)
            with open(os.path.join(args.disks, id + ".dsk"), "wb") as f:
                f.write(image)
        with open(os.path.join(APP, "main", "programs", id + ".h"), "w") as f:
            f.write("// Generated by tools/make_programs.py from programs/%s: do not edit\n\n#pragma once\n\n" % file)
            f.write("static uint8_t const Program_%s[%d] = {\n" % (id, size))
            for i in range(0, size, 32):
                f.write("  " + "".join("%d," % v for v in image[i:i + 32]) + "\n")
            f.write("};\n")

    with open(os.path.join(APP, "main", "programs.h"), "w", encoding="utf-8") as f:
        f.write("""/*
  Generated by tools/make_programs.py: do not edit.

  Free programs included in the firmware. Sources and licenses: programs/README.md
*/

#pragma once

#include <stdint.h>
#include <string.h>

""")
        for id, info, size in items:
            f.write('#include "programs/%s.h"\n' % id)
        f.write("""

namespace a2 {


struct IncludedProgram {
  char const *    id;
  char const *    title;
  char const *    author;
  int             year;
  char const *    license;
  char const *    kind;
  char const *    description;
  uint8_t const * data;          // first sectors of the disk, DOS 3.3 order
  int             size;
};


static IncludedProgram const IncludedPrograms[] = {
""")
        for id, info, size in items:
            f.write("  { %s, %s, %s, %s, %s, %s,\n    %s,\n    Program_%s, sizeof(Program_%s) },\n" % (
                cString(id), cString(info["title"]), cString(info.get("author", AUTHOR)), info.get("year", "2026"),
                cString(info.get("license", "GPL v3 (FabGL2)")), cString(info["kind"]), cString(info["desc"]), id, id))
        f.write("""};

constexpr int IncludedProgramsCount = sizeof(IncludedPrograms) / sizeof(IncludedPrograms[0]);


// index of a program, -1 if not found
inline int findProgram(char const * id)
{
  for (int i = 0; i < IncludedProgramsCount; ++i)
    if (strcmp(IncludedPrograms[i].id, id) == 0)
      return i;
  return -1;
}


// configurations always present in the launcher (fabgl::MachineConf::setBuiltIn())
static char const IncludedConfs[] =
  "desc\\0" "BASIC (Apple IIe Enhanced, 128K)\\0" "group\\0" "basic\\0" "aux\\0" "64\\0" "monitor\\0" "green\\0" "screen\\0" "vintage\\0" "\\0"
""")
        for id, info, size in items:
            f.write('  "desc\\0" %s "\\0" "group\\0" "inc\\0" "prog\\0" "%s\\0" "\\0"\n' % (cString(info["title"]), id))
        f.write("""  ;


}  // namespace a2
""")
    print("%d programs, %d KB" % (len(items), (sum(i[2] for i in items) + 1023) // 1024))


if __name__ == "__main__":
    main()
