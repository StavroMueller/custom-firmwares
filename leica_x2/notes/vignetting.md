# In-camera lens shading, true raw, and the vignetting opcode (patches 14–16)

CONFIRMED = instructions or data read at the cited addresses, or run in the
emulator (`tools/emucheck.py`). UNVERIFIED = inferred; said so where it
matters. main.bin offsets = runtime addresses.

## The problem

With a black pedestal, black in the DNG varies across the frame. At pedestal
128 and f/2.8 it runs from 135 at the centre to 191 in the corners, identical
in all four CFA planes to four decimals. Stock firmware clips black to 0 before
this gain, so 0 × gain = 0 and the effect never shows; it does cost corner
highlights, which clip earlier. A single BlackLevel can't describe it.

## What the camera does (CONFIRMED)

- **Two shading blocks in SIG1** (dump labels at 0x417799/0x4177A9):
  - SHADING1, 0xF0113500–0xF01135D0:
    - enable `0xF0113504` bits 0–1 (read back at 0x69D50);
    - set by 0x5D174, tables by 0x5CF64.
  - SHADING2, 0xF0113700–0xF01137FC:
    - enable `0xF0113704` bit 0 (read back at 0x69D78);
    - written only by 0x5E1B4, apart from the save/zero/restore in
      0xC62D0.
- **SHADING1 multiplies with the WB gains.** Its overflow guard 0x5D19C
  multiplies the WB gain (0xF0113494/8) by (coefficient + 0x80), and turns
  SHADING1 off when the product reaches 2³¹.
- **SHADING2 builder 0x186B70(on).**
  - It is "on" only if all of these hold:
    - on == 1;
    - the bin index 0x1873D8() is non-zero;
    - `[0x5FDA5238+0xB0] ≤ 100`.
  - The bin index needs `[0x5FDA5804] ≤ 1` and `[0x5FDE929C] ≤ 20`. It then
    comes from the shot's real aperture `[0x5FDA5238+0x158]` (F × 10, from
    the 1/3-stop table 0x418EC8: 29, 31, 35, 40 … 158): ≤ 29 → 1, ≤ 31 → 2,
    ≤ 35 → 3, ≤ 158 → 4.
  - With the bin, it copies one row of the knot table 0x4C8B0C (7 halfwords)
    and one of 0x4C8B7C (8 halfwords) into a struct, four times (the same
    row for every channel), and calls 0x5E1B4. That writes word 1 to
    0x704: 1 when on, 0 when off.
  - "Off" sends the zeroed struct: `bne 0x1873B4` at 0x186BAC.
- **Who turns it on.** After each still, 0x123758 → 0x13BEC4 → 0x1629E0 →
  0x187554 enables shading for the next frame. The capture paths 0x1237A0
  and 0x1239C4 turn it off before their own ISP runs. The raw job's mode 0
  (0x2EB0F0) turns it on, mode 1 (0x2EB128) off.
- **The data agrees with the table.** The corner lift per aperture follows
  the table rows, including the row for f/3.2 being weaker than the row for
  f/4+:

  | Aperture (EXIF) | Bin | Table, last knot | Measured gain, r ≈ 0.95 |
  |---|---|---|---|
  | f/2.8 | 1 | 384 | 1.397 |
  | f/3.2 | 2 | 262 | 1.284 |
  | f/6.3, f/9 | 4 | 286 | 1.304–1.310 |

  One model fits all three apertures: gain = 1 + s·T(K·r), with T = the row,
  linear between knots and T(0) = 0. With shared s = 0.001153 and K = 7.10
  the rms error is 0.22%. Holding any one aperture out of the fit predicts
  it within 0.012 in gain (`make_vignette.py --measure`).
- **SHADING1 isn't active in these shots.** The four CFA planes are identical,
  and the SHADING2 model alone explains the data. Its enable needs
  `[[0x5FDA3CC0]+0x354] == 0x10` (0x18ABB8–0x18ABC8), which never held in
  the frames measured.
- **A flat gain of 1079/1024 sits on top of the shading** (0x17DC88:
  `0x400 × 0x437 + 0x200 >> 10`, multiplied into the four WB gains by
  0x17DCFC).
  - The centre black matches it at both pedestals: 64 → 68.19,
    128 → 135.61. Both equal (P + 0.70) × 1079/1024, so the sensor sits
    0.70 DN above Leica's clamp target (0xF00F0228 = 200).
  - That the raw's WB gains are otherwise neutral is inferred: all planes
    match.

## The fix

