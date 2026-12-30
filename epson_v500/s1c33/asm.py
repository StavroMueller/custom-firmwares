"""A small assembler for the Epson S1C33000 core.

Encodings are the ones in disasm.py (Epson's "S1C33000 Core CPU Manual",
MF1097-03, section 4.2); tests check that assembling, then disassembling,
gives the source back.

Syntax, one statement per line, `;` starts a comment:

    label:
    .org 0x1000            ; next address, from the start of the output
    .word 0x02001000       ; a 32-bit word (or a label)
    .half 0x1234
    .ascii "text"
    .align 4
    name = 0x37f0dd        ; a constant
    ld.w   %r4, LAMP       ; any 32-bit value: ext lines are added as needed
    bset   [%r4], 0
    jp     loop            ; branches to labels always get one ext (+-2 MiB)
    jrne   short_loop      ; ...except conditional jumps written with a `.s`
                           ; suffix, e.g. jrne.s, which must be within +-256 bytes

Supported: nop slp halt brk retd reti ret ret.d int pushn popn
call/jp (label or %rb, .d forms), jr* conditional jumps, ld.b/ld.ub/ld.h/
ld.uh/ld.w (register, [%rb], [%rb]+, [%rb+imm], [%sp+imm], immediate),
add/sub/cmp/and/or/xor/not (register and immediate), add/sub %sp,
srl/sll/sra/sla/rr/rl, btst/bclr/bset/bnot, ld.w with special registers,
ext.
"""

from __future__ import annotations

import re
import struct
from dataclasses import dataclass

SPECIAL = {"%psr": 0, "%sp": 1, "%alr": 2, "%ahr": 3}
COND = {"jrgt": 0b0100, "jrge": 0b0101, "jrlt": 0b0110, "jrle": 0b0111,
        "jrugt": 0b1000, "jruge": 0b1001, "jrult": 0b1010, "jrule": 0b1011,
        "jreq": 0b1100, "jrne": 0b1101, "call": 0b1110, "jp": 0b1111}
SIMPLE = {"nop": 0x0000, "slp": 0x0040, "halt": 0x0080, "brk": 0x0400, "retd": 0x0440,
          "reti": 0x04C0, "ret": 0x0640, "ret.d": 0x0740}
LOAD_OP = {"ld.b": 0, "ld.ub": 1, "ld.h": 2, "ld.uh": 3, "ld.w": 4}
STORE_OP = {"ld.b": 5, "ld.h": 6, "ld.w": 7}
SCALE = {"ld.b": 1, "ld.ub": 1, "ld.h": 2, "ld.uh": 2, "ld.w": 4}
ALU_RR = {"add": 0, "sub": 1, "cmp": 2, "and": 4, "or": 5, "xor": 6, "not": 7}
ALU_IMM = {"add": 0, "sub": 1, "cmp": 2, "ld.w": 3, "and": 4, "or": 5, "xor": 6, "not": 7}
UNSIGNED_IMM = {"add", "sub"}
SHIFT = {"srl": 2, "sll": 3, "sra": 4, "sla": 5, "rr": 6, "rl": 7}
BITMEM = {"btst": 2, "bclr": 3, "bset": 4, "bnot": 5}


class AsmError(ValueError):
    pass


def reg(s: str) -> int:
    m = re.fullmatch(r"%r(\d+)", s.strip())
    if not m or int(m.group(1)) > 15:
        raise AsmError(f"not a register: {s}")
    return int(m.group(1))


def is_reg(s: str) -> bool:
    return re.fullmatch(r"%r(\d+)", s.strip()) is not None


def split_operands(s: str) -> list[str]:
    return [x.strip() for x in s.split(",")] if s.strip() else []


def ext_words(value: int, low_bits: int, count: int) -> list[int]:
    """The ext lines for {imm13 x count, low}: high part first."""
    high = value >> low_bits
    return [0xC000 | ((high >> (13 * (count - 1 - k))) & 0x1FFF) for k in range(count)]


def fits_signed(value: int, bits: int) -> bool:
    return -(1 << (bits - 1)) <= value < (1 << (bits - 1))


@dataclass
class Line:
    number: int
    label: str | None
    op: str
    args: str


