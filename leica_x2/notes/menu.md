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
