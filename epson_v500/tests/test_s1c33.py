# The S1C33 disassembler, checked against encodings and examples printed in
# Epson's "S1C33000 Core CPU Manual". No Epson firmware is needed.

import struct

import pytest

from s1c33.disasm import decode, disassemble
from s1c33.image import Firmware


def words(*ws):
    return struct.pack(f"<{len(ws)}H", *ws)


def text(*ws, base=0):
    return [i.text for i in disassemble(words(*ws), base=base)]


@pytest.mark.parametrize("word, expected", [
    (0x0000, "nop"), (0x0040, "slp"), (0x0080, "halt"),
    (0x0400, "brk"), (0x0440, "retd"), (0x04C0, "reti"), (0x0640, "ret"), (0x0740, "ret.d"),
    (0x0203, "pushn %r3"), (0x024F, "popn %r15"),
    (0x0482, "int 2"),
    (0x0605, "call %r5"), (0x0685, "jp %r5"), (0x0785, "jp.d %r5"),
    (0xB812, "adc %r2, %r1"),             # adc: 0xB800-0xB8FF
    (0x2E12, "ld.w %r2, %r1"),            # ld.w %rd,%rs: class 1, op1 011, op2 10
    (0x3012, "ld.w %r2, [%r1]"),          # load, op1 100
    (0x3112, "ld.w %r2, [%r1]+"),
    (0x3C12, "ld.w [%r1], %r2"),          # store, op1 111
    (0x5013, "ld.w %r3, [%sp+0x4]"),      # imm6 x 4
    (0x4813, "ld.h %r3, [%sp+0x2]"),      # imm6 x 2
    (0x5413, "ld.b [%sp+0x1], %r3"),
    (0x6FF4, "ld.w %r4, -0x1"),           # ld.w %rd,sign6: 0x6C00-0x6FFF
    (0x6014, "add %r4, 0x1"),
    (0x8001, "add %sp, 0x4"),             # imm10 x 4
    (0x8401, "sub %sp, 0x4"),
    (0x8885, "srl %r5, 8"),
    (0x8955, "srl %r5, %r5"),
    (0x9265, "swap %r5, %r6"),
    (0xA012, "ld.w %alr, %r1"),
    (0xA013, "ld.w %ahr, %r1"),
    (0xA432, "ld.w %r2, %ahr"),
    (0xA813, "btst [%r1], 3"),
    (0xB812, "adc %r2, %r1"),
    (0xC123, "ext 0x123"),
    (0xE000, ".word 0xe000"),             # class 7: reserved
])
def test_single(word, expected):
    assert decode(0, word).text == expected


def test_jp_back_to_itself():
    # The firmware's default trap handler: nop; jp -1; reti, an endless loop.
    insns = disassemble(words(0x0000, 0x1EFF, 0x04C0), base=0x120)
    assert insns[1].text == "jp 0x120"
    assert insns[1].flow == "jump"


def test_branch_range():
    assert decode(0x1000, 0x1E80).target == 0x1000 - 0x100   # PC-0x100
    assert decode(0x1000, 0x1E7F).target == 0x1000 + 0xFE    # PC+0xFE


def test_manual_example_two_ext_jump():
    # Manual, jp sign8: "ext 0x8; ext 0x0; jp 0x80 ; Jumps to ... PC+0x400100"
    insns = disassemble(words(0xC008, 0xC000, 0x1E80), base=0x2000)
    jp = insns[2]
    assert jp.uses_ext
    assert jp.target == jp.addr + 0x400100


def test_one_ext_jump_is_signed_22_bits():
    insns = disassemble(words(0xDFFF, 0x1EFF), base=0x10000)   # ext 0x1fff; jp -1
    assert insns[1].target == insns[1].addr - 2


def test_ext_load_immediate():
    # ld.w %rd,sign6 with one ext: sign19 = {imm13, sign6}
    assert text(0xC001, 0x6C04)[1] == "ld.w %r4, 0x40"
    # with two: sign32 = {imm13, imm13', sign6}
    assert text(0xC100, 0xC000, 0x6C04)[2] == "ld.w %r4, 0x8000000"
    # one ext with the top bit set gives a negative number
    assert text(0xDFFF, 0x6FF4)[1] == "ld.w %r4, -0x1"


def test_ext_memory_and_three_operand_forms():
    assert text(0xC010, 0x3012)[1] == "ld.w %r2, [%r1+0x10]"
    assert text(0xC010, 0x2212)[1] == "add %r2, %r1, 0x10"
    assert text(0xC001, 0x5013)[1] == "ld.w %r3, [%sp+0x41]"   # imm19 = {imm13, imm6}, not scaled
    assert text(0xC004, 0xA813)[1] == "btst [%r1+0x4], 3"


def test_ext_before_non_extendable_instruction_is_ignored():
    insns = disassemble(words(0xC010, 0x2E12))   # ld.w %rd,%rs can't be extended
    assert insns[1].text == "ld.w %r2, %r1"
    assert not insns[1].uses_ext


def test_firmware_layout():
    header = b"EDLA" + bytes(0x46) + struct.pack("<H", 0x04B8) + bytes(0xB4)
    image = struct.pack("<2I", 0x02001000, 0x12C) + bytes(0x10000 - 8)
    fw = Firmware.parse(header + image + b"\x10")
    assert fw.vendor_id == 0x04B8
    assert len(fw.image) == 0x10000
    assert fw.trailer == b"\x10"
    assert fw.traps(2) == [(0, "reset", 0x02001000), (4, "reserved", 0x12C)]


def test_rejects_other_files():
    with pytest.raises(ValueError):
        Firmware.parse(b"\x7fELF" + bytes(0x200))
