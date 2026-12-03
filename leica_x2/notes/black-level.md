# X2 1.1: black level in DNGs

CONFIRMED = instructions or data read at the cited address. UNVERIFIED = inferred.

## The black level is 200 (12-bit) at the sensor front end (CONFIRMED)

- CCD CRCT block at 0xF00F0200–0x2B4 is written by driver 0xBD03C (dispatcher
  0x18B5C0, ISP runner slot 2). Its tuning hook 0x1A3258 overwrites the params:
  [0x40]=200 (`0x1a32e4 mov r1,#0xc8`, again `0x1a3750` for modes 0/3/0x12),
  which goes to 0xF00F0228 (14-bit field: `0xbd040 lsl #0x12; lsr #0x12`,
  `0xbd140 ldr r1,[r0,#0x40]; str → 0xf00f0228`). [0x30..0x3c] give a window
  rows 8..60, columns 1246..3348 (scaled per readout mode: 0x1a3474 onward),
  which looks like the optical-black (OB) rows (UNVERIFIED meaning).
- 0xC6648 reads 0xF00F0228 back ("black"); 0xC6634 writes it.
- Digital gain 0x18D050 (gain %, from 0x10A6A0) keeps the black at that level:
  pre-offset r4 = black·100/gain − black → 0xF00F0308/30C, gain Q10 →
  0x310/314, post-offset 0 → 0x318/31C, and offsets to 0x3C0 block (bit 8).
  (x + b/g − b)·g = b at x = b. So high ISO multiplies around black 200.
- Capture sequence 0x1A6758: at 0x1A6D38, if flag 0x5FDE63F4 (`0x1631d0`)
  == 1 it zeroes black (0xC6634(0)), 0x200, gains 1.0 (`mov r0,#0x400`,
  0xC66C4); otherwise it runs 0x18B5C0(1), 0x18C1C4(1), 0x18D008 (normal).
  Setter 0x1631BC is called from 0x1237FC, 0x163040, 0x164CD8, 0x164DDC,
  0x1A66FC, 0x1A6734 (not traced: probably a factory/raw-test mode).

## Where black is subtracted

- **Develop pass, SIG1 WHITE BALANCE offsets (CONFIRMED).** Driver 0xBD424
  writes four 15-bit offsets to 0xF01134C0/C4. Hook 0x1A37E8 sets all four
  to 800 = 200·4 (`mov r2,#200,#30` at 0x1a37ec/f4/fc/804; modes 0 and 3
  again at 0x1a3824..83c) and to 0 in mode 1 when [0x5FDA5238+0x80]==1
  (dark frame already subtracted). 0x18040C also sets them from the register:
  `0x180598 bl 0xc6648; lsl r1,r1,#2; cmp 0xfff; movhi` → 0xBD424 (when
  +0x80==0). 14-bit domain = raw12·4, so this removes the 200 pedestal.
- **Front-end output offset 0xF00F0044 (CONFIRMED code, enable UNVERIFIED).**
  Driver 0xC0AB0 (dispatcher 0x18C59C): 0x044 = (low14(0x3C4) + param) &
  0xFFF, enable bit 16 of 0xF00F0000. Hook 0x1A42A0 sets param = 0xF38
  (−200 in 12-bit; literal 0x1A4FBC, used at 0x1a42a0 and 0x1a42bc). Its
  enable comes from RAM 0x5FDE94D4 (builder 0x18E574, 8 bytes), which no
  code writes through a literal; it is BSS, so probably 0 (path off).
- **0xF00F0038 (bit 4, driver 0xBF760)**: 800 − 4·low14(0x3C4); enable from
  data 0x4C9CA4[0] = 0 in every mode → off (CONFIRMED value; meaning UNVERIFIED).

**Which stage produces the DNG's clipped-at-0 data: UNVERIFIED.** The front
end stores black at 200 (the develop pass subtracts 4·0x228 from it), yet the
DNG is black 0 with a spike at 0. So the DNG raw is not the front-end buffer
as stored; it comes after a subtraction. The WB-offset stage of an ISP pass
is the best candidate (and an ISP raw pass would also explain the measured
1–2 pixel noise smoothing via SIG0 BAYER_NR), but I did not find the code
that writes the DNG strip from a buffer, so this is not proven.

