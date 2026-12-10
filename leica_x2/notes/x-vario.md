# Leica X Vario (Typ 107) firmware XV-1.100 vs Leica X2 1.1

Files: X2 `main.bin` (loads at 0) and XV `main.bin` (`XV-1_100.upd`, one
section, `LENGTH=5996948 SG6H1 VER=v6H1-77\0 DVR=XV-1.100`; the `\0` is two
characters, a backslash and a zero, typed by Leica; x2upd parses it fine). XV built `Feb 26 2014`, X2
`May 10 2012`. Both carry "Copyright (c) 2009-2010 Tokyo Electron Device Ltd."

CONFIRMED = read the instructions or data named. UNVERIFIED = inferred from
names, strings or analogy; nothing UNVERIFIED drives a proposal.
XV addresses are runtime (file offset + 0x40000) unless written "file".

## 1. Load base, memory, CPU

- **XV loads at 0x00040000. CONFIRMED.** The linker section table at file
  `0x5B8008–0x5B8190` has entries [name ptr][?][addr][size][flags]; name
  pointer `0x005F8188` names `.prog` at file `0x5B8188` (= ptr − 0x40000).
  String-pointer test: 1252 refs to string starts at base 0x40000, 2 at
  0x40004, 122–138 at 0x3F000/0x41000.
- Startup (XV `0x40000`): mode stacks `0x6FFFA000–0x6FFFF000`; BSS zeroed
  `0x6FDBD000–0x6FE5997C` (`0x40044`/`0x40048`); `.data` copied from runtime
  `0x5C1950` (file `0x581950`) to `0x6FE59980` up to `0x6FE8F56C`
  (`0x400E4–0x400F4`); 0x7F8 bytes copied from runtime `0x5F753C` (file
  `0x5B753C`) to `0x4FDBC000` (`0x400F8–0x40108`). CONFIRMED.
  So XV data RAM is `0x6Fxxxxxx` (X2: `0x5Fxxxxxx`).
- The block copied to `0x4FDBC000` is a NOR-style flash command routine:
  `strh #0xAA` to base+`0xAAA`, `#0x55` to base+`0x554` (XV `0x5F753C…`).
  CONFIRMED as code; that XV boots from NOR, not the X2's OneNAND, is
  UNVERIFIED (one routine, not traced to a caller).
- **CPU: same MPU-type ARM9 core as the X2. CONFIRMED.** XV `0x40808–0x40894`
  writes CP15 c6 c0..c7 (protection regions), c5 c0 #2/#3, c2 c0 #0/#1, c3,
  c1, then c7 c5/c6 — the same register sequence as X2 `0x410–0x4A0`. Region
  values not decoded.

## 2. Image processor

- Register-dump table: XV `0xB21DC` references "CCD CRCT\n" (XV `0x4E672F`),
  followed by register literals, like X2 `0x92B84`. Block base addresses used
  in code literals are the same in both for every block checked (CCD CRCT
  `0xF00F0000`, DEFC `0xF00F0E00`, SIG0 `0xF0112100`, BAYER_NR `0xF01122C0`,
  FPNR `0xF0112300`, RWMEDF `0xF0112400`, RTDEFC `0xF0112480`, SIG1
  `0xF0113100`, WB `0xF0113480`, PRE_TOP `0xF0114000`, APGEN `0xF0114500`,
  APKNEE `0xF0114800`, RGBLMAT `0xF0115100`, CKNEE `0xF0116A00`, BLT_YUV
  `0xF0117000`, YMED `0xF0117A00`, JPEG `0xE0800000`, SDHCI `0xE1A00000`).
  CONFIRMED that the literals exist in both; this alone does NOT show the
  register fields match.
- YUV_MIX `0xF0118C00`: 4 literals in X2, 0 in XV, and no "YUV_MIX" string
  in XV. CONFIRMED absent from XV code literals.
- CCD CRCT dump lists differ: X2 pool (from `0x92B88`) `0xF00F0004,
  0xF00F0000, 0xF00F0014, 0xF00F0010`; XV pool (from `0xB21F8`) `0xF00F0008,
  0xF00F0000, 0xF00F0018, 0xF00F0010`. CONFIRMED: the sensor front end's
  register set differs.
- **BAYER_NR register packing differs. CONFIRMED.**
  - X2 `0xC5438`: `0xF01122C0 = [r0] | [r0+4]<<16` (`0xC543C–0xC5450`);
    `0xF01122C4 = [r0+8]`; `0xF01122C8 = [r0+0xC] | [r0+0x10]<<8 | [r0+0x14]<<16`;
    `0xF01122D0 = [r0+0x18] | [r0+0x1C]<<16`.
  - XV `0xF3D08`: `0xF01122C0 = [r0] | [r0+4]<<4 | [r0+8]<<16`
    (`0xF3D0C–0xF3D2C`); `0xF01122C4 = [r0+0xC]`;
    `0xF01122C8 = [r0+0x10] | [r0+0x14]<<8 | [r0+0x18]<<16`;
    `0xF01122D0 = [r0+0x1C] | [r0+0x20]<<16`.
  - XV adds a field at bit 4 of `0xF01122C0`; XV `0x8C4E4–0x8C4F4` and
    `0x11BCD4–0x11BCE4` test `[0xF01122C0] & 0x10` as an enable. No such test
    found in X2. The parameter struct is shifted by one word after field 1.
  - So XV BAYER_NR parameters cannot be copied to the X2 as they stand.

