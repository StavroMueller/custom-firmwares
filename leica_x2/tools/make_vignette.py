"""make_vignette: the X2's in-camera lens-shading correction as DNG FixVignetteRadial opcodes.

    python3 make_vignette.py main.bin                  # print the four opcodes and their fit error
    python3 make_vignette.py main.bin --asm out.s      # also write the data block for patches/src
    python3 make_vignette.py main.bin --measure a.DNG  # fit (s, K) to a lens-cap frame shot with a pedestal

Background (notes/vignetting.md):
- Stock firmware corrects vignetting inside the raw data with the SIG1 SHADING2
  block. Its builder 0x186B70 picks a row of Leica's knot table (main.bin
  0x4C8B0C, 7 halfwords per row) by aperture bin and writes it to
  0xF0113700-0xF01137FC through 0x5E1B4.
- With a black pedestal, lens-cap frames show that gain directly: black(r) =
  c * (1 + s * T(K * r)), T = the row, linear between knots, T(0) = 0, r = 1 at
  the frame corner. Patch 14 turns SHADING2 off; this script turns the same
  gain into an OpcodeList3 FixVignetteRadial so converters apply it instead.
- (s, K) per bin were fitted to lens-cap frames (pedestal 128 or 64, shading
  on): bin 1 from L4630161 (f/2.8), bin 2 from L4630158 (f/3.2), bin 4 from
  L4630169 (f/9). Bin 3 (f/3.5) has no frame; it uses one (s, K) fitted to all
  three, which predicts each held-out bin within 0.012 in gain.
- FixVignetteRadial (DNG SDK dng_lens_correction.cpp): gain = 1 + k0 x + k1 x^2
  + ... + k4 x^5 with x = r^2, r = 1 at the corner farthest from the centre;
  parameters are 5 + 2 big-endian doubles, exactly 56 bytes.
"""

import argparse
import struct
import sys

import numpy as np

KNOTS_AT = 0x4C8B0C          # 8 rows x 7 int16; rows 1-4 = bins 1-4 (rows 5-8 repeat them)
ROWS = {1: [8, 32, 72, 128, 200, 288, 384], 2: [3, 12, 30, 62, 113, 182, 262],
        3: [4, 16, 36, 64, 101, 150, 214], 4: [6, 24, 54, 96, 150, 214, 286]}
FIT = {1: (0.00112414, 7.1185), 2: (0.0011781, 7.0971), 3: (0.00115337, 7.0994), 4: (0.00129375, 6.7109)}
# Bins by EXIF FNumber x 10 ([shot info + 4], 0x2380E8). The camera bins its real
# aperture (0x418EC8: 29, 31, 35, 40 ... 158) at <= 29, 31, 35, 158 (0x187434);
# the nominal values written to EXIF for those stops are 28, 32, 35, 40 ... 160.
LIMITS = [30, 33, 37, 0xFFFFFFFF]
WIDTH, HEIGHT = 4944, 3272   # raw SubIFD; no ActiveArea, so stage 3 is the whole frame
OPCODE_ID, OPCODE_VERSION, OPCODE_FLAGS = 3, 0x01030000, 1   # FixVignetteRadial, DNG 1.3, optional


def check_rows(main: bytes) -> None:
    for b in (1, 2, 3, 4):
        got = list(struct.unpack_from("<7h", main, KNOTS_AT + (b - 1) * 14))
        if got != ROWS[b] or got != list(struct.unpack_from("<7h", main, KNOTS_AT + (b + 3) * 14)):
            sys.exit(f"knot row {b} in main.bin is {got}, expected {ROWS[b]}: wrong firmware?")


def camera_gain(b: int, r: np.ndarray) -> np.ndarray:
    s, k = FIT[b]
    return 1 + s * np.interp(np.clip(r * k, 0, 7), np.arange(8), [0] + ROWS[b])


def frame_x(step: int = 4) -> np.ndarray:
    yy, xx = np.mgrid[0:HEIGHT:step, 0:WIDTH:step]
    r = np.hypot(yy - (HEIGHT - 1) / 2, xx - (WIDTH - 1) / 2) / np.hypot((HEIGHT - 1) / 2, (WIDTH - 1) / 2)
    return np.sort((r ** 2).ravel())


