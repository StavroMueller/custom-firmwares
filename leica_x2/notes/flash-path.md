# Leica X2 1.1: firmware update write path (decoded)

main.bin, loads at 0. "CONFIRMED" = the instructions cited were read and
their branches, literals and jump tables were decoded. Anything else is
marked UNVERIFIED.

## 0. Two prompt paths exist

**A. INFO at power-on (Leica's procedure). CONFIRMED.**
- The card-mount path calls `0x2AB848`. When it sets boot mode 1, it sends
  sub-CPU message 0xF5 (`0x2AB97C`) and calls `0x2C2F4C(0)` (`0x2AB984`).
- `0x2C2F4C` with any state other than 0x18 sets state
  `[0x5FDAEDE4+0x6C]` = 0x18 (`0x2C2FB0`) and byte `[+0x8A]` = 1
  (`0x2C2F90`), draws (`0x2730DC`, `0x2730B4`) and returns. **Nothing is
  written.**
- The update screen is `0x26E1E0` case 1. The jump table at `0x26E23C`
  gives byte 11 → `0x26E26C`. It draws "FIRMWARE VERSION" (`0x26E32C`) and
  "YES / NO" (`0x26E2AC`, `0x26E2CC`, `0x26E2EC`).
  - It highlights YES (attribute 0x1421) only when `[+0x8A]` == 0, and NO
    otherwise (`0x26E27C`–`0x26E294`).
  - Entry sets `[+0x8A]` = 1, so **NO is preselected**.
  - This screen uses built-in strings from main (`0x47245C` "YES",
    `0x472462` "NO", `0x472490`), not NDATA #281/#319.
- **Events in state 0x18** (`0x2C2FB8`–`0x2C2FCC`):
  - 0xCB47 or 0xCB48: `[+0x8A] ^= 1` (`0x2C325C`–`0x2C3268`) and a
    redraw. The selection toggles.
  - 0xCB49 with `[+0x8A]` != 0 (NO): the cancel path `0x2C3100`. State goes
    to 1 (`0x2C3198`) and normal operation resumes (`0x2C4524`,
    `0x2A5110`, `0x2A1A28`, …). The cancel path calls no flash writer.
  - 0xCB49 with `[+0x8A]` == 0 (YES) and boot mode 1 (`0x2C30C0`–
    `0x2C30E4`): `0x26E1E0(2)` ("EXCHANGING"), the header check
    `0x221F9C(0)`, then `0x221D68(0)`, the load and write. If that fails:
    `0x26E1E0(3)` ("BAD FIRMWARE").
  - Other events: nothing.
- Which physical keys send 0xCB47/48/49 is not decoded. On the camera
  (user, 2026-12-02), **down** moves NO → YES and the **centre (MENU/SET)**
  button confirms. The screen code has the text "PRESS MENU/SET KEY"
  (`0x472504`).
- **Blind recovery** (screen dark): put a known-good `.upd` on the card, hold
  INFO at power-on for a few seconds, press **down once**, then **centre**,
  and wait for the restart. The selection logic doesn't depend on the
  display: NO is set at entry (`0x2C2F90`), each 0xCB47/0xCB48 toggles it
  (`0x2C325C`), and 0xCB49 confirms (`0x2C2FD4`). Press down only once: a
  second press toggles back to NO, which is the safe outcome.
- **Battery on this path:** only `0x2AB848`'s gate, `0x235DE0(0)`: reading
  > 50 (`0x235E10`). This path has **no** ≥ 80 check.

**B. The "mfFWUpdate" menu form. CONFIRMED.**
- Descriptor `0x47F104` (name "mfFWUpdate" at `0x47F66C`, 2 items at
  `0x47F0CC`: [0] = #320 "No", [1] = #321 "Yes").
- Key handler `0x3FC2D4`: on key 0x11 with item index 1 selected
  (`[[r6+0x6C]+0x18]` == 1, `0x3FC360`–`0x3FC36C`) it runs `0x326CA4` →
  `0x253EB4` (rechecks every gate in `0x2AB848`), then `0x326CB0` →
  `0x253EF0`. In mode 1 that runs the header check and `0x221D68(0)`
  (`0x253F34`–`0x253F4C`).
- Otherwise ("No") it calls `0x326CC8`, which is `bx lr`, then closes the
  form (`0x323D30`). No flash writer is reachable.
- The result screen `0x3FC628`: on failure (< 0) it shows #308 "Update
  failed" (0x134) and #283 "Please restart Camera now!" (0x11B).

**C. A prompt-less power-on path, `0x2690D0`.**
- It is called with the power-on message (`0x21FE58`/`0x21FE60`). Its
  write branch needs `[0x5FDAFE98+0x155]` == 3, message byte 2 == 1,
  message byte 3 == 8 (`0x2691A0`), a sub-CPU query result of −2
  (`0x2691E0`) and a valid header (`0x2691F0`).
- Then, unless `[+0x48]` != 0, a battery reading ≥ 80, else "BATTERY LOW"
  and an endless loop (`0x269254`–`0x269270`). Then "FIRM UP" and
  `0x221D68(0)`. On failure: "FIRM UP ERR" and an endless loop
  (`0x2692B4`–`0x2692C8`).
- Power-on cases 2, 3 and 9 store byte 2 = 1 and byte 3 = 8 (jump table at
  `0x31C42C`; bodies `0x31C478`, `0x31C4A4`, `0x31C4C4`). Case 10 (INFO,
  bit 0x400) stores byte 3 = 0xA (`0x31C55C`), so **INFO does not take
  this path**.
- Which user actions give cases 2, 3 and 9, and the other two conditions,
  are UNVERIFIED.

## 1. Load and verify: `0x221D68(0)`. CONFIRMED.

1. **Find and read the file.** It finds the file (`0x221D10`), opens it
   (`0x329CAC`), gets the size (`0x3288EC`) and reads the whole file into
   RAM at `0x4127500C` (`0x329EAC`, `0x221E28`). Card reads only.
2. **Parse and verify `0x221980`** (returns −1 unless every check passes;
   the result is `[sp+0xC]`, set to 0 only at `0x221CE0`):
   - **Main section:** reads `LENGTH=` and `SUM=`, using the strings
     `0x4589A0` and `0x458998` ("SUM=" exists; it's 4 bytes, so short
     string scans miss it). It sums the main body's bytes
     (`0x221A50`–`0x221A68`) and fails on a mismatch (`0x221A74`).
   - **`LOADADDRESS=`:** if absent, mode flag `[0x5FDFBD20]` = 1 and load
     address 0x20000 (`0x221AB4`). If present it must be 0, else failure
     (`0x221AE0`–`0x221AE8`).
   - **Sections** named in the main header, from the table at `0x458940`:
     NPROG/NPG (type 0), NDATA/ND1 (type 1), NLIPI/NPI (type 2). It finds
     each in turn, checks its name prefix, reads `LENGTH=`, and if `SUM=`
     is present sums its bytes and fails on a mismatch
     (`0x221C4C`–`0x221C80`).
3. **Size check:** the file size must equal main length + 0x60 + each
   section's (length + 0x60) (`0x221EB0`–`0x221ECC`, `0x2217F0`), else −1.
4. **Nothing has been written before this point.** A bad SUM, length or
   size returns −1 here.

## 2. NDATA, NLIPI and the main write. CONFIRMED.

**Order inside `0x221D68`:** 1) section writes `0x221860`
(`0x221EDC`); 2) the NLIPI step `0x2218D4` (`0x221EEC`); 3) store the main
pointer, length and load address in `0x41275008`/`0x41275000`/`0x41275004`
(`0x221EF8`–`0x221F0C`); 4) the sub-CPU flag `0x22242C`; 5) the main write
`0x210F28` → `0x210D2C`; 6) the status check.

