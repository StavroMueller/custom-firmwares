# X2 1.1: the hidden DNG-only mode

CONFIRMED = read in code or data at the cited address. UNVERIFIED = inferred.
Addresses are main.bin offsets (= runtime).

## The setting (CONFIRMED)

- Compression is two bytes: JPEG quality `0x5FDB7EF5` (accessors
  `0x24FC10`/`0x24FC28`) and raw mode `0x5FDB012C+0x28` (`0x24FC3C`/`0x24FC54`).
- Option → value tables, 8-byte entries `[value, code]`:
  - quality `0x46E4C0`: 2, 1, 2, 1
  - raw `0x46E4E0`: 0, 0, 2, 2 (codes 0, 0, 1, 1)
- Setter `0x24FAC4`: `0x24ED50(option, table, 4)` returns entry[option].value.
- Getter `0x24FB90`: finds the option whose (quality, raw) pair matches,
  over 4 entries (`mov r0,#4` at `0x24FBB0`); with no match it returns 4.
- Reverse lookup `0x24EDE8(value, table, 4)` returns the code of the first
  entry with that value, or −1. It is used at `0x239C44`/`0x239C60` to write
  a 4-byte metadata field [raw code, quality code, 0, 0].
- Compression page `0x47E5F4`: 4 option records at `0x47F6FC` (ids
  0x48–0x4B, strings #8–#11); Shutter Volume's records follow at `0x47F76C`.

## Raw mode 1 = DNG only, implemented throughout (CONFIRMED)

Value 1 is never produced by the menu, yet the code handles it as "one raw
file, no JPEG":

- **Shot type.** `0x31113C`: mode 0 → state `0x5FDAEDE4+4` = JPEG quality;
  mode 1 or 2 → +4 = 6 (RAW), +8 = raw size `0x2C69FC` (`0x3111A4`–`0x3111D0`).
- **Single-shot save (mailbox pipeline, task 15 `0x330EB8` → `0x2E68E4` →
  `0x335FA0`).**
  - Job flag +0x40 is set only for mode 2 (`0x331F14`–`0x331F34`).
  - `0x335FA0`: +0x40 = 1 → DNG save `0x2DEE58` (`0x335FE8`). Otherwise,
    if state +4 = 6 → `0x2DF520` (`0x33601C`–`0x336034`), which is just
    `bl 0x2DEE58` (`0x2DF534`). Mode 1 therefore saves one DNG.
  - The JPEG second pass (return 0xA → `0x2C91C0(1)` → save again,
    `0x331130`–`0x331144`) is requested only when +4 = 6 **and** mode = 2
    (`0x2E9D5C`–`0x2E9D74`).
- **Continuous drive** (state +0x9C = 3, from +0xB0 = 1 or 3, `0x306DD4`;
  routes to `0x2E8094`).
  - DNG save `0x2E1D7C` skips only mode 0 (`0x2E1EC8`).
  - JPEG save `0x2E2048` returns success without saving in mode 1
    (`0x2E2064`–`0x2E2074`).
  - Bracket/burst loop `0x2E4A50`: the DNG block runs for 1 or 2
    (`0x2E4BB8`–`0x2E4BD0`); in mode 1 it skips the JPEG block
    (`0x2E4C70`–`0x2E4C78`).
  - File-count bookkeeping halves only for mode 2, two files per shot
    (`0x2E19B8`, `0x2E19F4`, `0x2E1AD0`, `0x2E3E3C`).
- **Remaining shots.** `0x2C7230(mode)`: 1 → raw size only (`0x2C6E54`);
  2 → raw + JPEG; 0 → JPEG (`0x2C7238`–`0x2C72C0`).
- **File names.** `0x24A500`: kind 0 → type `0x10000` (DNG), kind 1 → type 1
  (JPG) (`0x24A5C8`–`0x24A5D0`). The JPEG reuses the DNG's number only for
  mode 2 (`0x24A52C`–`0x24A578`), so in mode 1 each DNG gets the next number.
- **UI checks.** These treat 1 like 2 ("raw present"): `0x26D500`/`0x26D510`,
  `0x26D560`/`0x26D570`, `0x2E0D1C`/`0x2E0D2C`, `0x2FC988`/`0x2FC998`,
  `0x2E9D9C`/`0x2E9DAC`, `0x3114A8`/`0x3114B8`.
- **Strings.** #12 "DNG" and #263 "Compression: DNG" exist, translated, in
  all ten language tables (JPN `0x16400`, ENG `0x1FC00`, FRA `0x29400`, DEU
  `0x32E00`, ESP `0x3C800`, CHS `0x4EE00`, CHT `0x62400`, KOR `0x73200`, ITA
  `0x7CE00`, RUS `0x87400`, all in NDATA; CHS/CHT/KOR/RUS are UTF-16BE).

Conclusion: DNG-only was built and localised; only its menu option was
removed.

## Known cosmetic gap (CONFIRMED)

- The status line `0x28A30C`–`0x28A3B4` draws "Compression: …" (string IDs
  #259–262 from `0x473DCC`). Mode 1 gives index 4, which fails the bound
  `cmp r5,#4; bhs` and draws nothing.
- The word after the table (`0x108` = #264 "White Balance: …") belongs to
  the next table, so it must not be repointed. The line is simply blank in
  DNG mode.

## Patch: `patches_dngonly/dng-only-replaces-dng-jpg-fine.json`

| Offset | Old → new | Effect |
|---|---|---|
| `0x46E4F8` | `02 00 00 00` → `01 00 00 00` | option 3 sets raw mode 1. The entry's code stays 1, so the metadata reverse lookup returns 1 for mode 1, as for DNG+JPEG |
| `0x47F754` | `0b 00 00 00` → `0c 00 00 00` | option 3's label becomes #12 "DNG" |

Resulting options: JPG Super fine (2,0), JPG fine (1,0), DNG + JPG S. fine
(2,2), DNG (1,1). The pairs are all distinct, so the getter maps each back
correctly.

- Checks: both old bytes match main.bin. The patch applies alone, and
  together with patches 00–04 and 06–09 with no overlap (08's ranges
  0x480E80+ and 0x46FA30+ are clear); `x2upd info` passes all 3 sections.
- **Before flashing**, set Compression to anything except "DNG + JPG fine".
  A stored (1,2) matches no option after the patch: the getter returns 4,
  and the menu reads record 4 (Shutter Volume's "Off", #162) as its label.
  Capture still works; picking any option fixes it.
- Risk: low. Two data words, and a mode the firmware already implements on
  every save path read. No new code.

## Saving per shot (ESTIMATE)

- Skips the full-size JPEG encode and write. A 16 MP JPEG fine is typically
  about 4–8 MB, which is about 0.2–0.4 s at roughly 20 MB/s card speed, plus
  the encode on the JPEG block at `0xE0800000` (not timed), and about 15–25%
  less card space per shot.
- The develop pass still runs for the DNG's 720×480 preview. Whether it
  develops at full size first: UNVERIFIED.

## UNVERIFIED

- **Playback of a lone DNG.**
  - DNG is in the DCF extension table (`0x48167C`, type `0x10000`).
  - The JPG|DNG mask `0x10001` is used by a file filter (`0x2CD970`) and
    stored as a context's type mask (`0x2EBA2C`).
  - The player tracks a current file of type DNG (`0x304164`, `0x3041D4`,
    `0x304218` compare `[0x5FDADF90]` with `0x10000`).
  - The JPG/DNG pairing scanner `0x256410` reads RawDataUniqueID (0xC65D)
    from either file through `0x247E0C`.
  - Not traced: whether the player decodes and shows the DNG's IFD0 preview
    when no JPEG twin exists, or reports "No valid image to play".
- **Delete and protect of a DNG with no twin.** The pairing scanner
  tolerates a missing partner? Not traced.
- **The mode-2 second pass.** Its job builder `0x331F14` would set +0x40
  again, so how the second file becomes a JPEG isn't fully traced. Not
  needed for mode 1.

## Camera test

1. Before flashing, set Compression to "JPG fine". Flash, then pick "DNG".
2. Shoot one frame. The card should hold only `L100xxxx.DNG`, and the
   remaining-shot count should rise compared with DNG + JPG.
3. Press Play: does the image show? This is the open question.
4. Delete it from the camera, then check the card.
5. In continuous drive, shoot a burst; check one DNG per frame and the
   numbering.

## Checked by hand

- **The tables.** The Compression tables are 8-byte records per option.
  Raw mode `0x46E4E0` is (raw mode, raw present): (0,0) (0,0) (2,1) (2,1).
  The patch turns option 3's mode 2 into 1 at `0x46E4F8`.
- **The label.** The option labels at `0x47F754 − 3×28` … `0x47F754` are
  strings #8, 9, 10, 11. The patch makes option 3's label #12, "DNG".
- **Mode 1 is treated as a raw shot.** `0x3111A0` loads the raw-mode byte;
  1 → RAW shot type 6 (`cmp r0,#1; beq` at `0x3111A4`). The mode-2 path
  joins the same code.
- **Mode 1 skips the JPEG.** The JPEG second pass runs only when shot
  type = 6 and raw mode = 2 (`0x2E9D5C`–`0x2E9D70`). The continuous-drive
  JPEG save tests raw mode = 1 explicitly (`0x2E2064`–`0x2E2068`).
- **Leica wrote this on purpose.** Mode 1 is handled in several separate
  places, so this is a finished mode with only its menu entry removed.


## Checked before flashing (main session)

- **All 66 readers of the raw-mode byte** (`0x5FDB012C+0x28`) were
  classified:
  - 55 compare it with a constant (`#1` 22 times, `#2` 27 times, `#0` 6
    times), so none indexes anything.
  - The rest:
    - `0x2C7230` (remaining shots, shown from start-up) has an explicit
      `cmp r1,#1` case.
    - `0x24F484` looks it up in the Compression table, which includes 1
      after this patch.
    - `0x24FC00` compares.
    - `0x2F80C0` never reads it.
    - `0x308B6C` compares with `0x80000000`.
    - The copies at `0x5FDADF70+9`, `0x5FDB2228+6` and the profile
      struct are only written back (`0x234DF8`, `0x255D04`) or compared
      (`0x25BA00`).
- **Leica's own code uses mode 1.** At `0x21C9F4`–`0x21CA64`, in state
  `[0x5FDB00C4]` = 5, it saves the raw mode, sets it to 1, takes 5 shots,
  then restores it.
- **The patched data is only in menu code.** The table at `0x46E4E0` is
  referenced only at `0x24F89C`; the option items only from the menu
  descriptors `0x47E600` and `0x47ED08`. Neither is on the start-up or
  update path, so the INFO update still works as a way back.
- **"DNG" (#12) uses only characters already displayed** by #10/#11 in
  all 10 languages.
- **Step-1 file** (canary + this patch): exactly 2 bytes differ from the
  canary running on the camera, and the main SUM is unchanged (−1 and +1).
  All NDATA checks pass.
- **Not checked:** whether playback shows a DNG with no JPEG twin; checked
  on the camera instead.
