"""Build an upload file (EDLA format) from our own assembled image.

    python -m s1c33.firmware fw/lamp_blink.s lamp_blink.bin

The file has only what the loaders use: "EDLA", the upload header at 0x4c,
the 64 KiB body at 0x100 (padded with 0xff), and the checksum byte after it.
"""

from __future__ import annotations

import sys
from pathlib import Path

from .asm import assemble
from .image import HEADER_SIZE, LOAD_ADDRESS, MAGIC

BODY_SIZE = 0x10000


def edla(body: bytes) -> bytes:
    if len(body) > BODY_SIZE:
        raise ValueError(f"image is {len(body)} bytes, the most is {BODY_SIZE}")
    body = body + b"\xff" * (BODY_SIZE - len(body))
    header = bytearray(HEADER_SIZE)
    header[0:4] = MAGIC
    header[0x40:0x44] = HEADER_SIZE.to_bytes(4, "little")
    header[0x4A:0x4C] = (0x04B8).to_bytes(2, "little")
    header[0x4C:0x50] = (BODY_SIZE + 1).to_bytes(4, "little")  # body + checksum
    return bytes(header) + body + bytes([sum(body) & 0xFF])


def build(source: str) -> bytes:
    return edla(assemble(source, base=LOAD_ADDRESS))


def main() -> None:
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.write_bytes(build(src.read_text()))
    print(f"wrote {out} ({out.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
