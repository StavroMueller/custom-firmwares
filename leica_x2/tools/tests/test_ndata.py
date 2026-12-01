import struct
import unittest

from x2upd import ndata, upd

from tests.test_upd import NDATA


class NdataChecksumTest(unittest.TestCase):
    def test_fixture_is_consistent(self):
        self.assertEqual(ndata.compute(NDATA), ndata.stored(NDATA))

    def test_a_changed_byte_in_a_listed_sector_changes_the_sum(self):
        changed = bytearray(NDATA)
        changed[0x1400] ^= 0xFF
        self.assertNotEqual(ndata.compute(bytes(changed)), ndata.stored(bytes(changed)))
        fixed = ndata.with_checksum(bytes(changed))
        self.assertEqual(ndata.compute(fixed), ndata.stored(fixed))

    def test_the_stored_word_is_left_out_of_the_sum(self):
        other = bytearray(NDATA)
        struct.pack_into("<I", other, 0x1FC, 0x12345678)
        self.assertEqual(ndata.compute(bytes(other)), ndata.compute(NDATA))

    def test_bytes_outside_the_listed_sectors_are_not_summed(self):
        longer = NDATA + b"\xAA" * 0x200            # past the one listed sector
        self.assertEqual(ndata.compute(longer), ndata.compute(NDATA))

    def test_rejects_ndata_shorter_than_its_directory(self):
        with self.assertRaises(upd.UpdError):
            ndata.compute(b"\x00" * 100)


if __name__ == "__main__":
    unittest.main()
