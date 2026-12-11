"""FAT16 partitions inside the image, read and patched in place."""
import struct
from dataclasses import dataclass

DIRECTORY_ENTRY_SIZE = 32
ATTRIBUTE_DIRECTORY = 0x10
ATTRIBUTE_VOLUME_LABEL = 0x08
ATTRIBUTE_LONG_NAME = 0x0F
DELETED_ENTRY = 0xE5
END_OF_CHAIN = 0xFFF8
LONG_NAME_CHARACTER_OFFSETS = (1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30)


@dataclass
class FileEntry:
    path: str
    short_name: str
    size: int
    clusters: list
    entry_offset: int
    is_directory: bool


class FatVolume:
    def __init__(self, image, base):
        self.image = image
        self.base = base
        (
            self.bytes_per_sector,
            self.sectors_per_cluster,
            reserved_sectors,
            fat_count,
            self.root_entry_count,
            _,
            _,
            sectors_per_fat,
        ) = struct.unpack_from("<HBHBHHBH", image, base + 11)
        self.label = bytes(image[base + 43 : base + 54]).decode("ascii").rstrip()
        self.cluster_size = self.bytes_per_sector * self.sectors_per_cluster
        self.fat_offset = base + reserved_sectors * self.bytes_per_sector
        self.root_offset = self.fat_offset + fat_count * sectors_per_fat * self.bytes_per_sector
        self.data_offset = self.root_offset + self.root_entry_count * DIRECTORY_ENTRY_SIZE

    def cluster_offset(self, cluster):
        return self.data_offset + (cluster - 2) * self.cluster_size

    def chain(self, first_cluster):
        clusters = []
        cluster = first_cluster
        while 2 <= cluster < END_OF_CHAIN:
            clusters.append(cluster)
            cluster = struct.unpack_from("<H", self.image, self.fat_offset + 2 * cluster)[0]
        return clusters

    def _directory_entries(self, offsets, prefix):
        long_name_parts = []
        for offset in offsets:
            raw = self.image[offset : offset + DIRECTORY_ENTRY_SIZE]
            if raw[0] == 0:
                return
            attributes = raw[11]
            if raw[0] == DELETED_ENTRY:
                long_name_parts = []
                continue
            if attributes == ATTRIBUTE_LONG_NAME:
                characters = b"".join(raw[position : position + 2] for position in LONG_NAME_CHARACTER_OFFSETS)
                long_name_parts.insert(0, characters.decode("utf-16-le").split("\0")[0].rstrip("￿"))
                continue
            if attributes & ATTRIBUTE_VOLUME_LABEL:
                long_name_parts = []
                continue
            stem = bytes(raw[0:8]).decode("latin1").rstrip()
            extension = bytes(raw[8:11]).decode("latin1").rstrip()
            short_name = f"{stem}.{extension}" if extension else stem
            name = "".join(long_name_parts) or short_name
            long_name_parts = []
            if short_name in (".", ".."):
                continue
            first_cluster, size = struct.unpack_from("<HI", raw, 26)
            entry = FileEntry(
                prefix + name,
                short_name,
                size,
                self.chain(first_cluster),
                offset,
                bool(attributes & ATTRIBUTE_DIRECTORY),
            )
            yield entry
            if entry.is_directory:
                child_offsets = [
                    self.cluster_offset(cluster) + index * DIRECTORY_ENTRY_SIZE
                    for cluster in entry.clusters
                    for index in range(self.cluster_size // DIRECTORY_ENTRY_SIZE)
                ]
                yield from self._directory_entries(child_offsets, entry.path + "/")

    def entries(self):
        root_offsets = [self.root_offset + index * DIRECTORY_ENTRY_SIZE for index in range(self.root_entry_count)]
        return list(self._directory_entries(root_offsets, ""))

    def files(self):
        return [entry for entry in self.entries() if not entry.is_directory]

    def find(self, path):
        wanted = path.upper()
        for entry in self.files():
            short_path = "/".join(entry.path.split("/")[:-1] + [entry.short_name])
            if wanted in (entry.path.upper(), short_path.upper()):
                return entry
        raise KeyError(f"{path} not found in {self.label}")

    def read(self, path):
        entry = self.find(path)
        content = b"".join(
            bytes(self.image[self.cluster_offset(cluster) : self.cluster_offset(cluster) + self.cluster_size])
            for cluster in entry.clusters
        )
        if len(content) < entry.size:
            raise ValueError(f"{entry.path} runs past the end of the image")
        return content[: entry.size]

    def replace(self, path, content):
        """Write content over a file's existing clusters; the file may shrink or grow into its last cluster."""
        entry = self.find(path)
        capacity = len(entry.clusters) * self.cluster_size
        if len(content) > capacity:
            raise ValueError(f"{entry.path}: {len(content)} bytes do not fit in its {capacity} allocated bytes")
        padded = content + bytes(capacity - len(content))
        for index, cluster in enumerate(entry.clusters):
            start = self.cluster_offset(cluster)
            chunk = padded[index * self.cluster_size : (index + 1) * self.cluster_size]
            if start + len(chunk) > len(self.image):
                raise ValueError(f"{entry.path} runs past the end of the image")
            self.image[start : start + len(chunk)] = chunk
        struct.pack_into("<I", self.image, entry.entry_offset + 28, len(content))
