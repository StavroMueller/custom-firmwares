"""NDATA's internal checksum, which the camera checks before writing NDATA.

Transcribed from main 0x265790 (firmware 1.1); notes/flash-path.md has the
decoding. The camera sums, as 32-bit words wrapping at 2**32:

- the first 0x1400 bytes (the directory: 10 blocks of 512 bytes), except
  the word at 0x1FC, which holds the stored checksum;
- then, for each directory block i = 0..9, the 512-byte sectors from
  (halfword at i*0x200+4) - 0x20 for (halfword at i*0x200+6) sectors,
  stopping at the first block whose count is 0.

If the sum differs from the stored word, the update silently skips writing
NDATA (0x22177C) and still reports success.
"""

import struct

from .upd import UpdError

DIRECTORY = 0x1400
STORED_AT = 0x1FC


def compute(body: bytes) -> int:
    if len(body) < DIRECTORY:
        raise UpdError(f"NDATA is {len(body)} bytes, shorter than its 0x1400-byte directory")
    word = lambda a: struct.unpack_from("<I", body, a)[0]
    half = lambda a: struct.unpack_from("<H", body, a)[0]
    total = sum(word(a) for a in range(0, DIRECTORY, 4) if a != STORED_AT)
    for block in range(10):
        count = half(block * 0x200 + 6)
        if count == 0:
            break
        start = ((half(block * 0x200 + 4) - 0x20) & 0xFFFF) << 9
        end = start + (count << 9)
        if end > len(body):
            raise UpdError(f"NDATA directory block {block} runs past the end ({end:#x})")
        total += sum(word(a) for a in range(start, end, 4))
    return total & 0xFFFFFFFF


def stored(body: bytes) -> int:
    return struct.unpack_from("<I", body, STORED_AT)[0]


def with_checksum(body: bytes) -> bytes:
    """The body with the stored word set to what the camera will compute."""
    out = bytearray(body)
    struct.pack_into("<I", out, STORED_AT, compute(body))
    return bytes(out)
