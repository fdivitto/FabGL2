"""
Small 6502/65C02 assembler, used by make_roms.py and make_programs.py.

One statement per line: "label: opcode operand ; comment". Directives: .org, .byte, .word, .text "chars" (high bit set),
.ascii "chars", .res count [, value], .include handled by the caller. "name = expression" defines a symbol.
Numbers: 123, $7B, %01111011, 'c'. Expressions are Python ones; <expr and >expr give the low and the high byte.
Local labels start with "@" and belong to the previous normal label. Zero page addressing is chosen when the value of
the operand is known and lower than 256 ("a:" before the operand forces 16 bits).
"""

import re

_T = {}


def _op(name, **modes):
    _T.setdefault(name, {}).update(modes)


for i, n in enumerate(["ORA", "AND", "EOR", "ADC", "STA", "LDA", "CMP", "SBC"]):
    b = i << 5
    _op(n, izx=b | 0x01, zp=b | 0x05, imm=b | 0x09, abs=b | 0x0d, izy=b | 0x11, zpx=b | 0x15, aby=b | 0x19, abx=b | 0x1d, izp=b | 0x12)
del _T["STA"]["imm"]
for i, n in enumerate(["ASL", "ROL", "LSR", "ROR"]):
    b = i << 5
    _op(n, zp=b | 0x06, acc=b | 0x0a, abs=b | 0x0e, zpx=b | 0x16, abx=b | 0x1e)
_op("DEC", zp=0xc6, abs=0xce, zpx=0xd6, abx=0xde, acc=0x3a)
_op("INC", zp=0xe6, abs=0xee, zpx=0xf6, abx=0xfe, acc=0x1a)
_op("LDX", imm=0xa2, zp=0xa6, abs=0xae, zpy=0xb6, aby=0xbe)
_op("LDY", imm=0xa0, zp=0xa4, abs=0xac, zpx=0xb4, abx=0xbc)
_op("STX", zp=0x86, abs=0x8e, zpy=0x96)
_op("STY", zp=0x84, abs=0x8c, zpx=0x94)
_op("STZ", zp=0x64, abs=0x9c, zpx=0x74, abx=0x9e)
_op("CPX", imm=0xe0, zp=0xe4, abs=0xec)
_op("CPY", imm=0xc0, zp=0xc4, abs=0xcc)
_op("BIT", zp=0x24, abs=0x2c, imm=0x89, zpx=0x34, abx=0x3c)
_op("TSB", zp=0x04, abs=0x0c)
_op("TRB", zp=0x14, abs=0x1c)
_op("JMP", abs=0x4c, ind=0x6c, iax=0x7c)
_op("JSR", abs=0x20)
for n, c in dict(BPL=0x10, BMI=0x30, BVC=0x50, BVS=0x70, BCC=0x90, BCS=0xb0, BNE=0xd0, BEQ=0xf0, BRA=0x80).items():
    _op(n, rel=c)
for n, c in dict(BRK=0x00, PHP=0x08, CLC=0x18, PLP=0x28, SEC=0x38, RTI=0x40, PHA=0x48, CLI=0x58, RTS=0x60, PLA=0x68, SEI=0x78,
                 DEY=0x88, TXA=0x8a, TYA=0x98, TXS=0x9a, TAY=0xa8, TAX=0xaa, CLV=0xb8, TSX=0xba, INY=0xc8, DEX=0xca,
                 CLD=0xd8, INX=0xe8, NOP=0xea, SED=0xf8, PHX=0xda, PLX=0xfa, PHY=0x5a, PLY=0x7a).items():
    _op(n, imp=c)

_SIZE = dict(imp=1, acc=1, imm=2, zp=2, zpx=2, zpy=2, izx=2, izy=2, izp=2, rel=2, abs=3, abx=3, aby=3, ind=3, iax=3)


class AsmError(Exception):
    pass


class _Unknown(Exception):
    pass


def _split(line):
    """removes the comment, outside quotes"""
    q = None
    for i, c in enumerate(line):
        if q:
            if c == q:
                q = None
        elif c in "\"'" and not (c == "'" and i + 2 < len(line) and line[i + 2] != "'"):
            q = c
        elif c == ";":
            return line[:i]
    return line


def _args(text):
    out, cur, q, depth = [], "", None, 0
    for c in text:
        if q:
            cur += c
            if c == q:
                q = None
        elif c in "\"'":
            q = c
            cur += c
        elif c == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
        else:
            depth += (c == "(") - (c == ")")
            cur += c
    if cur.strip():
        out.append(cur.strip())
    return out


