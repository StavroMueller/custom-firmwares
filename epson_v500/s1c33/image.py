"""Epson's scanner firmware file (esfw*.bin) as the plugin uploads it.

Layout seen in esfw7C.bin (65,793 bytes):

    0x00000  0x100-byte header, starting "EDLA"; it holds Epson's USB
             vendor ID (0x04b8) at 0x4a
    0x00100  the program image, 64 KiB. It starts with the S1C33 trap table.
    0x10100  one byte, not yet understood (a checksum?)

The image runs at LOAD_ADDRESS, 0x02000000: the reset entry is 0x02001000,
where the code clears every register and sets up the stack, and nearly all
absolute addresses in the code are 0x020xxxxx. Some trap entries (0x120-0x132)
point at the image's first bytes instead; they're endless-loop stubs, so the
first part of the image is probably also visible at address 0.

At reset the code copies the image's first 0x200 bytes (trap table and stubs)
to address 0 in on-chip RAM, and 0x670 bytes from image offset 0x400 to 0x4d0:
the interrupt handlers run from there (RAM_CODE). It then sets %r8 to 0x200
and never changes it: the compiler addresses globals and the scanner chip's
registers as [%r8+X], so X + 0x200 is the real address (DATA_POINTER).
"""

from __future__ import annotations

import struct
from dataclasses import dataclass

from .disasm import trap_name

HEADER_SIZE = 0x100
MAGIC = b"EDLA"
LOAD_ADDRESS = 0x02000000
DATA_POINTER = 0x200                    # %r8 after reset
RAM_CODE = (0x400, 0x670, 0x4d0)        # image offset, length, run address


@dataclass
class Firmware:
    header: bytes
    image: bytes
    trailer: bytes

    @classmethod
    def parse(cls, data: bytes) -> "Firmware":
        if data[:4] != MAGIC:
            raise ValueError("not an Epson firmware file (no EDLA header)")
        body = data[HEADER_SIZE:]
        size = len(body) & ~0xFFF  # whole 4 KiB blocks; what's left over is the trailer
        return cls(data[:HEADER_SIZE], body[:size], body[size:])

    @property
    def vendor_id(self) -> int:
        return struct.unpack_from("<H", self.header, 0x4A)[0]

    def traps(self, count: int = 64) -> list[tuple[int, str, int]]:
        """(offset, name, handler address) for each trap table entry."""
        words = struct.unpack_from(f"<{count}I", self.image, 0)
        return [(i * 4, trap_name(i * 4), w) for i, w in enumerate(words)]
