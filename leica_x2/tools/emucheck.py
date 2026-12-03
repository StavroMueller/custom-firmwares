"""emucheck: run the patched DNG-writing and shading code of a built .upd in an ARM emulator.

    python3 emucheck.py firmware/step5-true-raw/X2-1_100.upd [stock X2-1_100.upd]

Needs unicorn (pip install unicorn). It maps main at 0 and at the 0x50000000
alias, RAM at 0x5F800000 and the ISP registers as plain memory, then calls the
firmware's own functions:

- OpcodeList3 wrapper 0x243A64 (Leica's handler 0x236FFC + patch 16's hook)
  for each aperture bin, and once with Leica's table damaged: the list must
  parse to exactly the tag's byte count (as Adobe's dng_opcode_list::Parse
  requires), with Leica's WarpRectilinear unchanged;
- BlackLevel wrapper 0x243854 (patch 15), with and without a dark frame this shot;
- patch 17's registration stub (from 0x23F81C) and its UserComment wrapper;
- the SHADING2 builder 0x186B70(1) and SHADING1 setter 0x18AB90(1), in the
  state that turns them on in stock firmware, and compares with stock.

Only 0x1ECC4C (the warp-table selector's input), 0xA2814, 0x1875A0 and
0x18AC0C are stubbed.
"""

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from x2upd import upd  # noqa: E402

try:
    from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_ARM, Uc
    from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2,
                                   UC_ARM_REG_R3, UC_ARM_REG_SP)
except ImportError:
    sys.exit("emucheck needs unicorn: pip install unicorn")

STOP = 0x7FFF0000
REC_OPC, REC_BL, CTX, SHOT = 0x4F4CF4, 0x4F4B94, 0x5FE154D4, 0x5FD00000


def main_of(path):
    return {(s.name or "main").lower(): s.body for s in upd.parse(Path(path).read_bytes())}["main"]


def machine(main, stubs=None):
    mu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    size = (len(main) + 0xFFFFF) & ~0xFFFFF
    for base in (0, 0x50000000):
        mu.mem_map(base, size)
        mu.mem_write(base, main)
    mu.mem_map(0x5F800000, 0x800000)
    mu.mem_map(0xF0100000, 0x100000)
    mu.mem_map(STOP, 0x1000)
    mu.reg_write(UC_ARM_REG_SP, 0x5FF80000)
    stubs = stubs or {}

    def hook(uc, addr, _size, _ud):
        if addr in stubs:
            stubs[addr](uc)
            uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))
    mu.hook_add(UC_HOOK_CODE, hook)
    return mu


def w32(mu, a, v):
    mu.mem_write(a, struct.pack("<I", v))


def r32(mu, a):
    return struct.unpack("<I", mu.mem_read(a, 4))[0]


def call(mu, fn, *args):
    for reg, v in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2), args):
        mu.reg_write(reg, v)
    mu.reg_write(UC_ARM_REG_LR, STOP)
    mu.emu_start(fn, STOP, count=2_000_000)


def parse_list(b):
    n, o, ops = struct.unpack_from(">I", b, 0)[0], 4, []
    for _ in range(n):
        oid, ver, fl, size = struct.unpack_from(">4I", b, o)
        ops.append((oid, ver, fl, b[o + 16:o + 16 + size]))
        o += 16 + size
    return o, ops


def check_opcodes(main):
    def selector(value):
        def stub(uc):
            w32(uc, uc.reg_read(UC_ARM_REG_R1), value)
            uc.reg_write(UC_ARM_REG_R0, 0)
        return stub
    ok = True
    for f10, sel, isosrc in [(28, 0, 0), (32, 0, 0), (35, 0, 0), (40, 0, 0), (90, 2000, 0), (160, 0, 0), (28, 0, 1)]:
        mu = machine(main, {0x1ECC4C: selector(sel)})
        w32(mu, 0x5FDFC560, SHOT)
        w32(mu, SHOT + 4, f10)
        w32(mu, 0x5FDFBE18, isosrc)
        storage = r32(mu, REC_OPC + 8)
        mu.mem_write(storage, b"\xAA" * r32(mu, REC_OPC + 4))
        w32(mu, CTX + 8, r32(mu, REC_OPC + 4))
        call(mu, 0x243A64, REC_OPC, 0x5FE15470, CTX)
        count = r32(mu, CTX + 8)
        end, ops = parse_list(bytes(mu.mem_read(storage, count)))
        table = main[0x46E224 + (sel > 1500) * 0xB8:][:0xB8]
        warp_same = (ops[0][0] == 1 and struct.unpack_from(">I", ops[0][3])[0] == 3
                     and struct.unpack_from(">20d", ops[0][3], 4) == struct.unpack_from("<20d", table, 0x18))
        vig = struct.unpack(">7d", ops[1][3]) if len(ops) > 1 else None
        good = end == count and warp_same and (vig is None or vig[5:] == (0.5, 0.5))
        ok &= good
        print(f"  F{f10 / 10:<4} selector {sel:<4} other-source {isosrc}: tag {count} B, list {end} B, "
              f"opcodes {[o[0] for o in ops]}, k0 {vig[0] if vig else '-':.6}  {'ok' if good else 'FAIL'}")
    mu = machine(main, {0x1ECC4C: selector(0)})
    w32(mu, 0x5FDFC560, SHOT)
    w32(mu, SHOT + 4, 28)
    mu.mem_write(0x46E224 + 0x10, b"\xa5")
    w32(mu, CTX + 8, r32(mu, REC_OPC + 4))
    call(mu, 0x243A64, REC_OPC, 0x5FE15470, CTX)
    end, ops = parse_list(bytes(mu.mem_read(r32(mu, REC_OPC + 8), 256)))
    good = r32(mu, CTX + 8) == 184 and len(ops) == 1
    ok &= good
    print(f"  Leica's table damaged: tag {r32(mu, CTX + 8)} B, opcodes {[o[0] for o in ops]}  {'ok' if good else 'FAIL'}")
    return ok


