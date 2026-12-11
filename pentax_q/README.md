# Pentax Q custom firmware

Research toward custom firmware for the Pentax Q (2011, 1/2.3" mirrorless).
So far: the layout of the 1.14 update file. **Nothing has been flashed to a
camera yet.**

| Path | What |
|---|---|
| `FEATURES.md` | features asked for, with what the firmware already has |
| `notes/face-detect.md` | the stock face detection and the plan for eye detection |
| `firmware/` | **gitignored.** Put Pentax's `q_v114.EXE` and the extracted `fwdc601p.bin` here; they are Pentax's copyright |

## The update file

`q_v114.EXE` is a Windows self-extractor. An LHa (`-lh5-`) archive starts at
offset `0x9a00` and holds one file, `fwdc601p.bin` (15,597,792 bytes, dated
2013-12-11). Python's `lhafile` extracts it.

## fwdc601p.bin

Not encrypted. The camera runs on a Zoran COACH chip with a MIPS LX4180
core (little-endian), ThreadX and FileX, built with Green Hills tools. The
file is a full flash image:

| Offset | What |
|---|---|
| `0x000000` | boot header (appears to be a register-setup script) |
| `0x000200` | updater program (`Zburn`), an ELF with its full symbol table |
| `0x100000` | second boot header and a partition table |
| `0x1026c0` | main program, part 1: an ELF, plain MIPS code loaded at `0x80000780` |
| `0x2c02c0`, `0x5d2e84`, `0x6dd310` | main program, parts 2 to 4: ELFs whose segments are compressed in a block format (not plain zlib), loaded at `0x801b4b80`, `0x806ad380`, `0x80872e00` |
| `0x884cc0` | `RESOURCE_A`, a FAT16 image: fonts, menu text (`STRING/*.BST`, 20 languages), sounds, JPEG previews, image-tuning tables |
| `0xec02c0` | `RESOURCE_B`, a FAT16 image: user JPEGs and `USP.BIN` |

The file ends with `EBISU`, `KB515`, `77540` and 8 more bytes, meaning not
yet known.

### Symbols

`RESOURCE_A` holds `MAINSO~3.ADR`, `MAINSO~5.OFT` and `MAINSO~7.STR`:
70,168 little-endian addresses, matching offsets into a string table, and
the names. They are the main program's symbol table. Names include
`AppUpgradeFlashFromCard`, `InflateElfStream` (the decompressor for parts 2
to 4, in the plain part 1) and the lens and mount-adapter firmware updaters.

### The updater's check

`BurnHashManager` in the updater hashes each section with MD5 and compares
the result with a 16-byte value. Where that value is stored is not yet
known. No signature check has been found so far.

The updater keeps a recovery area in flash ("Upgrade Recover Area"), which
may give a way back from a bad flash. Not verified.

## Next

1. Decode the compressed parts from `InflateElfStream`.
2. Find where the MD5 values are stored, then write a tool that unpacks,
   checks and rebuilds the image byte for byte.
3. First test: change one line of English menu text in `ENGLISH.BST`.
