"""Disassembler for the Epson S1C33000 CPU core (the V500's controller).

Every encoding here comes from Epson's "S1C33000 Core CPU Manual"
(MF1097-03): section 4.2, "Instruction Code Class", and the appendix tables
"Immediate Extension 1" and "Immediate Extension 2".

Instructions are 16 bits, little-endian. `ext imm13` extends the immediate or
displacement of the next instruction. One or two `ext`s may come before it.
Each `ext` is printed on its own line, and the instruction after it shows the
combined operand.
"""

from __future__ import annotations

from dataclasses import dataclass, field

SPECIAL = {0: "%psr", 1: "%sp", 2: "%alr", 3: "%ahr"}

# Trap table entries (manual appendix, "Memory Map and Trap Table").
TRAPS = {
    0: "reset", 16: "zero_division", 24: "address_error", 28: "nmi",
    48: "soft_exception_0", 52: "soft_exception_1", 56: "soft_exception_2", 60: "soft_exception_3",
}


def trap_name(offset: int) -> str:
    if offset in TRAPS:
        return TRAPS[offset]
    if offset >= 64:
        return f"int_{(offset - 64) // 4}"
    return "reserved"


def r(n: int) -> str:
    return f"%r{n}"


def sext(value: int, bits: int) -> int:
    sign = 1 << (bits - 1)
    return (value & (sign - 1)) - (value & sign)


def hexs(value: int) -> str:
    return f"-0x{-value:x}" if value < 0 else f"0x{value:x}"


@dataclass
class Insn:
    addr: int
    words: list[int]           # halfwords, the ext prefixes not included
    mnemonic: str
    operands: str = ""
    target: int | None = None  # branch or call destination
    flow: str = ""             # "", "jump", "cond", "call", "return", "indirect"
    delayed: bool = False      # .d form: the next instruction runs before the branch
    uses_ext: bool = False     # the ext lines before it were folded into this operand

    @property
    def text(self) -> str:
        return f"{self.mnemonic} {self.operands}".rstrip()


@dataclass
class Ext:
    """Pending ext immediates, oldest first."""
    imms: list[int] = field(default_factory=list)


CLASS0_SINGLE = {
    (0b0000, 0): "nop", (0b0000, 1): "slp", (0b0000, 2): "halt",
    (0b0010, 0): "brk", (0b0010, 1): "retd", (0b0010, 3): "reti",
    (0b0011, 1): "ret",
}
CLASS0_BRANCH = {
    0b0100: "jrgt", 0b0101: "jrge", 0b0110: "jrlt", 0b0111: "jrle",
    0b1000: "jrugt", 0b1001: "jruge", 0b1010: "jrult", 0b1011: "jrule",
    0b1100: "jreq", 0b1101: "jrne", 0b1110: "call", 0b1111: "jp",
}
LOADS = ["ld.b", "ld.ub", "ld.h", "ld.uh", "ld.w"]   # op1 0-4: memory to register
STORES = {5: "ld.b", 6: "ld.h", 7: "ld.w"}          # op1 5-7: register to memory
SP_SCALE = {"ld.b": 1, "ld.ub": 1, "ld.h": 2, "ld.uh": 2, "ld.w": 4}
ALU_RR = ["add", "sub", "cmp", "ld.w", "and", "or", "xor", "not"]
ALU_IMM = ["add", "sub", "cmp", "ld.w", "and", "or", "xor", "not"]
ALU_IMM_SIGNED = {"cmp", "ld.w", "and", "or", "xor", "not"}
SHIFTS = {2: "srl", 3: "sll", 4: "sra", 5: "sla", 6: "rr", 7: "rl"}
BITOPS = {2: "scan0", 3: "scan1", 4: "swap", 5: "mirror"}
DIVS = {2: "div0s", 3: "div0u", 4: "div1", 5: "div2s"}
BITMEM = {2: "btst", 3: "bclr", 4: "bset", 5: "bnot"}
CLASS5_RR = {(6, 0): "adc", (7, 0): "sbc", (0, 1): "ld.b", (1, 1): "ld.ub", (2, 1): "ld.h",
             (3, 1): "ld.uh", (0, 2): "mlt.h", (1, 2): "mltu.h", (2, 2): "mlt.w", (3, 2): "mltu.w"}


