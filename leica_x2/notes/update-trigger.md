# What starts a firmware update (traced in code)

Firmware 1.1 main program. Every line below was read in the code unless
it says UNVERIFIED.

## Requirements, all checked by `0x2AB848` before update mode

1. **Card state OK:** `0x24850C()` returns 0.
2. **An update file is found.** `0x221D10` searches with "X2-0_000UPD",
   flags `0x13`, through `0x3284DC`:
   - Only the first 3 name bytes are compared ("X2-"); flag `0x10` adds
     the extension "UPD".
   - Directories are skipped, and the first matching entry in the card's
     root wins.
   - So `X2-1_100.upd` matches, and no other `X2-*.UPD` should sit in the
     root.
3. **The header is valid** (`0x221F9C`):
   - It starts with `LENGTH=`.
   - It has the "SG" model field.
   - Six characters from the header equal the constant "SG5H3"
     (`0x4589CC`, strncmp at `0x2222C8`): a model check.
   - `DVR=` is at most 10 characters (`0x22236C`).
   - **No version comparison:** the DVR value at `0x5FDB7ECF` is only
     parsed and copied for display. An equal version (1.100 on 1.100) is
     accepted.
4. **Battery:** `0x235DE0(0)` needs the battery reading
   `[0x5FDAEDE4+0x44]` > 50 (`0x235E10`). The unit of the reading is
   UNVERIFIED: the thresholds look like percentages, but nothing read
   proves it. The camera's levels (`0x2E7F04`): > 80 → 7, > 65 → 6,
   > 50 → 5, > 25 → 4, > 5 → 3. Which icon notch shows which level isn't
   traced.
5. **The update flag `0x5FE1384C` is set.** If not, `0x31806C` runs and it
   returns −1 **silently**.

## The update flag

- **Set** only in the power-on handler `0x31BBE4`, case 10, at
  `0x31C56C`–`0x31C574`. Case 10 is chosen at `0x31C188`–`0x31C198` when
  `0x3133E0(9)` is non-zero. Further conditions are in the trigger notes
  (power-on reason `0x0F`/`0x4F`, `0x3209E0() != 1`, …).
- **`0x3133E0(k)` reads the sub-processor's command 3/3 word**
  (`0x311938`) and tests one bit (`0x31341C`–`0x313494`): k=8 → `0x1000`,
  **k=9 → `0x400`**, k=10 → `0x20`, k=11 → `0x40`. Case 10 also requires
  bit `0x1000` clear.
- **It is kept live.** Case 10 sets `0x5FE1384D` = 1, which makes
  `0x312BB0` rewrite the flag as `(word >> 10) & 0xFF` (`0x312C28`–
  `0x312C78`). `0x312BB0` is called from 60+ places, including the
  card-mount handler (`0x2AF3A0`, `0x2AF418`) next to its update check
  (`0x2AF530`) and the failure branch's `0x31807C`. **So the button must
  still be held when the card is checked;** releasing it earlier clears
  the flag.

## Not provable from this file

**Which physical button sets bit `0x400`.** The bits are packed by the
8-bit sub-processor, whose firmware is not in the `.upd`. The main program
has no table from these bits to button names; the factory key table
(`0x47A804`) uses event codes.

## Leica's guide

Read from the English "Installation Guide for Leica X2 Firmware Update 1.1",
supplied by the user:
1. Fully charge the battery. The guide: "If the battery is not fully
   charged, the update menu will not be displayed."
2. Format the card in the camera.
3. Put `X2-1_100.upd` in the card's root.
4. With the camera off, insert the battery and the card.
5. Switch on with the main switch while holding down INFO.
6. Confirm the update.
7. Restart when told to.
8. Format the card again.

So INFO is the button (bit `0x400`). This matches the code: the update
menu needs a battery reading above 50 (`0x235DE0` argument 0, decoded from
its jump table at `0x235E08`: bytes 1, 5, 9, 13, 17, 21 →
`0x235E10`/`20`/`30`/`40`/`50`/`60`). Flashing needs 80 or more. Which
icon notch shows which reading is not traced.

The guide also says updating is unnecessary if 1.1 is installed. The code
has no version check, so that's advice, not a block.

## Correction: the 80 check is not on the INFO path

The section below decodes correctly, but `0x269200`–`0x26928C` belongs to
a different, prompt-less power-on path (see `flash-path.md`). The INFO
path checks the battery only in `0x2AB848`, needing a reading above 50,
which is one of the fixed values 100, 80 or 65 (`card-and-battery.md`).

## The flashing step on the other path: battery at 80 or more

Just before loading the firmware (`bl 0x221D68` at `0x26928C`), the update
screen code checks:

- **If `[0x5FDAEDE4+0x48]` == 0 and the battery reading < 80**
  (`0x269240`–`0x269258`): it draws "BATTERY LOW" (`0x47233C`) and stops in
  an endless loop (`b 0x269270`). **Nothing is written.**
- **Otherwise:** it draws "FIRM UP" (`0x472334`) and loads the firmware.

So the update itself needs the top battery level (above 80), unless
`+0x48` is non-zero. What `+0x48` means (external power?) is UNVERIFIED.

