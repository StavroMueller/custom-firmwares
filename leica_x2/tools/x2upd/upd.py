"""The .upd container: a run of sections, each a 96-byte text header and a body.

    LENGTH=5253948 SG5H3 VER=v5H3-79 DVR=X2-1.100 SUM=541110758 NDATA NLIPI\r\n
    <spaces up to 96 bytes><5253948 bytes of ARM code, loaded at address 0>
    NDATA LENGTH=566784 SG5H3 VER=v5H3-79 DVR=X2-1.100 SUM=62240681\r\n
    <spaces up to 96 bytes><566784 bytes: fonts for 10 languages>
    NLIPI LENGTH=12  SG5H3 VER=v5H3-79 SUM=395\r\n
    <spaces up to 96 bytes><12 bytes>

The first section has no name; its header lists the names of the ones after
it. SUM is the plain sum of the body's bytes. Nothing else is checked that we
know of: the code that checks SUM and writes flash is in the camera's
bootloader, which no .upd contains.
"""

import re
from dataclasses import dataclass

HEADER_SIZE = 0x60
FIELD = re.compile(rb"(LENGTH|SUM)=(\d+)")


class UpdError(ValueError):
    pass


def byte_sum(data: bytes) -> int:
    return sum(data) & 0xFFFFFFFF


@dataclass
class Section:
    name: str      # "" for the main program, else e.g. "NDATA"
    header: str    # the header line without its \r\n, name prefix included
    body: bytes

    def field(self, key: str) -> str | None:
        m = re.search(rf"(?:^| ){key}=(\S+)", self.header)
        return m.group(1) if m else None

    def set_field(self, key: str, value: str) -> None:
        """Change an existing header field, e.g. DVR=X2-1.100 -> X2-1.101."""
        if self.field(key) is None:
            raise UpdError(f"section {self.name or 'main'} has no {key}=")
        if not value or " " in value or not value.isascii():
            raise UpdError(f"{key} must be ASCII with no spaces: {value!r}")
        self.header = re.sub(rf"(^| ){key}=\S+", lambda m: f"{m.group(1)}{key}={value}", self.header, count=1)

    @property
    def declared_length(self) -> int:
        return int(self.field("LENGTH"))

    @property
    def declared_sum(self) -> int:
        return int(self.field("SUM"))

    def problems(self) -> list[str]:
        out = []
        if self.declared_length != len(self.body):
            out.append(f"LENGTH={self.declared_length}, body is {len(self.body)}")
        if self.declared_sum != byte_sum(self.body):
            out.append(f"SUM={self.declared_sum}, body sums to {byte_sum(self.body)}")
        return out

    def encode(self) -> bytes:
        """Header with LENGTH and SUM set from the body, padded to 96 bytes."""
        values = {b"LENGTH": len(self.body), b"SUM": byte_sum(self.body)}
        old = self.header.encode("ascii")
        # Only the digits change, so spacing such as "LENGTH=12  SG5H3" is kept.
        line = FIELD.sub(lambda m: m.group(1) + b"=%d" % values[m.group(1)], old)
        line += b"\r\n"
        if len(line) > HEADER_SIZE:
            raise UpdError(f"section {self.name or 'main'}: header is over {HEADER_SIZE} bytes")
        return line.ljust(HEADER_SIZE, b" ") + self.body


def parse(data: bytes) -> list[Section]:
    sections, pos, names = [], 0, None
    while pos < len(data):
        head = data[pos:pos + HEADER_SIZE]
        end = head.find(b"\r\n")
        if len(head) < HEADER_SIZE or end < 0 or head[end + 2:].strip(b" "):
            raise UpdError(f"no section header at {pos:#x}")
        header = head[:end].decode("ascii")
        if names is None:
            name = ""
            names = header.split(" SUM=", 1)[-1].split()[1:]  # "SUM=541110758 NDATA NLIPI"
        else:
            if not names:
                raise UpdError(f"data after the last section, at {pos:#x}")
            name = names.pop(0)
            if not header.startswith(name + " "):
                raise UpdError(f"expected section {name} at {pos:#x}")
        section = Section(name, header, b"")
        start = pos + HEADER_SIZE
        section.body = data[start:start + section.declared_length]
        if len(section.body) != section.declared_length:
            raise UpdError(f"section {name or 'main'} is cut short")
        sections.append(section)
        pos = start + section.declared_length
    if names:
        raise UpdError(f"missing sections: {' '.join(names)}")
    return sections


def build(sections: list[Section]) -> bytes:
    return b"".join(s.encode() for s in sections)