def check_blacklevel(main):
    out = []
    for dark in (0, 1):
        mu = machine(main)
        mu.mem_write(0x5FDB0142, b"\x01")                 # enable byte: 1 in normal shooting
        w32(mu, 0x5FDA5238 + 0x80, dark)                   # this shot's dark-frame state
        call(mu, 0x243854, REC_BL, 0x5FE15470, CTX)
        out.append(struct.unpack("<2I", mu.mem_read(r32(mu, REC_BL + 8), 8)))
    print(f"  BlackLevel: {out[0][0]}/{out[0][1]}; when the shot ran a dark frame {out[1][0]}/{out[1][1]}")
    return out


def check_debug(main):
    """Patch 17: the registration stub, then the UserComment wrapper."""
    if main[0x23F81C:0x23F820] == bytes.fromhex("7d0100ea"):
        print("  debug record: not in this build")
        return True
    mu = machine(main)
    mu.reg_write(UC_ARM_REG_R3, 0x5FC00000)
    mu.emu_start(0x23F81C, 0x23FE18, count=100)
    wrapper = r32(mu, 0x5FC00000 + 0x4C8 + 4 * 0x15)
    vals = {0x5FDA52B8: 1, 0x5FDA5380: 4000000, 0x5FDA5388: 100, 0x5FDA5390: 29,
            0xF0113704: 0, 0xF01134C0: 288, 0xF0113494: 0x2000100}
    for a, v in vals.items():
        w32(mu, a, v)
    mu.mem_write(0x5FDB0142, b"\x01")
    mu.mem_write(0x5FE00308, b"\xff")
    w32(mu, 0x5FDFC560, SHOT)
    w32(mu, SHOT + 4, 28)
    w32(mu, SHOT + 8, 100)
    call(mu, wrapper, 0x4F3F64, 0x5FE15470, CTX)
    rec = bytes(mu.mem_read(r32(mu, 0x4F3F64 + 8), r32(mu, 0x4F3F64 + 4)))
    import dbgread
    fields = dbgread.decode(rec)
    good = (fields is not None and fields["dark_this_shot"] == 1 and fields["exposure_us"] == 4000000
            and fields["exif_f10"] == 28 and fields["wb_offset"] == 288 and fields["enable_byte"] == 1)
    print(f"  debug record via slot 0x15 -> {wrapper:#x}: {rec[:24]!r}...  {'ok' if good else 'FAIL'}")
    return good


def check_shading(main):
    def ret0(uc):
        uc.reg_write(UC_ARM_REG_R0, 0)
    mu = machine(main, {0xA2814: ret0})
    for addr, v in [(0x5FDA5804, 0), (0x5FDE929C, 5), (0x5FDA5238 + 0x158, 29), (0x5FDA5238 + 0xB0, 100)]:
        w32(mu, addr, v)
    w32(mu, 0xF0113704, 0xFFFFFFFF)
    call(mu, 0x186B70, 1)
    s2 = r32(mu, 0xF0113704)
    mu = machine(main, {0x1875A0: lambda uc: None, 0x18AC0C: lambda uc: None})
    w32(mu, 0x5FDA3CC0, 0x5FD10000)
    w32(mu, 0x5FD10000 + 0x354, 0x10)
    w32(mu, 0xF0113504, 0xFFFFFFFF)
    call(mu, 0x18AB90, 1)
    return s2, r32(mu, 0xF0113504)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    built = main_of(sys.argv[1])
    print(sys.argv[1])
    ok = check_opcodes(built)
    check_blacklevel(built)
    ok &= check_debug(built)
    s2, s1 = check_shading(built)
    print(f"  shading enables after turning on: SHADING2 0x704 = {s2:#x}, SHADING1 0x504 = {s1:#x}")
    if len(sys.argv) > 2:
        t2, t1 = check_shading(main_of(sys.argv[2]))
        print(f"  stock, same state:                SHADING2 0x704 = {t2:#x}, SHADING1 0x504 = {t1:#x}")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