## Pedestal candidates (NOT packaged: unverified stage)

P = pedestal in 12-bit. These lift the black in every output of that pass,
JPEG included, unless the DNG has its own pass.
- WB hook, all modes but 0/3: 0x1a37ec, 0x1a37f4, 0x1a37fc, 0x1a3804
  `c8 2f a0 e3` (mov r2,#800) → 800−4P (P=64: mov r2,#0x220 → `88 2f a0 e3`).
- 0x18040C path: 0x1805a8 `02 00 51 e1` (cmp r1,r2) → sub r1,r1,#4P;
  0x1805ac `02 10 a0 81` (movhi) → nop. (The clamp to 0xFFF never triggers
  with black 200.)
- Highlights: the DNG clips at 4095 after subtraction; with a pedestal P the
  scene clip point drops by P/4095 (P=64: 1.6 %, 0.02 stop). WhiteLevel stays
  4095.

## DNG BlackLevel tag (CONFIRMED mechanism)

- Raw SubIFD tag catalogue: header 0x4F4420 → records from 0x4F4430,
  [idx][type<<16|tag][count][value ptr]. BlackLevel: 0x4F4B90, idx 0x75,
  RATIONAL ×1, value 0x5FE1858C (8 bytes before 0x5FE18594).
  BlackLevelRepeatDim idx 0x74, ActiveArea idx 0x80, LinearizationTable 0x73
  also exist, unregistered.
- A tag is written when a callback is registered in the IFD's array at
  ctx+0x288+4·(idx+1). Registration for the raw SubIFD: 0x240210–0x240384
  (`add r2,r3,#0x288; add r2,r2,#off; ldr ip,=wrapper; str`). Decoding those
  slots gives 22 of the 24 tags in the real DNG's raw SubIFD and nothing
  else; NewSubfileType and OpcodeList3 are registered elsewhere.
- Each wrapper (e.g. 0x243854) calls 0x34E0D4(rec,0,0), checks [rec+4]
  (count) and [rec+8] (value ptr), then the handler, which writes the value
  at [rec+8]. BayerGreenSplit: slot +0x1F4 (0x24033c), wrapper 0x243854
  (only registration: pool 0x24067c), handler 0x238760 (only caller
  0x2438c0; r1 unused after the call).
- Patch `dng-blacklevel-tag-0.json`: move that registration to +0x1D8
  (BlackLevel) and make the handler write RATIONAL 0/1. BayerGreenSplit (0,
  the DNG default) disappears; BlackLevel 0/1 appears. No image change.
  With a pedestal, the same handler takes `mov r0,#P`.
- The writer loop that calls the callbacks was not located; the
  slot↔tag mapping rests on the 22-of-24 match above.

## Packaged after hand checks

- `patches/04-dng-blacklevel-tag.json`. Checked:
  - BlackLevel is catalogue entry `0x75` (RATIONAL, 1 value, storage
    `0x5FE1858C`, 8 bytes up to the next entry's `0x5FE18594`).
  - BayerGreenSplit is entry `0x7C`.
  - Callback slots are entry + 1: `0x1D8/4` = 118 and `0x1F4/4` = 125. The
    same rule holds for WhiteLevel (entry `0x78`, slot 121 registered at
    `0x24030C`).
  - Nothing else registers slot 118.
  - Still UNVERIFIED: that the tag loop passes each handler its own entry.
- `patches/05-test-black-pedestal.json`, a **test build**, which moves
  black to 64 on both candidate paths:
  - The develop path's black comes from `0xC6648`, which reads `0xF00F0228`.
    The patch is `subs r1,r1,#256` / `movmi r1,#0` at `0x1805A8`, with a
    floor because a factory mode sets black to 0.
  - The WB-offset hook's four 800s become 544.
  - BlackLevel stays 0, so a failed test leaves no wrongly tagged files.
  - `dngcheck` on a lens-cap ISO 12500 DNG shows which path feeds the DNG:
    the pile-up at 0 moves to about 64, or it doesn't.

## Follow-up: Black pedestal, follow-up (X2 1.1)

CONFIRMED = instructions or data read at the cited address. UNVERIFIED = inferred.

## The DNG is the output of an ISP raw pass inside the DNG save (CONFIRMED path)

- DNG save routine 0x2DEE58 (callers 0x2DF534 and 0x336000). At 0x2DF028, when
  [0x5FE00698+6] == 6:
  - It builds job 0x5FE0087C: [+0] src = [0x5FE0081C+4]>>2, [+4] = [0x5FE0081C+8]>>2,
    [+8] dst = src when [0x5FDAEDE4+0x9C] == 3, else [0x5FE0081C+0x28]>>2
    (0x2DF044–0x2DF0E4); flags +0x40..+0x45 = 0,1,0,1,1,0.
  - It runs the NR pass loop 0x2EB1CC(job) at 0x2DF168.
  - It runs the memory-to-memory ISP pass 0x10BA4C(job) at 0x2DF170
    (→ 0x4A830, once or twice).
- The develop-side NR calls skip RAW shots: 0x2E66F0 and 0x2E01A4 test shot type
  [0x5FDAEDE4+4] == 6 (RAW, set at 0x3111A4) and branch past 0x2EB1CC. So for
  DNG shots, the raw NR passes run only inside the DNG save, on this job.
- UNVERIFIED: that the job's destination is the buffer the DNG header is placed in
  front of. The DNG raw is [0x5FE1465C+0x20]+0x40000000 (0x33816C → 0x1145C4); the
  two maps (0x5FE1465C, 0x5FE0081C) are filled by copy routines (0x336D38…,
  0x2DFEB4/0x2DF278) that I didn't trace.

## Both candidate subtractors write the same registers (CONFIRMED)

- Hook 0x1A37E8 (ISP runner): four 800s (0x1A37EC–0x1A3808); modes 0 and 3 write
  800 again (0x1A3824–0x1A3840); mode 1 with +0x80 == 1 (dark frame) writes 0.
- Develop path 0x18040C: 0x180584 runs the ISP runner 0x18B2B8(1) (hook → 800),
  then, if +0x80 == 0, 0x180598 → 0xC6648 (reads 0xF00F0228 = 200) × 4 → 0x1805C4
  bl 0xBD424. That writes the same SIG1 WB offset registers, and it runs last.
- 0xBD424 masks four values to 15 bits and writes the offset registers only.
- So for normal stills, "A or B" isn't a real choice. A alone covers the case
  where 0x1805xx runs last. B alone is overwritten by the 800 from 0x1805C4.
  Both together (as in patches/05) cover every mode-1 path except the dark frame.

## Evidence that the DNG went through a scaling stage (CONFIRMED data, meaning UNVERIFIED)

- L4630140.DNG (ISO 12500): a pile at 4095 (R 62,037, G1 272,985, B 85,415) and
  a period-3 comb in the counts near 3880–3900 (R: 7/5/6/3 at 3884/3887/3890/3893
  against 24–84 elsewhere).
- Subtracting 200 alone would top out near 3895, so a gain stage runs after
  quantisation. If it runs after the WB offset, the pedestal lands at 64·g, not
  64: BlackLevel must then equal the measured black.

## The FE output offset 0xF00F0044 (-200)

- Driver 0xC0AB0: enable from param [+0], offset [+4] (+0xF38 from hook 0x1A42A0).
- Params come from builder 0x18E574, which copies 8 bytes FROM RAM 0x5FDE94D4.
  Its only literal is 0x18EBDC. No writer found: UNVERIFIED.
- If it were on, the develop path's 800 would crush JPEG blacks by 200. That
  argues it's off.

## Not covered

- Long exposures with a dark frame: 0x10B2BC subtracts in software and clamps at
  0, and the hook writes 0 offsets (+0x80 == 1). No pedestal survives that path
  without changing 0x10B2BC.
- JPEGs: the WB offsets are shared, so JPEG blacks lift by 64/4095 (about 1.6%,
  before the tone curve). A DNG-only pedestal would need the 0x10BA4C job to use
  its own offsets: not found.

## Patches (patches_black2/)

- `black-pedestal-64.json` (recommended): the develop path, the four hook values,
  and BlackLevel = 64 through 04's handler. It supersedes 04 and 05; it overlaps
  them, so use it instead.
- `-A-develop-only` and `-B-hook-only`, as asked. B alone shouldn't move black on
  normal stills (overwritten by 0x1805C4).
- All three stack with 00–03 and 06–11, and the result passes `x2upd info`.

## Camera test

Flash 05 (test), shoot a lens-cap ISO 12500 DNG, run dngcheck:
- If black sits at about 64 with no pile at 0: ship black-pedestal-64.
- If it sits at 64·g: change `mov r0,#64` at 0x238760 to the measured value.
- If the pile at 0 remains: the DNG doesn't pass the SIG1 offsets, and none of
  these apply.

### Checked by hand

- **The order of writes.** At `0x180584` the ISP runner `0x18B2B8` runs
  first (the hook's 800s). Then `0x180598` → `0xC6648` (reads `0xF00F0228`)
  → ×4 → `0xBD424` writes the same offsets last. So the develop path
  decides black for normal stills.
- **The pedestal patch decodes as intended:**
  - `subs r1,r1,#0x100` / `movmi r1,#0` at `0x1805A8`;
  - four `mov r2,#0x220` in the hook;
  - the slot move at `0x24033C`;
  - the handler at `0x238760` writing 64/1.
- **The real DNG's histogram.** No empty codes from 300 to 4094 in any
  plane, but the counts ripple and the values reach 4094. That fits a mild
  stretch (about 4095/3895 ≈ 1.05) after black is subtracted. So a 64
  pedestal may read about 67: set the tag from the lens-cap measurement.


## Dark frame on step 2 (before the black test)

`L4630147`: ISO 12500, 1/125 s, lens cap on, firmware step 2 (canary +
10 + 03).

- **55.3% of all pixels are exactly 0** (R 54.1%, G1 55.4%, G2 56.0%,
  B 55.6%), with a mean of about 28. Black noise is centred on black, so
  about half of it is being thrown away.
- **Values present below 200:** 0, 34–49, 70–101, 105–199. None at all
  from 1 to 33, or 50–69, or 102–104. So the raw near black isn't
  plain linear data: some quantised step (a gain, a coring, or a table)
  follows the subtraction. What it is hasn't been decoded.
- **What it means for the pedestal:** where a pedestal of 64 (before that
  step) lands in the DNG can't be predicted from this alone. The step-3
  test frame measures it.

## The black test on the camera (step 3, `05`)

`L4630148`: the same settings as `L4630147` (ISO 12500, 1/125 s, cap on),
on the step-3 test build.

| | Step 2 (`L4630147`) | Step 3 (`L4630148`) |
|---|---|---|
| Pixels at exactly 0 | 55.3% | 9.3% |
| Mean | 28.3 | 91.1 |
| Values below 200 | 0, 34–49, 70–101, 105–… | 0, 32–46, 67–96, 102–… |

- **The pedestal reaches the DNG.**
- **Black (the median, now unclipped) lands at R 86, G1 84, G2 83, B 84,**
  not 64. That is about 1.31× the 64 removed from the subtraction, so a
  gain stage follows it at ISO 12500.
- **The noise at black is about 63** (84th percentile minus median), and
  the fit is consistent: Φ(−84/63) ≈ 9.2% against 9.3% clipped.
- **A pedestal of 64 isn't enough at ISO 12500.** Holding about 3.5σ needs
  black near 220 in the file, about 168 before the gain.
- **Open:** whether the gain (and so where black lands) changes with ISO.
  If it does, `BlackLevel` must be chosen per ISO. Measured with dark
  frames at each ISO on this build.
- **While this test build is installed,** DNGs have black at about 84 but
  no tag saying so, so converters show slightly lifted blacks.

## Black and dark noise per ISO (step-3 test build, `05`)

`L4630149`–`L4630156`: lens cap on, 1/125 s, DNG, one frame per ISO.
Black is the median of each CFA plane (unclipped wherever under half is
at 0); σ is the 84th percentile minus the median.

| ISO | Black R/G1/G2/B | σ | At 0 |
|---|---|---|---|
| 100 | 77/77/77/77 | 10 | 0% |
| 200 | 77/77/77/77 | 10 | 0% |
| 400 | 78/77/77/77 | 9–10 | 0% |
| 800 | 78/77/77/77 | 10 | 0% |
| 1600 | 78/78/78/78 | 12–13 | 0% |
| 3200 | 82/81/81/81 | 12–16 | 0% |
| 6400 | 85/84/83/84 | 30–31 | 0.6% |
| 12500 | 86/84/83/84 | 63–64 | 9.3% |

- **The gain after the subtraction depends on ISO:** about 1.20× at ISO
  100–800 and about 1.31× at 6400–12500. A single BlackLevel would be off
  by up to about 9 at high ISO, so the tag should be chosen per ISO, and
  per colour from 3200 up.
- **A pedestal of 64 (before the gain)** removes clipping up to ISO 3200,
  leaves 0.6% at 6400 and 9.3% at 12500. Holding about 3.5σ at 12500 needs
  black near 220.
- **These σ values are the dark-noise floor** (the O term) of a noise
  profile per ISO.
- **Not measured:** dependence on exposure time and temperature. The
  front-end clamp (`0xF00F0228`) is held at 200, so black should be stable,
  but this is unverified.

## Long exposures (step-3 test build)

`L4630157`–`L4630160`: lens cap on, DNG. No "Noise Reduction" countdown
appeared on any of them, and none was clipped:

| Shot | Black R/G1/G2/B | σ |
|---|---|---|
| ISO 400, 1 s | 78/78/78/78 | 9 |
| ISO 400, 4 s | 74/74/74/74 | 7 |
| ISO 400, 15 s | 75/75/75/75 | 7 |
| ISO 3200, 4 s | 88/87/87/87 | 11–15 |

- **No dark frame was subtracted at these settings** (no countdown, black
  not 0).
- **Black drifts with exposure time:** ISO 400 74–78, ISO 3200 81 at
  1/125 against 87–88 at 4 s. So a BlackLevel chosen by ISO alone is
  accurate to about ±5. The σ drop at 4–15 s (7 against 9–10) hints at a
  different readout for long exposures; unverified.

## Per-ISO black: Per-ISO black: pedestal and BlackLevel tag (X2 1.1)

CONFIRMED = instructions or data read at the cited address (main.bin offsets).
UNVERIFIED = inferred, and not used to drive any byte in the patch.

## Result

- **Pedestal: constant 64, not per-ISO.** I can't prove that a per-ISO
  pedestal would land on the right shot (see "Why not a per-ISO pedestal").
  The develop-path and hook values are byte-for-byte those of `05`, which is
  on the camera now and was measured.
- **BlackLevel: per shot, from the shot's own EXIF ISO.** The handler at
  `0x92200` picks the nearest stop and writes the black measured for that
  stop at pedestal 64. Because P is constant, P and B can't disagree: B
  depends only on the shot's ISO.
- Files are in `patches_black3/`. They replace 04, 05 and 12 and stack on
  00 + 10 + 03.

## 1. The ISO source and its units (CONFIRMED)

- The EXIF ISO handler `0x237730` writes tag `0x8827` (`0x237744`), SHORT
  (`0x23774C`), count 1. Through `0x238254`, when `[0x5FDFBE18] == 0`, it
  stores `[r1+8]` unscaled (`0x2382C4`–`0x2382CC`).
- `r1` there is `[0x5FDFC560]`, the same pointer the BlackLevel wrapper
  passes. `0x243854` loads `r1 = [0x5FDFC560]` and `r2 = [0x5FDFC564]` at
  `0x2438AC`–`0x2438B8`, then calls the handler `0x238760` at `0x2438C0`.
- So the handler reads the number written into the file's ISO tag (100 …
  12500), from the struct the save is writing.
- `[0x5FDFBE18]` is cleared and then set to 1 by `0x235EC4` for 13 of 28
  image types (jump table at `0x235F10`; callers `0x331A34`, `0x331FB4`).
  For those types EXIF ISO comes from another source, so the handler writes
  0 there instead of guessing.
- **Develop path and hook:** no shot ISO is read at `0x18040C` or
  `0x1A37E8`. I found no ISO source there, which is one reason the pedestal
  stays constant.

## 2. Which black writer reaches the DNG, per route

- **Normal, DNG-only and continuous.** The SIG1 offsets `0xF01134C0/C4`
  are written by:
  - the develop path, `0x1805C4 bl 0xBD424`, which runs last when
    `+0x80 == 0`;
  - the hook `0x1A37E8`;
  - and saved, zeroed and restored by `0xC68B8` (`r0 == 0`: save to
    `0x5FDBAAF8/AFC` and zero; otherwise restore; sole caller `0xA578C`).

  Both writers carry P = 64 (`notes_black2.md`). DNG-only was measured on
  the camera: the step-3 build is 00 + 10 + 03 + 05, black 77–86 per the
  table. Continuous wasn't measured, but with a constant P every writer and
  every ordering gives the same offset.
- **Dark frame: when it can run (CONFIRMED chain).**
  - Capture copies `[param+0x68]` into state `[0x5FDA5238+0x80]`
    (`0x1257E0`–`0x1257EC`, from `0x122DC8`). `0x123008` branches on it to
    the two-exposure sequence `0x1A5500`.
  - The parameter is filled at `0x2DC690`–`0x2DC6B4`: `+0x68 = 0x2E04B4()`
    if `0x2E0414(0) == 1`, else 0. `0x2E04B4` returns 1 only if
    `0x2E0414(0) == 1` and `[0x5FDB7EAF] == 0`.
  - **`0x2E0414` returns 0 unless byte `0x5FDB012C+0x16` (= `0x5FDB0142`)
    is 1** (`0x2E0420`–`0x2E0428`). With argument 0 it then needs
    `[0x5FE00308]` non-zero, or, when that byte is 0xFF, `0x125E68()`, a
    capture-time comparison in `0x13EC18`.
  - The enable byte has two writers (literal scan):
    - `0x3113E4`–`0x311420`: 0, or 1 only when mode `[0x5FDAEDE4+0x99] == 9`
      and `0x26D2C0()`, which needs `+0xA7 == 5` and `+0xA9` equal to 3
      or 10;
    - `0x2E7C58/78`: the factory debug "NRMODE FORCEON/FROCEOFF"
      (`0x5FE13820`).
  - The mode-dial table `0x47A700` yields modes 6, 4, 1, 2, 3, and the
    P/A/S/M setters `0x2FD364` write `+0xA9 = 0x63`. Whether mode 9 with
    those sub-modes is reachable through the other mode writers (`0x24D4B0`,
    `0x258B98`, `0x2D1B20`, `0x315714`, `0x317580`, bulk load `0x312BB0`) is
    **UNVERIFIED**.
  - Your 15 s frame (black 75, no countdown) fits enable = 0.
  - The address `0x5FDB0142` also appears in three data tables
    (`0x471E1C`, `0x47D11C`, `0x4F1AC0`), possibly settings or debug lists
    (UNVERIFIED).
- **Decidable at tag time?** Only conservatively.
  - The enable byte can be read at tag time.
  - The per-shot result (`[0x5FDA5238+0x80]`) is global capture state.
    Capture (task 14) overlaps saving (task 15) (`notes/saving.md` §1), so
    at save time it may already belong to the next shot.
  - **The handler therefore writes 0 whenever the enable byte is set.** A
    dark-frame shot then gets the right tag: offsets zeroed by the hook when
    `+0x80 == 1`, or software subtraction clamped at 0 when `+0x80 == 2`
    (`0x10B2BC`).
  - A short shot in that mode gets 0 too, which is today's behaviour:
    lifted blacks, no data lost.

## 3. Exposure-dependent code (coordinator item 2)

- `0x1A6050` compares a clock-scaled value with 250000 (`0x1A6074`). It
  sets byte `+0x75` of a 0xA8-byte by-value copy (built at
  `0x122F2C`–`0x122F54` / `0x180504`–`0x18052C`), and calls `0xA3B94`,
  which stores flag `0x5FDBA6CC`.
  - The only reader of that flag is the getter `0xA3BA8`, which has no
    callers and no pointer to it. The literal `0xA4888` is loaded only at
    `0xA3B98` and `0xA3BAC`.
  - No `ldr/ldrb` reads offset 0x74–0x77 in `0x1A4000`–`0x1A8000` apart from
    an unrelated word at `[r6+0x74]`.
  - **No effect found.**
- `0x13EC18` (used only by the dark-frame decision) compares capture state
  `[0x5FDA5238+0x74]` or `+0x148` with `0x134958(1, …)`. The 500000 it
  loads at `0x13EC20` is overwritten at `0x13EC28` before use. It matters
  only when the enable byte is set, and then the tag is 0.
- **Nothing exposure-dependent reaches black that I could prove.** No
  exposure correction is in the patch. The table is the 1/125 one.
- **Known limit:** measured drift is up to +6 at ISO 3200 at 4 s (87–88
  against a tag of 81), which lifts blacks slightly with no clipping. It is
  −2 at ISO 400 at 15 s (75 against 77), which clips about 2 DN of noise.
  Both are small next to σ (7–16).

## 4. The code (assembled with `x2upd asm`, checked by disassembly)

`black3-pedestal64-blacklevel-per-iso.json`:

| Address | Change | Source |
|---|---|---|
| `0x1805A8/AC` | `subs r1,r1,#256` / `movmi r1,#0` | as 05 |
| `0x1A37EC/F4/FC/804` | `mov r2,#544` | as 05 |
| `0x24033C` | `add r2,r2,#0x1d8`: wrapper `0x243854` into BlackLevel's slot | as 04 |
| `0x238760` | `b 0x92200` (one word; r0, r1 and lr pass through) | new |
| `0x92200`–`0x922A3` | handler, 164 B (`blacklevel-per-iso.s`) | new |

- **Handler.** It loads `r3 = [rec+8]` and sets black = 0.
  - It keeps black = 0 and stores if `[0x5FDFBE18] != 0`, if the enable byte
    `0x5FDB0142` is set, or if r1 is 0.
  - Otherwise it takes ISO = `[r1+8]` and walks the limits 141, 282, 565,
    1131, 2262, 4525, 8970, 0xFFFFFFFF (the sentinel ends the loop), as in
    `tools/make_dngmeta.py`.
  - Black per stop: 77, 77, 77, 77, 78, 81, 84, 84. These are the means of
    R/G1/G2/B from L4630149–56, rounded. Integer /1, because some converters
    truncate rationals.
  - It ends with `stm r3,{r0,r1}` (RATIONAL black/1) and `bx lr`.
  - It's a leaf: it touches only r0–r3 and ip. The wrapper ignores the
    return (`0x2438C4 mov r3,#0`) and has already checked the storage and
    count (`0x243894`–`0x2438A8`).
- **Simulated** by stepping the assembled bytes (`tools/sim_bl.py`):
  - ISO 50…12500, 25600 and 0xFFFFFFFF give the expected stop. The edges
    2262/2263 give 78/81 and 4525/4526 give 81/84.
  - The three gates give 0/1.
- `gate-without-09.json`: `0x941B4` → `mov r0,#0; bx lr` and `0x91EEC` →
  `bx lr`, the same bytes as 09 and 09b. Use it **only** if 09/09b isn't
  flashed. x2upd refuses gate + 09 ("both change main 0x91eec"), and
  refuses this file + 05.

## 5. Safety

- **Placement.** `0x92200`–`0x922A3` is inside block A of the
  register-dump function (`notes/code-space.md`). Its only entry, `0x91EEC`,
  is gated.
  - Scan of all of main: no branch, literal load or (aligned or unaligned)
    pointer from outside `0x91EEC`–`0x9382C` targets `0x92200`–`0x922FF`.
  - It doesn't overlap 09 (`0x91EF0`–`0x91F37`), 09b (`0x92DCC`–`0x92F3B`)
    or make_dngmeta (`0x93400`+).
- **When it runs.** Only from `0x2438C0`, inside the raw-SubIFD BlackLevel
  wrapper, during a DNG save. Nothing here is on the boot or update path.
- **Faults.**
  - Reads: two static RAM words the firmware itself reads, plus `[r1+8]`
    only after `r1 != 0`.
  - Write: 8 bytes to the tag storage the wrapper validated, as 04 and 12
    do.
  - The loop is bounded by the sentinel.
- **Floor at 0.** Every table value is ≥ 0. The develop floor `movmi r1,#0`
  is unchanged from 05 (measured).
- **Builds.** All pass `x2upd info` (all three section sums ok):
  - A: 00 + 10 + 03 + black3 + gate;
  - B: … + 09b;
  - C: … + 09.

  A differs from the step-3 image on the camera only at `0x91EEC`,
  `0x92200`–`0x922A3`, `0x941B4`, `0x238760` and `0x24033C`. NDATA is
  identical.

## Why not a per-ISO pedestal

- The offsets are one global register pair.
  - They are written by develop (`0x1805C4`), the hook (`0x1A37E8`), the
    capture sequence (`0x1A6D38` → `0xC6634(0)`) and the save/restore
    `0xC68B8`.
  - The DNG pass `0x10BA4C` doesn't compute them per shot.
- Capture of shot N+1 runs in task 14 (prio 11) while task 15 (prio 13)
  saves shot N (`notes/saving.md`).
- No ISO source was found at either writer.
- No black was measured for P ≠ 64. A per-ISO P could land in the DNG of a
  different shot whose ISO differs (auto ISO, bursts), and nothing proves it
  can't. So it isn't built.

**To fix the 9.3% clipped at 12500 (next step):** flash a constant larger
P, e.g. 128 (develop `subs #512`, hook `mov #288`). Shoot the same
8-ISO lens-cap series at 1/125, then fill the table. That costs about 0.03
stop of highlight range at every ISO. At 12500 it puts black near 168 file DN,
about 2.7σ, so roughly 0.4% clipped instead of 9.3% (estimate, Gaussian).

### Checked by hand (main session)

- **The handler gets the shot-info pointer.** The wrapper `0x243854`
  loads `r1 = [0x5FDFC560]` and `r2 = [0x5FDFC564]`, then calls the
  handler (`0x2438B4`–`0x2438C0`).
- **The EXIF ISO uses the same value.** The entry (`0x237730`, tag
  `0x8827`) is built from `r1 = [0x5FDFC560]` (`0x243EA4`–`0x243EB0`).
  `0x238254` writes `[r1+8]` when `[0x5FDFBE18]` is 0 (`0x2382C4`), and
  another source otherwise. The handler uses the same pointer, offset and
  guard, so BlackLevel is chosen by the file's own EXIF ISO.
- **The handler itself:** it defaults to 0, the limit table ends in
  `0xFFFFFFFF` so the search always stops, and it stores RATIONAL B/1 into
  the storage at `[r0+8]`, as patch 04 does.
- **The black offset has several writers.** The routine `0xBD424` is
  called from `0x1263D0` (capture), `0x1805C4` (develop) and `0x18B654`
  (processor setup), and capture overlaps saving (`saving.md`). A
  per-ISO pedestal can't be proven to land in the right shot, so the
  pedestal stays constant.


## Correction: black varies across the frame (vignetting correction)

The pedestal-128 series (`L4630161`–`L4630169`, test build `05b`) against
the pedestal-64 series shows that **black in the DNG depends on position,
not on ISO**:

- **The pattern, per tile** (G1, ISO 100, 7×9 tiles):
  - pedestal 64: centre 68, corners 92;
  - pedestal 128: centre 136, corners 184.
  Every tile's offset from the centre doubles with the pedestal (ratios
  1.9–2.0), and within a tile the dark noise is only about 0.7.
- **It's the same at every ISO and in R, G and B:** centre ≈ 135, top edge
  ≈ 151, left edge ≈ 172, corners ≈ 185 (×1.35–1.39). A 4 s exposure
  differs (centre 145, corners 186); unexplained.
- **So the camera multiplies the pedestal by a position-dependent gain**
  (lens-vignetting correction) after black is set. In stock firmware black
  is clipped to 0 before that, so 0 × gain stays 0 and the problem never
  shows.
- **This retracts two earlier conclusions in this file:**
  - the "gain after the subtraction depends on ISO" (77 → 84): that was a
    median over a frame whose black varies spatially, mixed with
    ISO-dependent noise;
  - the per-ISO black table and the dark-noise σ figures taken from those
    medians.
  Patch `13-black-pedestal64-tag-per-iso` is built on that table and must
  not be used.
- **The pattern is nearly separable additively:** top + left − centre
  predicts the corner within 0–3%. So DNG `BlackLevelDeltaH`/`DeltaV`
  could describe it.
- **Options:**
  1. per-shot BlackLevelDeltaH/V from the camera's vignetting table;
  2. no in-camera vignetting correction on the raw, plus a DNG vignetting
     opcode (true raw);
  3. a pedestal added after the correction, if the hardware has such a
     stage.
- **Resolved:** option 2, decoded and built as patches 14–16. See
  `notes/vignetting.md`.