**The results of `0x221860` and `0x2218D4` are ignored.** `cmp r1,#1` at
`0x221EE4` and `0x221EF4` is followed by no conditional instruction, so a
failed or skipped NDATA write does not stop the update or show an error.

**NDATA (type 1)**, `0x2216BC` (`0x221740`–`0x2217C4`):
- Sector count = len/512 + 1, which must be 1..0xF00.
- `0x265A90`: header halfword 1 != 0xFFFF (`0x264BC8`); reads the
  installed NDATA sector (`0x264CB0(1)` → `0x32F52C(0x3000, 1,
  0x4FA92800)`) and compares the first 0x200 bytes. Either result
  proceeds; only 0 aborts.
- `0x265B0C` → `0x265790`: **the NDATA internal checksum.** The 32-bit
  word sum of NDATA sectors 0–9, skipping the word at offset 0x1FC, plus
  every data range listed in up to 10 directory entries (entry k: start
  = halfword at k·0x200+4, count = halfword at k·0x200+6; range =
  (start − 0x20)·0x200, count·0x200 bytes) must equal the word at 0x1FC.
  **If not, it returns 0 before any write.**
  - Recomputed on stock 1.1 NDATA: computed = stored = 0xFF2E33B9.
  - Entries: (0x2A, 15) → 0x1400–0x3200; (0x39, 15) → 0x3200–0x5000;
    (0x48, 15) → 0x5000–0x6E00; (0x57, 1052) → 0x6E00–0x8A600.
