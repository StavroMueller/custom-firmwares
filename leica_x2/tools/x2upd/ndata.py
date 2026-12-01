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

Each language block also carries its own checksum, which the camera checks
at every start-up before using that language's fonts and strings
(0x264DC0 → 0x2653F4). If it fails, all text draws as "NO FONT". A block
is (u16 at +6) * 512 + 512 bytes; its "MODEL_CODE=… LANG=…" line sits at
+0x200; the u32 at +0x1FC must equal the byte sum of [+0, +0x1FC) and
[+0x200, end). Equal means valid; anything else, including a stored 0,
fails. The blocks run back to back across the last directory range (stock
1.1: 0x6E00–0x8A600, ten languages).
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


def _ranges(body: bytes) -> list[tuple[int, int]]:
    half = lambda a: struct.unpack_from("<H", body, a)[0]
    out = []
    for block in range(10):
        count = half(block * 0x200 + 6)
        if count == 0:
            break
        start = ((half(block * 0x200 + 4) - 0x20) & 0xFFFF) << 9
        out.append((start, start + (count << 9)))
    return out


def language_blocks(body: bytes) -> list[int]:
    """Start offsets of the language blocks, walked as the camera lays them
    out and checked: each starts with its MODEL_CODE line at +0x200, and the
    chain ends exactly at the end of the last directory range."""
    ranges = _ranges(body)
    if not ranges:
        raise UpdError("NDATA directory lists no ranges")
    start, end = ranges[-1]
    blocks, at = [], start
    while at < end:
        if body[at + 0x200:at + 0x20B] != b"MODEL_CODE=":
            raise UpdError(f"NDATA language block at {at:#x} has no MODEL_CODE line at +0x200")
        size = (struct.unpack_from("<H", body, at + 6)[0] << 9) + 0x200
        blocks.append(at)
        at += size
    if at != end:
        raise UpdError(f"NDATA language blocks end at {at:#x}, not at {end:#x}")
    return blocks


def block_checksum(body: bytes, at: int) -> int:
    size = (struct.unpack_from("<H", body, at + 6)[0] << 9) + 0x200
    return (sum(body[at:at + 0x1FC]) + sum(body[at + 0x200:at + size])) & 0xFFFFFFFF


def bad_blocks(body: bytes) -> list[int]:
    return [at for at in language_blocks(body)
            if struct.unpack_from("<I", body, at + 0x1FC)[0] != block_checksum(body, at)]


def stored(body: bytes) -> int:
    return struct.unpack_from("<I", body, STORED_AT)[0]


def with_checksum(body: bytes) -> bytes:
    """The body with every language block's checksum, then the whole-NDATA
    checksum, set to what the camera will compute. The block checksums lie
    inside the summed ranges, so they go first."""
    out = bytearray(body)
    for at in language_blocks(body):
        struct.pack_into("<I", out, at + 0x1FC, block_checksum(bytes(out), at))
    struct.pack_into("<I", out, STORED_AT, compute(bytes(out)))
    return bytes(out)
