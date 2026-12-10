"""Build the DNG-metadata patch for Leica X2 firmware 1.1.

    python3 make_dngmeta.py main.bin out.json --artist "Jane Doe" --copyright "(c) Jane Doe"
        [--baseline-exposure 0.0]
        [--noise 100=S,O 200=S,O ... 12500=S,O]         (all 8 stops, measured)
        [--forward-matrix1 9 numbers --forward-matrix2 9 numbers]   (measured)

What it writes (evidence: ../notes/dng-metadata.md):
- New code and data in the reclaimed register-dump block B, 0x93400-0x9382C
  It needs the register-dump gate, which patches 09 and 09b already
  contain; apply one of them with it.
- A hook at the end of the DNG IFD0 registrations (0x23F12C, was
  `b 0x23F5D0`) that registers one wrapper per wanted IFD0 tag, then
  continues to 0x23F5D0.
- With --noise only: a hook at the end of the DNG raw-SubIFD registrations
  (0x240388, was `b 0x2404D8`), and the raw catalogue's unused
  LinearizationTable record (file 0x4F4B74) re-typed as NoiseProfile
  (tag 0xC761, DOUBLE x 2).

Every wrapper clears its storage with 0x34E0D4 exactly as Leica's wrappers
do, then copies a fixed-size value from this block with memcpy 0x3AC2D0.
Tags you don't ask for are not registered, so they stay absent.
"""

import argparse
import json
import struct
import sys

from keystone import KS_ARCH_ARM, KS_MODE_ARM, Ks

BASE, LIMIT = 0x93400, 0x9382C
IFD0_HOOK, IFD0_CONTINUE = 0x23F12C, 0x23F5D0
RAW_HOOK, RAW_CONTINUE = 0x240388, 0x2404D8
NOISE_RECORD = 0x4F4B74          # raw catalogue position 0x74 (was LinearizationTable)
ASCII_MAX = 19                   # Artist and Copyright: catalogue count 20, NUL included
STOPS = (100, 200, 400, 800, 1600, 3200, 6400, 12500)
# A shot's ISO picks the nearest stop: geometric midpoints between stops.
LIMITS = (141, 282, 565, 1131, 2262, 4525, 8970, 0xFFFFFFFF)

# IFD0 slot offsets from the slot array (catalogue position x 4), CONFIRMED:
# Artist 0x27, Copyright 0x49, BaselineExposure 0x7F, ForwardMatrix1/2 0x9C/0x9D.
IFD0_SLOTS = {"artist": 0x9C, "copyright": 0x124, "baseline": 0x1FC, "fm1": 0x270, "fm2": 0x274}


def words(data: bytes) -> str:
    return ", ".join(str(b) for b in data)


def srational(x: float, den: int) -> bytes:
    return struct.pack("<ii", round(x * den), den)


def ascii_field(text: str, name: str) -> bytes:
    if not text.isascii() or len(text) > ASCII_MAX:
        sys.exit(f"{name}: up to {ASCII_MAX} plain ASCII characters (use (c), not ©)")
    return text.encode().ljust(ASCII_MAX + 1, b"\0")


def build_source(a) -> tuple[str, list[str]]:
    tags, data = [], []      # (slot offset, stub label), data lines
    stubs = []

    def add_copy_tag(key, label, payload):
        tags.append((IFD0_SLOTS[key], f"dm_tag_{label}"))
        stubs.append(f"dm_tag_{label}:\n  adr r3, dm_{label}\n  mov ip, #{len(payload)}\n  b dm_copy")
        data.append(f".align 2\ndm_{label}: .byte {words(payload)}")

    if a.artist is not None:
        add_copy_tag("artist", "artist", ascii_field(a.artist, "--artist"))
    if a.copyright is not None:
        add_copy_tag("copyright", "copyright", ascii_field(a.copyright, "--copyright"))
    if a.baseline_exposure is not None:
        add_copy_tag("baseline", "baseline", srational(a.baseline_exposure, 100))
    if a.forward_matrix1 or a.forward_matrix2:
        if not (a.forward_matrix1 and a.forward_matrix2):
            sys.exit("give both --forward-matrix1 and --forward-matrix2 (9 numbers each)")
        for key, m in (("fm1", a.forward_matrix1), ("fm2", a.forward_matrix2)):
            add_copy_tag(key, key, b"".join(srational(x, 10000) for x in m))

    lines = ["dm_reg_ifd0:"]
    for off, stub in tags:
        lines += [f"  add r2, r3, #{off:#x}", f"  adr ip, {stub}", "  str ip, [r2]"]
    lines.append(f"  b {IFD0_CONTINUE:#x}")

    if a.noise:
        lines += ["dm_reg_raw:", "  add r2, r3, #0x288", "  add r2, r2, #0x1d0",
                  "  adr ip, dm_tag_noise", "  str ip, [r2]", f"  b {RAW_CONTINUE:#x}"]
        stubs.append("""dm_tag_noise:
  ldr r3, dm_shot_info
  ldr r3, [r3]
  cmp r3, #0
  ldrne r1, [r3, #8]
  moveq r1, #100
  adr r2, dm_iso_limits
  adr r3, dm_noise
dm_noise_find:
  ldr ip, [r2], #4
  cmp r1, ip
  bls dm_noise_found
  add r3, r3, #16
  b dm_noise_find
dm_noise_found:
  mov ip, #16
  b dm_copy""")
        table = b"".join(struct.pack("<dd", *a.noise[s]) for s in STOPS)
        data.append(".align 2\ndm_shot_info: .word 0x5fdfc560")
        data.append(".align 2\ndm_iso_limits: .word " + ", ".join(str(x) for x in LIMITS))
        data.append(f".align 2\ndm_noise: .byte {words(table)}")

    lines.append("""dm_copy:
  push {r4, r5, r6, lr}
  movs r4, r0
  beq dm_fail
  mov r5, r3
  mov r6, ip
  mov r2, #0
  mov r1, #0
  bl 0x34e0d4
  ldr r0, [r4, #8]
  cmp r0, #0
  beq dm_fail
  ldr r2, [r4, #4]
  cmp r2, #0
  beq dm_fail
  mov r1, r5
  mov r2, r6
  bl 0x3ac2d0
  mov r0, #0
  pop {r4, r5, r6, pc}
dm_fail:
  mvn r0, #0x42
  pop {r4, r5, r6, pc}""")
    return "\n".join(lines + stubs + data) + "\n", [t for _, t in tags]


