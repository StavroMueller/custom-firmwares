# Improving the X2: speed, focus and image quality

What firmware 1.00 does, what could be better, and what is ready to try.
Details and evidence are in `notes/autofocus.md`, `notes/image.md` and
`notes/speed.md`. Offsets are in `main.bin` (= runtime address).
**CONFIRMED** means read in the code; **LIKELY** means inferred. **Nothing
here has run on a camera.**

## Ready to try

Each is a patch file in `patches/`, applied with `x2upd patch`. Flash them
**one at a time**, canary first, so a problem has one cause.

| Patch | Change | Gain | Risk |
|---|---|---|---|
| `00-canary` | English menu "Firmware Version" reads "Firmware (Cajun)" | proves a patched file installs and boots | lowest possible: one string |
| `01-af-shorter-waits` | fixed 10 ms focus settle waits → 3 ms (final approach) and 5 ms (direction reversal) | about 15–25 ms off every AF | lost motor steps if the lens is still ringing: focus slightly off until the next power-on |
| `02-jpeg-quality-97` | every JPEG starts at IJG quality 97 | less JPEG compression, larger files | low: the camera's own fallback re-encodes lower if a file won't fit |

```sh
cd tools
mkdir -p ../firmware/canary
python3 -m x2upd patch ../firmware/X2-1_100.upd ../patches/00-canary.json ../firmware/canary/X2-1_100.upd
# copy canary/X2-1_100.upd to the card's top folder; install as Leica says (hold INFO at power-on)
```

Unknown until tried: whether the camera reinstalls the version it already
runs (`DVR=X2-1.100`). If it won't, the next step is a version bump in
the header, which `x2upd` doesn't do yet.

## Focus

**How it works (CONFIRMED).** Contrast AF with the lens moving
continuously while live-view frames are scored. Each score is tied to the
lens position at the middle of that frame's AF exposure (rolling shutter
included), so it doesn't stop and wait per step. A governor (`0x1565B4`)
slows the scan as contrast rises past thresholds 0x40/0x20/0x10, and on
falling contrast it turns round and doubles the step (`0x153CF4`). It ends
with a backlash approach: peak−3, wait, peak−3, wait, peak. The design is
sound; the slack is in fixed waits and conservative motor speed.

| # | Idea | Where | Gain | Risk | Conf. |
|---|---|---|---|---|---|
| 1 | shorter settle waits | `patches/01` | 15–25 ms per AF | low | CONFIRMED |
| 2 | faster focus motor ramp, 1000 → 800 µs/pulse top speed | `0x4C7F54`–`0x4C7F5C` | about 25% faster scans | **medium: stepper loses steps**. Bench-test with the factory STEPOUT check | LIKELY |
| 3 | tune the slow-down thresholds | `cmp` at `0x15663C`, `0x1566B0`, `0x1566D0` | higher = faster, may overshoot; lower = more accurate | none to hardware | LIKELY |
| 4 | finer re-scan after a reversal (no step doubling) | `0x153D3C` | more accurate in low contrast, slightly slower | low | LIKELY |

Not found: the starting step size, the rule that declares the peak, and
face detection or continuous AF (there are none).

## Image quality

**How it works (CONFIRMED).** The hardware pipeline runs dark frame, Bayer
NR, defect correction, shading, colour matrix, gamma, edge enhancement
(APGEN/APKNEE), bilateral NR, then JPEG. Software passes add Bayer NR
×2/4/8, long-exposure dark-frame subtraction and more. Per-ISO tuning
**stops at ISO 790**: everything from ISO 1600 to 12500 gets ISO-800 noise
reduction and sharpening, and edge gain drops to 0 from ISO 960. That is the
biggest weakness, and it fits Leica's 1.1 "improved high-ISO noise".

| # | Idea | Where | Gain | Risk | Conf. |
|---|---|---|---|---|---|
| 1 | JPEG quality 97 | `patches/02` | fewer artefacts | low | path CONFIRMED |
| 2 | high-ISO tiers: move the top tier from 790 to about 1600, strengthen NR above it | literal `0x18F9E8` (shared with APKNEE), table `0x4D2D6C` | cleaner ISO 1600+ | medium: field meanings partly guessed | LIKELY |
| 3 | less sharpening of noise at high ISO (raise APKNEE coring) | `0x4CA36C` | fewer crunchy edges | medium | LIKELY |
| 4 | gentler default sharpening, Standard 60/80/100/140/180 % → 50…160 | `0x428240` | less haloing | low | CONFIRMED |
| 5 | real ISO 1600–12500 tuning in our own code | empty hooks such as `0x1A3AEC` | the proper fix for #2 | needs free space found for new code | CONFIRMED hooks |

Do first: **get firmware 1.1 and compare it.** Leica already fixed high
ISO and white balance there; comparing the files tells us what they changed
and probably beats our own tuning. Also shoot one JPEG and one DNG on the
stock camera, to read the stock JPEG quality, chroma subsampling and DNG bit
depth. The DNG has a 256-entry linearization table, so its samples may be
8-bit companded (LIKELY).

## Speed

**How it is (CONFIRMED).** ARM946E-class core with caches on; a µITRON-style
RTOS with 33 tasks; Samsung OneNAND internal flash; SD at 48 MHz High-Speed
over a 4-bit bus with SDHC and exFAT (no UHS-I: the hardware never asks for
1.8 V). Debug printing is already compiled out. **Storage and I/O are
already near their limit**, and no fixed wait was found on the power-on or
shutter path.

| # | Idea | Gain | Risk | Conf. |
|---|---|---|---|---|
| 1 | AF waits (above) | faster shutter-to-focus | low | CONFIRMED |
| 2 | menu option to cap high-ISO Bayer NR at 4 passes | faster shot-to-shot at high ISO | more noise | LIKELY |
| 3 | let long-exposure dark-frame NR be switched off | halves the wait on slow shutter speeds | hot pixels | LIKELY |
| 4 | faster lens barrel drive at power-on | quicker start | gear stress, motor stall | LIKELY |

Not worth it: SD 48 → 50 MHz or ADMA2 (under 4% gain, card corruption
risk), and CPU/PLL overclocking (`0xD8B8`), which risks a brick for an
unknown gain.

## Order of work

1. Flash `00-canary`. It confirms the whole route: format, checksums and
   install.
2. Get 1.1 and compare it with 1.00; port these patches to 1.1 if it's
   the better base.
3. `01` and `02`, one at a time; measure AF with a phone's slow-motion
   video and compare JPEG sizes and quant tables.
4. High-ISO tuning, then the motor ramp on a bench test.
