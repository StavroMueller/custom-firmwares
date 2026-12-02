# UI text: why it looks soft (2026-12-02)

CONFIRMED = read in code or data, or checked by script against all 10 language
blocks. UNVERIFIED = inferred. Decoded by a subagent; the key points were
re-checked by hand (marked "by hand").

## The font is already a 1-bit bitmap font

- **Glyphs (CONFIRMED).**
  - Glyphs are stored 2 bits per pixel, run-length coded (decoder
    `0x49DFC`), and only levels 0 and 1 occur.
  - Every language block decodes with each glyph's length equal to the gap
    to the next, ending exactly at the directory size: ENG 0x1820,
    JPN 0x8E70 and so on.
  - There is one size: 40 px tall, advances 6–32. In ENG, 111 of 112 glyphs
    are exact 2×2 pixel-doubles of a ~12×20 design. The ENG "A" (NDATA
    `0x1DE84`) decodes to a clean pixel "A".
- **Directory.** Start sectors count from blk+0x200 (`0x265BB0`). Entries:
  - 3: the char→glyph map;
  - 7: the code list;
  - 8: the glyph count;
  - 10: the glyph table;
  - 14 and 16: the string count and string table.
- **Drawing (CONFIRMED by hand).** `0x4993C` stores a 4-bit palette index
  per pixel (`0x49D10`–`0x49D68`: mask `0x409E04[nib]`, OR in the level's
  colour). There is no blending, so no anti-aliasing.

## The softness comes from the display path (cause UNVERIFIED)

- **The OSD canvas is 640×480, 4 bpp** (`0x4C6C58`/`0x4C6C5C` = 640/480, by
  hand; buffers `0x40600000`/`0x40625800`).
- **The LCD output is 720×480** (`0x22F090 mov r0,#0x2D0`, `0x22F098 #0x1E0`;
  data `0x4C6C50`/`0x4C6C54`, by hand). So the OSD is resampled 9:8
  horizontally.
- **The panel is probably 320×240.** The X2's LCD is "230,000 dots", and
  320 × 240 × 3 = 230,400 (UNVERIFIED). The glyphs' 2×2 doubling would map
  exactly onto it at 640 → 320, but 640 → 720 → 320 is not an integer
  ratio, so every stroke lands between panel pixels.
- **Not decoded:**
  - the OSD zoom/filter registers (`0xF0190264`–`0x28C`, written by
    `0x3D7A4`; window copy `0x3DC7C`);
  - the panel's own scaler.
- **Risk.** Changing output geometry could make the panel lose sync and go
  black. The firmware-update prompt is drawn on the same OSD, so a black
  screen also hides the recovery route. Nothing here is patched.

## So

- A new pixel/"TUI" font is possible: the format allows any glyph size, and
  x2upd keeps the checksums. But it cannot fix this softness, and 1-px
  strokes would look worse than the stock 2-px ones.
- The cheapest next evidence is a macro photo of menu text on the LCD, to
  see the panel's pixel grid.

## The LCD signal, decoded (subagent; key values re-checked by hand)

- **Device 1 = the LCD.** Active area 1920 clocks × 240 lines, starting at
  x = 278 and y = 17 (tables `0x41D014`/`0x41D078`/`0x41D0DC`/`0x41D140`,
  by hand). The x offset is read only through `0x100DE8` (16 callers, all
  window setup, by hand).
  - The 720×480 values are only the UI's coordinate system.
  - The LCD line runs at 54 MHz, 3432 × 525 (subagent).
- **The OSD layers (2 and 5)** map 640 → 1920 with ratio 1024·640/1920 =
  341, i.e. 3 clocks per OSD pixel, and 480 → 240 at exactly 2:1. The ratio
  arithmetic is at `0x10191C`–`0x10192C`, by hand.
  - There is no filter or nearest-neighbour bit (none found).
  - The OSD ratio is independent of the video layers.
- **The panel SPI init script is at `0x4EC08C`** (80 entries, interpreter
  `0x108ABC`). The controller is not identified.
- **Theory (UNVERIFIED).** If the panel is 960 dots × 240 (230k) at 2
  clocks per dot:
  - Leica's 2×-doubled font pixel = 6 clocks = one RGB triad.
  - x = 278 is 2 mod 6, so every font pixel straddles two triads. That
    matches the photo: uneven stroke widths horizontally, clean rows
    vertically.
- **Test patches `18-test-lcd-xoffset-*`** change only the device-1 x offset.
  Sync timing is untouched, so the worst case is a picture shifted by a dot
  or two. Each test build differs from step 7 in one word only.
