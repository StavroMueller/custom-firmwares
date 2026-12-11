"""The fwdc601p.bin image: the updater's wrapper, the trailer, the ELFs and the FAT partitions."""
import io
import re
import struct

TRAILER_SIZE = 32
TRAILER_NAMES_SIZE = 24
FAT_BOOT_SIGNATURE = re.compile(rb"\xe9\x00\x00ZORAN   ")
MIPS_ELF_HEADER = re.compile(rb"\x7fELF\x01\x01\x01")
LHA_HEADER = re.compile(rb"..-lh[0-7d]-", re.S)
COMPRESSED_SEGMENT_MAGIC = b"\x02\0\0\0"


def extract_from_exe(exe):
    """Return (name, bytes) of the one file in Pentax's self-extracting updater."""
    import lhafile

    match = LHA_HEADER.search(exe)
    if not match:
        raise ValueError("no LHa archive in this file")
    archive = lhafile.LhaFile(io.BytesIO(exe[match.start():]))
    names = archive.namelist()
    if len(names) != 1:
        raise ValueError(f"expected one file in the archive, found {names}")
    return names[0], archive.read(names[0])


class Firmware:
    def __init__(self, data):
        self.data = bytearray(data)

    @property
    def body(self):
        return memoryview(self.data)[: len(self.data) - TRAILER_SIZE]

    def computed_checksum(self):
        return sum(self.body) & 0xFFFFFFFF

    def stored_checksum(self):
        return struct.unpack_from("<I", self.data, len(self.data) - 8)[0]

    def checksum_ok(self):
        return self.computed_checksum() == self.stored_checksum()

    def fix_checksum(self):
        struct.pack_into("<I", self.data, len(self.data) - 8, self.computed_checksum())

    def trailer_names(self):
        start = len(self.data) - TRAILER_SIZE
        names = self.data[start : start + TRAILER_NAMES_SIZE]
        return [names[index : index + 8].rstrip(b"\0").decode("ascii", "replace") for index in range(0, TRAILER_NAMES_SIZE, 8)]

    def version_word(self):
        return bytes(self.data[-4:])

    def version(self):
        major, minor = self.data[-4], self.data[-3]
        return f"{major}.{minor:02d}"

    def elf_images(self):
        images = []
        for match in MIPS_ELF_HEADER.finditer(self.data):
            offset = match.start()
            machine, _, entry, program_header_offset = struct.unpack_from("<HIII", self.data, offset + 18)
            if machine != 8:
                continue
            program_header_count = struct.unpack_from("<H", self.data, offset + 44)[0]
            segments = []
            for index in range(program_header_count):
                fields = struct.unpack_from("<8I", self.data, offset + program_header_offset + index * 32)
                segment_type, file_offset, virtual_address, _, file_size, memory_size = fields[:6]
                if segment_type == 1:
                    segments.append((offset + file_offset, virtual_address, file_size, memory_size))
            images.append((offset, entry, segments))
        return images

    def is_compressed(self, file_offset, file_size, memory_size):
        return file_size < memory_size and self.data[file_offset : file_offset + 4] == COMPRESSED_SEGMENT_MAGIC

    def fat_partitions(self):
        from qfw.fat import FatVolume

        return [FatVolume(self.data, match.start()) for match in FAT_BOOT_SIGNATURE.finditer(self.data)]

    def partition(self, label):
        for volume in self.fat_partitions():
            if volume.label == label:
                return volume
        raise KeyError(f"no partition labeled {label}")