def fit_poly(b: int, x: np.ndarray) -> tuple[list[float], float, float]:
    g = camera_gain(b, np.sqrt(x))
    a = np.vstack([x ** i for i in range(1, 6)]).T
    k = np.linalg.lstsq(a, g - 1, rcond=None)[0]
    err = 1 + a @ k - g
    return [float(v) for v in k], float(np.max(np.abs(err))), float(np.sqrt(np.mean(err ** 2)))


def opcode(k: list[float]) -> bytes:
    params = struct.pack(">7d", *k, 0.5, 0.5)
    return struct.pack(">4I", OPCODE_ID, OPCODE_VERSION, OPCODE_FLAGS, len(params)) + params


def measure(path: str) -> None:
    sys.path.insert(0, __file__.rsplit("/", 1)[0])
    import dngcheck
    from scipy.optimize import least_squares
    dngcheck.TAGS[0x829D] = "fnumber"
    data = open(path, "rb").read()
    t = dngcheck.read_ifds(data)
    a = dngcheck.unpack12(data, t["data_offset"], t["width"], t["height"]).astype(np.float64)
    h, w = a.shape
    yy, xx = np.mgrid[0:h, 0:w]
    r = np.hypot(yy - (h - 1) / 2, xx - (w - 1) / 2) / np.hypot((h - 1) / 2, (w - 1) / 2)
    edges = np.linspace(0, 1, 61)
    i = np.clip(np.digitize((r ** 2).ravel(), edges) - 1, 0, 59)
    n = np.bincount(i, None, 60)
    m = np.bincount(i, a.ravel(), 60) / n
    rc = np.sqrt(np.bincount(i, (r ** 2).ravel(), 60) / n)
    f10 = round(t["fnumber"] * 10)
    b = next(j + 1 for j, lim in enumerate(LIMITS) if f10 <= lim)
    q = least_squares(lambda p: (p[2] * (1 + p[0] * np.interp(np.clip(rc * p[1], 0, 7), np.arange(8),
                                                           [0] + ROWS[b])) - m) / m, [1e-3, 7, m[0]])
    print(f"{path}: f/{t['fnumber']} bin {b}: s={q.x[0]:.6g} K={q.x[1]:.4f} centre black {q.x[2]:.2f}, "
          f"rms {np.sqrt(np.mean(q.fun ** 2)):.5f}")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("main_bin")
    ap.add_argument("--asm", help="write the opcode data block (GNU as) to this file")
    ap.add_argument("--measure", nargs="*", default=[], help="lens-cap DNGs to fit instead")
    args = ap.parse_args()
    check_rows(open(args.main_bin, "rb").read())
    if args.measure:
        for p in args.measure:
            measure(p)
        return
    x = frame_x()
    blocks = []
    for b in (1, 2, 3, 4):
        k, worst, rms = fit_poly(b, x)
        blocks.append(opcode(k))
        print(f"bin {b} (FNumber x10 <= {LIMITS[b - 1] if b < 4 else 'any'}): corner gain "
              f"{camera_gain(b, np.array([1.0]))[0]:.4f}, k = {', '.join(f'{v:.6g}' for v in k)}; "
              f"poly vs camera model: max {worst:.4f}, rms {rms:.5f}")
    if args.asm:
        with open(args.asm, "w") as f:
            f.write("@ Generated by tools/make_vignette.py: OpcodeList3 FixVignetteRadial, one per\n"
                    "@ aperture bin, each 72 bytes, big-endian (ID 3, DNG 1.3, optional, 56 B).\n")
            f.write("vig_limits: .word " + ", ".join(hex(v) if v > 255 else str(v) for v in LIMITS) + "\n")
            f.write("vig_ops:\n")
            for b, blk in zip((1, 2, 3, 4), blocks):
                f.write(f"@ bin {b}\n")
                for j in range(0, 72, 12):
                    f.write("    .byte " + ", ".join(f"0x{v:02x}" for v in blk[j:j + 12]) + "\n")
        print(f"wrote {args.asm}")


if __name__ == "__main__":
    main()
