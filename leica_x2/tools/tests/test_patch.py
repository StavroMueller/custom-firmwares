import json
import tempfile
import unittest
from pathlib import Path

from x2upd import ndata, patch, upd
from x2upd.cli import main

from tests.test_upd import MAIN, NDATA as SAMPLE_NDATA, SAMPLE


def spec(old: str, new: str, firmware="X2-1.100", offset="0x10") -> dict:
    return patch.load_dict({"firmware": firmware, "patches": [
        {"section": "main", "offset": offset, "old": old, "new": new, "why": "test"}]})


class ApplyTest(unittest.TestCase):
    def test_changes_the_bytes_and_the_sum_follows(self):
        sections = upd.parse(SAMPLE)
        patch.apply(sections, spec("10 11", "aa bb"))
        self.assertEqual(sections[0].body[0x10:0x12], b"\xaa\xbb")
        rebuilt = upd.parse(upd.build(sections))[0]
        self.assertEqual(rebuilt.declared_sum, sum(rebuilt.body))

    def test_refuses_when_the_old_bytes_differ_and_changes_nothing(self):
        sections = upd.parse(SAMPLE)
        bad = patch.load_dict({"firmware": "X2-1.100", "patches": [
            {"section": "main", "offset": "0x10", "old": "10", "new": "aa", "why": "ok"},
            {"section": "main", "offset": "0x20", "old": "00", "new": "bb", "why": "wrong"}]})
        with self.assertRaisesRegex(upd.UpdError, "expected 00, found 20"):
            patch.apply(sections, bad)
        self.assertEqual(sections[0].body, MAIN)

    def test_refuses_another_firmware_version(self):
        with self.assertRaisesRegex(upd.UpdError, "for X2-1.110"):
            patch.apply(upd.parse(SAMPLE), spec("10", "aa", firmware="X2-1.110"))

    def test_refuses_a_length_change(self):
        with self.assertRaises(upd.UpdError):
            spec("10", "aa bb")


class CliTest(unittest.TestCase):
    def test_patch_writes_a_valid_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "in.upd").write_bytes(SAMPLE)
            (tmp / "p.json").write_text(json.dumps({"firmware": "X2-1.100", "patches": [
                {"section": "ndata", "offset": "0x1701", "old": "01", "new": "09", "why": "t"}]}))
            self.assertEqual(main(["patch", *(str(tmp / f) for f in ("in.upd", "p.json", "out.upd"))]), 0)
            out_ndata = upd.parse((tmp / "out.upd").read_bytes())[1].body
            self.assertEqual(out_ndata[0x1701], 9)
            self.assertEqual(ndata.bad_blocks(out_ndata), [])
            # the camera skips NDATA whose internal checksum is stale (0x22177C)
            self.assertEqual(ndata.compute(out_ndata), ndata.stored(out_ndata))
            self.assertNotEqual(ndata.stored(out_ndata), ndata.stored(SAMPLE_NDATA))
            self.assertEqual(main(["info", str(tmp / "out.upd")]), 0)

    def test_applies_several_files_together(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "in.upd").write_bytes(SAMPLE)
            for name, off, old in (("a.json", "0x10", "10"), ("b.json", "0x20", "20")):
                (tmp / name).write_text(json.dumps({"firmware": "X2-1.100", "patches": [
                    {"section": "main", "offset": off, "old": old, "new": "ee", "why": name}]}))
            self.assertEqual(main(["patch", *(str(tmp / f) for f in ("in.upd", "a.json", "b.json", "out.upd"))]), 0)
            body = upd.parse((tmp / "out.upd").read_bytes())[0].body
            self.assertEqual((body[0x10], body[0x20]), (0xEE, 0xEE))

    def test_refuses_two_files_changing_the_same_bytes(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "in.upd").write_bytes(SAMPLE)
            (tmp / "a.json").write_text(json.dumps({"firmware": "X2-1.100", "patches": [
                {"section": "main", "offset": "0x10", "old": "10 11", "new": "ee ee", "why": "a"}]}))
            (tmp / "b.json").write_text(json.dumps({"firmware": "X2-1.100", "patches": [
                {"section": "main", "offset": "0x11", "old": "11", "new": "dd", "why": "b"}]}))
            with self.assertRaisesRegex(upd.UpdError, "a.json and b.json both change main 0x11"):
                patch.merge([patch.load(tmp / "a.json"), patch.load(tmp / "b.json")])
            self.assertEqual(main(["patch", *(str(tmp / f) for f in ("in.upd", "a.json", "b.json", "out.upd"))]), 1)
            self.assertFalse((tmp / "out.upd").exists())

    def test_refuses_two_files_changing_the_same_offset(self):
        same = {"section": "main", "offset": "0x10", "old": "10", "new": "ee", "why": "x"}
        a = patch.load_dict({"firmware": "X2-1.100", "patches": [dict(same, file="a.json")]})
        b = patch.load_dict({"firmware": "X2-1.100", "patches": [dict(same, file="b.json")]})
        with self.assertRaisesRegex(upd.UpdError, "a.json and b.json both change main 0x10"):
            patch.merge([a, b])

    def test_version_option_sets_dvr_and_keeps_checksums(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "in.upd").write_bytes(SAMPLE)
            (tmp / "p.json").write_text(json.dumps({"firmware": "X2-1.100", "patches": [
                {"section": "main", "offset": "0x10", "old": "10", "new": "aa", "why": "t"}]}))
            args = ["patch", str(tmp / "in.upd"), str(tmp / "p.json"), str(tmp / "out.upd"), "--version", "X2-1.101"]
            self.assertEqual(main(args), 0)
            sections = upd.parse((tmp / "out.upd").read_bytes())
            self.assertEqual([s.field("DVR") for s in sections], ["X2-1.101", "X2-1.101", None])
            self.assertTrue(all(not s.problems() for s in sections))
            self.assertTrue(sections[0].header.startswith("LENGTH="))
            self.assertIn(" SUM=", sections[0].header)

    def test_version_over_ten_characters_is_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "in.upd").write_bytes(SAMPLE)
            (tmp / "p.json").write_text(json.dumps({"firmware": "X2-1.100", "patches": [
                {"section": "main", "offset": "0x10", "old": "10", "new": "aa", "why": "t"}]}))
            args = ["patch", str(tmp / "in.upd"), str(tmp / "p.json"), str(tmp / "out.upd"), "--version", "X2-1.100001"]  # 11 characters
            self.assertEqual(main(args), 1)
            self.assertFalse((tmp / "out.upd").exists())

    def test_a_refused_patch_writes_no_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "in.upd").write_bytes(SAMPLE)
            (tmp / "p.json").write_text(json.dumps({"firmware": "X2-1.100", "patches": [
                {"section": "main", "offset": "0", "old": "ff", "new": "09", "why": "t"}]}))
            self.assertEqual(main(["patch", *(str(tmp / f) for f in ("in.upd", "p.json", "out.upd"))]), 1)
            self.assertFalse((tmp / "out.upd").exists())


if __name__ == "__main__":
    unittest.main()