| Patch | What | Where |
|---|---|---|
| 14 | SHADING2 builder always takes its own "off" path | 0x186BAC `bne` → `b 0x1873B4` |
| 14 | SHADING1 setter always takes its "off" path | 0x18ABE4 `bne` → `b 0x18ABFC` |
| 15 | pedestal 128 (as 05b) | 0x1805A8/AC, 0x1A37EC/F4/FC/804 |
| 15 | BlackLevel in the raw SubIFD: 1356/10; 0/1 when the long-exposure dark frame is enabled | slot 0x24033C, 0x238760 `b 0x92300`, code 0x92300 |
| 16 | OpcodeList3 = Leica's WarpRectilinear + FixVignetteRadial by aperture bin | record 0x4F4CF8, 0x243AD0 `bl 0x92340`, code 0x92340–0x92513 |

- **14: true raw.** The data carries no position-dependent gain, so black is
  flat and corner highlights keep their headroom. Both edits send the
  builders down paths stock firmware already runs: 0x1238B0, 0x2EB128 and
  0x187524 call them with "off".
- **16: the correction moves into the file, where converters apply it.**
  - Stock DNGs already have an OpcodeList3: one 3-plane WarpRectilinear,
    184 bytes, written by 0x236FFC from table 0x46E224 (two entries,
    chosen by 0x2373A8).
  - The hook calls that handler, checks the list is exactly Leica's (count 1,
    164 parameter bytes), then appends one FixVignetteRadial and sets the
    count to 2: 256 bytes.
  - The record's storage moves to 0x5FE18400, inside the LinearizationTable
    storage 0x5FE18388–0x5FE18588. That table is never registered, and only
    its own record points at the storage. Its count becomes 256.
  - If the list is not Leica's, the hook sets the serializer's count (context
    0x5FE154D4+8, copied from the record at 0x34D404 and written at
    0x34D61C) back to 184. Adobe rejects a list whose length differs from the
    tag's byte count (`dng_opcode_list.cpp`).
- **The bin comes from the shot's EXIF FNumber × 10**, `[shot info + 4]`.
  That is the value 0x2380E8 writes when `[0x5FDFBE18] == 0`, from the same
  struct as the EXIF ISO.
  - Nominal stops are 28, 32, 35, 40 … 160, against the real 29, 31, 35,
    40 … 158, so the limits are ≤ 30, ≤ 33, ≤ 37, else bin 4.
  - Unknown source → bin 4.
- **The opcode format** comes from the DNG SDK (`dng_lens_correction.cpp`):
  - ID 3, version 1.3, flags 1 (optional), 56 parameter bytes:
    k0…k4, then centre h, v = 0.5, 0.5;
  - gain = 1 + k0·r² + … + k4·r¹⁰, with r = 1 at the farthest corner of the
    stage-3 image (the whole 4944 × 3272 frame: there is no ActiveArea).
- **The coefficients** are fitted per bin by `tools/make_vignette.py`:
  - against the camera model: rms ≤ 0.07%;
  - against the measured frames, including L4630149 (not used in the fit):
    max 0.46%, under 0.01 EV.
  - Bin 3 (f/3.5) has no frame, so it comes from the shared fit; its
    leave-one-out error is ≤ 0.012 in gain.
- **Room in the file.** Tag data runs from offset 8 to 7602 and the thumbnail
  starts at a fixed 11472. The +72 bytes (opcode) and +20 (BlackLevel entry)
  fit. The MakerNote's offsets are relative to its own start (its 0x0407
  entry points at the file name), so moving it is safe.
- **The serializer reads the count when it writes.** 0x34D30C copies
  `[rec+4]`/`[rec+8]` into its context, calls the tag's callback, then
  passes (tag, type, count, pointer) to the TIFF writer 0x1E4E88. The clear
  0x34E0D4 also loops to `[rec+4]` (type 7: byte loop at 0x34E2A8).

## Checked by emulation (tools/emucheck.py, CONFIRMED on the step-5 build)

