import tempfile
import unittest
from pathlib import Path

from qfw import bst
from qfw.cli import main
from qfw.image import Firmware
from tests import fake_image


class FirmwareTest(unittest.TestCase):
    def test_trailer(self):
        firmware = Firmware(fake_image.build())
        self.assertTrue(firmware.checksum_ok())
        self.assertEqual(firmware.version(), "1.14")
        self.assertEqual(firmware.trailer_names(), ["EBISU", "KB515", "77540"])

    def test_fix_checksum_after_a_change(self):
        firmware = Firmware(fake_image.build())
        firmware.data[0] ^= 0xFF
        self.assertFalse(firmware.checksum_ok())
        firmware.fix_checksum()
        self.assertTrue(firmware.checksum_ok())


class FatTest(unittest.TestCase):
    def test_list_and_read(self):
        volume = Firmware(fake_image.build()).partition("RESOURCE_A")
        self.assertEqual([entry.path for entry in volume.files()], ["STRING/ENGLISH.BST"])
        self.assertEqual(volume.read("string/english.bst"), fake_image.english_text())

    def test_replace_in_place(self):
        firmware = Firmware(fake_image.build())
        volume = firmware.partition("RESOURCE_A")
        volume.replace("STRING/ENGLISH.BST", b"short")
        self.assertEqual(volume.read("STRING/ENGLISH.BST"), b"short")
        self.assertEqual(len(firmware.data), len(fake_image.build()))

    def test_replace_refuses_more_than_allocated(self):
        volume = Firmware(fake_image.build()).partition("RESOURCE_A")
        with self.assertRaises(ValueError):
            volume.replace("STRING/ENGLISH.BST", bytes(fake_image.CLUSTER + 1))


class BstTest(unittest.TestCase):
    def test_round_trip(self):
        content = fake_image.english_text()
        header, strings = bst.decode(content)
        self.assertEqual(strings, ["Initial Setting", "Exit", "Face Detection"])
        self.assertEqual(bst.encode(header, strings), content)

    def test_characters_are_shifted(self):
        self.assertEqual(fake_image.english_text()[22:24], bytes([0xAA, 0]))


class CliTest(unittest.TestCase):
    def test_text_set_writes_a_checked_image(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "in.bin"
            output = Path(directory) / "out.bin"
            source.write_bytes(fake_image.build())
            main(["text", str(source), "ENGLISH", "--set", "2", "Faces", "--output", str(output)])
            firmware = Firmware(output.read_bytes())
            self.assertTrue(firmware.checksum_ok())
            _, strings = bst.decode(firmware.partition("RESOURCE_A").read("STRING/ENGLISH.BST"))
            self.assertEqual(strings[2], "Faces")


if __name__ == "__main__":
    unittest.main()
