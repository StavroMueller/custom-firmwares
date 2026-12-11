"""A small made-up firmware image: one FAT16 partition holding STRING/ENGLISH.BST, and a trailer."""
import struct

from qfw import bst

SECTOR = 512
CLUSTER = 2 * SECTOR
ROOT_ENTRIES = 16
PREFIX = b"\x11" * 0x40


def directory_entry(stem, extension, attributes, cluster, size):
    return stem.ljust(8).encode() + extension.ljust(3).encode() + bytes([attributes]) + bytes(14) + struct.pack("<HI", cluster, size)


def english_text():
    return bst.encode(b"ZST\0" + bytes(4) + struct.pack("<IHHI", 0, 70, 16, 0), ["Initial Setting", "Exit", "Face Detection"])


def build():
    text = english_text()
    boot = bytearray(SECTOR)
    boot[0:11] = b"\xe9\x00\x00ZORAN   "
    struct.pack_into("<HBHBHHBH", boot, 11, SECTOR, 2, 1, 1, ROOT_ENTRIES, 64, 0xF8, 1)
    boot[43:54] = b"RESOURCE_A "
    fat = bytearray(SECTOR)
    struct.pack_into("<4H", fat, 0, 0xFFF8, 0xFFFF, 0xFFFF, 0xFFFF)
    root = bytearray(ROOT_ENTRIES * 32)
    root[0:32] = directory_entry("STRING", "", 0x10, 2, 0)
    string_directory = bytearray(CLUSTER)
    string_directory[0:32] = directory_entry("ENGLISH", "BST", 0x20, 3, len(text))
    text_cluster = text + bytes(CLUSTER - len(text))
    body = PREFIX + bytes(boot + fat + root + string_directory + text_cluster)
    names = b"EBISU\0\0\0KB515\0\0\x0077540\0\0\0"
    return body + names + struct.pack("<I", sum(body) & 0xFFFFFFFF) + bytes([1, 14, 0, 0x1C])