def ext_unsigned(ext: list[int], low: int, low_bits: int) -> int:
    """{imm13, low} or {imm13, imm13', low}, as an unsigned number."""
    value = 0
    for imm in ext:
        value = (value << 13) | imm
    return ((value << low_bits) | low) & 0xFFFFFFFF


def ext_signed(ext: list[int], low: int, low_bits: int) -> int:
    value = ext_unsigned(ext, low, low_bits)
    total = 13 * len(ext) + low_bits
    return sext(value, min(total, 32))


def branch_disp(ext: list[int], sign8: int) -> int:
    """Displacement of a PC-relative branch (manual, jp sign8)."""
    if not ext:
        return sext(sign8, 8) * 2
    if len(ext) == 1:
        return sext((ext[0] << 9) | (sign8 << 1), 22)
    high = ext[0] >> 3  # the low 3 bits of the first imm13 are ignored
    return sext((high << 22) | (ext[1] << 9) | (sign8 << 1), 32)


def mem_disp(ext: list[int]) -> int:
    """[%rb+imm13] or [%rb+imm26]."""
    return ext_unsigned(ext, 0, 0)


def decode(addr: int, word: int, ext: list[int] | None = None) -> Insn:
    """Decode one halfword. `ext` holds the imm13s of the ext lines before it.

    If the instruction can't take an extension, the result has uses_ext False
    and the ext lines had no effect (the manual: "the previous ext instruction
    is invalidated").
    """
    ext = ext or []
    cls = word >> 13
    i = Insn(addr, [word], ".word", f"0x{word:04x}")

    if cls == 0:
        op1 = (word >> 9) & 0xF
        d = bool(word & 0x100)
        if op1 >= 0b0100:
            name = CLASS0_BRANCH[op1]
            disp = branch_disp(ext, word & 0xFF)
            i.mnemonic = name + (".d" if d else "")
            i.target = (addr + disp) & 0xFFFFFFFF
            i.operands = f"0x{i.target:x}"
            i.flow = "call" if name == "call" else "jump" if name == "jp" else "cond"
            i.delayed, i.uses_ext = d, bool(ext)
            return i
        op2 = (word >> 6) & 3
        low = word & 0xF
        if word & 0x30:
            return i
        if (op1, op2) in CLASS0_SINGLE and low == 0:
            i.mnemonic, i.operands = CLASS0_SINGLE[(op1, op2)], ""
            if i.mnemonic in ("ret", "reti", "retd"):
                i.flow = "return"
            if op1 == 0b0011:
                i.mnemonic += ".d" if d else ""
                i.delayed = d
            return i
        if op1 == 0b0001 and op2 in (0, 1):
            i.mnemonic, i.operands = ("pushn" if op2 == 0 else "popn"), r(low)
        elif op1 == 0b0010 and op2 == 2 and low < 4:
            i.mnemonic, i.operands = "int", str(low)
        elif op1 == 0b0011 and op2 in (0, 2):
            name = "call" if op2 == 0 else "jp"
            i.mnemonic, i.operands = name + (".d" if d else ""), r(low)
            i.flow, i.delayed = "indirect", d
        return i

    if cls == 1:
        op1 = (word >> 10) & 7
        op2 = (word >> 8) & 3
        hi = (word >> 4) & 0xF
        lo = word & 0xF
        if op2 in (0, 1):
            post = "+" if op2 == 1 else ""
            if op2 == 0 and ext:
                addr_s = f"[{r(hi)}+{hexs(mem_disp(ext))}]"
                i.uses_ext = True
            else:
                addr_s = f"[{r(hi)}]{post}"
            if op1 < 5:
                i.mnemonic, i.operands = LOADS[op1], f"{r(lo)}, {addr_s}"
            else:
                i.mnemonic, i.operands = STORES[op1], f"{addr_s}, {r(lo)}"
            return i
        if op2 == 2:
            name = ALU_RR[op1]
            i.mnemonic = name
            if ext and name in ("add", "sub", "cmp", "and", "or", "xor"):
                i.operands = f"{r(lo)}, {r(hi)}, {hexs(ext_unsigned(ext, 0, 0))}"
                i.uses_ext = True
            else:
                i.operands = f"{r(lo)}, {r(hi)}"
        return i

    if cls == 2:
        op1 = (word >> 10) & 7
        imm6 = (word >> 4) & 0x3F
        reg = r(word & 0xF)
        name = LOADS[op1] if op1 < 5 else STORES[op1]
        if ext:
            disp = ext_unsigned(ext, imm6, 6)
            i.uses_ext = True
        else:
            disp = imm6 * SP_SCALE[name]
        mem = f"[%sp+{hexs(disp)}]"
        i.mnemonic = name
        i.operands = f"{reg}, {mem}" if op1 < 5 else f"{mem}, {reg}"
        return i

    if cls == 3:
        op1 = (word >> 10) & 7
        imm6 = (word >> 4) & 0x3F
        name = ALU_IMM[op1]
        if name in ALU_IMM_SIGNED:
            value = ext_signed(ext, imm6, 6) if ext else sext(imm6, 6)
        else:
            value = ext_unsigned(ext, imm6, 6) if ext else imm6
        i.mnemonic, i.operands, i.uses_ext = name, f"{r(word & 0xF)}, {hexs(value)}", bool(ext)
        return i

    if cls == 4:
        op1 = (word >> 10) & 7
        if op1 in (0, 1):
            i.mnemonic = "add" if op1 == 0 else "sub"
            i.operands = f"%sp, 0x{(word & 0x3FF) * 4:x}"
            return i
        op2 = (word >> 8) & 3
        hi = (word >> 4) & 0xF
        rd = r(word & 0xF)
        if op2 == 0 and hi <= 8:
            i.mnemonic, i.operands = SHIFTS[op1], f"{rd}, {hi}"
        elif op2 == 1:
            i.mnemonic, i.operands = SHIFTS[op1], f"{rd}, {r(hi)}"
        elif op2 == 2 and op1 in BITOPS:
            i.mnemonic, i.operands = BITOPS[op1], f"{rd}, {r(hi)}"
        elif op2 == 3 and op1 in DIVS:
            i.mnemonic, i.operands = DIVS[op1], r(hi)
        elif op2 == 3 and op1 == 6 and word & 0xFF == 0:
            i.mnemonic, i.operands = "div3s", ""
        return i

    if cls == 5:
        op1 = (word >> 10) & 7
        op2 = (word >> 8) & 3
        hi = (word >> 4) & 0xF
        lo = word & 0xF
        if op2 == 0 and op1 == 0 and lo in SPECIAL:
            i.mnemonic, i.operands = "ld.w", f"{SPECIAL[lo]}, {r(hi)}"
        elif op2 == 0 and op1 == 1 and hi in SPECIAL:
            i.mnemonic, i.operands = "ld.w", f"{r(lo)}, {SPECIAL[hi]}"
        elif op2 == 0 and op1 in BITMEM and not lo & 8:
            mem = f"[{r(hi)}+{hexs(mem_disp(ext))}]" if ext else f"[{r(hi)}]"
            i.mnemonic, i.operands, i.uses_ext = BITMEM[op1], f"{mem}, {lo & 7}", bool(ext)
        elif (op1, op2) in CLASS5_RR:
            i.mnemonic, i.operands = CLASS5_RR[(op1, op2)], f"{r(lo)}, {r(hi)}"
        elif op1 == 4 and op2 == 2 and lo == 0:
            i.mnemonic, i.operands = "mac", r(hi)
        return i

    if cls == 6:
        i.mnemonic, i.operands = "ext", f"0x{word & 0x1FFF:x}"
        return i

    return i  # class 7: reserved


def disassemble(data: bytes, base: int = 0, start: int = 0, end: int | None = None) -> list[Insn]:
    """Linear disassembly of data[start:end], read as if loaded at `base`.

    ext lines come back as their own Insn (mnemonic "ext"). The instruction
    after them gets the combined operand.
    """
    end = len(data) if end is None else end
    out: list[Insn] = []
    pending: list[int] = []
    for off in range(start, end - 1, 2):
        word = data[off] | (data[off + 1] << 8)
        addr = base + off
        insn = decode(addr, word, pending[-2:])
        out.append(insn)
        if insn.mnemonic == "ext":
            pending.append(word & 0x1FFF)
        else:
            pending = []
    return out