def parse_noise(items):
    if not items:
        return None
    out = {}
    for item in items:
        iso, pair = item.split("=")
        s, o = (float(x) for x in pair.split(","))
        out[int(iso)] = (s, o)
    if sorted(out) != list(STOPS):
        sys.exit(f"--noise needs exactly these stops: {' '.join(map(str, STOPS))}")
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("main_bin"); p.add_argument("out")
    p.add_argument("--artist"); p.add_argument("--copyright")
    p.add_argument("--baseline-exposure", type=float)
    p.add_argument("--noise", nargs="+", metavar="ISO=S,O")
    p.add_argument("--forward-matrix1", nargs=9, type=float)
    p.add_argument("--forward-matrix2", nargs=9, type=float)
    p.add_argument("--source", help="also write the generated assembly here")
    a = p.parse_args()
    a.noise = parse_noise(a.noise)
    main_bin = open(a.main_bin, "rb").read()

    src, tags = build_source(a)
    if not tags and not a.noise:
        sys.exit("nothing to add: give --artist, --copyright, --baseline-exposure, --noise or forward matrices")
    if a.source:
        open(a.source, "w").write(src)
    ks = Ks(KS_ARCH_ARM, KS_MODE_ARM)
    code = bytes(ks.asm(src, BASE)[0])
    if BASE + len(code) > LIMIT:
        sys.exit(f"{len(code)} bytes: past {LIMIT:#x}")
    def at(addr, asm_line):
        return bytes(ks.asm(asm_line, addr)[0])

    # dm_reg_ifd0 is first; each tag registration is 3 instructions, then one branch.
    entry = {"dm_reg_ifd0": BASE, "dm_reg_raw": BASE + 4 * (3 * len(tags) + 1)}
    label_addr = entry.__getitem__

    patches = [{"section": "main", "offset": hex(BASE), "old": main_bin[BASE:BASE + len(code)].hex(),
                "new": code.hex(), "why": f"DNG metadata code and data ({len(code)} bytes, reclaimed register-dump block B): wrappers for {', '.join(tags + (['NoiseProfile'] if a.noise else []))}"}]
    hook = at(IFD0_HOOK, f"b {label_addr('dm_reg_ifd0'):#x}")
    assert main_bin[IFD0_HOOK:IFD0_HOOK + 4] == at(IFD0_HOOK, f"b {IFD0_CONTINUE:#x}")
    patches.append({"section": "main", "offset": hex(IFD0_HOOK), "old": main_bin[IFD0_HOOK:IFD0_HOOK + 4].hex(),
                    "new": hook.hex(), "why": "end of the DNG IFD0 registrations: register the new IFD0 tags, then continue at 0x23f5d0"})
    if a.noise:
        hook = at(RAW_HOOK, f"b {label_addr('dm_reg_raw'):#x}")
        assert main_bin[RAW_HOOK:RAW_HOOK + 4] == at(RAW_HOOK, f"b {RAW_CONTINUE:#x}")
        patches.append({"section": "main", "offset": hex(RAW_HOOK), "old": main_bin[RAW_HOOK:RAW_HOOK + 4].hex(),
                        "new": hook.hex(), "why": "end of the DNG raw-SubIFD registrations: register NoiseProfile, then continue at 0x2404d8"})
        old = main_bin[NOISE_RECORD:NOISE_RECORD + 8]
        assert old == struct.pack("<II", 0x0003C618, 256), old.hex()
        patches.append({"section": "main", "offset": hex(NOISE_RECORD), "old": old.hex(),
                        "new": struct.pack("<II", 0x000CC761, 2).hex(),
                        "why": "raw catalogue position 0x74: unused LinearizationTable (SHORT x 256, 512-byte storage) becomes NoiseProfile 0xC761 (DOUBLE x 2, 16 bytes); slot 0x74 unchanged"})
    json.dump({"firmware": "X2-1.100", "patches": patches}, open(a.out, "w"), indent=2)
    open(a.out, "a").write("\n")
    print(f"wrote {a.out}: {len(code)} bytes of code and data at {BASE:#x}, tags: {', '.join(tags)}{' + NoiseProfile' if a.noise else ''}")


if __name__ == "__main__":
    main()
