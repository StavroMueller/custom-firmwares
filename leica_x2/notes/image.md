# Leica X2 1.1: image-quality notes

All addresses are runtime addresses. `main.bin` offset = runtime address for
code/rodata (base 0). Initialised data is used through the DRAM alias at
`0x50000000`: runtime `0x504Cxxxx` = main.bin offset `0x4Cxxxx`.
To patch the `.upd`, add 0x60 (main header) to a main.bin offset.

Confidence: CONFIRMED = read the instructions that use it; LIKELY or
UNVERIFIED = inferred.

**Read the follow-ups at the end first.** They correct this first pass:
normal stills run in ISP mode 1, so the per-ISO "mode 2" tables in the
section on noise reduction and sharpening don't apply to them; and the user
shoots DNG only, which none of the YUV/JPEG tuning reaches.

## Camera state struct (CONFIRMED)

`ctx = 0x5FDA5238` (RAM). Names come from the per-shot debug writer at
`0x182214`/`0x182b94`, which prints `name=0x%08x` for each field:

| ctx+ | name | used by |
|---|---|---|
| 0x080 | cam_noize_rdct (user NR setting) | hook 0x1a37e8, 0x1a5500 … |
| 0x094 | cam_wb | |
| 0x098 | cam_color_level | hooks 0x1a3c2c, 0x1a452c |
| 0x09C | cam_color_mode (film mode, 0..4) | most tuning hooks |
| 0x0A0 | cam_adj_pic | |
| 0x0A4 | cam_edge (user sharpness) | hook 0x1a39a0, 0x1a4590 |
| 0x148 | shutter_acq | |
| 0x150 | sens_acq (**ISO**) | every per-ISO builder |
| 0x158 | Fno | |
| 0x2C9 | flag_mix_acq | selects ISP mode index 2 vs 1 (0x18d570) |

## ISP architecture (CONFIRMED)

Register dump table at `0x92b60–0x94300` pairs block names with addresses:

- CCD CRCT `0xF00F0000` (sensor front end), DEFC `0xF00F0E00`
- SIG0 `0xF0112100–25FF`: VLN_C, DELTA DARK, DARK SHADING, BAYER_NR `22C0`,
  FPNR `2300`, RWMEDF `2400`, RTDEFC `2480`, PMC
- SIG1 `0xF0113100–38FF`: 3DDNR, RAW ZOOM, WHITE BALANCE `3480`,
  SHADING1/2, GRV_C
- PRE_TOP `0xF0114000–49FF`: HSEP, LM, RAWAPKNEE, CORRECT_G, CSEP,
  **APGEN `4500`** (edge generator), GAPSUP, MEDF, SHUSA_C, **APKNEE `4800`**
- MAT_TOP `0xF0114C00–52FF`: APKNEE, RGBIIR, IGAMMA, RGBLMAT `5100`, PSTIGAM
- GAM_TOP `0xF0115800–5BFF`: GAMDEC, GAM_BAS, YCMAT, GAMMA TABLE, RGBMAT_PL, GAMINT
- PST_TOP `0xF0115E00–6BFF`: Y_GAMMA, YUVHMF, YUVIIR, MKHAP, YSHD_C, APSUP,
  DITHER, SHOOT_G, CUVCONT, CSUP, ECSUP, **CKNEE `6A00`**, CUVLPF/YLPF
- **BLT_YUV `0xF0117000`** (bilateral YUV NR), YMED `7A00`, C_SAT_C,
  CONTRAST `8000`, YUV_MIX `8C00`, FIR (YUVFIR, FOCALZM, ADD_RND), PSF, MT2
- JPEG codec `0xE0800000` (quant regs `+0x100` Y, `+0x140` C)