- **The real wrapper 0x243A64** (Leica's handler plus the hook), at f/2.8,
  3.2, 3.5, 4, 9 and 16, with both warp tables, and with the other ISO
  source:
  - the list parses to exactly 256 bytes, the tag count;
  - its warp doubles equal Leica's table;
  - the vignette opcode carries the right bin's coefficients.
- **With Leica's table damaged**, the tag count is set back to 184 and the
  list stays 1 opcode.
- **The BlackLevel wrapper 0x243854** writes 1356/10, or 0/1 with the
  dark-frame byte set.
- **Shading enables, in the state that turns them on in stock firmware:**
  stock writes 0x704 = 1 and 0x504 = 1; step 5 writes 0 and 0.

## Not verified / limits

- **That black is flat on the camera.** It follows from the code and the
  model, but has not been measured yet. Step 5's dark frames will show it.
- **Converter support:**
  - Adobe's SDK implements FixVignetteRadial, and darktable's lens module
    reads it in "embedded metadata" mode (`src/iop/lens.cc`).
  - Lightroom/ACR applying it automatically, and RawTherapee: not checked.
  - A reader that ignores it shows the uncorrected lens, about 0.5 EV
    darker in the f/2.8 corners.
- **Side effects of shading off in the camera:**
  - Live view, the playback preview and the DNG's embedded thumbnail show
    the lens's vignetting.
  - AE metering sees darker corners and may expose slightly brighter; the
    size of that is not known.
- **Intermediate apertures.** If P mode picks a real aperture between stops,
  the EXIF value could fall in a neighbouring bin. Neighbouring bins differ
  by at most about 0.06 in corner gain.
- **Stock leaves shading off when** `[0x5FDA5804] > 1`, `[0x5FDE929C] > 20`
  or `[+0xB0] > 100`. What those states are is not traced. Step 5 corrects in
  them too.
- **The BlackLevel of 135.6** is from shading-on frames. Frame-to-frame
  drift is about ±1 DN; at ISO 3200 and above the mean is skewed by hot
  pixels, while the median stays at 134.6.

## Step 5 on the camera (L4630170–173, 2026-12-02)

- **Black is flat.** At ISO 100 every corner, edge and the centre read 136
  (median), against 135 → 191 with shading on. At ISO 3200 it reads
  136–140. Patch 14 works on the camera.
- **OpcodeList3 is as designed.** Count 2, Leica's WarpRectilinear
  unchanged, and FixVignetteRadial with the f/2.8 coefficients (L170–172)
  and the f/3.2 ones (L173). The tag is 256 bytes and parses to exactly 256.
- **BlackLevel was written as 0/1 in every file: a bug in 15's condition.**
  - Byte 0x5FDB0142 is **1 in normal shooting**, so it is not "a dark frame
    is on".
  - Whether a shot gets a dark frame is decided per shot:
    - 0x2E0414 needs that byte == 1 and the mode byte [0x5FE00308] != 0
      (all four writers set 0xFF, "auto");
    - auto then runs 0x13EC18: exposure (state +0x148) > a limit from
      table 0x424B28. The limit is 15 s up to ISO 961, then 8, 4, 2 and
      1 s at higher ISO; a second column, 26/30/40, is UNVERIFIED as
      sensor temperature.
  - This matches the earlier long exposures: 15 s at ISO 400 is not over
    15 s, so there was no dark frame.
  - Step 6 tests capture state [0x5FDA5238+0x80], the per-shot result
    (0x1257EC, 0x123008).
- **The bright frames (L172 f/2.8, L173 f/3.2) were not evenly lit.**
  - Their four corners differ by up to 40%. With the opcode applied, the
    corner/centre ratio goes 0.44 → 0.62 and 0.50 → 0.65.
  - So they can't show whether Leica's correction is complete.
  - The opcode equals the camera's own correction by construction; whether
    that correction is full, and whether it can be improved, needs an even
    flat field (a diffuser over the lens, pointed at an overcast sky).

## Patch 17: a debug record in every DNG

- **What it writes.** EXIF UserComment (0x9286, 126 bytes at 0x5FE167FC)
  holds 14 runtime values as hex text, read by `tools/dbgread.py`. Fields:
  - the dark-frame enable byte, its mode, and the per-shot state;
  - exposure, ISO and real aperture from the capture state;
  - the shot info's EXIF aperture and ISO;
  - the SHADING1/2 enables, the WB offset and gains;
  - [0x5FDFBE18].
- **How it is wired.** The registration stub sits at the end of the DNG
  EXIF block: 0x23F81C `b 0x23FE18` → `b 0x92520`, which stores the
  wrapper in slot 0x15 and continues.
- **Safety.** No new file I/O: the DNG writer emits the tag like any other.
  It only reads RAM and registers that stock code already reads.
- **Checked** by emulation (`tools/emucheck.py`).

## Step 6 on the camera (L4630174–187, 2026-12-02)

- **BlackLevel reads 135.6 in every file.** The per-shot condition works.
- **Debug record (`tools/dbgread.py`), all 14 shots:**
  - enable byte 1, dark-frame mode byte [0x5FE00308] = 0 at save time,
    `dark_this_shot` 0;
  - both shading enables 0.
- **Real vs EXIF aperture** pairs: 29↔28, 31↔32, 35↔35, 40↔40, 44↔45,
  50↔50, 56↔56, 63↔63. That confirms the bin limits 30/33/37.
- **`06` works:** L176/L177 hold 16666 µs (1/60) and raise ISO to 500/640.
- **Black, lens cap, shading off:**
  - ISO 100: mean 136.23 (L170 and L174, two days, two builds), flat to
    ±0.05 over 16 tiles per plane, the same in R/G1/G2/B;
  - ISO 3200: mean 138.7, median 137.
  - So the tag is 0.6 DN low at ISO 100 and about 3 low at 3200. A per-ISO
    tag (from EXIF ISO, as the withdrawn 13 did; the pedestal stays
    constant) needs one lens-cap frame per ISO.