## 3. DNG writer

- **Same tag catalogue, same layout. CONFIRMED.** 16-byte records
  `[idx u32][type<<16|tag u32][count u32][value ptr u32]`:
  X2 raw SubIFD catalogue file `0x4F4D50…` and XV file `0x5B6998…` match
  record for record (idx 0 `0x00FF`, 1 `ImageWidth`, 2 `ImageLength`,
  3 `BitsPerSample` SHORT×3, 4 `Compression`, …). The TIFF/EP/DNG catalogue
  (X2 file `0x4F4B10`, XV file `0x5B6758`) matches too, including
  `0xC618 LinearizationTable` SHORT ×256 at idx `0x73` in both.
  Word-by-word over X2 file `0x4F3200–0x4F5300` vs XV (+`0xC1C48`): 1513 equal,
  498 RAM pointers moved by a constant `0x1003F2xx`, 101 different (all in
  the area before the templates). Value slots: X2 `0x5FE16000–0x5FE18900`,
  XV `0x6FE550C0…`.
- Writer code: X2 refers to the first template (`0x504F3394`) at
  `0x34CB58` and `0x34F808` (0x2CB0 apart); XV to its copy (`0x6FE8D00C`) at
  `0x3EE2C8` and `0x3F0D94` (0x2ACC apart). 207 of 912 16-byte chunks of X2
  `0x34C000–0x34F900` occur verbatim in XV code. CONFIRMED: same writer
  family, modified; the changes weren't diffed.
- A separate constant-value template (X2 file `0x4EFA7C`, XV `0x5AD410`)
  says ImageWidth 1600, ImageLength 1200, **BitsPerSample 12**, Compression 1,
  Photometric 2 (RGB), DateTime "1997:08:07", Model "LEICA X2" / "LEICA X
  VARIO (". This is an RGB TIFF template, **not** the DNG raw IFD: it says
  nothing about DNG bit depth. CONFIRMED (data read).
- **DNG bit depth and whether the 256-entry LinearizationTable is filled:
  NOT TRACED in either firmware.** Values are written by index through a
  generic setter; no literal refers to the value slots (searched X2
  `0x5FE16000–0x5FE18900`: 0 refs). A `mov r1,#0x73` search found only a
  property serializer (X2 `0x365B04`: writes `u16 id,u16 val` records via
  `0x3641C4`) and XV UI drawing (`0x3BC1D8`), neither the DNG table.
  Web searches found no published bit depth for either camera. Read one real
  DNG from each camera instead.

## 4. ISO tuning

- X2 BLT_YUV selector (X2 `0x18F720–0x18F76C`): `ldr ip,=0x316; cmp r3,ip`,
  `cmp r3,#0x17C`, `cmp r3,#0xBE` → tiers at 790/380/190, tables
  `0x504D2D6C`, `0x504D2E14`, `0x504D2EBC` (+`0x504D282C`). XV has no
  `cmp r3,#380 … cmp r3,#190` chain. CONFIRMED.
- XV has 42-word tables with the same layout as the X2's BLT tables (header
  `[0,4095,0,0,0,0,0,1]`): XV file `0x58CE2C, 0x58D024 … 0x58D4BC` (nine,
  listed in one literal pool at XV `0x1D8458–0x1D847C`) and `0x590DF0,
  0x591288, 0x591330 …`. Fields 8–22 match the X2's once read as signed
  bytes (X2 255/221/253 = XV −1/−35/−3). The XV values in fields 30–34 go up
  to 71,101,123,139,168 (`0x58D024`); X2's highest is 34,48,58,66,79
  (`0x4D2D6C`). CONFIRMED (data). That XV's selector picks these tables per
  ISO is NOT TRACED.
- XV `0x1D8000–0x1D8858`: interpolates 7-word parameter vectors
  (`0x6FE5F774 + 0x1C·k`) between ISO anchors with `bl 0x1D6C68`; anchors read
  at `0x1D8074/0x1D8078` (`0x26DF`=9951, `0x1396`=5014), `0x1D80E4` (`0x9F2`=2546),
  `0x1D81F0` (`0x4F4`=1268), `0x1D82FC` (`0x275`=629); the ISO is compared
  against `[0x6FE6402C]` at `0x1D80C0`, `0x1D81CC`, `0x1D82D8`. CONFIRMED that
  XV tunes something per ISO up to ~10000. Which ISP block it feeds: NOT
  TRACED.
- The `1000/1250/1600/2000/2500/3200` ladders (X2 `0x288F1C`, XV `0x3BF8EC`)
  are display rounding (`"%s%d"` formatting), not tuning. CONFIRMED.

## 5. What can transfer to X2 DNGs

Nothing is ready to carry over.

- BLT_YUV tables: same data layout, stronger high-ISO values in XV. But
  BLT_YUV works on YUV, after the raw data is captured, so it can't change a
  DNG (UNVERIFIED that the DNG tap is before BLT_YUV; the pipeline order in
  the X2 notes puts SIG0 first and BLT_YUV late). JPEG-only value, and only
  after the X2 and XV BLT_YUV register drivers are compared field by field
  (not done).
- BAYER_NR (raw domain): register packing differs (section 2), so XV
  parameters don't transfer as they stand.
- DNG writer: same template; finding the bit depth in one camera's code or
  file tells us where to look in the other, but doesn't prove they match.

## Sensor

Not established from code; resolution and sensor model weren't read from
either firmware. The sensor front-end register lists differ (section 2).
