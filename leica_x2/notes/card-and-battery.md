# Card format, update search on exFAT, battery value (X2 firmware 1.1)

Every line was read in the code, with addresses, unless marked UNVERIFIED.

## 1. What the camera's formatter picks for a 64 GB card: exFAT (CONFIRMED)

- **One formatter.** `0xFE090` is the only dispatcher, called only from
  `0xFAB4C` in `0xFAA60`, which is reached only via `0x1D31C4`. It sends
  type < 3 to the FAT formatter `0xFD0F4` and type == 3 to the exFAT
  formatter `0xFBAD8` (`0xFE0A4`–`0xFE0DC`). The exFAT formatter writes
  "EXFAT   " into the boot sector (`0xFBD68`–`0xFBD8C`).
- **The type.** It is set in `0xFB378` (`0xFB400`–`0xFB43C`):
  - sectors ≤ `0x400000` → FAT12 or FAT16, by cluster count;
  - ≤ `0x4000000` → 2 (FAT32);
  - otherwise → 3 (exFAT).

  It is stored to the params at `0xFB734`/`0xFB738` (`ldr sb,[sp];
  str sb,[r5]`), the same params `0xFE090` reads (`0xFAAE4` → `0xFB804` →
  `0xFB7A4` → `0xFB378`).
- **The capacity unit is 512-byte sectors.** For SD cards with a version-2
  CSD (`byte & 0xC0 == 0x40`, `0x1F174`), it is (C_SIZE + 1) << 10
  (`0x1F1E0`–`0x1F1EC`), stored at `0x5FDB8E58`. It is read via `0x225F8`,
  then `0x16900`–`0x16960` into `0x5FDB8D90`, then `0x1696C`, `0x14424`
  (device `0x0B`), `0x13CF4` and `0xF988C` into `0xFAA60`. (Device `0x3C`
  also returns bytes >> 9.)
- **So a 64 GB card** (about 1.2 × 10⁸ sectors > `0x4000000`) is formatted
  exFAT.

## 2. Update search on exFAT: the file is found (CONFIRMED, except the last open step)

- **The search reads a library-built list, not raw sectors.** `0x3284DC`
  walks 16-byte records (`add r3,r3,#0x10`, `0x328718`), built by
  `0x1D66D0` → `0x1F7C5C(0x5FDF46B4, buf, 10000, 0, 0)` (`0x1D678C`).
