# DNG metadata: Artist, Copyright, BaselineExposure, ForwardMatrix, NoiseProfile

CONFIRMED = read in code or data; UNVERIFIED = inferred. Offsets are main.bin.

## How the DNG writer picks its tags (CONFIRMED)

- **Catalogue records** are 16 bytes: `[type<<16 | tag][count][storage ptr][slot]`.
  - The 4th word is the callback slot. It equals the array position except
    raw positions 0x8C/0x8D (OpcodeList3 → slot 0x8E, RawDataUniqueID → 0x8F).
  - This corrects the `[idx][tt][cnt][ptr]` reading in black-level.md. The
    slot numbers come out the same either way.
- **Catalogue locations.**
  - IFD0: header 0x4F3394 (0xA2 records at 0x4F33A4), plus a pointer list
    0x4F3DC4 (SubIFDs 0x14A, ExifIFD 0x8769, 0xC634).
  - Raw SubIFD: 0x4F4434 (0x90 records).
  - EXIF: 0x4F3E14 (55 records).
- **Registration** is in function 0x23EE58: slot array base `r3`; IFD0 at
  r3 + 4·slot, raw at r3 + 0x288 + 4·slot, EXIF at r3 + 0x4C8 + 4·slot.
  - The DNG path (r0 ≠ 0, [r1+8] = 2) registers IFD0 at 0x23EFA8–0x23F128.
    That is 33 tags, which plus SubIFDs and ExifIFD are exactly the 35 IFD0
    tags of the real DNG.
  - It registers the raw SubIFD at 0x240214–0x240384: 24 tags, exactly the
    real raw IFD.
- **Unregistered tags are not written**, confirmed by those two exact
  matches.
- **Wrapper pattern** (e.g. 0x242198 BaselineSharpness):
  `bl 0x34E0D4(rec,0,0)` clears the storage by type, a check of `[rec+8]` and
  `[rec+4]`, then the handler writes the value into `[rec+8]`
  (0x236EA0 writes 1/1). Returns 0, or −0x43 if there's no storage.
- **The writer emits tags in tag order.**
  - The raw catalogue has OpcodeList3 (0xC74E) at position/slot before
    RawDataUniqueID (0xC65D). The real DNG lists 0xC65D first.
  - The pointer tags 0x14A/0x8769 come from a separate list and land in
    tag order too.
  - So adding Copyright (catalogue position 0x49, out of tag order) is safe
    for ordering. The sort itself wasn't located (UNVERIFIED mechanism,
    CONFIRMED effect).
- **The type sizes** (0x34E494) and the clear (0x34E0D4) handle types 1–12,
  including DOUBLE = 8 bytes. (FLOAT is also sized 8, a Leica quirk; not
  used here.)

## The wanted tags

| Tag | Catalogue | Storage | Registered today |
|---|---|---|---|
| Artist 0x13B | IFD0 pos/slot 0x27, ASCII × 20 | 0x5FE15F24, 20 B | no (DNG path) |
| Copyright 0x8298 | IFD0 0x49, ASCII × 20 | 0x5FE16064, 20 B | no |
| BaselineExposure 0xC62A | IFD0 0x7F, SRATIONAL × 1 | 0x5FE16420, 8 B | no |
| ForwardMatrix1/2 0xC714/5 | IFD0 0x9C/0x9D, SRATIONAL × 9 | 0x5FE1663C / 0x5FE16684, 72 B each | no |
| NoiseProfile 0xC761 | **not in any catalogue** | — | — |

- Only the catalogue records point at these storages; nothing else in main
  does.
- Another path (r0 = 0, probably JPEG; UNVERIFIED) registers the generic
  wrapper 0x34DA30 on Artist and Copyright.
- **NoiseProfile:** the raw catalogue's position 0x74 (LinearizationTable
  0xC618, SHORT × 256, 512 B at 0x5FE18388) is unregistered in every
  decoded path. No code word holds 0xC618, its record or its storage. It
  becomes NoiseProfile, DOUBLE × 2 (one (S,O) pair for all planes, allowed
  by the spec), with the slot unchanged.