Software passes (Shift-JIS debug labels at `0x417a9d…`): SIGPRO_RawToYuv,
RawToRawVmix with 黒RAW減算 ZNR (dark-frame subtraction), SuperResolution
(超解像), CENH-NR, SamboNR (サンボNR), RawToRawBayerNR 2/4/8 (multi-scale,
画素間引き = decimation). These belong to an **intermediate-buffer dump
facility** (`%4s%04dRAW/TXT`, tags R2YI/R2YO/BLKI/BY2O/BY4O/BY8O/CNRO/PSFO/SMBO
at `0x94234…`). A debug path that writes pipeline buffers to the card would be
very useful for tuning.

### How a block gets its parameters (CONFIRMED)

Per block a dispatcher (list in `blocks2.txt`) does:

```
mode = 0x18d4f8(arg)                  ; 0..6; still: 1, or 2 if flag_mix_acq==1
builders[mode](arg, &params)          ; table in .data, e.g. APGEN 0x504C8EB4
hook(arg, &params)                    ; user settings; MANY ARE EMPTY "bx lr"
driver(&params)                       ; writes the registers
```

Empty hooks (free patch points, one `bx lr` each): `0x1a3aec` (APGEN),
`0x1a3af0`, `0x1a3af4`, and others in `0x1a3880–0x1a4350`; each can become a
branch to our own code to override any block's params after the stock logic.

## JPEG

- **Quant tables (CONFIRMED):** IJG standard tables pre-scaled for quality
  1..100, raster order, 64 bytes each. Luma `0x411EED + (q-1)*64`, chroma
  `0x4137ED + (q-1)*64`. Std Huffman tables `0x411E95…`, AC `0x4150ED`.
  Zigzag `0x411E55`.
- **Codec setup `0x541a0` (CONFIRMED):** q = `jpeg+0x0E` (1..100). Copies
  table q-1 to HW and zigzags it into the file header (RAM `0x5FDB70E6`
  Y / `0x5FDB7126` C). So the file's DQT is an exact IJG table, and **any X2
  JPEG's DQT gives the stock quality** (JPEGsnoop / exiftool -JPEGQuality…).
- **Main capture quality (CONFIRMED path, value unknown):**
  `capture_params+0x90` → `0x1151f4 ldr r2,[r7,#0x90]` → global
  `0x5FDE46A8+0x54` → `0x110378 ldr r1,[r6,#0x54]` → `jpeg+0x0E`.
- **Size fallback (CONFIRMED) `0x10f574–0x10f920`:** if the JPEG overflows
  its buffer, re-encode lower: q≥71 −5; 51–70 −10; 26–50 −15; 11–25 → 10;
  ≤10 → 1. Detailed images may already be getting quietly lower quality.
- **Small-image ladder (CONFIRMED) at `0x504C881C`:** u32
  {25,50,70,80,85,90,92,95,98,99}, walked upward by `0x5af94` and `0x5c0f4`
  (start index 0). Looks like a size-capped encode (EXIF thumbnail /
  preview): highest quality that fits. LIKELY.
- **Chroma subsampling:** `0x54100`: `params+8 == 0x10` sets HW bit1, else
  bit0 of `0xE0800000`. Which value is 4:2:2 vs 4:2:0 is unknown; check
  YCbCrSubSampling on a real X2 JPEG.

## DNG

- IFD templates in .data (`0x504F3394…0x504F4CD4`), 16-byte entries
  `[idx u32][tag u16][type u16][count u32][value ptr u32]`, serialised by
  the generic writer at `0x34c000–0x34f900`. Values live in RAM
  `0x5FE16000–0x5FE18700`, set by index at runtime.
- Raw IFD (`0x504F4424`) has BitsPerSample, Compression, CFA, **a
  256-entry LinearizationTable (`0xC618`, type SHORT)**, BlackLevel
  (RATIONAL), WhiteLevel, DefaultCrop, BayerGreenSplit, AntiAliasStrength,
  ActiveArea, MaskedAreas. IFD0 also has ColorMatrix1/2,
  CameraCalibration1, AnalogBalance, AsShotNeutral, BaselineExposure/Noise/
  Sharpness, LinearResponseLimit, ShadowScale, LensInfo, DNGPrivateData.