- `0x265B34` → `0x32F4B8(0x3000, count, ptr)`: the write.
  `0x32F014(8)` → volume table entry 0 at `0x4F32F4` {key 8, **partition
  0x69**, 0, 0x3000}, then XSR write `0x1D2DE8(0x69, 0x3000, …)`. No
  read-back here. It writes count = len/512 + 1 sectors, i.e. 512 bytes
  beyond NDATA's end (566,784 = 1107·512), from the following RAM bytes;
  stock behaves the same.
- `0x265B5C` → `0x265890`: re-reads NDATA from flash and recomputes the
  checksum (post-write verify). Its result is also ignored by
  `0x221D68`.

**NLIPI (type 2):** nothing is written (`0x2217D8` returns 1).
`0x2218D4` checks the magic "0ILN" (0x4E4C4930, `0x221938`) and stores
word2 − word1 (0x0060000C − 0xC = 0x600000) in `0x5FDFBCAC` (`0x210954`),
the program area size.

**Main program, `0x210D2C`:**
- **Partition.** `0x210F28` picks mode 1 (partition 0x66) only if the load
  address is below 0x20000; the default 0x20000 gives **partition 0x69**
  (`0x210F34`–`0x210F48`, `0x210D58`–`0x210D70`). The X2 headers have no
  `LOADADDRESS=`, so 0x69. Whether 0x66 is a boot loader is UNVERIFIED.
- **Capacity.** It gets the partition info through XSR (`0x1D2D80`,
  `0x1D29A4`, `0x1D2D54`, `0x1D2F88`, `0x1D2E94`). It sizes the area from
  `0x5FDFBCAC` via `0x210A70`, which writes the record's max-size field
  with a verified write. It fails if the needed sectors exceed the
  capacity (`0x210EE0`).
- **Writing**, `0x210BEC`:
  1. Read the **update record**, partition 0x65 sector 0, into
     `0x4FD58400` (`0x1D2DAC`). Initialise it if its magic is not "0IPI"
     (0x49504930; `0x21175C` zeroes 0x38 bytes, sets the magic and byte
     0xB = 1).
  2. **record+0xC = 0x0BADC0DE** (in progress); write the record
     (`0x21096C`).
  3. Write the image to partition 0x69 at start sector `[record+0x24]`
     (`0x21096C`). This is the same place as the old image: **in place,
     no second copy**.
  4. record+0x28 = length, record+0x34 = 1 (valid), record+0xC = 0; write
     the record.
- **`0x21096C` = write, then read back and compare every word**: XSR write
  `0x1D2DE8`, then reads in chunks of up to 8 sectors into `0x4FD58C00`
  and compares (`0x2109D0`–`0x210A44`). A mismatch is an error.
- **Status** `0x5FDFBCA8` (RAM): 0x0BADC0DE before the image write
  (`0x210EE8`), 0x10211021 after success (`0x210F0C`).
- **The caller decides** (`0x221F38`–`0x221F90`): 0 or 0x10211021 is
  success. Anything else is error 0x171 (`0x267730`), return −1 → "BAD
  FIRMWARE" (path A) or "Update failed" (B).
  - So if `0x210D2C` fails **before** setting 0x0BADC0DE (XSR open or info
    error, too big), the status stays 0 and the update reports **success
    without writing main**. Not a brick: nothing was written.
- **The sub-CPU flag.** `0x22242C` sets bit 0x40000000 in sub-CPU
  register 2 (`0x315E5C(2)` | 0x40000000 → `0x312CFC(v, 2)`) before the
  main write. `0x222394` clears it after success (`0x2223AC`–`0x2223C4`).
  What the sub-CPU does with it, and whether it survives power loss, is
  UNVERIFIED.

**Which partitions code can write.** Every caller of the XSR write
`0x1D2DE8`: `0x21096C` (partitions 0x65, 0x66, 0x69), `0x32F4B8`
(volume key 8 → 0x69), `0x32F178` (volume keys 0–7 → 0x68, 0x67, 0x6C:
settings and adjustment data, from `0x2672B4`/`0x32F204`/`0x32F2C8`), and
`0x211030` (by ID → 0x67/0x68/0x69/0x6C/0x6B; no callers or pointers).
**No other partition is written by main.** Partition 0x66 is written only
when the header has `LOADADDRESS=0`.