- **On exFAT it uses the exFAT lister.** `0x1F7C5C` uses
  `[volinfo+0x30]`; == 3 → `0x20B524`. Mount sets 3 only after the boot
  sector's FS name equals "EXFAT   " (strncmp at `0x202044`; `mov r0,#3;
  str r0,[r4,#0x30]` at `0x202234`–`0x202238`). The FAT path sets 2
  (`0x2028A4`).
- **The record writer.** `0x20B524` with mode 0 (`r1 = 0` from `0x1F7D04`;
  jump table at `0x20B6FC`, bytes 3,11,16,21,26,31,39,64×6,47; mode 0 →
  `0x20B70C`) calls `0x20D8E8`. That copies entry bytes 0–7 (name), 8–10
  (extension), 11 (attribute) and 4 position bytes into the 16-byte
  record. Directories are skipped in mode 0 (`0x20B664`–`0x20B69C`).
- **The entry.** `0x20B418` stops at exFAT File entries (`cmp #0x85`,
  `0x20B490`) and calls `0x20C840`. `0x20C61C` reads the File (`0x85`,
  `0x20C668`) and Stream (`0xC0`, `0x20C6E0`) entries, then the name
  entries (`0x20C798`–`0x20C830`; no explicit `0xC1` check seen:
  UNVERIFIED detail).
- **The UTF-16 name becomes ASCII.** `0x20FBFC` → `0x211D38` →
  `0x211C8C`, at most 12 characters, through the callback at `0x504EC024`
  = `0x211AA4` (≤ `0x7F` copied as-is, otherwise −1). Its only pool
  reference is the load at `0x211DAC`.
- **The 8.3 name is synthesised** (`0x20C934`–`0x20C9B8`): if the exFAT
  name length (stream byte 3, `[sp+0x2F]`) ≤ 12, `0x20136C` builds an 8.3
  name into the entry (`ctx+0x220`). The name is zeroed only if that
  returns 2, or the name is longer than 12.
- **`0x20136C` on "X2-1_100.upd":**
  - No character is in the illegal bitmap (`0x458210`, checked per
    character).
  - The extension check string `0x45820C` is " ".
  - a–z → & `0x5F` (`0x2016E4`, `0x201924`): `upd` → `UPD`, NT case flag
    `0x10`.
  - Digits, `-` and `_` go through `0x504EBA80` = `0x1D7E40` (uppercases
    a–z, else returns the character).
  - Base exactly 8 characters, extension 3: not lossy.
  - Returns 0 (`0x201A34`).

  The codepage pointers `0x504EBA78`/`7C`/`80` are written only by
  `0x1D8204` (codepage 0) with these same defaults; codepages 1–3 return −1.
- **The match.** The record holds `X2-1_100`, `UPD`, a file attribute
  (`0x20F9C8` passes the exFAT low attribute byte). `0x3284DC`'s mask
  (flags 3 → first 3 bytes) matches "X2-", and the extension "UPD"
  (`0x328684`–`0x3286C8`). **Found.**
- **The open.** `0x329CAC(0x2C, rec, 0)` → `0x329C58` copies 16 bytes to
  `0x5FDB1930` → `0x328C40` → `0x32893C` → `0x1D4438`. That compares the
  11 name bytes against the same in-memory list (`0x1D4514`–`0x1D4540`),
  copies the entry's position bytes (`0x1D454C`–`0x1D455C`), then calls
  `0x1D4688`. **`0x1D4688` opening from those positions on exFAT:
  UNVERIFIED.**
- **A name over 12 characters is never found on exFAT** (e.g. "X2-1_100
  (1).upd"): its 8.3 name is zeroed (`0x20C934`–`0x20C9B0`).

## 3. Battery value `[0x5FDAEDE4+0x44]`: fixed steps, not a percentage (CONFIRMED)

- **Where it comes from.** `0x219B18` sends sub-CPU command {3, `0x0A`}
  through `0x21935C` → `0x1B0988`, and reads reply byte `[sp+4]`. That the
  reply lands there is consistent with the code (`0x219B4C`, `0x219B78`);
  the internals of `0x1B0988` were not decoded.
- **The mapping.** Index = byte & 7 (`0x219B78`–`0x219B84`). Jump table at
  `0x219B94` = 1,5,9,13,17,21,25,29 → `0x219B98` + 4·n:

  | Index | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
  |---|---|---|---|---|---|---|---|---|
  | Value | 100 | 80 | 65 | 50 | 25 | 5 | 2 | 100 |

  (`0x219B9C`–`0x219C14`). Then `0x320CAC` returns it unchanged, and it is
  stored back (`0x219C2C`–`0x219C34`). These are the only stores to `+0x44`.
- **The gates.**
  - Update menu (`0x235E10`): `cmp #0x32; ble` → passes for 100, 80 and 65
    (index 0, 1, 2, 7).
  - Flashing (`0x269254`): `cmp #0x50; bge` → passes for 100 and 80
    (index 0, 1, 7).
- **Bits 4–6 of the same byte** == `0x10` set `[+0x8D]` = 1
  (`0x219B4C`–`0x219B74`); meaning UNVERIFIED.
- **The icon.** The level thresholds at `0x2E7F04` (> 80 → 7, > 65 → 6,
  > 50 → 5, > 25 → 4, > 5 → 3, > 2 → 2, else 1) sit in `0x2E7EEC`, a
  per-level 0x24-byte settings get/set, not the icon drawing. **Which
  notch shows which value: UNVERIFIED (not found).**

## 4. `[0x5FDAEDE4+0x48]`: always 0 (CONFIRMED)

The only store is `0x219C20`: `str r0` from `bl 0x31A16C`, which is
`mov r0,#0; bx lr`. So the exemption at `0x269240` never applies; flashing
always needs a value ≥ 80.

## Checked by hand (main session)

- **The battery reading takes a few fixed values.** `0x219B78` takes the
  sub-processor's level byte & 7, and a jump table (`0x219B88`–`0x219B90`)
  stores one fixed value in `+0x44`. The stores read are 100 (`0x219B9C`),
  80, 65, 50, 25, 5 and 2 (`0x219BFC`). So the "> 50" update check passes
  only at 100, 80 or 65. Which icon notch shows which value: UNVERIFIED.
- **The `+0x48` exemption never applies.** Its source `0x31A16C` is
  `mov r0,#0; bx lr`.
- **The exFAT name path:** `0x20C934` checks the name length ≤ 12
  (`cmp r7,#0xC; ble 0x20C9C0`). The rest of the short-name building is
  from the investigator, not redone by hand.

