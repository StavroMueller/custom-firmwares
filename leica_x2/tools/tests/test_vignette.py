"""make_vignette: opcode layout (per the DNG SDK) and how closely the polynomial follows the camera."""

import struct
import unittest

import numpy as np

import make_vignette as mv


class OpcodeLayout(unittest.TestCase):
    def test_fix_vignette_radial_block(self):
        k = [0.5, -0.2, 0.4, -0.4, 0.1]
        blk = mv.opcode(k)
        self.assertEqual(len(blk), 72)                       # 16-byte header + 7 doubles
        oid, ver, flags, size = struct.unpack_from(">4I", blk)
        self.assertEqual((oid, ver, flags, size), (3, 0x01030000, 1, 56))
        vals = struct.unpack_from(">7d", blk, 16)
        self.assertEqual(list(vals[:5]), k)
        self.assertEqual(vals[5:], (0.5, 0.5))

    def test_limits_cover_every_stop(self):
        # nominal EXIF FNumber x 10 for the X2's 1/3 stops -> camera bin (0x187434)
        nominal = [28, 32, 35, 40, 45, 50, 56, 63, 71, 80, 90, 100, 110, 130, 140, 160]
        bins = [next(i + 1 for i, lim in enumerate(mv.LIMITS) if f <= lim) for f in nominal]
        self.assertEqual(bins, [1, 2, 3] + [4] * 13)


class Fit(unittest.TestCase):
    def test_polynomial_follows_camera_gain(self):
        x = mv.frame_x(step=16)
        for b in (1, 2, 3, 4):
            k, worst, rms = mv.fit_poly(b, x)
            self.assertLess(rms, 0.001, b)                   # 0.1 % of gain
            self.assertLess(worst, 0.013, b)                 # at the model's knot corners only
            g = 1 + sum(c * x ** (i + 1) for i, c in enumerate(k))
            self.assertTrue(np.all(g >= 1.0 - 1e-3), b)      # correction never darkens


if __name__ == "__main__":
    unittest.main()