## 3. Who reads the record, and power loss

- **Main never reads record+0xC or the 0IPI record at boot.** The only
  users of 0x0BADC0DE and 0x49504930 are the writers listed above
  (`0x210A70`, `0x210B3C`, `0x210BEC`, `0x210D2C`, `0x21163C`). So the
  **boot loader** must consume them. That code is not in the `.upd`, so
  how it handles them is UNVERIFIED.
- **Power-loss phases:**
  - **P0, before `0x221860`:** only card reads. Safe.
  - **P1, during the NDATA write** (partition 0x69, sectors 0x3000+, no
    in-progress marker): NDATA partly old, partly new. Main and the record
    are untouched, so the camera should still start main (UNVERIFIED
    without the loader).
    - Boot checks NDATA only by its header: `0x264C10` → `0x264CB0` (10
      tries) → `0x264BC8` (halfword 1 != 0xFFFF). The full checksum
      `0x265790` is used only by the update path (its only caller is
      `0x265B0C` ← `0x2216BC`).
    - The INFO update screen uses built-in strings from main, not NDATA. A
      retry should therefore remain possible (UNVERIFIED: `0x274458`'s
      font source).
    - **For the current canary, P1 doesn't happen:** its NDATA fails the
      internal checksum, so it is never written (§4).
  - **P2, after the 0x0BADC0DE record write, during the main write:** the
    main image is partly overwritten in place and the record says in
    progress. Recovery depends on the loader (UNVERIFIED). **The real
    brick risk, and the same as any official Leica update.**
  - **P3, main written, record not yet finalised:** the image is complete
    and verified, the marker is still set. Depends on the loader
    (UNVERIFIED).
  - **P4:** done.

## 4. The canary's own risk

- **Main section:** byte-identical to stock (only NDATA and its header's
  SUM digits differ, 10 bytes). So the main write puts back the same
  bytes: same partition, same length, verified.
- **NDATA:** the outer byte SUM is right, so the file passes `0x221980`.
  **But the NDATA internal checksum at NDATA+0x1FC is not updated by
  x2upd.** Recomputed on the canary NDATA: 0xA90B11B0 against the stored
  0xFF2E33B9. **Mismatch.** The canary's change (NDATA 0x20984) lies inside
  entry 3's range (0x6E00–0x8A600).
  - So `0x265B0C` returns 0, `0x2216BC` returns 0 **before** `0x265B34`,
    and **NDATA is not written**. `0x221D68` ignores this and goes on to
    rewrite main.
  - **Net effect of flashing the canary today:** the update reports
    success, main is rewritten with identical bytes, NDATA is unchanged,
    and the label still reads "Firmware Version". It proves nothing, and
    it still takes the main-write brick risk (P2/P3) for no benefit.
- **The fix, before any NDATA patch is flashed:** after changing NDATA
  bytes, recompute the word sum above and store it at NDATA+0x1FC. Then
  rebuild the outer SUM. This applies to every patch touching NDATA
  (00-canary, 11, 11b, 09b strings). With the checksum fixed, the NDATA
  bytes are written by `0x32F4B8` and re-verified by `0x265890`.
- **Boot validation of NDATA content:** only `0x264BC8` (header halfword 1
  != 0xFFFF) runs at boot. The string change sits in the string table
  (offsets unchanged, same length), and nothing at boot checksums it.
  "NO FONT" (`0x27136C`) depends on `0x265F1C`; "FONT ERR." (`0x271460`)
  depends on per-glyph data in `0x2712B8`. These are text-drawing paths,
  not affected by a string change (glyph data untouched).

## 5. Main or boot loader?

**Main does the flashing itself:** the NDATA write `0x32F4B8` and the main
image `0x210BEC` with read-back verify, while running from RAM. There is
no hand-off to a loader for writing. The loader's part is UNVERIFIED: it
loads partition 0x69 per the record, and how it handles 0x0BADC0DE is
unknown.

## 6. Correction to earlier notes

"Flashing needs a battery reading ≥ 80" is true **only for path C**
(`0x2690D0`). Leica's INFO procedure is path A, which checks only the
> 50 gate in `0x2AB848` before writing. Leica's guide still asks for a
full battery. The ≥ 80 "BATTERY LOW" screen is not on path A.

