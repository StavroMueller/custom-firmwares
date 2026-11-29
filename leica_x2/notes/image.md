# Leica X2 1.1: image-quality notes

All addresses are runtime addresses. `main.bin` offset = runtime address for
code/rodata (base 0). Initialised data is used through the DRAM alias at
`0x50000000`: runtime `0x504Cxxxx` = main.bin offset `0x4Cxxxx`.
To patch the `.upd`, add 0x60 (main header) to a main.bin offset.

Confidence: CONFIRMED = read the instructions that use it; LIKELY = inferred.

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

## Noise reduction and sharpening, still mode 2 (CONFIRMED)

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
