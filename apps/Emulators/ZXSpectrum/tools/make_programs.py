#!/usr/bin/env python3
#
# Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - www.fabgl.com
# Copyright (c) 2019-2026 Fabrizio Di Vittorio.
# All rights reserved.
#
# This file is part of FabGL Library.
# GPL v3, see the LICENSE file of the repository.
#
# Converts the BASIC programs of ../programs (*.bas) into tokenized ZX Spectrum programs and writes:
#   ../main/programs.h  : the TAP images as C arrays + the program table (included in the app flash)
#   <dir>/*.tap         : the TAP files too, with --taps <dir>
#
# Source format (*.bas):
#   #title: Snake            menu title (the tape name is the first 10 characters)
#   #model: 48K | 128K       128K programs use PLAY and the AY chip
#   #desc: ...               one line description
#   10 REM ...               numbered BASIC lines: keywords in UPPERCASE, variables in lowercase
#   (empty lines and lines starting with ' are ignored)
#
# Inside strings, {n} inserts the character code n (e.g. {144} = UDG A).
#
# Usage: python3 make_programs.py [--taps DIR]

import argparse
import glob
import math
import os
import re
import struct
import sys

# keyword tokens of the 48K ROM (0xA5-0xFF) and of the 128K ROM (0xA3 SPECTRUM, 0xA4 PLAY)
KEYWORDS48 = [
  "RND", "INKEY$", "PI", "FN", "POINT", "SCREEN$", "ATTR", "AT", "TAB", "VAL$", "CODE", "VAL", "LEN", "SIN", "COS",
  "TAN", "ASN", "ACS", "ATN", "LN", "EXP", "INT", "SQR", "SGN", "ABS", "PEEK", "IN", "USR", "STR$", "CHR$", "NOT",
  "BIN", "OR", "AND", "<=", ">=", "<>", "LINE", "THEN", "TO", "STEP", "DEF FN", "CAT", "FORMAT", "MOVE", "ERASE",
  "OPEN #", "CLOSE #", "MERGE", "VERIFY", "BEEP", "CIRCLE", "INK", "PAPER", "FLASH", "BRIGHT", "INVERSE", "OVER",
  "OUT", "LPRINT", "LLIST", "STOP", "READ", "DATA", "RESTORE", "NEW", "BORDER", "CONTINUE", "DIM", "REM", "FOR",
  "GO TO", "GO SUB", "INPUT", "LOAD", "LIST", "LET", "PAUSE", "NEXT", "POKE", "PRINT", "PLOT", "RUN", "SAVE",
  "RANDOMIZE", "IF", "CLS", "DRAW", "CLEAR", "RETURN", "COPY",
]
assert len(KEYWORDS48) == 0x100 - 0xA5


def keywordTable(is128):
  table = { kw: 0xA5 + i for i, kw in enumerate(KEYWORDS48) }
  if is128:
    table["SPECTRUM"] = 0xA3
    table["PLAY"] = 0xA4
  # longest first: INKEY$ before INK before IN
  return sorted(table.items(), key = lambda kv: -len(kv[0]))


def zxNumber(text):
  """5 byte number of the ROM: small integer form when possible, else floating point"""
  v = float(text)
  if v == int(v) and -65535 <= v <= 65535:
    i = int(v)
    if i >= 0:
      return bytes([0, 0, i & 0xff, i >> 8, 0])
    i += 65536
    return bytes([0, 0xff, i & 0xff, i >> 8, 0])
  if v == 0:
    return bytes(5)
  sign = v < 0
  v = abs(v)
  e = math.floor(math.log2(v)) + 1
  m = v / (2 ** e)                 # 0.5 <= m < 1
  if m >= 1:
    m /= 2
    e += 1
  if m < 0.5:
    m *= 2
    e -= 1
  mi = int(round(m * (1 << 32)))
  if mi >= (1 << 32):
    mi >>= 1
    e += 1
  if not (-127 <= e <= 127):
    raise ValueError("number out of range: " + text)
  b = struct.pack(">I", mi)
  first = (b[0] & 0x7f) | (0x80 if sign else 0)
  return bytes([e + 128, first]) + b[1:]


NUMBER_RE = re.compile(r"(\d+\.?\d*|\.\d+)(e[+-]?\d+)?", re.IGNORECASE)


def tokenizeLine(text, keywords, where):
  out = bytearray()
  i = 0
  n = len(text)
  prev = ""     # previous source character (outside strings): tells a variable name (a1) from a number
  while i < n:
    c = text[i]
    # strings
    if c == '"':
      out.append(0x22)
      i += 1
      while True:
        if i >= n:
          raise ValueError(where + ": unterminated string")
        if text[i] == '"':
          if i + 1 < n and text[i + 1] == '"':
            out += b'""'
            i += 2
            continue
          out.append(0x22)
          i += 1
          break
        if text[i] == '{':
          j = text.index('}', i)
          out.append(int(text[i + 1:j]))
          i = j + 1
          continue
        out.append(ord(text[i]))
        i += 1
      prev = '"'
      continue
    if c == ' ':
      i += 1
      continue
    # keywords (uppercase only, not inside a longer uppercase word)
    matched = None
    for kw, code in keywords:
      m = re.match(re.escape(kw).replace(r"\ ", " ?"), text[i:])
      if not m:
        continue
      end = i + m.end()
      if kw[-1].isalpha() and end < n and text[end].isupper():
        continue
      if kw[0].isalpha() and prev.isupper():
        continue
      matched = (code, end, kw)
      break
    if matched:
      code, end, kw = matched
      out.append(code)
      i = end
      prev = "\x00"        # a token: a number may follow

      if kw == "REM":
        rest = text[i:].lstrip(' ')
        out += rest.encode("latin-1")
        break
      continue
    # numbers (not part of a variable name such as a1)
    if (c.isdigit() or (c == '.' and i + 1 < n and text[i + 1].isdigit())) and not (prev.isalnum() or prev == '$'):
      m = NUMBER_RE.match(text, i)
      s = m.group(0)
      out += s.encode("ascii") + b"\x0e" + zxNumber(s)
      i = m.end()
      prev = '0'
      continue
    if ord(c) > 127:
      raise ValueError(where + ": character not allowed: " + c)
    out.append(ord(c))
    prev = c
    i += 1
  return bytes(out)


