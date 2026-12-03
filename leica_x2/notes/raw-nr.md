# X2 1.1: raw-domain noise reduction and the DNG

CONFIRMED = instructions or data read at the cited addresses. UNVERIFIED =
inferred; no patch rests on it. main.bin offsets = runtime addresses.

## What the strings are

The `SIGPRO_*` strings are labels for a debug image-dump facility.
Table `0x9424C`–`0x942B0`, read by the header writer `0x93D98`–`0x94164`,
which compares 4-character tags with `strncmp` (`0x3A7A64`). Decoded from
Shift-JIS:

- `BLKI/BLKB/BLKO`: RawToRawVmix, black-RAW subtraction NR (input,
  black frame, output). This is the dark frame; code near `0x10B2A0`.
- `BY2I/BY2O/BY4O/BY8O`: RawToRawBayerNR. "BAYER-NR, 2-pixel decimation,
  before/after RAW", then 4- and 8-pixel. A multi-scale raw NR.
- `R2YI/R2YO/R2YF`: RawToYuv. `CNRO`, `PSFO`, `SMBO`: CENH-NR,
  SuperResolution and SamboNR, all on YUV output.

The tags have local copies inside the code that uses them: BY2I at
`0x112830`, BY2O/BY4O at `0x112C50`/`58` (in `0x112240`), BY8O at `0x112F14`.

## The raw Bayer NR chain (CONFIRMED)

1. **Gate and per-shot setup**, `0x18CD98(mode)`. It runs only if
   `state(0x5FDA5238)+0x314` bit 0 is set (`0x18CDA8`–`0x18CDB4`) and
   mode == 1 (stills).
   - It copies the hardware Bayer-NR params: `0x18E39C` copies 0x48 bytes from
     `0x504C97E4`, a fixed table with no ISO input (`0x18F870` from
     `0x504CA180` for mix mode).
   - It refreshes the cached NR level (`0x18CDF0` → `0x18D7A0(0)`) and pass
     list (`0x18CDF8` → `0x18D864(0)`).
   - It programs `0xF01122C0`–`0xF01122E4` through `0xC5438`.
   - `state+0x314` is copied from settings records (`0x124628` from
     `[r4+0x100]`, `0x125B10` from `[r4+0x2C4]`).
2. **Selectors.** Both read ISO from `state+0x150` (sens_acq) and return 0
   when `flag_mix_acq` (+0x2C9) is 1.
   - Pass list `0x18D7F4`: ≥ 9961 (`0x26E9`) → `0x842`; ≥ 5109 (`0x13F5`) → `8`;
     otherwise 0.
   - Level `0x18D6F0`: ≥ 9961 → 3, ≥ 5109 → 2, ≥ 2723 (`0xAA3`) → 1, else 0.
   - Cached at `0x5FDE92B4` (pass list) and `0x5FDE92B0` (level).
   - Mapping sens_acq to menu ISO: UNVERIFIED. If equal, ISO 3200 gets no
     passes, ISO 6400 the 8-px pass only, and ISO 12500 all three.
3. **Job.** The capture job filler `0x125B88` zeroes `+0xF4` and `+0xF8`
   (`0x125D80`–`0x125D94`). Only if `state+0x314 & 1` (`0x125D98`–`0x125DA8`)
   does it set `+0xF4 = 0x18D7A0(1)` (cached level) and
   `+0xF8 = 0x18D864(1)` (cached pass list).
   - The job travels through `0x122D58` → `0x2E5ECC`. It is built in slot
     `[0x504F3374] + i×0x150` by `0x330C94` and sent on mailbox 5
     (`0x330EB0`, `0x9120`).
   - It is received by the task `0x330EB8` (`0x91C8`, memcpy of 0x150).
   - `0x2E624C` stores job `+0xFC` (= sub `+0xF8`) into `0x5FE136C4`
     (`0x2E6274` → `0x2EB34C`) and `+0xF8` into `0x5FE136C8`.
   - Those two globals are reached only via `0x2EB34C`/`0x2EB360` and
     `0x2EB374`/`0x2EB388` (their literal slots `0x2EB414`/`0x2EB418` are loaded
     nowhere else).
4. **Pass loop** `0x2EB1CC`.
   - It runs only if the pass list is non-zero (`0x2EB21C`).
   - The params are src `[r6]` → `+0`, and `+8 = [sp] = [r6]`
     (`0x2EB250`–`0x2EB26C`): **source = destination, so the NR runs in
     place on the raw.**
   - It loops 8 nibbles, `mask = (list >> 4i) & 0xF` (`0x2EB2F0`–`0x2EB300`),
     and calls `0x112240` per non-zero nibble. Afterwards it clears both
     globals (`0x2EB32C`–`0x2EB338`).
   - Called from `0x2DF168`, `0x2E01BC` and `0x2E6708` (the last directly
     before RawToYuv `0x10DD3C`).
5. **Pass engine** `0x112240`.
   - The mask is `+0x3C` (`0x112374`), tested `tst #2/#4/#8` at `0x112488`,
     `0x1125E4` and `0x112800`.
   - It programs the same SIG0 block (`0x91918` writes `0xF01122C0` when
     bit 0 is set; mode nibble set to 3 at `0x112498`–`0x1124A0`). Per-level
     params come from `0x12699C`, and the CFA phase swaps (0↔2, 1↔3) at
     `0x11252C`.
   - It runs the hardware through `0x533D8`.
   - So the "software" 2/4/8 NR is the SIG0 Bayer-NR hardware run
     memory-to-memory.

