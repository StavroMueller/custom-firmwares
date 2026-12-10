# Leica X2 custom firmware

Research toward custom firmware for the Leica X2 (2012, APS-C compact, model
code `SG5H3`). So far: the update file format, and a tool that unpacks,
checks and rebuilds it. **Nothing has been flashed to a camera yet.**

| Path | What |
|---|---|
| `FEATURES.md` | modern features the X2 lacks, ranked, with what the firmware already has to build on |
| `IMPROVEMENTS.md` | what's verified, what's ready to try and what's next, for DNG and focus |
| `patches/` | ready-to-try patch files for `x2upd patch`, untested on a camera; `src/` holds assembly for patches with new code |
| `notes/` | what the code does: `autofocus.md`, `image.md` (DNG too), `speed.md` (hardware too), `x-vario.md` (the X Vario compared), `dng-sample.md` (a real DNG, measured), `raw-nr.md`, `autofocus-sequence.md`, `saving.md`, `code-space.md`, `black-level.md`, `auto-iso.md`, `menu.md`, `snap-focus.md`, `dng-only.md`, `dng-metadata.md`, `update-trigger.md`, `flash-path.md` (what an update writes, and the brick risk), `card-and-battery.md` |
| `tools/make_dngmeta.py` | builds the DNG-metadata patch: Artist, Copyright, BaselineExposure, and NoiseProfile/ForwardMatrix once measured (needs keystone) |
| `tools/make_vignette.py` | turns the camera's lens-shading table into the DNG FixVignetteRadial opcodes of patch 16, or fits it to lens-cap frames (`--measure`) |
| `tools/emucheck.py` | runs a built `.upd`'s DNG-tag and shading code in an ARM emulator and checks the result (needs unicorn) |
| `tools/dbgread.py` | prints patch 17's debug record (EXIF UserComment) from DNGs |
| `tools/dngcheck.py` | measures a DNG: format, black and white tags, black clipping, raw noise smoothing; run it before and after a patch (needs numpy) |
| `tools/x2upd/` | reads, checks, patches and rebuilds `.upd` files |
| `tools/tests/` | tests on a made-up `.upd` (`python3 -m unittest discover -s tests -t .` from `tools/`) |
| `firmware/` | **gitignored.** Put Leica's `.upd` files here; they are Leica's copyright |

## The tool

```sh
cd tools
python3 -m x2upd info   ../firmware/X2-1_100.upd           # sections, LENGTH and SUM checked
python3 -m x2upd unpack ../firmware/X2-1_100.upd ../firmware/x2-100/
python3 -m x2upd pack   ../firmware/x2-100/ ../firmware/X2-custom.upd
python3 -m x2upd patch  ../firmware/X2-1_100.upd a.json b.json ../firmware/X2-custom.upd
python3 -m x2upd patch  ../firmware/X2-1_100.upd a.json ../firmware/X2-custom.upd --version X2-1.101
python3 -m x2upd asm    ../firmware/X2-1_100.upd 0x1151f4 code.s code.json --why "what it does"
```

A patch file lists byte changes, each with the bytes it expects to replace
(see `tools/x2upd/patch.py`). Several files can be applied together. If any
expected bytes or the firmware version don't match, or two files change the
same bytes, nothing is written.

`asm` assembles ARM (or `--thumb`) code at a fixed address into a patch file,
reading the bytes it replaces from the firmware. It needs
`pip install keystone-engine`; the other commands need only Python.

It also reads the Leica X Vario's `.upd` (model `SG6H1`, one section),
which comes from the same platform.

`pack` sets LENGTH and SUM from the bodies and reads the result back before
writing it. Unpacking 1.1 and packing it again gives the same bytes.

## Firmware versions

| File | Version | Date | Notes |
|---|---|---|---|
| `X2-1_100.upd` | 1.1 | built 10 May 2012, released June 2012 | Leica's last X2 release (high-ISO noise, auto white balance); the one studied here |

The header says `DVR=X2-1.100`: Leica writes 1.1 as `1.100`, and its
install guide names this file as version 1.1. The firmware's version for
the launch release is not known; it isn't needed.

