# The S1C33 assembler: assemble, disassemble, compare. Plus the upload file
# format and the lamp-blink test firmware.

import struct
from pathlib import Path

import pytest

from s1c33.asm import AsmError, assemble
from s1c33.disasm import disassemble
from s1c33.firmware import BODY_SIZE, build, edla
from s1c33.image import Firmware, LOAD_ADDRESS

FW = Path(__file__).resolve().parent.parent / "fw"


def roundtrip(line, base=0):
    code = assemble(line, base)
    return [i.text for i in disassemble(code, base) if i.mnemonic != "ext"]


@pytest.mark.parametrize("line", [
    "nop", "halt", "reti", "ret", "ret.d", "int 3",
    "pushn %r3", "popn %r15",
    "call %r5", "jp %r5", "jp.d %r5",
    "ld.w %r2, %r1", "ld.ub %r2, %r1", "ld.h %r2, %r1",
    "ld.w %r2, [%r1]", "ld.b [%r1], %r2", "ld.w %r2, [%r1]+", "ld.w [%r1]+, %r2",
    "ld.w %r2, [%r1+0x10]", "ld.ub %r2, [%r1+0x37f640]",
    "ld.w %r3, [%sp+0x4]", "ld.h [%sp+0x2], %r3", "ld.w %r3, [%sp+0x41]",
    "ld.w %r4, 0x1", "ld.w %r4, -0x1", "ld.w %r4, 0x40", "ld.w %r4, 0x37f0dd",
    "ld.w %r4, 0x2000000", "ld.w %r4, -0x12345678",
    "add %r4, 0x1", "add %r4, 0x10000", "sub %r1, 0x800000", "cmp %r10, 0xf9",
    "and %r10, 0x3", "or %r2, %r3", "xor %r2, %r3",
    "add %sp, 0x4", "sub %sp, 0x8",
    "srl %r5, 8", "sll %r10, 2", "sra %r5, %r6",
    "ld.w %psr, %r0", "ld.w %sp, %r4", "ld.w %r2, %ahr",
    "btst [%r1], 3", "bset [%r4], 0", "bclr [%r8+0x37eedd], 0",
])
def test_roundtrip(line):
    assert roundtrip(line) == [line]


def test_branches_to_labels():
    src = """
    start:  nop
            jrne.s  start
            jp      far
            call    start
            .org    0x40000
    far:    jp.s    far
    """
    insns = [i for i in disassemble(assemble(src, 0x1000), 0x1000) if i.mnemonic not in ("ext", ".word")]
    assert [(i.mnemonic, i.target) for i in insns[:4]] == [
        ("nop", None), ("jrne", 0x1000), ("jp", 0x40000), ("call", 0x1000)]


def test_short_branch_out_of_range():
    with pytest.raises(AsmError, match="line 3: jrne.s: target out of short range"):
        assemble("a: nop\n.org 0x400\njrne.s a")


def test_constants_and_data():
    code = assemble("X = 0x10\n.word X+0x2, here\nhere: .half 0xbeef\n.ascii \"ok\"\n.align 4", 0x100)
    assert code == struct.pack("<IIH", 0x12, 0x108, 0xBEEF) + b"ok"


def test_unknown_symbol():
    with pytest.raises(AsmError, match="unknown symbol"):
        assemble("jp nowhere")


def test_edla_file():
    data = edla(b"\x01\x02")
    fw = Firmware.parse(data)
    assert len(data) == 0x100 + BODY_SIZE + 1
    assert data[0x4C:0x50] == b"\x01\x00\x01\x00"   # what the plugin sends: body + checksum
    assert fw.image[:2] == b"\x01\x02" and fw.image[2:] == b"\xff" * (BODY_SIZE - 2)
    assert data[-1] == sum(fw.image) & 0xFF


def test_lamp_blink_firmware():
    fw = Firmware.parse(build((FW / "lamp_blink.s").read_text()))
    traps = fw.traps()
    assert traps[0] == (0, "reset", LOAD_ADDRESS + 0x1000)      # where the boot ROM starts us
    assert all(h != traps[0][2] for _, _, h in traps[1:])
    code = [i for i in disassemble(fw.image, LOAD_ADDRESS) if i.addr >= LOAD_ADDRESS + 0x1000]
    end = next(n for n, i in enumerate(code) if i.mnemonic == "ret")
    assert all(i.mnemonic != ".word" for i in code[:end])       # the code decodes cleanly
