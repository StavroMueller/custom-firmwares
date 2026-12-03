# Improving the X2: what's verified, what's ready, what's next

Firmware 1.1 (`DVR=X2-1.100`), Leica's last X2 release. Goal: better
**DNG** files and focus; time after a shot doesn't matter. Evidence is in
`notes/`: `dng-sample.md` (a real DNG measured), `raw-nr.md`,
`autofocus.md` and `autofocus-sequence.md`, `saving.md`, `code-space.md`,
`image.md`, `speed.md`, `x-vario.md`, `black-level.md`, `auto-iso.md`,
`menu.md`, `snap-focus.md`, `dng-only.md`, `dng-metadata.md`.
**CONFIRMED** = read in the code; **UNVERIFIED** = inferred, and never the
basis of a patch. **Nothing here has run on a camera.**

## The keeper build (2026-12-03)

`firmware/keeper/X2-1_100.upd`, built from:

```
00-canary 10-dng-only 03-raw-nr-off 01-af-shorter-waits 02-af-final-drive-wait
06-autoiso-raise-iso-at-1-60 11b-autoiso-slowest-and-max 09b-snap-focus-menu
14-raw-shading-off 15-black-pedestal128-tag 16-vignette-opcode
```

- `09b` carries the dump gate that 15 and 16 need.
- It is step 7 minus `17`, the debug record: 345 bytes differ, all of them
  17's.
- Checks: `info` (all sums ok), `textcheck` (all characters proven) and
  `emucheck` (all ok) pass.
- If an `18-test-lcd-xoffset-*` test proves crisper, add that one file.

## Proven on the camera (2026-12-01)

- **The update route works on a camera already running 1.1.** Steps:
  fully charged battery, `X2-1_100.upd` in the root of the camera-formatted
  64 GB exFAT card, INFO held while switching on until the prompt appears,
  "Yes", restart.
- **A first canary blanked all menu text ("NO FONT").** Its English block
  checksum was stale; see `notes/flash-path.md`.
- **The corrected canary**, with all NDATA checksums set by `x2upd`,
  restored the text, and the menu shows "Firmware - Cajun": patched
  firmware installs and runs.
- **Step 1, `10-dng-only` (on top of the canary), works:**
  - Compression shows "DNG", and the card gets only `.DNG` files, a burst
    included.
  - Playback shows them and delete works.
  - The DNG (`L4630143`, ISO 1600) is the same size and tag layout as a
    DNG+JPEG raw.
  - Its noise correlation is −0.03 to −0.05 (untouched), as the raw-NR
    tiers predict for ISO 1600.
  - Its date read 2013-01-01, so the clock had reset; cause not verified.
- **Step 3, `05` black test, works.** Clipping at 0 in an ISO 12500 dark
  frame fell from 55.3% to 9.3%. Black was measured per ISO
  (`notes/black-level.md`).
- **Pedestal 128 test (`05b`):** clipping was 0% up to 3200, 0.01% at
  6400 and 0.32% at 12500. But black **varies across the frame** (centre
  ≈ 135, corners ≈ 185): the in-camera vignetting correction multiplies
  the pedestal. A single BlackLevel can't describe that, so 13 must not be
  used; see "Correction" in `notes/black-level.md`.