## Does it reach the DNG?

- In place on the raw buffer: CONFIRMED (step 4).
- That the DNG strip is written after it: **UNVERIFIED statically**. The
  DNG/EXIF writer is table-driven (function pointers `0x34CB14`…), and I did
  not finish tracing the strip write. Supporting evidence from data: the ISO
  12500 DNG shows lag-1 correlation +0.11/+0.24, which fits the 2-px pass
  (same-colour neighbours).
- Whether SIG0 Bayer NR, as programmed at `0x18CD98`, also filters during
  sensor-to-DRAM capture: **UNVERIFIED**. The register semantics are unknown
  (`0xF01122C0` = 3, `0xF01122C4` = 0xFFF, …).

## Kept untouched (worth keeping)

- **Dark frame (long exposures)**: `0x123008` → `0x1A5500`, subtraction at
  `0x10B2BC` (BLK path). Separate code; not affected by the patches.
- **Defect / hot-pixel correction**: not traced. Not affected by the patches
  (no SIG0 register is changed).

## Patches (`patches_rawnr/`)

1. `raw-nr-off.json`: at `0x125DA8`, `beq #0x125DD0` (`0800000a`) →
   `b #0x125DD0` (`080000ea`, keystone-assembled and capstone-checked).
   The job's pass list and level stay 0, `0x2EB1CC` exits at `0x2EB21C`, and
   no in-place passes run in any of the three develop paths.
   - Side effect: JPEGs at ISO ≥ 6400 lose raw NR. Their YUV NR is
     unchanged.
   - It can't spare JPEGs, because NR is in place on the shared buffer;
     keeping it for JPEG would need a second 24 MB buffer or a reorder.
2. `raw-nr-coarse-only.json`: literal `0x18DCDC` `0x842` → `0x8`, loaded
   only at `0x18D820`. The top tier then runs only the 8-px pass, like ISO
   6400. Pixel-level noise stays; coarse blotches are still smoothed.
   The raw is not fully honest.

Both apply with `x2upd patch` and pass `info`.

## Camera test

Same defocused, evenly lit plain surface, DNG, measured with the lag-1
method in `notes/dng-sample.md`:

- Stock firmware: ISO 3200 (no passes) against ISO 12500. If NR reaches the
  DNG, 3200 ≈ −0.05 and 12500 ≈ +0.1/+0.24.
- After `raw-nr-off`: ISO 12500 ≈ −0.05. If it stays positive, the
  smoothing is in the capture path (SIG0 streaming) or the sensor, and this
  patch isn't enough.

## Checked before flashing (main session)

- **The job fields start at 0.** The filler `0x125B88` begins by zeroing
  70 words of the job (`0x125B98`–`0x125BB4`: `str 0` for `r1` 0…`0x45`),
  which covers `+0xF4` and `+0xF8`. So skipping their stores leaves them
  0, not garbage.
- **The patch:** `beq 0x125DD0` → `b 0x125DD0` at `0x125DA8` (same target).
- **Capture only.** The filler's only caller is `0x12378C`, in the capture
  code; it isn't on the start-up or update path.
- **The chain to the passes:**
  - `0x2E624C` reads `[r4+4+0xF8]` (the job's `+0xF8`) and calls the
    setter `0x2EB34C`, which stores `0x5FE136C4`.
  - The pass loop `0x2EB1CC` reads it through `0x2EB360` and exits when
    it's 0 (`0x2EB21C`).
  - The setter's only other caller, `0x2EB330`, stores 0 after the
    passes run.
  - So the list can only be non-zero from the job.
- **Step-2 file** (canary + 10 + 03): 4 bytes differ from step 1, the
  main SUM digits and the branch condition byte.
- **Open:** whether these passes are the only smoothing in high-ISO DNGs.
  To be measured with `dngcheck` on an ISO 12500 DNG.

## Measured on the camera: patch 03 works

Flat, defocused shots at ISO 12500, 1/125 s: `L4630145` (stock raw NR)
and `L4630146` (step 2: canary + 10 + 03). Each plane was cut into 16×16
blocks, a plane was fitted per block to remove shading, and the residual
variance (fine) and the variance of 4×4 sub-block means (coarse) were
compared between blocks of **matched brightness**:

| Plane | After / before, fine | After / before, coarse |
|---|---|---|
| R | 1.27–1.42× | 1.20–1.37× |
| G | 0.98–1.07× | 0.98–1.11× |
| B | 1.32–1.48× | 1.28–1.44× |

- **What the stock firmware did:** at ISO 12500 it cut R and B noise
  variance by about 25–32% in the raw, at fine and coarse scales, and left
  G alone. Patch 03 stops it. Green unchanged is the control: a change in
  conditions would move it too.
- **Why lag-1 correlation missed it:** it was −0.014 to −0.019 in both
  shots. This NR lowers noise amplitude rather than spreading it across
  neighbours.
- **Black clipping is now worse:** 5,269 pixels at exactly 0 and none at
  1, against 181/2 before. More of the real noise falls below black, which
  is what the black pedestal (`black-level.md`) fixes.