**Starting an update** is traced in `notes/update-trigger.md`:
- **No version check.** An equal version is accepted.
- **The file:** the first `X2-*.UPD` in the card's root.
- **A full battery.**
- **One button,** held from power-on until the update prompt appears. The
  flag follows the button live, so releasing it early silently cancels.
- **Which button:** INFO, held while switching on with the main switch
  (Leica's guide), with a **fully charged** battery. A low charge hides
  the update menu.

## The .upd format

Plain, not encrypted or compressed. Three sections, each a 96-byte header
(one ASCII line ending `\r\n`, padded with spaces) and a body:

| File offset | Section | Size | Header |
|---|---|---|---|
| `0x000000` | main | 5,253,948 | `LENGTH=5253948 SG5H3 VER=v5H3-79 DVR=X2-1.100 SUM=541110758 NDATA NLIPI` |
| `0x502b9c` | `NDATA` | 566,784 | `NDATA LENGTH=566784 SG5H3 VER=v5H3-79 DVR=X2-1.100 SUM=62240681` |
| `0x58d1fc` | `NLIPI` | 12 | `NLIPI LENGTH=12  SG5H3 VER=v5H3-79 SUM=395` |

- `SUM` is the sum of the body's bytes. All three match.
- The main header names the sections after it (`NDATA NLIPI`).
- `DVR=X2-1.100` is the version the camera shows. The camera's check wants
  it to be 10 characters.

### main: the camera program

32-bit ARM, little-endian, mostly ARM-mode code, **loaded at address 0**
(the exception vectors are its first 32 bytes). Evidence: 2,393 pointers to
string starts at base 0, against about 500 at any other base tried.

- Reset sets up six mode stacks at `0x5FFCA000`–`0x5FFCF000` and zeroes
  BSS `0x5FDA0000`–`0x5FF36BB8`, so main RAM is around `0x5F000000`.
  The IRQ handler saves state at `0x504C6C00`.
- Hardware registers around `0x41275000` hold the update file's header
  while the camera checks it.
- Contains libpng 1.2.5, zlib inflate 1.2.1, and
  "Copyright (c) 2009-2010 Tokyo Electron Device Ltd."
- Built `May 10 2012`. Also mentions an 8-bit sub-CPU firmware
  (`8BIT FIRMWARE VERSION`, `SUB_FIRMHEX`) and stabiliser firmware
  (`TEBURE VERSION`, from Japanese 手ぶれ, camera shake).

**The update check** (main, around `0x221F9C`–`0x222380`) reads the `.upd`
header, matches `LENGTH=`, `SG`/`SX`, the model code `SG5H3` and `DVR=`.
The string `SUM=` is nowhere in main: **the checksum check and the flash
write are in the bootloader, which no `.upd` contains.** That is the part we
can't see, and the risk in flashing anything.

**Factory adjustment mode.** Main also runs scripts from the card
(`SCRIPT  DAT`, `INPUT   DAT`, `RESPONSEDAT`, `FINISH  MRK`, messages such
as `ADJ INIT ERR`, `PLEASE PWROFF`). It looks like the factory calibration
tool. It could write calibration data, so leave it alone until it is
understood.

### NDATA: fonts

Starts with a small table, then ten font blocks, each with a header like
`MODEL_CODE=SG5H3  FONT_VERSION=Version 1.000  LANG=ENG`, at NDATA offsets
`0x7000` (JPN), `0x18200` (ENG), `0x21A00` (FRA), `0x2B400` (DEU),
`0x34E00` (ESP), `0x3E800` (CHS), `0x50A00` (CHT), `0x64000` (KOR),
`0x75400` (ITA), `0x7EE00` (RUS).

### NLIPI

12 bytes: `30 49 4C 4E 0C 00 00 00 0C 00 60 00` (`0ILN`, then 12, 12,
0x60). Not yet understood.

## Before flashing anything

- No recovery path is known. If a bad main program bricks the camera, the
  bootloader may or may not still accept a good `.upd`.
- A first test should change as little as possible and be easy to see, for
  example one menu string, so a working update is obvious and the camera
  is otherwise stock.