- **The cause is decoded, and a fix is built: step 5, "true raw"**
  (`notes/vignetting.md`):
  - SIG1 SHADING2 applies an aperture-binned lens-vignetting gain to the
    raw. Leica's knot table predicts the measured pattern at every
    aperture.
  - `14` turns that off, so black is flat.
  - `15` keeps the 128 pedestal and writes BlackLevel 135.6.
  - `16` puts the same correction in the DNG as an OpcodeList3
    FixVignetteRadial, chosen per shot by aperture, next to Leica's
    colour-fringe warp.
  - Checked by byte accounting and by running the patched code in an
    emulator (`tools/emucheck.py`).
  - **Step 5 shot (L4630170–173):** black is flat at 136 and the opcodes
    are correct. BlackLevel came out 0, because 15 tested a byte that is
    always 1.
  - **Step 6** fixes that (per-shot dark-frame state) and adds `17`, a
    debug record in every DNG (`tools/dbgread.py`). See
    `notes/vignetting.md`.
  - **Step 6 build:** 00 + 10 + 03 + 01 + 02 + 06 + gate + 14 + 15 + 16
    + 17. The AF and auto ISO sites were re-decoded before folding them in:
    - `02`'s literal (0x15DCC8) is the one window W at all three of its
      loads (0x15D7C0, 0x15D81C, 0x15D830);
    - `06`'s handheld limit 0x13482C is reached only through 0x126F14,
      which has 14 callers (auto ISO, P-mode programs, flash). All of them
      now treat 1/60 as the handheld limit.
  - **Step 6 shot:** BlackLevel 135.6, debug record present, 1/60 held.
  - **Step 7 build:** step 6 with `09b` (which carries the gate) and `11b`
    in place of `gate.json`.
- **A per-ISO pedestal isn't needed.** Black is constant across ISO once
  the shading is out of the way.
- **Step 2, `03-raw-nr-off` (on top of step 1), works:**
  - In matched-brightness comparisons of flat ISO 12500 shots, R and B
    raw noise is 1.2–1.5× (variance) what stock leaves, and G is
    unchanged (`notes/raw-nr.md`).
  - So the stock firmware was smoothing R/B in the raw, and the DNG now
    keeps it.

## Before flashing anything that changes menu text

Every text change must pass `x2upd info` with all NDATA checks ok: the
section SUM, the whole-NDATA checksum, and each language block's checksum
(a bad one makes every text draw as "NO FONT"; see `notes/flash-path.md`).
New text must also use only characters the language's font is shown to
have. **Done (2026-12-02), `tools/textcheck.py`:**
- `11b` passes as is.
- `09b`'s "Inf" became "INF" in every language, because CHS, CHT and RUS
  never draw "f". Its row title became "Snap" in JPN, CHS, CHT and RUS,
  because JPN and RUS never draw "c".
- Every rewritten string in the step-7 build now uses only characters its
  language's stock strings use.

## The recommended set

Some patches replace earlier ones. The set to end up with:

| Patch | For |
|---|---|
| `00-canary` | proves the update route |
| `01-af-shorter-waits`, `02-af-final-drive-wait` | faster focus |
| `03-raw-nr-off` | DNGs keep the real sensor noise |
| `10-dng-only` | Compression "DNG": no JPEG written |
| `11b-autoiso-slowest-and-max` | auto ISO floors 1/250, 1/125, 1/60, 1/30 and max ISO up to 12500 (**replaces 07 and 11**) |
| `09b-snap-focus-menu` | the simplified menu plus a Snap Focus row: Off, 1 m, 1.5 m, 2.5 m, 5 m, Inf (**replaces 08 and 09**) |
| `06-autoiso-raise-iso-at-1-60` | ISO starts rising at 1/60 |
| `14-raw-shading-off`, `15-black-pedestal128-tag`, `16-vignette-opcode` + `gate.json` | true raw: flat black at a 128 pedestal, BlackLevel 135.6, vignetting corrected by the converter from an opcode (**replaces 04, 05, 05b and 12**; step 5) |
| `11b-autoiso-slowest-and-max` | Slowest Speed choices 1/250, 1/125, 1/60, 1/30 (1/8 dropped: the setting is saved in 2 bits, so 4 choices max), and all of `07` | packing entry {mask `0x180`, shift 7} at about `0x47D400`; options and tables in the never-called `0xA7C80`; labels #31/#32 rewritten in 10 languages; decoded from the stacked firmware (`notes/menu.md`) | a stored 1/8 becomes 1/125 |
| `09b-snap-focus-menu` | `08`'s simplified menu plus a **Snap Focus** row (Off / 1 m / 1.5 m / 2.5 m / 5 m / Inf), with snap code that reads it | reuses Leica's removed row ID `0x14B` and its option page; code at `0x92DCC` reviewed; the menu calling convention read at `0x323EF4`/`0x323F24`; decoded from the stacked firmware | whether the chosen distance survives power-off is LIKELY, not proven (default 2.5 m) |
| `make_dngmeta.py` | builds a patch adding **Artist** and **Copyright** (19 ASCII characters each) and BaselineExposure to every DNG; NoiseProfile and ForwardMatrix once measured | hooks at the ends of the IFD0 and raw registration blocks; catalogue entries `0x26`/`0x48`/`0x7E` match slots 39/73/127, none already used (`notes/dng-metadata.md`) | text may also appear in JPEGs; needs `09` or `09b` (the gate) |

