# Improving the X2: what's verified, what's ready, what's next

Firmware 1.1 (`DVR=X2-1.100`), Leica's last X2 release. Goal: better
**DNG** files and focus; time after a shot doesn't matter. Evidence is in
`notes/` (`image.md`, `autofocus.md`, `speed.md`, `x-vario.md`).
**CONFIRMED** = read in the code; **UNVERIFIED** = inferred, and never the
basis of a patch. **Nothing here has run on a camera.**

## Ready to try

Flash one at a time, canary first, so a problem has one cause.

| Patch | Change | Evidence | Risk |
|---|---|---|---|
| `00-canary` | menu string #196 "Firmware Version" → "Firmware (Cajun)" | entry #196 of the English string table (NDATA `0x1FC00`, offsets from the table start) points at it, between #195 "Format" and #197 "User Profile": CONFIRMED. That the setup menu draws #196: UNVERIFIED | one string |
| `01-af-shorter-waits` | the busy-waits before the final focus move and after a motor reversal: 10 ms → 3 ms and 5 ms | wait function `0xA57D0` spins on a microsecond clock (`0x3AE39C` → `0x3AE190`: seconds × 10⁶ + ticks ÷ (rate ÷ 10⁶)), so `10000` = 10 ms; call sites `0x14F640`, `0x14F658`, `0x1416D8`, `0x141730`, `0x14174C`, `0xCD380`, `0xCCC3C`: CONFIRMED | motor steps lost if the lens is still settling: focus off until the next power-on |

```sh
cd tools
mkdir -p ../firmware/canary
python3 -m x2upd patch ../firmware/X2-1_100.upd ../patches/00-canary.json ../firmware/canary/X2-1_100.upd
# copy canary/X2-1_100.upd to the card's top folder; power on holding INFO
```

Unknown until tried: whether the camera reinstalls the version it already
runs. If it won't, the next step is a version bump in the header.

## DNG

**What the DNG holds** (`notes/image.md`, "DNG-only follow-up"):

- **12-bit samples, uncompressed.** The raw buffer is 12-bit packed
  (unpacker `0x10B2BC`: 8 samples from 3 words, clamped to 4095), and the
  DNG writer's size constant is 24,265,152 = 4944 × 3272 × 1.5 (`0x2388FC`).
  The values are CONFIRMED; which tag each one fills is UNVERIFIED. No
  14-bit or losslessly compressed mode was found.
- **No 8-bit companding found.** The 256-entry LinearizationTable is a slot
  in a generic tag catalogue; nothing was found that fills it.
- **Long exposures subtract a dark frame** (`0x123008` → `0x1A5500`,
  subtraction in `0x10B2BC` when `+0x80` = 2: CONFIRMED). Not traced into
  the DNG write. Nothing proposed touches it.
- **Raw-stage noise reduction:** not traced either way. The hardware Bayer
  NR, defect and shading blocks, and the software Bayer NR 2/4/8 passes,
  have not been followed to or away from the DNG buffer.
- Metadata: DNG 1.3; ColorMatrix1/2 (Std A and D65) copied from `0x46DF1C`
  and `0x46DF64`; AsShotNeutral from the white balance gains. No code was
  found that fills ForwardMatrix, BlackLevel or the crop tags.

**No DNG patch is ready.** Everything read so far says the DNG is already
honest 12-bit data. The open questions are settled fastest by one real file:

1. Shoot a DNG on the stock camera (a high-ISO one is best) and run
   `exiftool -a -G1 -u file.DNG`. That shows BitsPerSample, BlackLevel,
   LinearizationTable, ForwardMatrix and the crop.
2. If BlackLevel is missing or wrong, fixing it is the most valuable
   metadata change. Its handler isn't found yet.
3. Better colour matrices need a colour target shot, not code.
4. Only if high-ISO DNGs look smeared: trace the Bayer NR output to the DNG
   write before proposing to turn it off.

**Not relevant to DNG:** JPEG quality, sharpening, and the YUV-stage noise
reduction. Normal stills run in ISP mode 1 (`0x18D570`: mode 2 only when
`+0x2C9` = 1), so even for JPEGs the per-ISO mode-2 tables don't apply.

**Found while checking:** a `name=value` override parser (`0x182214`) that
can set `flag_mix_acq`, `flag_flash`, `shutter`, white balance gains and
more from a text buffer. It runs only in certain camera modes (`0x13EF08`).
Where the text comes from is not traced; if it's a card file, settings
could be tested without patching.

## Focus

**How it works (CONFIRMED, `notes/autofocus.md`).** Contrast AF with the lens
moving continuously while live-view frames are scored, each score tied to
the lens position mid-exposure. A governor (`0x1565B4`) slows the scan at
contrast-rise thresholds 0x40/0x20/0x10, reverses and doubles the step on
falling contrast (`0x153CF4`), and ends with a backlash approach.
**Face detection exists** as an AF mode (with 1-point, 11-point, spot); its
code isn't traced.

| # | Idea | Where | Gain | Risk | Status |
|---|---|---|---|---|---|
| 1 | shorter settle waits | `patches/01` | 15–25 ms per AF | low | ready |
| 2 | faster focus motor ramp | `0x4C7F54`–`0x4C7F5C` (2000/1000/1000) | about 25% faster scans | **lost steps** | the values are CONFIRMED; that they are µs per pulse is UNVERIFIED |
| 3 | tune the slow-down thresholds | `cmp` at `0x15663C`, `0x1566B0`, `0x1566D0` | speed vs overshoot | none to hardware | needs bench tests |

## Speed

Storage and I/O are already near their limit: SD at 48 MHz High-Speed with
a 4-bit bus, no UHS-I in the hardware, caches on, debug output compiled out.
The remaining ideas trade image quality for speed and are dropped. The
user prefers quality.

## The X Vario

Same platform, two years newer (`notes/x-vario.md`). It is closely related
but **nothing carries over to X2 DNGs**:

- The raw Bayer NR block has the same address, but its fields differ
  (X2 `0xC5438`, X Vario `0xF3D08`).
- Its DNG writer is a modified relative of the X2's, with bit depth untraced.
- Its high-ISO interpolation (anchors up to ISO 9951) feeds the YUV stage,
  so it reaches JPEGs only.

## Order of work

1. Flash `00-canary`.
2. Send one stock DNG (high ISO) and its `exiftool` output.
3. `01-af-shorter-waits`; measure with a phone's slow-motion video.
4. DNG metadata fixes, guided by what that file shows.
