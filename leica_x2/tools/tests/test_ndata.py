import struct
import unittest

from x2upd import ndata, upd

from tests.test_upd import NDATA


class NdataChecksumTest(unittest.TestCase):
    def test_fixture_is_consistent(self):
        self.assertEqual(ndata.compute(NDATA), ndata.stored(NDATA))

    def test_fixture_language_block_is_valid(self):
        self.assertEqual(ndata.language_blocks(NDATA), [0x1400])
        self.assertEqual(ndata.bad_blocks(NDATA), [])

    def test_a_changed_string_byte_breaks_both_sums_and_with_checksum_fixes_them(self):
        changed = bytearray(NDATA)
        changed[0x1400 + 0x300] ^= 0xFF            # inside the language block's data
        changed = bytes(changed)
        self.assertNotEqual(ndata.compute(changed), ndata.stored(changed))
        self.assertEqual(ndata.bad_blocks(changed), [0x1400])     # start-up would show NO FONT
        fixed = ndata.with_checksum(changed)
        self.assertEqual(ndata.compute(fixed), ndata.stored(fixed))
        self.assertEqual(ndata.bad_blocks(fixed), [])

    def test_block_checksum_is_a_byte_sum_skipping_its_own_slot(self):
        block = NDATA[0x1400:]
        expected = sum(block[:0x1FC]) + sum(block[0x200:])
        self.assertEqual(ndata.block_checksum(NDATA, 0x1400), expected)

    def test_a_block_without_its_model_code_line_is_refused(self):
        broken = bytearray(NDATA)
        broken[0x1400 + 0x200] = ord("X")
        with self.assertRaises(upd.UpdError):
            ndata.language_blocks(bytes(broken))

    def test_the_stored_word_is_left_out_of_the_sum(self):
        other = bytearray(NDATA)
        struct.pack_into("<I", other, 0x1FC, 0x12345678)
        self.assertEqual(ndata.compute(bytes(other)), ndata.compute(NDATA))

    def test_bytes_outside_the_listed_sectors_are_not_summed(self):
        longer = NDATA + b"\xAA" * 0x200            # past the listed range
        self.assertEqual(ndata.compute(longer), ndata.compute(NDATA))

    def test_rejects_ndata_shorter_than_its_directory(self):
        with self.assertRaises(upd.UpdError):
            ndata.compute(b"\x00" * 100)


if __name__ == "__main__":
    unittest.main()
