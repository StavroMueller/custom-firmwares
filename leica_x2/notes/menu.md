# X2 1.1 menu system

CONFIRMED = read in code or data at the cited address. UNVERIFIED = inferred.
Addresses are main.bin offsets (= runtime); NDATA offsets say so.

## Text by ID (CONFIRMED)

- UI string IDs are plain indices into the current language's NDATA table
  (English at NDATA 0x1FC00: u32 offsets from the table start).
- `0x2660A0(id)`: if 0 <= id <= count (`[0x5FDFE15C]`), returns
  `table + table[id]`, the table pointer being `[0x5FDFE130]`. The language
  block is loaded at RAM 0x4FA51800 (parser 0x2652C8, "FONT_VERSION",
  "LANG").
- IDs 0x810A–0x815F are formatted strings built by `0x295A74`
  (`0x26F304` routes by `cmp id,#0x810A`).
- Code passes IDs as literals (e.g. `ldr r0,=0x126` at 0x28A874 before draw
  `0x2712B8`). Menu IDs live in data tables.

## Data format (CONFIRMED)

**Menu descriptor (MD), 0x24 bytes:**

| Offset | Field |
|---|---|
| +0x00 | form ID |
| +0x04 | form name pointer |
| +0x08 | **count** |
| +0x0C | **items** pointer |
| +0x10 | kind (1 = item list) |
| +0x14 | enabled callback (called by 0x324BA4) |
| +0x18 | per-index callback (0x324B20) |
| +0x1C | **get current index** (0x323ECC) |
| +0x20 | **set index** (0x323EFC) |

**Item, 0x1C bytes:**

| Offset | Field |
|---|---|
| +0x00 | item ID (returned by 0x323FE0) |
| +0x04 | string ID (`ldrh` at 0x323FD4) |
| +0x08 | 0 |
| +0x0C | **flags** (0x324240): bit 0 = action row with no value column, bit 1 = open child as popup (0x32429C), bit 2 = other path (0x324310), bit 3 = has option list |
| +0x10 | child MD |
| +0x14 | label callback (0x323F2C uses it instead of +4 when set) |
| +0x18 | value-label callback (0x324064) |

**How the engine uses them:**

- Rows shown = MD count (`0x32403C`: `ldr r0,[r4,#8]`).
- Item address = items + idx × 28 (`lsl #3; sub; lsl #2; ldr [md,#0xc]`,
  0x323F6C–0x323F7C).
- Index bound: idx < count (`0x324A88`).
- The value column calls the child MD's getter (+0x1C) and shows that
  option's label (0x324064–0x324150).
- Menu stack: up to 3 RAM entries of 0x24 bytes at 0x5FDB4220 (`0x323C04`).
  The cursor is at entry+0xC (`0x324988`), reset to 0 when the main menu
  opens (0x3EE3A4–0x3EE3AC).

## Main menu (CONFIRMED)

MD 0x47DCD8: form 0x4B "mfmain", **count 0x26 = 38**, items 0x480E80
(rodata), hooks 0x32600C (returns 1), 0x3262D4, 0x3262FC, 0x326678.

**A second table indexed by row position:** 0x46FA30, 8 B per row, gives
each row a menu-function number (Resolution 0x0 … Language 0x2B, Protect
0x2E, User Profile 0x33). Its only users, each with `mov r2,#0x26`:

- `0x24F91C` (MD setter): row → number; number 0x2E → `0x3252F8(1)`.
- `0x24F95C` (MD getter): on first setup (`0x2313FC()`==1) jumps to the row
  whose number is 0x2B.
- `0x24F9A0`: row → number, called at 0x25AB58, which compares with 0x17.

No absolute pointer into the item array except the MD's (0x47DCE4).

**Rows** (ID, string, flags, child MD):