## Checked by hand (main session)

- **The NDATA internal checksum** (`0x265790`) was transcribed and run on
  real files:
  - stock NDATA: computed and stored `0xFF2E33B9` (match);
  - the first canary: computed `0xA90B11B0` against stored `0xFF2E33B9`
    (mismatch).
  The ranges it sums are `0x1400`–`0x3200`, `0x3200`–`0x5000`,
  `0x5000`–`0x6E00` and `0x6E00`–`0x8A600`, after the `0x1400`-byte
  directory, leaving out the stored word at `0x1FC`. `x2upd` now
  recomputes it (`x2upd/ndata.py`), and `info` flags a mismatch.
- **A mismatch skips the NDATA write.** `0x22177C` calls the check wrapper
  `0x265B0C`; anything but 1 returns 0 before the NDATA write
  (`bl 0x265B34` at `0x22179C`).
- **The update carries on anyway.** At `0x221EDC` it calls `0x221860`,
  then `cmp r1,#1` with no branch before the next call (`0x2218D4`). So a
  skipped NDATA still ends in success.
- **Section SUMs are checked before any write.** `0x221A40`–`0x221A74`
  byte-sums each section; a mismatch branches to the error path
  `0x221CE4`.
- **"No" is pre-selected.** The prompt opens with the selection byte
  `[0x5FDAEDE4+0x8A]` = 1 (`0x2C2F88`–`0x2C2F90`). Confirm reads it at
  `0x2C2FD4`: if non-zero → cancel (`0x2C3100`). Only 0 (YES, after
  toggling with `eor #1` at `0x2C3264`) reaches the load and write
  (`0x2C30D0`–`0x2C30E4`).
- **The INFO path** goes from the confirm straight to `0x221F9C` →
  `0x221D68`, with no battery check in between. Its only battery check is
  the one in `0x2AB848` (reading > 50).
- **Not redone by hand:** that no flash writer is reachable from the cancel
  path (the investigator's call-graph search), and the details of the main
  image write (update record `0x0BADC0DE`, read-back compare at
  `0x21096C`).


## The start-up font check that blanked the menus

Found after the first canary (only the whole-NDATA checksum fixed)
flashed, and the camera then drew every text as "NO FONT". All of this was
read in code and checked against the real files.

- **The text drawer checks a flag first.** `0x2712B8` draws "NO NAND" if
  `0x264C10()` is 0, and "NO FONT" if `0x265F1C()` (the byte
  `0x5FDFE120`) is 0. Both messages go through the built-in drawer
  `0x274458`, which doesn't use NDATA fonts.
- **Start-up sets that flag** in `0x264DC0`–`0x264F08`:
  1. For each language in the table at `0x4FA92804`, read 2 sectors into
     `0x4FA52800` and match the language from the text at buffer+0x200
     (`0x265318`).
  2. Read the rest of the block (`0x32F52C`).
  3. Validate it with `0x2653F4`; only a 1 leads to `0x265BB0`, which sets
     the flag (`0x265F10`). On failure, `0x265BB0` is called with 0 and
     clears it (`0x265BDC`).
- **`0x2653F4` is a per-block byte sum.** It sums `[blk, blk+0x1FC)` and
  `[blk+0x200, blk+size)`, with size = `(u16 at +6) × 512 + 512`, and
  compares with the u32 at `blk+0x1FC`. Equal → 1; anything else,
  including a stored 0, → 0 (`0x265774`–`0x265784`).
- **On the real files:**
  - all 10 stock blocks (`0x6E00`, `0x18000`, `0x21800`, `0x2B200`,
    `0x34C00`, `0x3E600`, `0x50800`, `0x63E00`, `0x75200`, `0x7EC00`)
    match their stored sums;
  - the first canary's English block computed `0x5456ED` against stored
    `0x545791`.
- **The fix.** `x2upd` sets every block's sum, then the whole-NDATA sum
  (`x2upd/ndata.py`), and `info` reports a bad block as "NO FONT".
- **The update screen** (`0x26E1E0`) draws all its text, "FIRMWARE
  VERSION", "YES / NO" and "EXCHANGING", with `0x274458` (20 calls, none to
  `0x2712B8`). So the update prompt shows even when the fonts don't.
- **Characters.** No stock English string uses "(" or ")", so the canary
  label became "Firmware - Cajun", using only characters found in stock
  English strings. Patches that put new text into other languages (09b,
  11, 11b) need the same check for each language before flashing.