- A 256-entry linearisation table normally means 8-bit companded samples
  (as on the M8/M9). LIKELY, not confirmed: no static source table found,
  so it is computed at runtime. **Check one real DNG** (BitsPerSample,
  LinearizationTable).
- Whether RTDEFC/FPNR/dark shading are applied before the DNG tap: unknown.

## Noise reduction and sharpening in ISP mode 2 (not used for normal stills; see follow-ups)

All tiers key on `sens_acq` (ISO). **No tier exists above ~ISO 800**, so
ISO 1600–12500 get the ISO-800 settings. This is firmware 1.1, Leica's
last X2 release, so its "improved high-ISO noise" did not add such tiers.

1. **BLT_YUV bilateral NR**, builder `0x18f6fc`, 0xA8 bytes (42 u32):
   - <190 `0x504D282C`; ≥190 `0x504D2EBC`; ≥380 `0x504D2E14`; ≥790 `0x504D2D6C`
   - Differences: field 23: 0 → 192 from ISO 190; fields 24–28 and 30–34
     (two channels, 5 levels each, probably range thresholds):
     23,32,39,44,53 → 34,48,58,66,79 from ISO 380. 790 = same as 380.
   - Thresholds: `0x18f76c cmp #0xbe`, `0x18f748 cmp #0x17c`, `0x316` from
     the literal at `0x18f9e8`, **shared with APKNEE**.
2. **APKNEE edge coring/limit**, builder `0x18fb7c`, 7 u32. Interpolates
   by ISO (`0x18d958` = lerp) between anchors `0x504CA334` [22,10,30,10,30,10,0],
   `…350` [15,30,15,30,15,30,0], `…36C` [20,25,20,35,20,35,0], `…388`
   [25,12,25,12,25,12,0]; anchors 190/380/790; clamps above 790.
   User Sharpness then scales fields 0/8/0x10 in hook `0x1a39a0`:
   `%gain[color_mode][level]` at `0x428240/0x4282A4/0x428308`
   (Standard 60,80,100,140,180; mode1 80..220; mode2 40..140;
   mode3 60..180; mode4 100..240), plus additive offsets at
   `0x42836C/0x4283D0/0x428434` indexed by `ctx+0x340` (only at the extremes).
3. **APGEN edge generator**, builder `0x18f330`, 8 u32 → regs `4500–4510`.
   Field 5/6: ISO <724 128/128; >724 128/64; ≥960 176/0; ≥2799 208/0.
   Tables `0x504C9E18…0x504C9ED8`. Effectively off at ISO ≥960.
4. **CKNEE** builder `0x18f528`, 1 ISO compare; not dumped yet.
5. **HW Bayer NR** `0xF01122C0`: still path only if `ctx+0x314 bit0`;
   params `0x504CA180` (mix) and `0x504C97E4` (non-mix) are identical
   [3,0,4095,0,0,0,0,28,768,4,64,96,256,256,64,96,256,256]; **no ISO
   dependence at all**.

Mode 1 (flag_mix_acq==0) builders are mostly flat copies (e.g. APGEN
`0x504C957C`), so if normal stills run in mode 1, none of the ISO tiering
above applies. Which mode real stills use is open question 1.

## AWB

Debug names: `wb_adjustment_BA_step/GM_step` (`0x5FDA5C58/5C5C`),
`adjgain_r/g/b` (`0x5FDA5CE8`), manual presets `MAN_R/G/B5100` and
`…_2` (`0x5FDA3CC4+0x34..0x3C`, `+0x1D0..0x1D8`), `WBDATALIST`,
`AWB_DEBUG_MODE` (`0x181f60`). The AWB algorithm itself was not traced.
There is no later firmware to diff against: this file is 1.1, the last.

## Patch candidates (ranked)

