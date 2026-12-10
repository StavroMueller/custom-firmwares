"""dngcheck: measure what the X2 firmware did to a DNG, before and after a patch.

    python3 dngcheck.py L4630140.DNG [more.DNG ...]
    python3 dngcheck.py --noise-profile flat1.DNG [flat2.DNG ...]   # same ISO

Reports the raw format and black/white tags, how many pixels sit clipped at
0 and at the white level, and the lag-1 noise correlation in flat areas
(about -0.05 for untouched noise; clearly positive means smoothing).
For a lens-cap (dark) frame it lists which raw values occur near black instead.
Needs numpy. Method and first results: ../notes/dng-sample.md.

--noise-profile fits the DNG NoiseProfile model, variance = S*x + O with x
the signal from 0 (black) to 1 (white), per colour plane, from flat,
defocused frames shot at one ISO. Several frames at different brightness
widen the fit. Shoot them with raw NR off (patch 03): smoothed noise reads
low.
"""

import struct
import sys

import numpy as np

TAGS = {0x100: "width", 0x101: "height", 0x102: "bits", 0x103: "compression",
        0x111: "data_offset", 0x117: "data_bytes", 0x14A: "sub_ifds", 0x8769: "exif_ifd",
        0x8827: "iso", 0x829A: "exposure_s", 0xC61A: "black_level", 0xC61D: "white_level",
        0xC618: "linearization_table", 0x828E: "cfa_pattern"}
TYPE_SIZE = {1: 1, 2: 1, 3: 2, 4: 4, 5: 8, 7: 1, 9: 4, 10: 8, 11: 4, 12: 8}
TYPE_FMT = {1: "B", 3: "H", 4: "I", 9: "i"}


def read_ifds(data: bytes) -> dict:
    """Every tag we care about, from IFD0, its SubIFDs and the Exif IFD (later IFDs win)."""
    e = "<" if data[:2] == b"II" else ">"
    found, todo, seen = {}, [struct.unpack_from(e + "I", data, 4)[0]], set()
    while todo:
        off = todo.pop(0)
        if not off or off in seen:
            continue
        seen.add(off)
        for k in range(struct.unpack_from(e + "H", data, off)[0]):
            tag, typ, count = struct.unpack_from(e + "HHI", data, off + 2 + 12 * k)
            size = TYPE_SIZE.get(typ, 1) * count
            at = off + 10 + 12 * k if size <= 4 else struct.unpack_from(e + "I", data, off + 10 + 12 * k)[0]
            if typ in (5, 10):
                v = struct.unpack_from(e + ("I" if typ == 5 else "i") * 2 * count, data, at)
                value = [v[i] / v[i + 1] for i in range(0, len(v), 2)]
            elif typ in TYPE_FMT:
                value = list(struct.unpack_from(e + TYPE_FMT[typ] * count, data, at))
            else:
                value = data[at:at + count]
            if tag in (0x14A, 0x8769):
                todo += value
            if tag in TAGS:
                found[TAGS[tag]] = value[0] if isinstance(value, list) and len(value) == 1 else value
    return found


def unpack12(data: bytes, offset: int, width: int, height: int) -> np.ndarray:
    """TIFF order: two samples in three bytes, most significant bits first."""
    b = np.frombuffer(data, np.uint8, width * height * 3 // 2, offset).astype(np.uint16)
    out = np.empty(width * height, np.uint16)
    out[0::2] = (b[0::3] << 4) | (b[1::3] >> 4)
    out[1::2] = ((b[1::3] & 0xF) << 8) | b[2::3]
    return out.reshape(height, width)


def box(a: np.ndarray, k: int) -> np.ndarray:
    p = k // 2
    c = np.pad(np.pad(a, p, mode="edge").cumsum(0).cumsum(1), ((1, 0), (1, 0)))
    return (c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k]) / (k * k)


def noise_correlation(plane: np.ndarray, white: int) -> tuple[float, float, int]:
    """Lag-1 correlation of the fine residual in flat, unclipped areas."""
    level = box(plane, 9)
    gradient = sum(np.abs(g) for g in np.gradient(level))
    flat = (gradient < np.percentile(gradient, 20)) & (level > 0.04 * white) & (level < 0.75 * white)
    residual = plane - box(plane, 5)
    h = flat[:, :-1] & flat[:, 1:]
    v = flat[:-1, :] & flat[1:, :]
    return (np.corrcoef(residual[:, :-1][h], residual[:, 1:][h])[0, 1],
            np.corrcoef(residual[:-1, :][v], residual[1:, :][v])[0, 1], int(flat.sum()))


