import json
import struct
import tempfile
import unittest
from pathlib import Path

from x2upd import upd
from x2upd.cli import main


def section(header: str, body: bytes) -> bytes:
    """A section laid out the way Leica's 1.00 file is."""
    return (header.encode() + b"\r\n").ljust(upd.HEADER_SIZE, b" ") + body


MAIN = bytes(range(256)) * 4
def make_ndata() -> bytes:
    """A minimal NDATA laid out as the camera reads it, with both checksums
    computed here independently of x2upd:
    - a 0x1400-byte directory whose first block lists one range: start field
      0x20 + 0x1400/0x200, count 2 sectors;
    - in that range, one language block: count 1 at +6 (size 1*512 + 512),
      its byte-sum checksum at +0x1FC, and its MODEL_CODE line at +0x200;
    - the whole-NDATA word sum at 0x1FC."""
    directory = bytearray(0x1400)
    struct.pack_into("<HH", directory, 4, 0x20 + 0x1400 // 0x200, 2)
    block = bytearray(0x400)
    struct.pack_into("<H", block, 6, 1)
    line = b"MODEL_CODE=SG5H3  FONT_VERSION=Version 1.000  LANG=ENG\r\n"
    block[0x200:0x200 + len(line)] = line
    block[0x300:0x400] = bytes(range(256))
    struct.pack_into("<I", block, 0x1FC, sum(block[:0x1FC]) + sum(block[0x200:]))
    words = lambda b: sum(struct.unpack(f"<{len(b) // 4}I", b))
    struct.pack_into("<I", directory, 0x1FC, (words(directory) + words(block)) & 0xFFFFFFFF)
    return bytes(directory) + bytes(block)


NDATA = make_ndata()
NLIPI = b"0ILN\x0c\x00\x00\x00\x0c\x00\x60\x00"  # same bytes as in 1.00
SAMPLE = (
    section(f"LENGTH={len(MAIN)} SG5H3 VER=v5H3-79 DVR=X2-1.100 SUM={sum(MAIN)} NDATA NLIPI", MAIN)
    + section(f"NDATA LENGTH={len(NDATA)} SG5H3 VER=v5H3-79 DVR=X2-1.100 SUM={sum(NDATA)}", NDATA)
    + section(f"NLIPI LENGTH=12  SG5H3 VER=v5H3-79 SUM={sum(NLIPI)}", NLIPI)
)


class ParseTest(unittest.TestCase):
    def test_finds_the_sections_named_in_the_first_header(self):
        sections = upd.parse(SAMPLE)
        self.assertEqual([s.name for s in sections], ["", "NDATA", "NLIPI"])
        self.assertEqual([s.body for s in sections], [MAIN, NDATA, NLIPI])
        self.assertTrue(all(not s.problems() for s in sections))

    def test_build_reproduces_the_file_exactly(self):
        self.assertEqual(upd.build(upd.parse(SAMPLE)), SAMPLE)

    def test_reports_a_wrong_sum(self):
        broken = SAMPLE.replace(b"SUM=395", b"SUM=396")
        self.assertEqual(upd.parse(broken)[2].problems(), ["SUM=396, body sums to 395"])

    def test_reads_a_single_section_file_like_the_x_vario(self):
        # XV-1_100.upd: one section, and Leica's header really says "v6H1-77\0"
        body = b"\x10\x20" * 50
        one = section(f"LENGTH={len(body)} SG6H1 VER=v6H1-77\\0 DVR=XV-1.100 SUM={sum(body)}", body)
        (only,) = upd.parse(one)
        self.assertEqual((only.name, only.body, only.problems()), ("", body, []))
        self.assertEqual(upd.build([only]), one)

    def test_rejects_a_file_cut_short(self):
        with self.assertRaises(upd.UpdError):
            upd.parse(SAMPLE[:-1])

    def test_rejects_a_missing_section(self):
        with self.assertRaises(upd.UpdError):
            upd.parse(SAMPLE[:-(upd.HEADER_SIZE + len(NLIPI))])


class EncodeTest(unittest.TestCase):
    def test_sets_length_and_sum_from_a_changed_body(self):
        s = upd.parse(SAMPLE)[1]
        s.body = b"\xff" * 1000
        header = s.encode()[:upd.HEADER_SIZE]
        self.assertTrue(header.startswith(b"NDATA LENGTH=1000 SG5H3"))
        self.assertIn(b" SUM=255000\r\n", header)

    def test_keeps_the_spacing_after_a_number(self):
        s = upd.parse(SAMPLE)[2]
        self.assertTrue(s.encode().startswith(b"NLIPI LENGTH=12  SG5H3"))


class CliTest(unittest.TestCase):
    def test_unpack_patch_pack(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "in.upd").write_bytes(SAMPLE)
            self.assertEqual(main(["unpack", str(tmp / "in.upd"), str(tmp / "out")]), 0)
            manifest = json.loads((tmp / "out/sections.json").read_text())
            self.assertEqual([m["file"] for m in manifest], ["main.bin", "ndata.bin", "nlipi.bin"])

            patched = bytearray((tmp / "out/main.bin").read_bytes())
            patched[0] = 0x7F
            (tmp / "out/main.bin").write_bytes(patched)
            self.assertEqual(main(["pack", str(tmp / "out"), str(tmp / "new.upd")]), 0)

            main_section = upd.parse((tmp / "new.upd").read_bytes())[0]
            self.assertEqual(main_section.body, bytes(patched))
            self.assertEqual(main_section.declared_sum, sum(patched))
            self.assertEqual(main(["info", str(tmp / "new.upd")]), 0)

    def test_info_fails_on_a_bad_sum(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "bad.upd"
            path.write_bytes(SAMPLE.replace(b"SUM=395", b"SUM=396"))
            self.assertEqual(main(["info", str(path)]), 1)


if __name__ == "__main__":
    unittest.main()