- That NoiseProfile belongs in the raw IFD is from memory of the DNG 1.3
  spec (UNVERIFIED here).

## The shot's ISO at write time (CONFIRMED)

- The EXIF ISO wrapper is 0x243E40 (EXIF slot 4, registered at
  0x23F61C/0x23F864). Its handler 0x237730 → 0x238254 takes ISO =
  `[[0x5FDFC560] + 8]` when `[0x5FDFBE18] = 0`; another source is used if it
  isn't.
- The NoiseProfile code reads the same `[[0x5FDFC560] + 8]` (100 if the
  pointer is 0). That this is the plain ISO number (12500) is LIKELY, since
  EXIF ISO is written from it.

## Design

- **Where the code lives.** Block B from 0x93400; the full build (all tags)
  is 564 B, ending 0x93634, under the 0x9382C limit. Nothing outside the
  dump function branches or points into 0x93400–0x9382C (checked).
- **Gate.** It needs the register-dump gate, which patches 09 and 09b
  contain: apply one of them with it.
- **Hooks**, both reached only by fall-through (no branch targets them):
  - IFD0: 0x23F12C `b 0x23F5D0` → `b dm_reg_ifd0`.
  - Raw (only with NoiseProfile): 0x240388 `b 0x2404D8` → `b dm_reg_raw`.
  - Live registers there: r0, r1, r3. The new code uses only r2 and ip, as
    Leica's registrations do.
- **One copy routine** `dm_copy(rec, src, n)`: clear via 0x34E0D4, check
  storage and count, memcpy 0x3AC2D0 (dst, src, n; checked at 0x17F04).
  Sizes are fixed to each storage: 20, 20, 8, 72, 72, 16.
- **NoiseProfile stub** picks the nearest of 8 stops (100…12500) by
  geometric midpoints 141, 282, 565, 1131, 2262, 4525, 8970, then copies 16
  bytes (two little-endian doubles).
- **Generator** `patches_dngmeta/make_dngmeta.py`. Only the options given
  are registered; NoiseProfile and ForwardMatrix need real values.

## Unverified / risks

- The writer copying DOUBLE storage bytes unchanged into a little-endian
  file. The size code handles type 12, but no stock tag uses DOUBLE.
- Whether Adobe reads NoiseProfile from the raw IFD.
- Copyright is limited to 19 ASCII characters (catalogue count 20). A
  longer one would spill into neighbouring storage; not done.
- The Artist/Copyright storage may also feed the JPEG path's generic
  wrapper, so the text could appear in JPEGs too (harmless; UNVERIFIED).

## Checked by hand

- **The hooks.** `0x23F12C` (`b 0x23F5D0`) and `0x240388` (`b 0x2404D8`)
  are the plain branches that end each registration block. The new code
  registers its tags, then branches to the same place.
- **Catalogue entries match the slots** (slot = entry + 1):

  | Tag | Entry | Type | Slot |
  |---|---|---|---|
  | Artist `0x13B` | `0x26` | ASCII × 20 | offset `0x9C` (39) |
  | Copyright `0x8298` | `0x48` | ASCII × 20 | offset `0x124` (73) |
  | BaselineExposure `0xC62A` | `0x7E` | SRATIONAL × 1 | offset `0x1FC` (127) |

- **No slot is taken twice.** None of the 28 IFD0 slots Leica registers
  directly in `0x23EE58`–`0x23F12C` is one of these.
- **The copy routine mirrors Leica's wrapper** `0x243854`: null checks,
  clear with `0x34E0D4`, check the storage `[r0+8]`, then memcpy
  `0x3AC2D0`.
- **Stacking.** A generated Artist/Copyright build stacks with 00–03, 06,
  10, 12, 11b and 09b, and passes `x2upd info`.

