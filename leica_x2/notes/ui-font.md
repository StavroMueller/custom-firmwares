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
