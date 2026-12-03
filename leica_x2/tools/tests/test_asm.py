import json
import tempfile
import unittest
from pathlib import Path

from x2upd import upd
from x2upd.cli import main

from tests.test_upd import SAMPLE

try:
    import keystone  # noqa: F401
except ImportError:
    keystone = None


@unittest.skipIf(keystone is None, "needs keystone-engine")
class AsmTest(unittest.TestCase):
    def test_assembles_at_the_address_and_records_the_old_bytes(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "in.upd").write_bytes(SAMPLE)
            # A branch is relative, so it only encodes right at its real address.
            (tmp / "code.s").write_text("mov r2, #97\nb 0x40\n")
            self.assertEqual(main(["asm", str(tmp / "in.upd"), "0x20", str(tmp / "code.s"),
                                   str(tmp / "code.json"), "--why", "test"]), 0)
            (entry,) = json.loads((tmp / "code.json").read_text())["patches"]
            self.assertEqual(entry["offset"], "0x20")
            self.assertEqual(entry["old"], "20 21 22 23 24 25 26 27")
            # b at 0x24 to 0x40: offset (0x40 - (0x24 + 8)) / 4 = 5
            self.assertEqual(entry["new"], "61 20 a0 e3 05 00 00 ea")

            self.assertEqual(main(["patch", str(tmp / "in.upd"), str(tmp / "code.json"), str(tmp / "out.upd")]), 0)
            self.assertEqual(upd.parse((tmp / "out.upd").read_bytes())[0].body[0x20:0x24],
                             bytes.fromhex("6120a0e3"))


if __name__ == "__main__":
    unittest.main()