class Assembler:
    def __init__(self, base: int = 0):
        self.base = base
        self.symbols: dict[str, int] = {}

    # ---- values ----

    def value(self, s: str, final: bool) -> int:
        s = s.strip()
        try:
            return int(s, 0)
        except ValueError:
            pass
        def token(m: re.Match) -> str:
            t = m.group(0)
            if t[0].isdigit():
                return str(int(t, 0))
            if t in self.symbols:
                return str(self.symbols[t])
            if final:
                raise AsmError(f"unknown symbol {t!r}")
            return "0"  # not defined yet: a later pass fills it in
        expr = re.sub(r"0[xX][0-9a-fA-F]+|\d+|[A-Za-z_.$][\w.$]*", token, s)
        if not re.fullmatch(r"[\d\s+\-*()<>|&~]+", expr):
            raise AsmError(f"bad expression {s!r}")
        return int(eval(expr, {"__builtins__": {}}))  # digits and operators only

    # ---- one instruction -> halfwords ----

    def encode(self, op: str, args: str, addr: int, final: bool) -> list[int]:
        a = split_operands(args)
        if op in SIMPLE and not a:
            return [SIMPLE[op]]
        if op in ("pushn", "popn"):
            return [(0x0200 if op == "pushn" else 0x0240) | reg(a[0])]
        if op == "int":
            return [0x0480 | (self.value(a[0], final) & 3)]
        if op == "ext":
            return [0xC000 | (self.value(a[0], final) & 0x1FFF)]

        base_op = op.removesuffix(".s").removesuffix(".d")
        delayed = 0x100 if ".d" in op else 0
        if base_op in COND:
            if a and is_reg(a[0]):
                if base_op not in ("call", "jp"):
                    raise AsmError(f"{op} takes a label")
                return [(0x0600 if base_op == "call" else 0x0680) | delayed | reg(a[0])]
            disp = self.value(a[0], final) - addr
            if disp % 2:
                raise AsmError("branch to an odd address")
            if op.endswith(".s") or op.endswith(".s.d"):
                if final and not -0x100 <= disp <= 0xFE:
                    raise AsmError(f"{op}: target out of short range ({disp:+#x})")
                return [(COND[base_op] << 9) | delayed | ((disp >> 1) & 0xFF)]
            # one ext: the branch is the second halfword, pc = its address
            disp = self.value(a[0], final) - (addr + 2)
            if final and not fits_signed(disp, 22):
                raise AsmError(f"{op}: target out of range")
            return [0xC000 | ((disp >> 9) & 0x1FFF),
                    (COND[base_op] << 9) | delayed | ((disp >> 1) & 0xFF)]

        if base_op in ("add", "sub") and a and a[0] == "%sp":
            n = self.value(a[1], final)
            if n % 4 or not 0 <= n < 0x1000:
                raise AsmError("add/sub %sp takes a multiple of 4 below 0x1000")
            return [(0x8000 if base_op == "add" else 0x8400) | (n // 4)]

        if base_op == "ld.w" and len(a) == 2 and (a[0] in SPECIAL or a[1] in SPECIAL):
            if a[0] in SPECIAL:
                return [0xA000 | (reg(a[1]) << 4) | SPECIAL[a[0]]]
            return [0xA400 | (SPECIAL[a[1]] << 4) | reg(a[0])]

        if base_op in BITMEM:
            rb, disp = self.mem(a[0], final)
            bit = self.value(a[1], final)
            word = 0xA000 | (BITMEM[base_op] << 10) | (rb << 4) | (bit & 7)
            return self.with_disp(disp, word)

        if base_op in SHIFT:
            rd = reg(a[0])
            if is_reg(a[1]):
                return [0x8100 | (SHIFT[base_op] << 10) | (reg(a[1]) << 4) | rd]
            n = self.value(a[1], final)
            if not 0 <= n <= 8:
                raise AsmError("shift count must be 0-8")
            return [0x8000 | (SHIFT[base_op] << 10) | (n << 4) | rd]

        if base_op in LOAD_OP or base_op in STORE_OP:
            return self.load_store(base_op, a, final)

        if base_op in ALU_IMM and len(a) == 2:
            rd = reg(a[0])
            if is_reg(a[1]):
                return [0x2200 | (ALU_RR[base_op] << 10) | (reg(a[1]) << 4) | rd]
            return self.alu_imm(base_op, rd, self.value(a[1], final))

        raise AsmError(f"can't assemble: {op} {args}")

    def mem(self, s: str, final: bool) -> tuple[int, int | None]:
        m = re.fullmatch(r"\[\s*(%r\d+)\s*(?:\+\s*(.+))?\]", s.strip())
        if not m:
            raise AsmError(f"expected [%rb] or [%rb+imm]: {s}")
        return reg(m.group(1)), (self.value(m.group(2), final) if m.group(2) else None)

    @staticmethod
    def with_disp(disp: int | None, word: int) -> list[int]:
        if not disp:
            return [word]
        if disp < 0 or disp >= 1 << 26:
            raise AsmError("displacement must be 0 to 2^26-1")
        count = 1 if disp < 1 << 13 else 2
        return ext_words(disp, 0, count) + [word]

    def load_store(self, op: str, a: list[str], final: bool) -> list[int]:
        dst, src = a
        if dst.startswith("["):              # store
            if op not in STORE_OP:
                raise AsmError(f"{op} can't store")
            return self.memory(STORE_OP[op], op, dst, reg(src), final)
        if src.startswith("["):              # load
            return self.memory(LOAD_OP[op], op, src, reg(dst), final)
        if is_reg(src):                      # register to register
            if op == "ld.w":
                return [0x2E00 | (reg(src) << 4) | reg(dst)]
            return [0xA100 | (LOAD_OP[op] << 10) | (reg(src) << 4) | reg(dst)]
        if op != "ld.w":
            raise AsmError(f"{op} takes no immediate; use ld.w")
        return self.alu_imm("ld.w", reg(dst), self.value(src, final))

    def memory(self, op1: int, op: str, operand: str, r: int, final: bool) -> list[int]:
        s = operand.strip()
        if s.endswith("]+"):
            return [0x2100 | (op1 << 10) | (reg(s[1:-2]) << 4) | r]
        m = re.fullmatch(r"\[\s*%sp\s*(?:\+\s*(.+))?\]", s)
        if m:
            disp = self.value(m.group(1), final) if m.group(1) else 0
            scale = SCALE[op]
            if disp % scale == 0 and 0 <= disp // scale < 64:
                return [0x4000 | (op1 << 10) | ((disp // scale) << 4) | r]
            if disp < 0 or disp >= 1 << 19:
                raise AsmError("[%sp+imm] displacement too large")
            return ext_words(disp, 6, 1) + [0x4000 | (op1 << 10) | ((disp & 0x3F) << 4) | r]
        rb, disp = self.mem(s, final)
        return self.with_disp(disp, 0x2000 | (op1 << 10) | (rb << 4) | r)

    def alu_imm(self, op: str, rd: int, n: int) -> list[int]:
        signed = op not in UNSIGNED_IMM
        n &= 0xFFFFFFFF
        if signed:
            sv = n - (1 << 32) if n & 0x80000000 else n
            for count, bits in ((0, 6), (1, 19)):
                if fits_signed(sv, bits):
                    word = 0x6000 | (ALU_IMM[op] << 10) | ((sv & 0x3F) << 4) | rd
                    return ext_words(sv & ((1 << bits) - 1), 6, count) + [word]
        else:
            for count, bits in ((0, 6), (1, 19)):
                if n < 1 << bits:
                    return ext_words(n, 6, count) + [0x6000 | (ALU_IMM[op] << 10) | ((n & 0x3F) << 4) | rd]
        return ext_words(n, 6, 2) + [0x6000 | (ALU_IMM[op] << 10) | ((n & 0x3F) << 4) | rd]

    # ---- whole source ----

    def parse(self, source: str) -> list[Line]:
        lines = []
        for number, raw in enumerate(source.splitlines(), 1):
            text = re.sub(r'\s*;(?=(?:[^"]*"[^"]*")*[^"]*$).*', "", raw).strip()
            label = None
            m = re.match(r"([A-Za-z_.$][\w.$]*):\s*(.*)", text)
            if m:
                label, text = m.group(1), m.group(2)
            m = re.match(r"([A-Za-z_.$][\w.$]*)\s*=\s*(.+)", text)
            if m:
                lines.append(Line(number, label, "=", f"{m.group(1)},{m.group(2)}"))
                continue
            op, _, args = text.partition(" ")
            lines.append(Line(number, label, op.lower(), args.strip()))
        return lines

    def run(self, source: str) -> bytes:
        lines = self.parse(source)
        out = b""
        for final in (False, False, True):  # sizes settle after the first pass
            out = bytearray()
            for line in lines:
                addr = self.base + len(out)
                if line.label:
                    self.symbols[line.label] = addr
                try:
                    out += self.statement(line, addr, final)
                except AsmError as e:
                    raise AsmError(f"line {line.number}: {e}") from None
        return bytes(out)

    def statement(self, line: Line, addr: int, final: bool) -> bytes:
        op, args = line.op, line.args
        if not op:
            return b""
        if op == "=":
            name, expr = args.split(",", 1)
            self.symbols[name] = self.value(expr, final)
            return b""
        if op == ".org":
            target = self.value(args, final) - self.base
            here = addr - self.base
            if target < here:
                raise AsmError(".org goes backwards")
            return b"\xff" * (target - here)
        if op == ".align":
            n = self.value(args, final)
            return b"\xff" * (-(addr - self.base) % n)
        if op == ".word":
            return b"".join(struct.pack("<I", self.value(x, final) & 0xFFFFFFFF) for x in split_operands(args))
        if op == ".half":
            return b"".join(struct.pack("<H", self.value(x, final) & 0xFFFF) for x in split_operands(args))
        if op == ".ascii":
            return args.strip()[1:-1].encode("latin1").decode("unicode_escape").encode("latin1")
        if addr % 2:
            raise AsmError("instruction at an odd address")
        return b"".join(struct.pack("<H", w) for w in self.encode(op, args, addr, final))


def assemble(source: str, base: int = 0) -> bytes:
    return Assembler(base).run(source)
