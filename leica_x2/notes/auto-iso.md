# Leica X2 1.1: auto ISO

CONFIRMED = read the instructions or data; LIKELY/UNVERIFIED = inferred.
Addresses are main.bin offsets (= runtime addresses).

## Settings and menus (CONFIRMED)

- Menu tree records (rodata): Slowest Speed node at 0x47dd78 (id 6,
  "mfisoSLspeedmenu", 3 items at 0x47dddc: {item 0x4c, string #25 "1/30"},
  {0x4d, #26 "1/15"}, {0x4e, #27 "1/8"}). Max ISO node at 0x47dda0 (id 7,
  "mfmaxIsomenu", 5 items of 28 bytes at 0x47ff14: {79,#29}..{83,#33}).
  The second word of each item matches the NDATA string id of its label.
- Set/get: 0x32673c -> 0x24fe88 (set slowest: position -> value via table
  0x46e738 = {0,1,2}, stored as a byte at 0x5fdb7f1e by 0x24ff1c). 0x326750
  -> 0x24ff78 (set max ISO: table 0x46e750 = {5,6,7,8,9}, stored at
  0x5fdb7f1f by 0x25002c). Getters 0x24fedc / 0x24ffcc search the same
  tables (0x24ed8c); an unknown value shows as position 0.
- ISO ids (table 0x4224d4, 11 records {id, nominal, sens}): 1:50/114,
  3:100/114, 4:200/234, 5:400/489, 6:800/961, 7:1600/1869, 8:3200/3577,
  25:5000/5322, 9:6400/6641, 30:12500/13282. Lookup 0x129398 -> 0x1293b8
  scans all 11 (cmp #0xb at 0x129418), so id 30 works. "sens" is the AE's
  ISO unit (state 0x5fda5238 +0x150 = sens_acq).
- Manual ISO menu table 0x46e720 = {3,4,5,6,7,8,9,30}: 100..6400, 12500.

## From menu to AE (CONFIRMED)

- 0x2dc58c fills the 900-byte capture-settings struct (built by 0x3311d0,
  passed to the capture at 0x122d58 from 0x2e4780 / 0x2e5ecc):
  +0x164 = 0x254900() = (min-ISO id from [0x504f1288]) << 16 | max-ISO id;
  +0x254 = 0x2548d4() = slowest-speed table value, or 0 when the settings
  word 0x5fdaede4+0xa0 is non-zero.
- Slowest-speed table 0x46e420: {0: 33333, 1: 66666, 2: 125000} in us
  (0x24f298 -> 0x24ece8).
- Capture job copies them into state 0x5fda5238: +0x224 (0x1259a0) and
  +0x324 (0x125a94).
- 0x134908 (only via 0x126fac): slow limit = state+0x324 if 0x126a08(2)
  == 1, state+0x78 (manual ISO id) == 0 and +0x324 != 0; else 500000 us.
- 0x12ce88 / 0x12ced8: clamp a sens value to <= sens(state+0x224 low 16,
  the max ISO) and >= sens(high 16, the min ISO).

## The auto ISO program line

- Only when ISO is auto: 0x12ba38 takes the manual path if state+0x78 != 0
  (CONFIRMED).
- Program lines at 0x422938, 32-byte records. Type 3 header at record 1
  (min sens 114), then three segments, records 2-4, each with cap
  sens 0x19f1 = 6641 (ISO 6400) in the low 16 bits of +4. Type 4 line,
  records 5-8: cap 0x74d = 1869 (ISO 1600). Which camera state selects
  type 3 or 4 (0x126a08(3)) is not traced.
- Segment kinds by +8 & 0xE0000000 (0x12bb20-0x12bb7c, CONFIRMED):
  0x20000000 -> shutter target from 0x126f94 (the handheld limit);
  0x40000000 -> shutter target from 0x126fac (the user's slowest speed);
  0x80000000 -> no shutter target (the ISO segment, solved by 0x12cf24).
  Each segment's ISO range is clamped by the user's max at 0x12bbf0.
- Handheld limit (CONFIRMED arithmetic): 0x13482c: x = 300, or a value
  derived from the lens (0xdb6a0) when pz_m_pos ([0x5fda5804]) > cal(8)
  (0x170c84); then 0x134868 x/10 and 0x134874 1e6/(x/10) us. With 300 that
  is 33333 us = 1/30 s. Which branch the X2 takes is UNVERIFIED (the
  lens-derived value is likely about 1/focal).
- So, LIKELY (from the segment order 0x20000000, 0x80000000, 0x40000000):
  from bright to dim the shutter slows to the handheld limit (~1/30), then
  ISO rises to min(6400, user max), then the shutter slows to the user's
  "Slowest Speed" (1/30, 1/15, 1/8). That is why every choice is 1/30 or
  slower: the menu choice is the floor after ISO runs out, not the point
  where ISO starts rising.
- What happens below the floor is UNVERIFIED. One range clamp
  (0x1273cc-0x1273e4) caps exposure time at the slow limit, which suggests
  underexposure rather than a slower shutter.
- Other ISO-6400 constants: 0x1267c0 (an id -> sens switch that already
  has 0x33e2 for id 30) and 0x135eb4 (a branch at sens >= 6641, which
  12500 still takes). Neither caps auto ISO.

## Patches (drafts in patches_autoiso/; all "old" bytes match, and they
apply alone and together with patches 00-03)

1. autoiso-raise-iso-at-1-60.json: 0x134868 `mov r0,#10` -> `mov r0,#5`.
   The handheld limit halves (1/30 -> 1/60, or 1/f -> 1/2f on the lens
   branch), so auto ISO starts raising ISO at 1/60. That is the modern
   "Auto" rule (about 1/(2 x 36 mm-eq)). Side effects, read in code: the
   same limit, via 0x126f14, is used at 14 sites, including the P-mode
   flash shutter floor (0x13431c: shutter <= limit unless slow sync), so
   flash pictures use 1/60 rather than 1/30, which is common practice. The
   other sites are not individually traced. Risk: low; image noise rises
   about one stop sooner in dim light.
2. autoiso-max-12500.json: Max ISO choices become 800/1600/3200/6400/12500
   (table 0x46e750 -> ids 6,7,8,9,30; labels at 0x47ff14 point to the
   manual-ISO strings #17-#21, so all languages stay right), and the type 3
   program line's caps go to 13282 (0x42297c, 0x42299c, 0x4229bc). The
   type 4 line keeps its ISO 1600 cap: unknown mode, left as stock. Risk:
   low. Note: a stored max of 400 (id 5) is no longer in the table; the
   menu shows position 0 and the AE keeps using 400 until the user picks a
   value again.
3. Not drafted: remapping the Slowest Speed choices. The labels are
   plain-text strings only in JPN/ENG/FRA/DEU/ESP/ITA (NDATA 0x16a98,
   0x202a8, 0x29aa0, 0x334a8, 0x3cea8, 0x7d49c); "1/8" has 4 bytes, so it
   can't become "1/60". CHS/CHT/KOR/RUS use another encoding, not found.
   With patch 1 the floors (1/30, 1/15, 1/8) still make sense. A
   "never slower than 1/60" choice needs one new string per language, or
   the menu system.
4. More choices (e.g. 1/125, 1/250, Auto) need the menu system: item
   records are fixed-size in rodata (0x47dddc has 3 entries of 28 bytes
   with a count of 3 in the node at 0x47dd80), value tables at
   0x46e420/0x46e738, and new strings.

## Camera check

Program mode, auto ISO, max 12500, a dim room. Note the shutter and ISO in
EXIF (exiftool) at several light levels.
- Stock: ISO starts rising when the shutter reaches 1/30.
- Patch 1: rising starts at 1/60.
- Patch 2, darker still: ISO reaches 12500 (EXIF ISO 12500) before the
  shutter drops below 1/60, then the shutter slows to the chosen floor.
- Check a flash shot in P: the shutter should be 1/60.

## Checked by hand

- The handheld limit at `0x13482C` is `1,000,000 / (x / 10)` µs, with
  x = 300 (`mov r1,#0x12c`) or from the lens (`0xDB6A0`). The patch to
  `mov r0,#5` at `0x134868` gives 1/60, or 1/(2f) on the lens branch.
- The max ISO ids at `0x46E750` (8-byte records) are 5, 6, 7, 8, 9.
- The ISO table at `0x4224D4` holds (id, ISO, internal value) records:
  … (8, 3200, 3577), (25, 5000, 5322), (9, 6400, 6641), (30, 12500, 13282).
- The type-3 plan caps at `0x42297C`, `0x42299C` and `0x4229BC` are 6641.
- The new labels #17–21 are the manual ISO strings "800"…"12500".

## Slowest Speed 1/60 (`patches/11`), checked by hand

- **The segments are dispatched by kind** (`0x12BB20`–`0x12BB7C`, field &
  `0xE0000000`): `0x20000000` → `0x126F94`, `0x40000000` → `0x126FAC`
  (the floor), `0x80000000` → raise ISO.
- **`06` really reaches auto ISO.** `0x126F94` calls the evaluator
  `0x12C954`; the literal 33333 it passes is dead, because `r1` is
  overwritten at `0x12C964`. The evaluator calls `0x126F14` → `0x13482C`
  (the handheld limit) at `0x12CCF4`, after walking the plan table
  `0x422938`. So `06`'s change to `0x13482C` reaches the handheld segment.
- **The floor caps the exposure.** At `0x1273CC` the floor from `0x126FAC`
  becomes the longest allowed exposure (`cmp r6,r4; movle r4,r6`). Holding
  the floor and underexposing past it is LIKELY; a dark-room test settles it.
- **Only these items use the labels.** The Slowest Speed page
  (`0x47DD78`) has 3 items, `0x4C`/`0x4D`/`0x4E`, with labels #25/#26/#27.
  No other item record uses #25 or #26.
- **The tables in every language.** The string tables are at JPN
  `0x16400`, ENG `0x1FC00`, FRA `0x29400`, DEU `0x32E00`, ESP `0x3C800`,
  CHS `0x4EE00`, CHT `0x62400`, KOR `0x73200`, ITA `0x7CE00` and RUS
  `0x87400`. Each starts with 1468 = 367 × 4. CHS, CHT, KOR and RUS are
  UTF-16BE, with 12-byte slots for these labels.
- **Choosing 1/60, 1/30, 1/8.** "1/8"'s slot is 4 bytes (ASCII) or 8
  (UTF-16), too small for "1/15", so 1/15 is the choice dropped.