| Row | ID | String | Flags | Child MD |
|---|---|---|---|---|
| 0 | 13F | Resolution | 8 | 47E5A4 (n 5) |
| 1 | 140 | Compression | 8 | 47E5F4 (n 4) |
| 2 | 141 | Auto ISO Settings | 9 | 47DD08 |
| 3 | 142 | Metering Mode | 8 | |
| 4 | 143 | Continuous | 8 | |
| 5 | 144 | AF Assist Lamp | 8 | |
| 6 | 145 | MF Assist | 8 | |
| 7 | 146 | Image Stabilization | 8 | |
| 8 | 147 | Preset Film | 8 | 47E67C |
| 9 | 148 | Sharpening | 8 | 47E6A4 |
| 10 | 149 | Saturation | 8 | 47E7CC |
| 11 | 14A | Contrast | 8 | 47E6CC |
| 12 | 14C | Opt. Viewfinder | | |
| 13 | 14D | Flash Sync | | |
| 14 | 14E | Monitor Brightness | | |
| 15 | 14F | EVF Brightness | | |
| 16 | 151 | Monitor Color Adj. | D | |
| 17 | 152 | EVF Color Adj. | D | |
| 18 | 150 | Play on Monitor | | |
| 19 | 153 | Rec. Histogram | | |
| 20 | 154 | Play Histogram | | |
| 21 | 155 | Reset Numbering | 9 | |
| 22 | 156 | Auto Review | 9 | |
| 23 | 157 | Auto Power Off | | |
| 24 | 158 | Auto LCD Off | | |
| 25 | 159 | Color space | 8 | 47EBB4 |
| 26 | 15A | Date | | |
| 27 | 15B | Time | | |
| 28 | 15C | Shutter Vol. | | |
| 29 | 15D | Acoustic Signal | 9 | |
| 30 | 15E | Language | | |
| 31 | 15F | Auto Rotate | | |
| 32 | 160 | HDMI | | |
| 33 | 161 | Protect | 9 | |
| 34 | 162 | Copy | 9 | |
| 35 | 163 | Format | 9 | |
| 36 | 164 | **Firmware Version (string #196)**, flags 0 | | |
| 37 | 165 | User Profile | 9 | |

Row 36 confirms the canary: the menu row's label is string #196.

Leica already hid one row: item 0x14B is absent, but its option-list MD
"mfNoiseReductmenu" (0x47E6F4: form 0xE, count 5, items 0x480144) still
exists and is listed in the MD table at 0x4F31D8. They removed the record
from the array.

## Auto ISO submenu (CONFIRMED)

- MD 0x47DD08: form 8 "mfAutoISOmenu", count 2, items 0x47DD40.
  - {0x54, #24 "Slowest Speed", flags 0xC, MD 0x47DD78}
  - {0x55, #28 "Max ISO", flags 0xC, MD 0x47DDA0}
- **Slowest Speed** MD 0x47DD78: form 6, count 3, items 0x47DDDC
  ({0x4C,#25 "1/30"}, {0x4D,#26 "1/15"}, {0x4E,#27 "1/8"}).
  - Getter 0x326370 → `0x24FEDC`; setter 0x32673C → `0x24FE88`.
  - The value table at 0x46E738 holds 0, 1, 2 (8 B per entry, via `0x24ED50`).
  - Stored in byte `0x5FDB7F1E`. The setter also calls 0x313DF4 and
    0x266B44 with state 0x5FDAEDE4+0x99 and byte 0x5FDB7F1C.
- **Max ISO** MD 0x47DDA0: form 7, count 5, items 0x47FF14.
- The option item array can't grow in place: the string "mfmaxIsomenu"
  follows at 0x47DE30. To add options, move the array and edit MD+0xC.
- **Adding 1/60, 1/125 and so on needs the exposure code that reads byte
  0x5FDB7F1E to accept values 3+ (not traced).** It also needs new label
  strings (none exist for 1/60).

## Settings behind the JPEG-look rows (CONFIRMED variables)

| Row | Variable | Value table |
|---|---|---|
| Resolution | byte 0x5FDB7EEF (accessor 0x24FAB0) | 0x46E6C8 = 12, 11, 7, … |
| Preset Film | word 0x5FDAEDE4+0x18 (0x251900) | 0x46E498 |
| Sharpening | byte 0x5FDB012C+0x12 (0x251B2C) | |
| Saturation | byte 0x5FDB012C+0x13 (0x251BF8) | |
| Contrast | byte 0x5FDAEDE4+0x97 (0x251CC4) | |
| Color space | byte 0x5FDB7F27 (0x25294C) | |

**Compression** is two bytes:

- JPEG quality `0x5FDB7EF5` and raw mode `0x5FDB012C+0x28`.
- They are mapped through pair tables 0x46E4C0 and 0x46E4E0: quality
  2/1/2/1 and raw 0/0/2/2 for the four options (0x24FAC4, 0x24FB90).
- **There is no DNG-only option:** the array 0x47F6FC holds exactly 4
  records, and Shutter Volume's options follow.
- String #12 "DNG" and #263 "Compression: DNG" exist. Whether a raw-mode
  value for DNG only is handled anywhere: **NOT traced**.

**What reads them:**

- Sharpening, Saturation, Contrast and a fourth value (0x251D60) are packed
  into 4 bytes by tag-value callback 0x2399CC (`strb` into `[ctx+8]`), i.e.
  metadata.
- Their other readers (0x245xxx, 0x303Exx) and Color space's (0x2E0xxx–
  0x2E6xxx develop) are JPEG/ISP-side: UNVERIFIED that none touches the raw.
- Resolution byte: 32 direct readers, including 0x2E6410. That it doesn't
  affect DNG readout is UNVERIFIED; the DNG size constant is fixed
  (0x2388FC).
- Hiding a row never changes the stored value. The DNG's 720×480 embedded
  preview (IFD0) is developed with these settings, so set them before
  hiding.

## Hiding (CONFIRMED mechanism)

There's no per-item visible flag. Hiding means taking the record out of the
array and lowering the count, which is what Leica did with 0x14B. For the
main menu, the following must change together:

1. MD count at 0x47DCE0
2. the item array at 0x480E80
3. the position table at 0x46FA30, compacted the same way
4. the three `mov r2,#0x26` at 0x24F928, 0x24F974 and 0x24F9AC

Patches move hidden rows to the tail of both arrays, beyond the count, so
their data stays for reuse or undo.

## Adding or repurposing (mechanism CONFIRMED; nothing built)

- A new row is a 28-byte record: unique ID, string ID, flags 8, child MD.
  The child MD is 0x24 bytes: count, option records, getter and setter.
  Raising the count and adding a position-table entry (8 B) makes it appear.
  Space for that already exists: hidden tail records, and the freed child
  MDs and option arrays of hidden rows.
- Labels: reuse a freed string ID by rewriting its NDATA text per language
  (≤ the old length), or use a label callback (+0x14).
- **A spare persisted settings byte saved with the User Profiles was NOT
  found**: the profile save layout isn't traced. The hidden rows' own
  bytes are still read by develop code, so reusing one would change JPEGs.

## Freed by hiding the 6 rows

- 6 main-menu rows (168 B, rodata 0x481240–0x4812A8 after the move).
- 6 option MDs (36 B each) and their option arrays (5 × 28 B; Color space
  2 × 28 B).
- String IDs #1–6, #72–100 and #147–149 in each language.
- **No executable space**: menu data is rodata, not code.

## Patches (`patches/08-menu-hide-jpeg-look.json`, `08-alt-…-and-size.json`)

Both alter the same bytes, so use one or the other. Each was applied
stacked on 00–03 with `x2upd patch` (no overlaps), passed `info`, and was
decoded back to the intended list.

| File | Hides | Rows left |
|---|---|---|
| `menu-hide-jpeg-look.json` | Preset Film, Sharpening, Saturation, Contrast, Color space | 33 |
| `menu-hide-jpeg-look-and-size.json` | those plus Resolution | 32 |

Each changes: MD count 0x47DCE0 (26 → 21/20), items 0x480E80 (1064 B),
position table 0x46FA30 (304 B), and `mov r2,#0x26` → `#0x21`/`#0x20` at
0x24F928, 0x24F974 and 0x24F9AC.

## Unverified and risks

- Row-number constants outside the three known users (e.g. page or tab
  maths) weren't searched exhaustively. Absolute pointers were checked;
  arithmetic ones weren't.
- A function panel or quick menu (FUNC_PANEL, LISTITM_*) may still expose
  Film and similar settings. Not checked; harmless.
- Whether a stored cursor or number outside these paths survives across
  power-off: not traced. The open path resets the cursor to 0.

## Checked by hand

- The patched bytes decode to the intended menu. The count at `0x47DCE0`
  goes 38 → 33, and the three `mov r2,#0x26` at `0x24F928`, `0x24F974` and
  `0x24F9AC` become `#0x21`.
- The 33 visible rows are the stock 38 minus Preset Film, Sharpening,
  Saturation, Contrast and Color space, in the same order.
- Every visible row keeps its own (item ID, row-table code) pair from the
  stock firmware. The row table at `0x46FA30` holds a per-row code, not the
  item ID, and moves in step with the items.

## Follow-up: Menu features: NR row (A), snap distance (B), faster slowest speeds (C)

CONFIRMED = read in code or data at the cited address; UNVERIFIED =
inferred. Addresses are main.bin offsets; NDATA ones say so.

## A. Leica's hidden "Noise Reduction" row: not restored

**It isn't the long-exposure dark frame, and Leica gutted it (CONFIRMED).**

- The orphan option page `0x47E6F4` ("mfNoiseReductmenu", form 0xE) has
  5 options labelled #90–94: Low, Medium Low, Standard, Medium High, High.
  These are the same strings as Saturation's options. It was a 5-level
  noise-reduction strength.
- Getter `0x3263C4` → `0x251D08` → `0x251D60`, which is `mov r0,#0; bx lr`:
  always 0.
- Setter `0x3267C8` → `0x251CD8` → `0x251D48`, which is
  `mov r1,#0; strb r1,[0x5FDB7F25]`: it ignores the choice and stores 0.
- The value is read only through the constant getter `0x251D60`, by:
  - capture settings +0x260 (`0x2DC94C`);
  - develop structs +0x284 (`0x2DD32C`, `0x2EBE48`) and +0x154 (`0x2EBA9C`);
  - the metadata packer `0x2399D8`.

  So every capture gets NR level 0 whatever the menu says.
- The dark-frame flag, state +0x80, is copied from capture-job fields
  (`0x1243B8` from +0x3C, `0x1257EC` from +0x68, `0x12B610` from +0x0C),
  not from this setting.

**Restoring the row would show a menu that does nothing.** Making it work
would mean un-stubbing a JPEG/develop NR strength Leica deliberately
disabled. For a DNG-only shooter that has no value and unknown risk, so
nothing is built.

**Found while looking: a debug NR mode, not exposed (CONFIRMED).**

- The factory debug list `0x47A40C` holds (0, "NRMODE OFF"),
  (1, "NRMODE FORCEON") and (2, "NRMODE FROCEOFF"). Its value goes to byte
  `0x5FE13820` (`0x2FF9AC`).
- `0x2E7C40` applies it: 1 → byte `0x5FDB012C+0x16` = 1, 2 → 0, 0 → left
  alone.
- Normally `+0x16` is set at `0x3113E4`–`0x311420`: it's 0, except in
  shooting mode 9 (state `0x5FDAEDE4+0x99`), where it's 0x26D2C0()'s
  result.
- It's read at `0x2E0420`, `0x2EBBD4` (develop +0x38), `0x297788`,
  `0x2977B0` and `0x3085D8`.
- That `+0x16` is the long-exposure dark frame is **UNVERIFIED**: none of
  those readers was traced to `0x123008` / `0x1A5500`. A "Long exposure NR"
  row needs that trace first.

## C. Slowest Speed 1/250, 1/125, 1/60, 1/30: `11b-autoiso-slowest-and-max.json`

**How the setting works (CONFIRMED).**

- Setter `0x24FE88`: position → key via table `0x46E738` (`0x24ED50`:
  bounds check, then `[table + 8·pos]`, n = `mov r2,#3` at `0x24FE94`).
  It stores the byte `0x5FDB7F1E`.
- Getter `0x24FEDC`: key → position via `0x24ED8C` (search, n = `#3` at
  `0x24FEF4`).
- Floor: `0x24F298` → `0x24ECE8`, which searches key → word +4 in
  `0x46E420` (n = `#3` at `0x24F2A0`). It's called only from `0x2548F8`,
  in `0x2548D4`.
- The tables are reached only through literals `0x2506E4` and `0x24F880`.
- The page callbacks `0x325BB4` and `0x3260A0` return 1.

**Why 4 choices, not 5 (CONFIRMED).**

- The key is packed into 2 bits. Packing table `0x47D3A8` (rows: mask,
  shift, variable, 0, default; `0x320A18` ORs default << shift) has row 4 =
  mask `0x180`, shift 7, `0x5FDB7F1E`. Its neighbours, bit 6 (`0x40`) and
  bits 9–12 (`0x1E00`), are in use.
- The same table's other rows match the save mechanism, so a key of 4 would
  come back as 0 (`4<<7 & 0x180 = 0`). That this table is what persists
  settings is LIKELY: `0x318CE4` packs rows like it into a word.
- So 1/8 was dropped. Key 2, formerly 1/8, now means 1/125. Anyone who had
  1/8 stored gets 1/125.

**The patch** (supersedes 07 and 11; includes all of 07).

- **Options** at `0xA7C80` (in never-called `0xA7C80`–`0xA7E40`: no
  branch, no pointer under either base, no outside literal load, all
  checked):
  - 1/250: id `0x5F` (the only free id in 0x40–0x7F), label #31;
  - 1/125: id `0x4C`, #32;
  - 1/60: id `0x4D`, #25;
  - 1/30: id `0x4E`, #26.
- **Index table** `0xA7CF0` = keys 3, 2, 0, 1. **µs table** `0xA7D10` =
  {0: 16666, 1: 33333, 2: 8000, 3: 4000}.
- **Page and lookups:** page `0x47DD78` count 3 → 4 and items → `0xA7C80`;
  literals `0x2506E4` and `0x24F880` repointed; the three `mov r2,#3` →
  `#4`.
- **Labels**, whole slots, in all 10 languages: #25 "1/60", #26 "1/30",
  #31 "1/250" and #32 "1/125". #31 and #32 are the old Max ISO "1600" and
  "3200", freed by 07's relabel to #17–21. The only item records using
  #31/#32 are the Max ISO ones (`0x47FF4C`, `0x47FF68`). #30 was avoided:
  another record (`0x485164`) uses it.
- **Decoded after patching:** 1/250, 1/125, 1/60 and 1/30 in ENG, JPN, CHS
  and RUS → 4000, 8000, 16666 and 33333 µs. Max ISO reads 800…12500.

## B. Snap distance in the menu: `09b-snap-focus-menu.json` + `.s`

Supersedes 08 and 09: the menu, the strings and the code need each other.

**The setting byte: `0x5FDB7F25`, Leica's stubbed NR-level byte.**

- Its only writer was stub `0x251D48`, which stores 0. Nothing reads it:
  getter `0x251D60` returns a constant.
- The stub runs from the film-preset apply `0x2519C8` (`0x251A68`), whose
  callers are `0x24F7EC`, `0x2517E0` and `0x255834`. So 09b makes the stub
  `bx lr`.
- **Persistence: UNVERIFIED.** The byte is in the per-setting registry at
  `0x4720B0` (id `0x4A`, profile slot `0x5FDB3AD6`), so it's LIKELY saved
  with User Profiles. It's in no packing table, so it's LIKELY reset to 0
  at power-on.
- That's why value 0 = 2.5 m, patch 09's behaviour.

**The code** (200 B at block B `0x92DCC`–`0x92E94`, assembled with
keystone and every PC-relative reference checked).

- Hook `0x141BC0` → `bl 0x92DCC`. It runs the original `0x1562E4` first.
- It reads the setting: Off → normal AF.
- Otherwise, if `0x3143BC(1)` = 1, it moves the lens exactly as `0x161740`
  does, to {2500, –, 1000, 1500, 5000, 100000} mm, and returns 0.
- The getter `0x92E34` and setter `0x92E50` follow the engine's calls:
  getter(md) at `0x323EF4`, setter(md, pos) at `0x323F24`. They map
  positions Off, 1 m, 1.5 m, 2.5 m, 5 m, Inf ↔ values 1, 2, 3, 0, 4, 5.
- The block-B gate patches (`0x941B4`, `0x91EEC`) are included, as in 09.
- `0x91EF0` is no longer used; the AF agent may take block A.

**The menu.**

- Leica's orphan page `0x47E6F4` gets 6 options at `0x92E94`: Off (#62,
  existing, localized), 1 m (#74), 1.5 m (#76), 2.5 m (#77), 5 m (#75) and
  Inf (#73). Ids are `0x6C`–`0x70` plus `0x102`, which is free. Its count,
  items, getter and setter change.
- New main row: id `0x14B` (Leica's removed row id, free) with label #72,
  flags 8 and child `0x47E6F4`, after Image Stabilization. Its row code is
  `0x34`, unused; only 0x17, 0x2B and 0x2E are special (`0x24F94C`,
  `0x24F95C`, `0x25AB64`).
- The main menu has 34 rows: 08's hide plus Snap. Counts at `0x47DCE0` and
  the three `mov r2` are 34. Four hidden records are kept past the count;
  Color space's no longer fits, which is harmless because nothing points at
  them.
- Strings #72–77 are freed by hiding Preset Film. They're used only by its
  row (`0x480F60`) and the film-option callback table `0x47E400` (sole user
  `0x326E2C`); the other runs of 73–77 in rodata are counting sequences.
  #72 becomes "Snap Focus", or "Snap" where the slot is too small (CHS,
  CHT, KOR). #73–77 become the distances; the text is English digits in
  every language.

**Decoded after patching.** The 34 rows are as intended, with row codes
unique. The option page shows 6 items, and the menu → distance mapping
round-trips.

## Stacking

- 00–04, 06, 10, 11b and 09b apply together and pass `info`.
- `x2upd` refuses 09b with 08 or 09, and 11b with 07 or 11.

## Camera tests

- **C.** P mode, auto ISO, Slowest Speed 1/250. Dim the light: EXIF shutter
  should never be slower than 1/250, with ISO rising to the max. Then power
  off and on: the setting should still read 1/250.
- **B.**
  1. Set Snap Focus = 1 m. A one-motion full press should jump the lens
     near and fire.
  2. Set Off: a full press should run AF.
  3. Set 5 m, power off and on, and re-check the menu. If it reads 2.5 m,
     the setting isn't persisted and resets to the default.
  4. Applying a Preset Film can no longer clear it (the stub is a no-op).

### Checked by hand

- **The Noise Reduction row is dead.** Its setter `0x251D48` stores 0
  whatever is chosen; its getter `0x251D60` returns 0. So it was not
  restored.
- **Slowest Speed can hold only 4 values.** It is saved through the packing
  table entry {mask `0x180`, shift 7, byte `0x5FDB7F1E`} at about
  `0x47D400`: 2 bits.
- **The menu calling convention.** Getters are called with `r0` = the page
  descriptor (`blx r1` at `0x323EF4`); setters with `r0` = page, `r1` =
  position (`blx r2` at `0x323F24`).
- **The snap setting byte** `0x5FDB7F25` sits in a settings table at
  `0x4720BC` next to what looks like a backup copy (`0x5FDB3AD6`), walked by
  code at `0x265A88`/`0x266AEC`. So it is LIKELY saved with profiles, but
  not proven.
- **Decoded from the fully stacked firmware:**
  - **Main menu:** 34 rows, with "Snap Focus" after Image Stabilization.
    The row is ID `0x14B`, label #72, and opens page `0x47E6F4`: 6 options,
    items at `0x92E94`, getter `0x92E34`, setter `0x92E50`.
  - **Snap options:** "Off" (translated), 1 m, 1.5 m, 2.5 m, 5 m, Inf, in
    ENG/FRA/KOR/RUS.
  - **Slowest Speed:** 4 items at `0xA7C80`, "1/250, 1/125, 1/60, 1/30" in
    ENG/DEU/CHS/RUS.
  - **Hooks:** `0x141BC0` → `bl 0x92DCC`; `0x251D48` → `bx lr`.
  - **The snap source was reviewed:** the value ↔ position tables are exact
    inverses, and the stored value is bounds-checked.

