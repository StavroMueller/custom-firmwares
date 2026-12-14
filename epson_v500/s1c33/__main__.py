"""Disassemble an S1C33 binary or an Epson esfw*.bin firmware file.

    python -m s1c33 esfw7C.bin                  # trap table, then the code
    python -m s1c33 esfw7C.bin --from 0x4d0 --to 0x600
    python -m s1c33 raw.bin --raw --base 0x80000

Never commit the output for Epson's firmware: it is their code.
"""

from __future__ import annotations

import argparse
import sys

from .disasm import Insn, disassemble
import re

from .image import DATA_POINTER, Firmware, HEADER_SIZE, LOAD_ADDRESS, RAM_CODE


def labels_for(insns: list[Insn], traps: list[tuple[int, str, int]]) -> dict[int, str]:
    labels: dict[int, str] = {}
    for insn in insns:
        if insn.target is None:
            continue
        prefix = "sub" if insn.flow == "call" else "loc"
        if labels.get(insn.target, "").startswith("sub"):
            continue
        labels[insn.target] = f"{prefix}_{insn.target:x}"
    for _, name, handler in traps:
        if name != "reserved":
            labels.setdefault(handler, name)
            if not labels[handler].startswith(name):
                labels[handler] = f"{name}  ; also {labels[handler]}"
    return labels


R8_OPERAND = re.compile(r"\[%r8\+(0x[0-9a-f]+)\]")


def render(insns: list[Insn], labels: dict[int, str], data: bytes, start: int, base: int,
           dp: int | None = None) -> str:
    lines = []
    for insn in insns:
        if insn.addr in labels:
            lines.append(f"\n{labels[insn.addr]}:")
        off = insn.addr - base
        word = data[off] | (data[off + 1] << 8)
        text = insn.text
        if insn.target is not None and insn.target in labels:
            text += f"  ; {labels[insn.target].split()[0]}"
        m = R8_OPERAND.search(text) if dp is not None else None
        if m:
            text += f"  ; = {int(m.group(1), 16) + dp:#x}"
        lines.append(f"  {insn.addr:08x}:  {word:04x}  {text}")
        if insn.flow in ("return", "jump", "indirect") and not insn.delayed:
            lines.append("")
    return "\n".join(lines)


def parse_int(s: str) -> int:
    return int(s, 0)


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(prog="python -m s1c33", description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("file")
    p.add_argument("--raw", action="store_true", help="a plain binary, not an esfw file")
    p.add_argument("--base", type=parse_int,
                   help=f"load address (default {LOAD_ADDRESS:#x} for esfw files, 0 for --raw)")
    p.add_argument("--dp", type=parse_int,
                   help=f"value of %%r8, to show [%%r8+X] as an address "
                        f"(default {DATA_POINTER:#x} for esfw files, none for --raw)")
    p.add_argument("--from", dest="start", type=parse_int, help="first address to show")
    p.add_argument("--to", dest="end", type=parse_int, help="address to stop at")
    a = p.parse_args(argv)

    data = open(a.file, "rb").read()
    traps: list[tuple[int, str, int]] = []
    if a.raw:
        image = data
    else:
        fw = Firmware.parse(data)
        image = fw.image
        traps = fw.traps()
        print(f"; header {HEADER_SIZE:#x} bytes, vendor {fw.vendor_id:#06x}, "
              f"image {len(image):#x} bytes, trailer {fw.trailer.hex()}")
        print("; trap table")
        for off, name, handler in traps:
            if name != "reserved" or handler not in (0, 0xFFFFFFFF):
                print(f";   +{off:3d}  {name:18s} {handler:#010x}")

    if a.base is None:
        a.base = 0 if a.raw else LOAD_ADDRESS
    if a.dp is None and not a.raw:
        a.dp = DATA_POINTER
    insns = disassemble(image, base=a.base)
    labels = labels_for(insns, traps)
    start = a.start if a.start is not None else a.base + (0x100 if traps else 0)
    end = a.end if a.end is not None else a.base + len(image)
    shown = [i for i in insns if start <= i.addr < end]
    print(render(shown, labels, image, start, a.base, a.dp))
    if not a.raw and a.start is None and a.end is None:
        off, size, run = RAM_CODE
        print(f"\n; image {a.base + off:#x}-{a.base + off + size:#x}, copied to {run:#x} at reset")
        ram = disassemble(image[off:off + size], base=run)
        print(render(ram, labels_for(ram, traps), image[off:off + size], run, run, a.dp))
    return 0


if __name__ == "__main__":
    sys.exit(main())