def tokenizeProgram(path):
  meta = {}
  program = bytearray()
  lines = []
  for lineNo, raw in enumerate(open(path, encoding = "utf-8").read().splitlines(), 1):
    line = raw.rstrip()
    if not line.strip() or line.startswith("'"):
      continue
    if line.startswith("#"):
      k, v = line[1:].split(":", 1)
      meta[k.strip()] = v.strip()
      continue
    m = re.match(r"\s*(\d+)\s+(.*)$", line)
    if not m:
      raise ValueError("%s:%d: line number expected" % (path, lineNo))
    lines.append((int(m.group(1)), m.group(2), lineNo))
  is128 = meta.get("model", "48K") == "128K"
  keywords = keywordTable(is128)
  last = 0
  for num, text, lineNo in lines:
    if num <= last or num > 9999:
      raise ValueError("%s:%d: bad line number order" % (path, lineNo))
    last = num
    body = tokenizeLine(text, keywords, "%s:%d" % (path, lineNo)) + b"\x0d"
    program += struct.pack(">H", num) + struct.pack("<H", len(body)) + body
  meta.setdefault("title", os.path.splitext(os.path.basename(path))[0])
  for k in ("title", "desc"):
    if ";" in meta.get(k, ""):
      raise ValueError("%s: ';' not allowed in #%s (menu separator)" % (path, k))
  meta["is128"] = is128
  meta["autostart"] = lines[0][0]
  return meta, bytes(program)


def tapBlock(flag, data):
  b = bytes([flag]) + data
  x = 0
  for v in b:
    x ^= v
  b += bytes([x])
  return struct.pack("<H", len(b)) + b


def makeTAP(meta, program):
  name = meta["title"][:10].ljust(10).encode("ascii")
  header = bytes([0]) + name + struct.pack("<HHH", len(program), meta["autostart"], len(program))
  return tapBlock(0x00, header) + tapBlock(0xff, program)


def cString(s):
  return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
  here = os.path.dirname(os.path.abspath(__file__))
  parser = argparse.ArgumentParser(description = "ZX Spectrum BASIC programs -> programs.h (and TAP files)")
  parser.add_argument("--taps", help = "also write the TAP files to this folder")
  args = parser.parse_args()

  sources = sorted(glob.glob(os.path.join(here, "..", "programs", "*.bas")))
  items = []
  for src in sources:
    meta, program = tokenizeProgram(src)
    tap = makeTAP(meta, program)
    ident = re.sub(r"\W", "_", os.path.splitext(os.path.basename(src))[0])
    items.append((ident, meta, tap))
    print("%-24s %-5s %5d bytes  %s" % (os.path.basename(src), "128K" if meta["is128"] else "48K", len(program), meta["title"]))
    if args.taps:
      os.makedirs(args.taps, exist_ok = True)
      with open(os.path.join(args.taps, ident + ".tap"), "wb") as f:
        f.write(tap)

  out = []
  out.append("// Generated by tools/make_programs.py from programs/*.bas: do not edit.")
  out.append("// Original programs by Fabrizio Di Vittorio, made for the FabGL2 ZX Spectrum emulator.")
  out.append("")
  out.append("#pragma once")
  out.append("")
  out.append("#include <stdint.h>")
  out.append("")
  out.append("")
  out.append("namespace zx {")
  out.append("")
  for ident, meta, tap in items:
    out.append("static const uint8_t TAP_%s[%d] = {" % (ident, len(tap)))
    for i in range(0, len(tap), 24):
      out.append("  " + ", ".join("0x%02x" % b for b in tap[i:i + 24]) + ",")
    out.append("};")
    out.append("")
  out.append("struct IncludedProgram {")
  out.append("  char const *    title;")
  out.append("  char const *    description;")
  out.append("  bool            needs128K;")
  out.append("  uint8_t const * tap;")
  out.append("  int             size;")
  out.append("};")
  out.append("")
  out.append("static const IncludedProgram IncludedPrograms[] = {")
  for ident, meta, tap in items:
    out.append("  { %s, %s, %s, TAP_%s, sizeof(TAP_%s) }," % (cString(meta["title"]), cString(meta.get("desc", "")),
                                                          "true" if meta["is128"] else "false", ident, ident))
  out.append("};")
  out.append("")
  out.append("static constexpr int IncludedProgramsCount = sizeof(IncludedPrograms) / sizeof(IncludedProgram);")
  out.append("")
  out.append("}   // namespace zx")
  out.append("")
  with open(os.path.join(here, "..", "main", "programs.h"), "w") as f:
    f.write("\n".join(out))
  print("%d programs -> main/programs.h" % len(items))


if __name__ == "__main__":
  main()
