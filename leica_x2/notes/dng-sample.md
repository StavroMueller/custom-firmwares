# One real X2 DNG, measured

`L4630140.DNG` (kept out of git): firmware 1.1, ISO 12500, 1/1600 s,
f/10, daylight. Read with a TIFF tag reader and a 12-bit unpacker written
for this; nothing below comes from exiftool or guesswork.

## Tags (CONFIRMED, read from the file)

| What | Value |
|---|---|
| IFD0 | 720×480 JPEG preview (this is the picture apps show) |
| Raw (SubIFD) | 4944×3272, `BitsPerSample=12`, `Compression=1` (none), CFA RGGB, 24,265,152 bytes |
| `WhiteLevel` | 4095 |
| `BlackLevel` | **absent**, so converters use 0 |
| `LinearizationTable` | **absent**: no companding |
| `DefaultCropOrigin` / `Size` | 8,4 / 4928×3264 |
| `ColorMatrix1` / `2` | Std A (17) / D65 (21), as in firmware `0x46DF1C` / `0x46DF64` |
| `ForwardMatrix`, `BaselineExposure`, `CameraCalibration` | absent |
| `AntiAliasStrength` | 0.7 |
| `OpcodeList3` | one opcode, ID 1 (WarpRectilinear: distortion correction) |

This agrees with the firmware reading in `image.md`: 12-bit packed,
uncompressed, 4944 × 3272 × 1.5 bytes.

## Black is subtracted in camera and clipped at 0 (CONFIRMED)

The unpacking is right: same-colour neighbours differ by 135 on average,
against 340 for neighbours of different colours.

Raw value counts at the bottom: **0: 95,337**, 1: 349, 2: 1,819, 3: 1,802,
4: 2,301. A spike 270× its neighbour is clipping: the camera subtracts
black and throws away the noise that falls below it.

At high ISO that biases dark areas upward and tints them, because only the
positive half of the noise survives. Converters can't undo it.

The fix would be a pedestal: write raw + offset and a matching
`BlackLevel`, as most makers do. Where the subtraction happens in the
firmware (a hardware clamp in SIG0, or software) is **not traced**.

## Short-range smoothing in the raw (CONFIRMED in the data; cause LIKELY)

Method: in flat, mid-level patches of each colour plane (lowest 20 % of
local gradient, levels 150–3000), subtract a 5×5 local mean and correlate
each residual with its neighbour. Pure random noise through the same steps
gives about −0.05.

| Plane | Flat px | Noise sd | Lag-1 horizontal | Lag-1 vertical |
|---|---|---|---|---|
| R | 457,983 | 84.6 | +0.098 | +0.190 |
| G1 | 590,480 | 114.1 | +0.114 | +0.240 |
| B | 443,830 | 88.2 | +0.101 | +0.207 |

G1 against distance, after removing per-column offsets:

| Lag | Horizontal | Vertical |
|---|---|---|
| 1 | +0.112 | +0.237 |
| 2 | −0.119 | +0.031 |
| 3 | −0.085 | −0.011 |
| 4 | −0.056 | −0.062 |

- **Column noise is not the cause.** Columns do carry small offsets (spread
  9.1 against 6.7 expected for noise alone), but removing them changes
  nothing above.
- **The correlation is gone by lag 2–3**, which fits a small smoothing
  filter on the raw (noise reduction), stronger vertically.
- **The one alternative not ruled out is scene texture** (denim weave).
  Settled by the test below.

## No sign of digital gain

Above code 200 no value is missing, so ISO 12500 is not an integer digital
multiply of a lower ISO. The irregular counts at codes 1–20 more likely
come from the clipping.

## Exposure

4.3 % of raw pixels sit at 4095. That is the exposure (ISO 12500 in sun),
not the firmware.

`tools/dngcheck.py` repeats these measurements on any DNG.

## Test that settles the open questions

On the stock camera, DNG, straight off the card, zipped:

1. A plain surface (wall or card), **defocused**, evenly lit: ISO 100 and
   ISO 12500. The correlation at ISO 100 against 12500 shows whether noise
   reduction is switched on by ISO, with no texture in the way.
2. **Lens cap on**, ISO 12500, same shutter speed: about half the pixels at
   exactly 0 would show how much the clipping throws away.

## Correction: a flat-field shot at ISO 12500 (stock raw NR on)

`L4630145` (before patch 03): ISO 12500, 1/125 s, a plain surface
defocused. The same flat-area method, now compared with pure noise over
the same mask:

| Lag | Camera R / G / B (h, v) | Pure noise |
|---|---|---|
| 1 | −0.016/−0.017, −0.015/−0.014, −0.018/−0.016 | about −0.050 |
| 2 | about −0.07 | about −0.06 |
| 3 | about +0.01 | about +0.02 |

- **There is a small, short-range smoothing** at ISO 12500: lag 1 is
  about +0.035 above pure noise, the same horizontally and vertically.
- **The +0.11/+0.24 measured on `L4630140` was mostly scene texture**
  (denim), the one alternative that section could not rule out. Its
  "likely raw NR" reading was too strong.
- **Whether patch 03 removes this +0.035** is measured by the same shot
  after flashing.
