"""Menu text files (STRING/*.BST): a header, then length-prefixed UTF-16 strings shifted by 0x61."""
import struct

MAGIC = b"ZST\0"
HEADER_SIZE = 20
CHARACTER_SHIFT = 0x61


def decode(content):
    if content[:4] != MAGIC:
        raise ValueError("not a BST file")
    count = struct.unpack_from("<I", content, 4)[0]
    header = bytes(content[:HEADER_SIZE])
    strings = []
    offset = HEADER_SIZE
    for _ in range(count):
        byte_length = struct.unpack_from("<H", content, offset)[0]
        units = struct.unpack_from(f"<{byte_length // 2}H", content, offset + 2)
        strings.append("".join(chr((unit - CHARACTER_SHIFT) & 0xFFFF) for unit in units))
        offset += 2 + byte_length + 2
    if offset != len(content):
        raise ValueError(f"{len(content) - offset} bytes left after {count} strings")
    return header, strings


def encode(header, strings):
    parts = [header[:4], struct.pack("<I", len(strings)), header[8:HEADER_SIZE]]
    for text in strings:
        units = [(ord(character) + CHARACTER_SHIFT) & 0xFFFF for character in text]
        parts.append(struct.pack(f"<H{len(units)}HH", 2 * len(units), *units, 0))
    return b"".join(parts)