| # | Where (runtime) | Now | Proposed | Effect | Risk | Conf. |
|---|---|---|---|---|---|---|
| 1 | `0x1151f4` (main.bin same; .upd +0x60) | `90 20 97 e5` ldr r2,[r7,#0x90] | `61 20 a0 e3` mov r2,#97 (or 95/98/100) | every capture starts at q97; fallback still protects buffer | low; bigger files, slower write | path CONFIRMED, effect LIKELY |
| 2 | BLT ≥790 table `0x4D2D6C` fields 24–28, 30–34 | 34,48,58,66,79 | ~50,70,85,100,120 | stronger luma/chroma NR from ISO 800 up | medium; smearing; verify field meaning | LIKELY |
| 3 | literal `0x18f9e8` | 0x316 (790) | e.g. 0x640 (1600) with #2 | shifts top tier up, keeps 800 as is; also moves APKNEE's last anchor | low | CONFIRMED |
| 4 | APKNEE anchor `0x4CA36C` | [20,25,20,35,20,35,0] | raise coring fields | less noise sharpened at high ISO | medium | LIKELY |
| 5 | sharpness %-tables `0x428240/2A4/308` | Std 60…180 | e.g. Std 50,70,85,120,160 | gentler default sharpening, fewer halos | low (per-taste) | CONFIRMED mechanism |
| 6 | ladder `0x4C881C` | 25,50,… | 80,85,90,92,95,97,98,99,100,100 | better thumbnails/previews (if that's what it is) | low; may slow encode | LIKELY |
| 7 | empty hooks `0x1a3aec`… | `bx lr` | branch to a code cave | per-ISO tiers for 1600–12500 in our own code | needs a cave | CONFIRMED hooks |

Quality-loop patches 1 and 6 are 4-byte changes; 2–5 are data-only.

## Open questions

1. Do normal stills run in ISP mode 2 (flag_mix_acq==1) or mode 1? Decides
   whether the per-ISO tables matter at all.
2. Stock JPEG quality for Fine / Super Fine: read the DQT of real X2 JPEGs.
3. DNG bit depth and whether the linearisation table is real.
4. Chroma subsampling: read YCbCrSubSampling of a real X2 JPEG.
5. Meaning of each BLT_YUV / APKNEE field: compare against a Fujitsu
   Milbeaut-style ISP datasheet, or test shots.
6. (Dropped: this file is already 1.1, so there is nothing newer to diff.)

## Quality-first follow-up (partial; superseded by the DNG-only scope)

### Q2: stills run in ISP mode 1, so the mode-2 per-ISO tables do NOT apply (CONFIRMED)

- Mode selector `0x18d4f8`, still branch `0x18d570`:
  `ldrb r0,[r8,#0x2c9]` (r8 = ctx 0x5FDA5238) / `cmp r0,#1` / `bne 0x18d588` /
  `mov r1,#2` … `0x18d588 mov r1,#1`. Mode 2 only if `flag_mix_acq == 1`.
- The only instruction that stores a non-constant to `+0x2C9` in normal code is
  `0x18d394 strb r3,[r8,#0x2c9]` inside `0x18d36c`. `0x18d36c` has **no
  callers**: no BL/B (any condition, full scan), no pointer (aligned or not)
  to `0x18d36c`/`0x18d36d`, no ADD/SUB-PC (ADR). Dead code.
- Other writers store 0: `0x1632f0 strb r1,[r8,#0x2c9]` after `mov r1,#0`,
  and `0x18042c` (after `mov r1,#0`). `0x18242c` stores the return of
  `0x182094`, which reads a value back from the debug text file (a card-side
  debug override, not normal use).
- The ISP runner `0x18b2b8` calls 66 of the 68 block dispatchers. Still
  callers pass `r0=1`, e.g. `0x122ffc mov r0,#1; bl 0x18b2b8` and
  `0x180584 mov r0,#1; bl 0x18b2b8`; `0x18040c` clears `+0x2C9` at
  `0x18042c` first.
- So the ISO-tiered still builders documented above (`0x18f330`, `0x18f6fc`,
  `0x18fb7c`; mode index 2) are dead in normal shooting. Mode-1 builders
  (table column 1, `blocks_m1.txt`) are mostly flat copies. ISO-dependent
  ones in mode 1 (read `ldr …[r8,#0x150]`): `0x18e5a0` (PRE CORRECT_G),
  `0x18e62c` (PRE APKNEE, 52 tables), `0x18efec` (GAM_GS GAMDEC),
  `0x18e148` (BLT_YUV, 15 tables), `0x18e594` (SIG0 FPNR), `0x18e3bc`
  (C_SAT_C). Not decoded. JPEG/YUV-only, so out of scope now.

## DNG-only follow-up

Standard used: CONFIRMED = I read the instructions or data cited;
UNVERIFIED = inferred (strings, names, order, shape). No patch is proposed
on UNVERIFIED grounds.

### A. Bit depth and packing

**Raw buffers in RAM are 12-bit packed, 8 pixels per 12 bytes (CONFIRMED).**
- `0x10b2bc` (two-frame raw op) unpacks three words into eight 12-bit samples:
  `0x10b42c lsr r8,sb,#0x14` / `0x10b434 lsl r8,sb,#0xc; lsr r8,r8,#0x14` /
  `0x10b440 and r8,sb,#0xff; lsl sb,r8,#4; orr r8,sb,r0,lsr #28` … and
  clamps each to 4095: `0x10b374 lsr sl,r2,#0x14; cmp sl,#0x1000;
  movge sl,#0xf00; addge sl,sl,#0xff`. MSB-first packing, the same bit order
  as DNG/TIFF 12-bit.
- The buffer-dump helper `0x93d98` sizes RAW as w·h·3/2 when `[r5,#0x14]==0`
  (TYPE RAW): `0x93db8 mul r1,r2,r1; add r1,r1,r1,lsl #1; … asr r1,r1,#1`.
  YUV is w·h·2 (`0x93ddc mul; lsl r1,r1,#1`).

**DNG strip values (values CONFIRMED; which tag each belongs to is
UNVERIFIED).** These are leaf value callbacks in `0x238554–0x238688`. I
found no table pointing at them (aligned, unaligned and ADR scans), so the
callback→tag binding is inferred from the values and their order:
- `0x238554: ldr r3,[r0,#8]; mov r0,#0xc; strh r0,[r3]`: 12 (BitsPerSample)
- `0x238568: mov r0,#1; strh`: 1 (Compression = none)
- `0x23857c: ldr r0,=0x8023; strh`: 32803 (Photometric = CFA)
- `0x238590: ldr r0,=0x2d25e; str`: 184926 (StripOffsets)
- `0x2385a8: mov r0,#1`: 1 (SamplesPerPixel)
- `0x2385bc: ldr r0,=0xcc8`: 3272 (RowsPerStrip)
- `0x2385d0: ldr ip,=0x17241c0` (pool 0x2388fc `c0 41 72 01`): 24,265,152 =
  4944×3272×1.5 exactly (StripByteCounts of a 12-bit packed strip)
- `0x23860c`: 2,2 (CFARepeatPatternDim); `0x23862c`: bytes 0,1,1,2 (CFAPattern RGGB)
- `0x238664: mov r0,#1; strh` (unknown)
- `0x238678: ldr r0,=0xfff` (pool 0x238900 `ff 0f 00 00`): 4095 (WhiteLevel)

Conclusion: the DNG is **uncompressed 12-bit packed, white level 4095**.
The arithmetic (24,265,152 = 4944·3272·1.5) is CONFIRMED; the tag binding
is UNVERIFIED. The 256-entry LinearizationTable in the template is a slot in
a generic tag superset (the same templates declare Artist, HostComputer,
Predictor, ColorMap…). I found no handler that fills it, so **8-bit
companding is not supported by anything I read**. A real DNG
(`exiftool -BitsPerSample -LinearizationTable -StripByteCounts`) closes it.

**14-bit / lossless path: none found.** Everything I read clamps at 4095,
and the only raw size constant is the 12-bit one. The sensor's native ADC
depth is unverified: strings mention CMOS LVDS/AFE, but I did not decode the
readout setup (`0xF00F0000` CCD CRCT). A 14-bit mode would need sensor/AFE
register changes, a new raw buffer layout, ISP input format, the dark-frame
unpack code above and the DNG values. Not a patch; a project.

### B. Raw-domain processing vs the DNG

- **Long-exposure dark frame (CONFIRMED mechanism).** Still capture
  `0x122d58`: `0x123008 ldr r0,[r8,#0x80]; cmp r0,#0; beq 0x123148`. When
  non-zero it calls `0x1a54f8` → `0x1a5500`, which does two exposure
  sequences (`0x1a555c bl 0x1a53d4` … `0x1a568c bl 0x1a53d4`), then
  `0x1a56d8 ldr r1,[r8,#0x80]; cmp r1,#2; bne 0x1a5754`. For value 2 it gets
  two buffers (`0x1a5718/0x1a5730 bl 0xa2814` with r0=0,1) and calls
  `0x10b2bc`, which per pixel does `out = A − B` clamped ≥0, keeping A where
  B ≥ 4095 (`0x10b49c cmp r8,sb(0xfff); bge; subs sl,r8,sl; bpl …; mov sl,#0`).
  So setting 2 = software dark-frame subtraction on the packed raw.
  - Who sets `+0x80`: copied from settings structs (`0x1243b8`, `0x124774`,
    `0x124f74`, `0x1257ec`, `0x12b610`), forced to 0 only at `0x180438` in
    the special path `0x18040c`. **The default and the rule (for example
    shutter length) are not traced.** I can't say what the default is.
  - **Is the subtracted buffer the one saved as DNG? Not traced.** Where
    `0x10b2bc` writes its output and when the DNG write reads its source
    buffer are both unread. Nothing proposed here touches `+0x80`,
    `0x1a5500` or `0x10b2bc`.
- **Hardware SIG0/SIG1 (Bayer NR `0xF01122C0`, FPNR, dark shading,
  RTDEFC, WB, lens shading):** these blocks are configured by the ISP runner
  `0x18b2b8`. That they run only inside raw→YUV (memory raw in, so not baked
  into the stored raw) is **UNVERIFIED**: it rests on the dump labels
  (`SIGPRO_RawToYuv 入力RAW`) and architecture, not on a traced buffer.
- **Sensor front end** (`0xF00F0000` CCD CRCT, `0xF00F0E00` DEFC): probably
  applied during readout, so in the DNG. UNVERIFIED.
- **Software RawToRawBayerNR (2/4/8 decimation):** not located. The dump
  helper `0x93d98` matches labels by a 4-character name in its argument
  struct, and none of BY2I/BY2O/BY4O/BY8O appears as a literal or pool word.
  `0x10dd3c` (4 dump calls) is **not** it: it ends in the JPEG encoder setup
  (`bl 0x10ff9c`). `0x10ae14` (3 dump calls; calls `0x4b73c/0x4be00/0x4c6f0`)
  might be RawToRawVmix (UNVERIFIED). **Whether any Bayer NR is baked into
  DNGs is unknown.**
- **YUV passes** (CENH-NR, SamboNR, SuperResolution): their own labels say
  YUV output (処理後YUV), so they can't touch the raw. That rests on labels
  (UNVERIFIED), but the YUV-only conclusion holds unless the labels lie.

### C. DNG metadata (values CONFIRMED where cited)

- DNGVersion: `0x236d44` stores bytes 1,3,0,0 (`0x236d4c mov r0,#1`,
  `0x236d58 mov ip,#3`). DNGBackwardVersion `0x236d7c`: 1,1,0,0.
- ColorMatrix1 copied from `0x46DF1C` (`0x236dd8 ldr r1,=0x46df1c; bl memcpy`),
  9 SRATIONAL /10000: `10702 −3867 −44 / −4003 12850 4350 / −384 962 8216`.
  ColorMatrix2 from `0x46DF64` (`0x236e0c`): `7158 −1911 −606 / −3603 10669
  2530 / −659 1236 5530`. In the .upd at file offset +0x60.
- CalibrationIlluminant: `0x236fa4 … mov r0,#0x11; strh` = 17 (Std A);
  `0x236fb8 … mov r0,#0x15` = 21 (D65). The binding to tags 0xC65A/0xC65B
  is UNVERIFIED (order and value).
- AsShotNeutral-shaped handler `0x236e1c`: three rationals 256/[r1+0x4c],
  512/[r1+0x50], 256/[r1+0x54] (from WB gains). UNVERIFIED binding.
- Three handlers storing rational 1/1 (`0x236e80/0x236ea0/0x236ec0`):
  probably BaselineExposure / BaselineNoise / BaselineSharpness or
  AnalogBalance. UNVERIFIED.
- LensInfo-shaped `0x236f1c`: 24/1, 24/1, 28/10, 28/10.
- Templates have slots for ForwardMatrix1/2 (`0x4F3D64`, `0x4F3D74`) and
  Camera/ProfileCalibrationSignature (`0x4F3CC4/0x4F3CD4`), and none for
  OpcodeList1/2/3 (0xC740–0xC742). I found no handler filling ForwardMatrix
  or BlackLevel/DefaultCrop/ActiveArea; whether they are emitted is
  UNVERIFIED. Check a real file.
- I did not find the BlackLevel value. If it is missing or wrong, that
  matters more for converters than anything else here.

### D. Dark-frame default

Mechanism CONFIRMED (above). Default not traced. No proposal touches it.

### Patch proposals

Ready to write: **none.** Everything I read shows the DNG already carries the
full 12-bit data uncompressed; there is no hidden 14-bit or lossless mode to
switch on, and no raw-domain NR I could trace into the DNG to switch off.

Needs one real DNG first (exiftool), then possibly small data patches:
1. If BlackLevel is absent or 0 while the data has a pedestal: add or fix it
   (needs the handler that is not yet found). Highest value.
2. If converters show colour casts: ColorMatrix1/2 at `0x46DF1C`/`0x46DF64`
   are plain data (72 bytes each), easy to replace with a better-fitted pair,
   plus ForwardMatrix if its slot can be emitted. Needs a colour target shot,
   not code.
3. If the DNG shows smeared high-ISO detail: first find RawToRawBayerNR
   (not located) and trace its output buffer to the DNG write. No patch until then.

## Checked again by hand

- `0x18d570` loads the state block `0x5FDA5238` and picks mode 2 only if
  byte `+0x2C9` is 1 (CONFIRMED).
- Every ARM `strb` to `+0x2C9` in main: `0x1632F0`, `0x18042C` (store 0),
  `0x18D394` (in uncalled `0x18D36C`), `0x20A990` (a stack variable, not
  the block), and **`0x18242C`, which the first pass missed**. That one is
  in `0x182214`: `ldrb r3,[r8,#0x2c9]` / `ldr r0,="flag_mix_acq"` /
  `bl 0x182094` / `strb`. `0x182094` → `0x181FEC` searches a text buffer
  for the name, then `=` (`0x427A90`), then converts the number after it
  (`0x3AA5A4`); if the name is missing or unparsable it returns the current
  value. So `0x182214` applies `name=value` overrides (also `flag_flash`,
  `shutter`, `r,g,g2,b=0x…` and more) from a text buffer (CONFIRMED).
- It runs from `0x182AC4` (called at `0x17E604`) and `0x1836F4` (called
  at `0x17F2D0`). At `0x17E604` the buffer is `0x5FDE6918` and it's applied
  only when `0x13EF08` returns 1, which it does for mode numbers `0x22`,
  `0x33`, … at `0x5FDA47A0+0xA2` (CONFIRMED). These look like factory or
  test modes (UNVERIFIED). **Where the text comes from is not traced**: a
  card file would allow testing parameters without patching, but that is
  unproven.
- Raw size constant `0x17241C0` at `0x2388FC` = 24,265,152 =
  4944 × 3272 × 3/2, i.e. 12-bit packed; `0xFFF` at `0x238900`;
  `mov r0,#0xc` / `strh` at `0x23855C` (CONFIRMED values; which DNG tag
  each fills is UNVERIFIED).