class Assembler:

    def __init__(self, symbols=None):
        self.symbols = dict(symbols or {})
        self.scope = ""

    def eval(self, expr, pc):
        expr = expr.strip()
        if expr[:1] in "<>" and expr[:1]:
            v = self.eval(expr[1:], pc)
            return (v >> 8) & 0xff if expr[0] == ">" else v & 0xff
        e = re.sub(r"'(.)'", lambda m: str(ord(m.group(1))), expr)
        e = re.sub(r"\$([0-9A-Fa-f]+)", r"0x\1", e)
        e = re.sub(r"%([01]+)\b", r"0b\1", e)
        e = re.sub(r"(?<![\w)])\*", "_pc_", e)
        e = re.sub(r"@(\w+)", lambda m: self.scope + "__" + m.group(1), e)
        names = dict(self.symbols, _pc_=pc)
        try:
            return int(eval(e, {"__builtins__": {}}, names))
        except NameError as err:
            raise _Unknown(str(err))

    def assemble(self, source, org=0):
        """returns (origin, bytes)"""
        previous = None
        for n in range(12):
            out, start = self._pass(source, org, False)
            state = dict(self.symbols)
            if state == previous:
                break
            previous = state
        out, start = self._pass(source, org, True)
        return start, bytes(out)

    def _pass(self, source, org, final):
        pc = start = org
        out = bytearray()
        self.scope = ""
        for number, raw in enumerate(source.split("\n"), 1):
            line = _split(raw).strip()
            try:
                m = re.match(r"^(@?\w+):\s*(.*)$", line)
                if m:
                    name = m.group(1)
                    if name[0] == "@":
                        name = self.scope + "__" + name[1:]
                    else:
                        self.scope = name
                    self.symbols[name] = pc
                    line = m.group(2)
                if not line:
                    continue
                m = re.match(r"^(\w+)\s*=\s*(.+)$", line)
                if m:
                    try:
                        self.symbols[m.group(1)] = self.eval(m.group(2), pc)
                    except _Unknown:
                        if final:
                            raise
                    continue
                parts = line.split(None, 1)
                op, arg = parts[0], parts[1].strip() if len(parts) > 1 else ""
                if op == ".org":
                    value = self.eval(arg, pc)
                    if not out:
                        start = value
                    elif value < pc:
                        raise AsmError("code too long: %04X past %04X" % (pc, value))
                    else:
                        out += bytes(value - pc)
                    pc = value
                    continue
                data = self._statement(op, arg, pc, final)
                out += data
                pc += len(data)
            except (AsmError, _Unknown, SyntaxError) as err:
                raise AsmError("line %d: %s: %s" % (number, raw.strip(), err))
        return out, start

    def _value(self, expr, pc, final):
        try:
            return self.eval(expr, pc)
        except _Unknown:
            if final:
                raise
            return None

    def _statement(self, op, arg, pc, final):
        if op in (".text", ".ascii"):
            m = re.match(r'^"(.*)"$', arg)
            return bytes((ord(c) | 0x80) if op == ".text" else ord(c) for c in m.group(1))
        if op == ".byte":
            return bytes((self._value(a, pc, final) or 0) & 0xff for a in _args(arg))
        if op == ".word":
            r = bytearray()
            for a in _args(arg):
                v = self._value(a, pc, final) or 0
                r += bytes([v & 0xff, (v >> 8) & 0xff])
            return r
        if op == ".res":
            a = _args(arg)
            return bytes([self.eval(a[1], pc) if len(a) > 1 else 0]) * self.eval(a[0], pc)
        name = op.upper()
        if name not in _T:
            raise AsmError("unknown instruction")
        modes = _T[name]
        if "rel" in modes:
            v = self._value(arg, pc, final)
            d = 0 if v is None else v - pc - 2
            if final and not -128 <= d <= 127:
                raise AsmError("branch out of range (%d)" % d)
            return bytes([modes["rel"], d & 0xff])
        if not arg:
            return bytes([modes["imp"] if "imp" in modes else modes["acc"]])
        if arg.upper() == "A" and "acc" in modes:
            return bytes([modes["acc"]])
        if arg[0] == "#":
            return bytes([modes["imm"], (self._value(arg[1:], pc, final) or 0) & 0xff])
        force16 = arg.startswith("a:")
        if force16:
            arg = arg[2:]
        for rx, zmode, amode in ((r"^\((.+),\s*[xX]\)$", "izx", "iax"), (r"^\((.+)\),\s*[yY]$", "izy", None),
                                 (r"^\(([^()]+)\)$", "izp", "ind"), (r"^(.+),\s*[xX]$", "zpx", "abx"),
                                 (r"^(.+),\s*[yY]$", "zpy", "aby"), (r"^(.+)$", "zp", "abs")):
            m = re.match(rx, arg)
            if m:
                break
        v = self._value(m.group(1), pc, final)
        zp = v is not None and 0 <= v < 256 and not force16
        mode = zmode if zmode in modes and (zp or amode not in modes) else amode
        if mode not in modes:
            raise AsmError("addressing mode not available")
        v = v or 0
        if _SIZE[mode] == 2:
            if final and not 0 <= v < 256:
                raise AsmError("not in zero page")
            return bytes([modes[mode], v & 0xff])
        return bytes([modes[mode], v & 0xff, (v >> 8) & 0xff])


def assemble(source, org=0, symbols=None):
    return Assembler(symbols).assemble(source, org)