def check(path: str) -> None:
    data = open(path, "rb").read()
    t = read_ifds(data)
    print(f"{path}")
    print(f"  {t.get('width')}x{t.get('height')}, {t.get('bits')}-bit, compression {t.get('compression')}, "
          f"ISO {t.get('iso')}, {t.get('exposure_s')} s")
    white = t.get("white_level", 4095)
    print(f"  BlackLevel {t.get('black_level', 'absent (converters use 0)')}, WhiteLevel {white}, "
          f"LinearizationTable {'present' if 'linearization_table' in t else 'absent'}")
    if t.get("bits") != 12 or t.get("compression") != 1:
        print("  (only 12-bit uncompressed raw is measured)")
        return
    raw = unpack12(data, t["data_offset"], t["width"], t["height"]).astype(float)
    black = t.get("black_level", 0)
    black = black[0] if isinstance(black, list) else black
    zeros, ones = np.sum(raw == 0), np.sum(raw == 1)
    print(f"  pixels at 0: {zeros} ({zeros / raw.size * 100:.2f}%), at 1: {ones}  "
          f"{'<- clipped black' if zeros > 20 * max(ones, 1) else ''}")
    print(f"  pixels at white level: {np.mean(raw >= white) * 100:.2f}%")
    if raw.mean() < 0.04 * white:
        values = np.unique(raw[raw < 200]).astype(int)
        print(f"  dark frame: mean {raw.mean():.1f}; values present below 200: "
              f"{', '.join(_ranges(values))}")
        return
    for name, (y, x) in (("R", (0, 0)), ("G", (0, 1)), ("B", (1, 1))):
        plane = raw[y::2, x::2] - black
        h, v, n = noise_correlation(plane, white - black)
        flag = "<- smoothed" if max(h, v) > 0.05 else ""
        print(f"  {name}: lag-1 noise correlation h {h:+.3f} v {v:+.3f} over {n} flat px {flag}")


def _ranges(values) -> list[str]:
    """[0, 34, 35, 36] -> ["0", "34-36"]"""
    out, start = [], None
    for prev, v in zip([None] + list(values), list(values) + [None]):
        if start is None:
            start = v
        elif v is None or v != prev + 1:
            out.append(f"{start}-{prev}" if prev != start else f"{start}")
            start = v
    return out


def load(path: str) -> tuple[dict, np.ndarray, float, float]:
    data = open(path, "rb").read()
    t = read_ifds(data)
    if t.get("bits") != 12 or t.get("compression") != 1:
        raise SystemExit(f"{path}: only 12-bit uncompressed raw is measured")
    black = t.get("black_level", 0)
    black = float(black[0] if isinstance(black, list) else black)
    return t, unpack12(data, t["data_offset"], t["width"], t["height"]).astype(float), black, float(t.get("white_level", 4095))


def noise_profile(paths: list[str], block: int = 32) -> None:
    """Fit variance = S*x + O per plane from block statistics of flat frames."""
    planes = {"R": (0, 0), "G": (0, 1), "B": (1, 1)}
    points = {name: [] for name in planes}
    isos = set()
    for path in paths:
        t, raw, black, white = load(path)
        isos.add(t.get("iso"))
        for name, (y, x) in planes.items():
            plane = raw[y::2, x::2]
            # High-pass by subtracting a 5x5 mean: removes shading, keeps pixel
            # noise. For independent noise, var(x - mean5) = var(x) * (1 - 1/25).
            residual = (plane - box(plane, 5)) / np.sqrt(1 - 1 / 25)
            level = box(plane, 5)
            h, w = (s - s % block for s in plane.shape)
            res = residual[:h, :w].reshape(h // block, block, w // block, block)
            lev = level[:h, :w].reshape(h // block, block, w // block, block)
            var, mean = res.var(axis=(1, 3)).ravel(), lev.mean(axis=(1, 3)).ravel()
            spread = lev.std(axis=(1, 3)).ravel()
            keep = (mean > black + 0.01 * (white - black)) & (mean < black + 0.8 * (white - black)) \
                & (spread < np.percentile(spread, 50))       # flattest half of the blocks
            scale = white - black
            points[name] += list(zip((mean[keep] - black) / scale, var[keep] / scale ** 2))
    print(f"NoiseProfile fit from {len(paths)} frame(s), ISO {sorted(i for i in isos if i)}")
    pairs = []
    for name in planes:
        x, v = map(np.array, zip(*points[name])) if points[name] else (np.array([]), np.array([]))
        if len(x) < 20 or np.ptp(x) < 0.02:
            print(f"  {name}: not enough brightness range ({len(x)} blocks); add frames at other exposures")
            continue
        S, O = np.polyfit(x, v, 1)
        pairs.append((S, O))
        print(f"  {name}: S {S:.4e}  O {O:.4e}  over {len(x)} blocks, x {x.min():.3f}..{x.max():.3f}")
    if len(pairs) == 3:
        r, g, b = pairs
        print("  DNG order R, G, G, B:", " ".join(f"{S:.4e} {O:.4e}" for S, O in (r, g, g, b)))


if __name__ == "__main__":
    args = sys.argv[1:]
    if not args:
        sys.exit(__doc__)
    if args[0] == "--noise-profile":
        noise_profile(args[1:])
    else:
        for p in args:
            check(p)
