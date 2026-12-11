# Pentax Q custom firmware

Research toward custom firmware for the Pentax Q (2011, 1/2.3" mirrorless).
So far: the layout of the 1.14 update file. **Nothing has been flashed to a
camera yet.**

| Path | What |
|---|---|
| `FEATURES.md` | features asked for, with what the firmware already has |
| `notes/face-detect.md` | the stock face detection and the plan for eye detection |
| `notes/bold-monochrome-z9.md` | the Bold Monochrome effect as a Nikon Z9 Picture Control |
| `tools/qfw/` | reads, checks and patches `fwdc601p.bin` |
| `tools/tests/` | tests on a made-up image (`python3 -m unittest discover -s tests -t .` from `tools/`) |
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

### The trailer

The last 32 bytes: three 8-byte names (`EBISU`, `KB515`, `77540`), then the
32-bit sum of every byte before them (`0x5066a5f9` in 1.14), then the
version, `01 0e 00 1c` (1.14). Whether the camera checks more than this sum
is in the compressed part, so not yet known.

### Menu text

`STRING/<LANGUAGE>.BST`: `ZST\0`, the string count, 12 more header bytes,
then each string as a 2-byte byte length, UTF-16 code units each shifted up
by `0x61`, and two zero bytes.

### Symbols

`RESOURCE_A` holds `MAINSO~3.ADR`, `MAINSO~5.OFT` and `MAINSO~7.STR`:
70,168 little-endian addresses, matching offsets into a string table, and
the names. They are the main program's symbol table. Names include
`AppUpgradeFlashFromCard`, `InflateElfStream` (the decompressor for parts 2
to 4, in the plain part 1) and the lens and mount-adapter firmware updaters.

### The updater's check

`BurnHashManager` in the updater checks MD5s only when it loads from a card
or USB with hashing switched on (`DownloadCard`, `DownloadUsb`): each chunk it
reads ends with the MD5 of the rest of the chunk. `fwdc601p.bin` has no such
trailers, so that path isn't the one the camera's own update uses. The
camera's update (`AppUpgradeFlashFromCard`) is in the compressed part.

The updater keeps a recovery area in flash ("Upgrade Recover Area"), which
may give a way back from a bad flash. Not verified.

## The tool

```sh
cd tools
pip install -r requirements.txt                      # lhafile, for extract only
python3 -m qfw extract ../firmware/q_v114.EXE ../firmware/
python3 -m qfw info ../firmware/fwdc601p.bin         # checksum, version, ELFs, partitions
python3 -m qfw ls   ../firmware/fwdc601p.bin
python3 -m qfw get  ../firmware/fwdc601p.bin RESOURCE_A/FD_TEMP.BIN fd.bin
python3 -m qfw put  ../firmware/fwdc601p.bin RESOURCE_A/FD_TEMP.BIN fd.bin ../firmware/out.bin
python3 -m qfw text ../firmware/fwdc601p.bin ENGLISH --grep face
python3 -m qfw text ../firmware/fwdc601p.bin ENGLISH --set 153 "Face Detect" --output ../firmware/out.bin
```

`put` writes a file over its existing clusters, so the new file may not be
larger than the clusters it already has. `put` and `text --set` fix the
byte sum and read the result back. Putting a file back unchanged, or
setting a string to its current text, gives the same bytes as Pentax's.

## Next

1. Decode the compressed parts. The block after each part's 12-byte header
   is a table for a decoder (short codes repeat 2, 4 and 8 times); it is not
   deflate.
2. First flash test: one changed English menu string, made with
   `qfw text`. It touches only `RESOURCE_A` and the byte sum.