`x2upd patch` refuses any two files that change the same bytes, so a
replaced patch can't be mixed in by mistake.

Artist and Copyright tags are optional: `tools/make_dngmeta.py --artist …
--copyright …` builds a patch with your own text, kept out of the repo.

## Ready to try

Flash one at a time, canary first, so a problem has one cause. Once one
works, keep it in and add the next: `x2upd patch` takes several files and
refuses two that change the same bytes.

| Patch | Change | Evidence | Risk |
|---|---|---|---|
| `00-canary` | menu string #196 "Firmware Version" → "Firmware (Cajun)" | entry #196 of the English string table (NDATA `0x1FC00`, offsets from the table start) points at it, between #195 "Format" and #197 "User Profile": CONFIRMED. That the setup menu draws #196: UNVERIFIED | one string |
| `01-af-shorter-waits` | the busy-waits before the final focus move and after a motor reversal: 10 ms → 3 ms and 5 ms | wait function `0xA57D0` spins on a microsecond clock (`0x3AE39C` → `0x3AE190`: seconds × 10⁶ + ticks ÷ (rate ÷ 10⁶)), so `10000` = 10 ms; call sites `0x14F640`, `0x14F658`, `0x1416D8`, `0x141730`, `0x14174C`, `0xCD380`, `0xCCC3C`: CONFIRMED | motor steps lost if the lens is still settling: focus off until the next power-on |
| `02-af-final-drive-wait` | the wait before the final peak−3 move: 10 ms → 3 ms (up to 7 ms per focus) | `0x15D798` returns 10 ms minus the time since a frame-timed point (it reads the live-view rate, `0x16FA50`); both callers (`0x1416BC`, `0x141714`) pass that to the µs busy-wait: CONFIRMED. Why it is frame-aligned: UNVERIFIED | the final move's frame alignment shifts; no AF samples are taken during it |
| `03-raw-nr-off` | DNGs keep the sensor's real noise: no raw-domain Bayer NR passes | `0x125DA8` `beq` → `b` skips filling the pass list when bit 0 of state `+0x314` is set (`0x125D98`–`0x125DA8`: CONFIRMED). Tiers (`0x18D7F4`): value ≥ 9961 → passes 2, 4 and 8 px (`0x842`), ≥ 5109 → 8 px, else none: CONFIRMED. That state `+0x150` is the menu ISO, and that the DNG is written after this pass: UNVERIFIED | JPEGs at the top ISO tiers lose this NR too (their YUV NR stays): one raw buffer serves both |
| `03-alt-raw-nr-coarse-only` | instead of `03`: the top tier runs only the 8 px pass, as the 5109+ tier does | pass list `0x842` → `0x8` at `0x18DCDC`: CONFIRMED | pixel-level noise kept, coarse blotches still smoothed |
| `04-dng-blacklevel-tag` | the DNG gains a `BlackLevel` tag (0 for now; BayerGreenSplit, always the default 0, is dropped) | catalogue entry and slot mapping checked by hand (`notes/black-level.md`); that the tag loop passes each handler its own entry is UNVERIFIED | none to images; worst case the tag is missing or odd, which `dngcheck` shows |
| `05-test-black-pedestal` | **test build only**: subtract 64 less black on both candidate paths, to find which one feeds the DNG | black is held at 200 by the front end (`0xF00F0228`) and subtracted ×4 in the develop pass (`0x180598`) or the WB-offset hook (`0x1A37E8`): CONFIRMED. Which feeds the DNG: the unknown this build measures | JPEG blacks lift by 64/4095 while it's installed |
| `12-black-pedestal` | **the black fix**: black is kept at a pedestal of 64 instead of clipped at 0, and BlackLevel says so. Replaces `04` and `05` (the patcher refuses to mix them) | the develop path writes the channel offsets last (`0x180598` → `0xBD424`), so its `subs`/`movmi` at `0x1805A8` decides normal stills; the hook's 800s → 544 cover the earlier writer; BlackLevel 64 via the `04` slot (`notes/black-level.md`). Use only after the `05` test shows black moved: if it reads e.g. 67, change `mov r0,#64` at `0x238760` to match | JPEG blacks lift 1.6% before the tone curve; long-exposure dark-frame shots still clip at 0 (software clamp `0x10B2BC`) |
| `06-autoiso-raise-iso-at-1-60` | auto ISO starts raising ISO at 1/60 instead of 1/30 (1/(2f) on the lens-driven branch) | the handheld limit is 10⁶ / (x / 10) µs with x = 300 (`0x13482C`); `#10` → `#5` at `0x134868`: CONFIRMED (`notes/auto-iso.md`). It's also the P-mode flash floor; 12 other uses not traced | flash shots in P use 1/60 |
| `07-autoiso-max-12500` | Max ISO choices become 800/1600/3200/6400/12500, and auto ISO can reach 12500 | ids (`0x46E750`), labels (manual-ISO strings #17–21) and plan caps (`0x42297C`…) read and checked | a stored max of 400 shows as 800 until re-picked |
| `11-autoiso-slowest-1-60` | the auto ISO "Slowest Speed" choices become **1/60**, 1/30, 1/8 (1/15 dropped). At 1/60 the shutter never goes slower than 1/60 in auto ISO | floor times at `0x46E424`/`0x46E42C`; labels #25/#26 rewritten in all 10 languages within their slots (only the Slowest Speed items use them). The floor caps the longest exposure at `0x1273CC` (`movle r4,r6`); that the camera then underexposes, not slows, is LIKELY. Use with `06` | in a very dark scene at max ISO, pictures come out dark instead of blurred |
| `08-menu-hide-jpeg-look` | menu 38 → 33 rows: hides Preset Film, Sharpening, Saturation, Contrast, Color space | decoded after patching: same order, each row keeps its own row code (`notes/menu.md`). Set those five as you want them first: they still shape the DNG's built-in preview | none to images |
| `08-alt-menu-hide-jpeg-look-and-size` | as `08`, and hides Resolution too (32 rows) | as `08`; that Resolution never affects DNG is UNVERIFIED | as `08` |
| `09-snap-focus-2.5m` | **full-press snap**: a one-motion full press fires at 2.5 m with no AF; a half-press still focuses | reclaims the factory register dump (gate `0x941B4` returns 0), adds 72 bytes at `0x91EF0`, hooks the AF decision at `0x141BC0`. It copies Leica's own move at `0x161740`, and the "full press" bit is read the way Leica's S2 sequence reads it (`notes/snap-focus.md`) | if the fast-press window is short, some quick presses still focus normally; no hardware risk |
| `10-dng-only` | Compression's "DNG + JPG fine" becomes **"DNG"**: one DNG per shot, no full-size JPEG encoded or written | Leica's hidden raw mode 1: marked RAW at `0x3111A4`, JPEG pass only for mode 2 (`0x2E9D5C`), continuous drive skips JPEG for mode 1 (`0x2E2068`). Two data words: mode table `0x46E4F8`, label `0x47F754` → string #12 "DNG", in every language (`notes/dng-only.md`). Playback of a lone DNG: UNVERIFIED | pick another Compression option before flashing, or that row shows "Off" until re-picked; if playback can't show a lone DNG, review needs a computer |

```sh
cd tools
mkdir -p ../firmware/canary
python3 -m x2upd patch ../firmware/X2-1_100.upd ../patches/00-canary.json ../firmware/canary/X2-1_100.upd
```

How to start the update: see `notes/update-trigger.md`. There's no
version check, so no version bump is needed. One button must be held from
power-on until the prompt appears; which button can't be proven from this
file.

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

**Measured on a real ISO 12500 DNG** (`notes/dng-sample.md`): 12-bit and
uncompressed are confirmed, but there are two real problems.

1. **Black is clipped at 0 (CONFIRMED).** The camera subtracts black and
   throws away the noise below it (95,337 pixels at 0 against 349 at 1),
   and writes no `BlackLevel` tag. At high ISO that lifts and tints the
   shadows, and no converter can undo it. The fix is a pedestal: keep an
   offset and write a matching `BlackLevel`. Where the subtraction happens
   is not traced yet; that is the next code to find.
2. **The raw noise is smoothed over 1–2 pixels** (lag-1 correlation +0.11
   horizontally and +0.24 vertically, against −0.05 for pure noise; gone by
   lag 3). **Found** (`notes/raw-nr.md`): at the top ISO tier the camera
   runs the hardware Bayer NR block over the raw **in place**, in passes at
   2, 4 and 8 px spacing (pass loop `0x2EB1CC`, same buffer in and out at
   `0x2EB250`–`0x2EB26C`). Patch `03` turns that off. Still to prove on the
   camera: that the DNG is written after the pass.
3. Lesser: no `ForwardMatrix` or `BaselineExposure`. Better colour matrices
   would need a colour-target shot, not code.

**Ready:** `03-raw-nr-off` (or `03-alt`) and `04-dng-blacklevel-tag`.
**Black pedestal:** found where black is held (200, front end) and
subtracted (develop pass or WB-offset hook, `notes/black-level.md`). The
test build `05` tells which path feeds the DNG, and then the real build
sets `BlackLevel=64`. Check both with `tools/dngcheck.py` on a defocused plain surface
at ISO 12500, stock against patched: lag-1 correlation near −0.05 after `03`.

**Not relevant to DNG:** JPEG quality, sharpening, and the YUV-stage noise
reduction. Normal stills run in ISP mode 1 (`0x18D570`: mode 2 only when
`+0x2C9` = 1), so even for JPEGs the per-ISO mode-2 tables don't apply.

**Found while checking:** a `name=value` override parser (`0x182214`) that
can set `flag_mix_acq`, `flag_flash`, `shutter`, white balance gains and
more from a text buffer. It runs only in certain camera modes (`0x13EF08`).
Where the text comes from is not traced; if it's a card file, settings
could be tested without patching.

## Focus

**How it works (CONFIRMED, `notes/autofocus.md`, `notes/autofocus-sequence.md`).**
- **Scanning.** Contrast AF with the lens moving continuously while
  live-view frames are scored, each score tied to the lens position
  mid-exposure. A coarse scan of 11-pulse steps, then a fine scan of 3-pulse
  steps, from the 100 m position toward the near limit, at most 50 points.
  In bright light each point takes one frame.
- **Stopping and the peak.** It stops 1–2 points past the peak (contrast
  more than ⅛ below the maximum, or 1/16 below it twice: `0x15C1E8`). It
  then refines the peak between steps from its neighbours (`0x152794`), so
  peak interpolation already exists.
- **Final drive.** It always approaches from the scanning side, which is
  right for backlash.
- **Not rushed.** This is careful engineering; the slack is in fixed waits.
- **Dead code.** The "wrong direction, reverse and double the step" path
  (`0x153CF4`) never runs: its flag is set at `0x14BA04` and cleared two
  instructions later at `0x14BA24`. Left alone, as that behaviour was never
  tested.
**Face detection exists** as an AF mode (with 1-point, 11-point, spot); its
code isn't traced.

| # | Idea | Where | Gain | Risk | Status |
|---|---|---|---|---|---|
| 1 | shorter settle waits | `patches/01`, `02` | about 25–30 ms per AF in all | low | ready |
| 2 | faster focus motor cruise | `0x4C7F58` 1000 → 900 (runs as 896 µs/step, quantised by >>7 at `0xE1F7C`–`0xE1FA4`) | **about 11–20 ms per AF (4–8%)**. The AF scan itself uses profile 2, rebuilt per AF from the frame period (`0xDB778`), not this table | **lost steps**; Leica never runs this motor faster than 1000 anywhere | not worth it now (`notes/autofocus.md`, 2026-12-02) |
| — | AF at 120/225 fps live view | `notes/autofocus-sequence.md` | up to about 150 ms | 120 fps needs our own video-clock values; 225 fps blanks the screen and reads ¼ of the lines | **no-go** |
| 3 | tune the slow-down thresholds | `cmp` at `0x15663C`, `0x1566B0`, `0x1566D0` | speed vs overshoot | none to hardware | needs bench tests |

## Saving

**Already well built: no patch** (`notes/saving.md`). Checked by hand:

- **No 24 MB copy.** The DNG header is placed exactly `0x2D25E` = 184,926
  bytes in front of the raw buffer (`0x114614`–`0x114624`), and the real
  DNG's raw data starts at file offset 184,926. The file is written straight
  from where the raw already sits.
- **Capture and saving overlap.** They run in two tasks linked by
  mailboxes 4 and 5, with two raw buffers used alternately.
- **Large card writes.** Aligned to 16 KB and to the card's 4 MB erase
  unit, issued as 16 MB multi-block writes (`0x170A0`), with Auto-CMD23.
- **No fixed waits on the DNG path.** The 80 ms, 50 ms and 2 s waits found
  are for flash or special modes only.

The limit is the card and the 48 MHz bus. Measure it: film the card-busy
light at 240 fps; 24.45 MB divided by its on-time is the card's real write
speed. A faster card is the upgrade here.

## The X Vario

Same platform, two years newer (`notes/x-vario.md`). It is closely related
but **nothing carries over to X2 DNGs**:

- The raw Bayer NR block has the same address, but its fields differ
  (X2 `0xC5438`, X Vario `0xF3D08`).
- Its DNG writer is a modified relative of the X2's, with bit depth untraced.
- Its high-ISO interpolation (anchors up to ISO 9951) feeds the YUV stage,
  so it reaches JPEGs only.

## Looked at and left alone

- **Leica's hidden Noise Reduction row** (item `0x14B`) was a 5-level NR
  strength, not the long-exposure dark frame. Leica gutted it: its setter
  stores 0 whatever is chosen (`0x251D48`), and its getter returns 0. A
  restored row would do nothing. Its ID and option page now carry Snap
  Focus.
- **A real dark-frame switch** may exist as a debug mode
  ("NRMODE OFF / FORCEON") writing `0x5FE13820`. It's not traced to the
  dark-frame capture.

## Room for new code

About 5.4 KB in two blocks inside Leica's factory ISP register dump
(`0x91EF0`–`0x929F0`, `0x92DCC`–`0x9382C`), once its gate `0x941B4` is
made to return 0 (all 7 calls are behind it: CONFIRMED). Also about 6.5 KB
of never-called functions in small pieces. See `notes/code-space.md`.
`x2upd asm` assembles code at a chosen address into a checked patch.

## Order of work

1. Flash `00-canary`.
2. Shoot the tests in `notes/dng-sample.md` on the stock firmware.
3. Add `03-raw-nr-off`, repeat the ISO 12500 shot, and run `dngcheck`.
4. Add `01` and `02`; measure AF with a phone's slow-motion video.
5. `05` (test): a lens-cap DNG at ISO 12500 through `dngcheck`. If black
   moved to about 64 (or 67), switch to `12-black-pedestal` with its tag set
   to the measured value. If the pile at 0 stays, the DNG skips these
   offsets and `12` doesn't apply.
6. `06` + `07` + `11`: in P with auto ISO and Slowest Speed 1/60, dim the
   light and read shutter and ISO from EXIF. ISO should start rising at
   1/60 and reach 12500, and the shutter should never go slower than 1/60.
7. `10`: choose "DNG", shoot, and check that only `.DNG` files land on the
   card, that Play shows them, and that delete works.
8. `08` (set the five hidden items first), then `09`. Check that a one-motion
   full press jumps to 2.5 m and fires, that half-press then full keeps
   AF, and that MF never moves the lens.
