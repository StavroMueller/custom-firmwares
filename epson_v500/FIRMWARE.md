# Our own firmware for the V500: what the scanner's hardware looks like

Goal: firmware of our own that the existing driver (`web/`, `v500/`) can
upload instead of Epson's `esfw7C.bin`. That removes the Epson download, and
the page could then be shared publicly.

Everything here was learned by disassembling `esfw7C.bin` with `s1c33/`
(see the README). Addresses are facts about the hardware; no Epson code is
reproduced. Anything not tried on the scanner is marked **(unverified)**.

## Loading: nothing to brick

The scanner has a boot ROM that takes an upload over USB (`1b 06`, see
PROTOCOL.md) into RAM at `0x02000000` and starts it (`1b 16 80`). Nothing is
written to flash. A power cycle always brings back the boot ROM, so a bad
image costs a power cycle, nothing more.

Both loaders (`v500/firmware.py`, `web/v500/firmware.js`) accept any `EDLA`
file: `EDLA` at 0, the 4-byte upload header `01 00 01 00` at `0x4c`, the
64 KiB body at `0x100`. They compute the checksum themselves.

## CPU

Epson S1C33 (S1C33000 core): 32-bit, sixteen registers, 16-bit
instructions, little-endian. Manual: "S1C33000 Core CPU Manual" (MF1097-03).

## Memory map

| Address | What | How we know |
|---|---|---|
| `0x00000000`–`0x00001000` | on-chip RAM, 4 KiB. Stack top is `0x1000` | reset clears it and sets `%sp` = `0x1000` |
| `0x00000000`–`0x00000200` | the trap table and default handlers, copied there at reset | startup copy |
| `0x00000200`–`0x000004d0` | global variables, addressed as `[%r8+X]` with `%r8` = `0x200` | startup sets `%r8`; one variable is used both as `0x480` and `[%r8+0x280]` |
| `0x000004d0`–`0x00000b40` | interrupt handlers, copied from image offset `0x400` | startup copy; the copy decodes as save-registers / call / `reti` |
| `0x00040000` | S1C33 on-chip peripherals (clocks, timers, interrupt controller) | stored as a base pointer at `0x3a0` |
| `0x00048000`–`0x00048200` | written at the very start of reset (`0x4812d`, `0x48134`) **(meaning unverified: watchdog or clock setup?)** | startup |
| `0x00310000` | USB device controller | stored as a base pointer at `0x3a4`; the send routine writes the FIFO here |
| `0x0037e000`–`0x00380000` | the scanner chip: lamp, motor, sensor, buttons | lamp and other handlers |
| `0x02000000`–`0x02010000` | our 64 KiB image (external RAM). Reset entry `0x02001000` | trap table, startup code |
| `0x02010000`–`0x02200000` | more external RAM (buffers, stack-like data near `0x021fxxxx`) | absolute addresses in the code |

## Startup, in order

1. Clear all registers, `%psr`, `%ahr`, `%alr`.
2. `%sp` = `0x1000`, `%r8` = `0x200`.
3. Read a strap at `0x37fc02` bit 0; depending on it, either go on or jump
   to the image start **(unverified what the strap means)**.
4. Clear on-chip RAM `0`–`0x1000`; copy the trap table to 0 and the
   interrupt handlers to `0x4d0`.
5. Write `0x59` to `0x4812d`, `0` to `0x48134`, `0` to `0x4812d`.
6. Call the main initialisation with 0, which stores the peripheral and USB
   base pointers, then sets up USB and the scanner chip.

## Commands from the host

One dispatcher reads the command byte from the global at `0x489` (offset
`0x289`) and jumps through a table:

- `1e xx`: a table of 250 handlers indexed by `xx - 1`. Every `1e` command
  in PROTOCOL.md has a real handler there, and unused slots go to a single
  "unknown command" handler.
- `1b xx`: a table indexed by `xx - 3`. Handlers exist for `03` (status),
  `13` (identity), `16`, `20`–`25` and `40` (reset).

Command handlers receive parameters with a "receive n bytes" routine and
reply with a "send n bytes" routine: buffer in `%r12`, length in `%r13`.

## USB controller (base `0x310000`)

From the send routine **(register names are ours)**:

| Offset | Use |
|---|---|
| `+0x56` | bulk-in FIFO: bytes to the host are written here one at a time |
| `+0x52` | endpoint control; bit 6 is set after a short (last) packet |
| `+0x57`, `+0x09` | bits set before sending (bits 1-2 and 5) |

The packet size (512 at high speed) is kept in the global at `0x3bc`.

## Lamp

`1e a2 n` switches the lamp. The low-level switch:

1. Remember bit 0 of `0x37f840` and clear it (maybe an interrupt or access
   gate).
2. Clear bit 4 of `0x37f0c1` and set bit 0 of `0x37f0dc` (probably: pin
   function to GPIO, then pin direction to output).
3. Set (on) or clear (off) bit 0 of `0x37f0dd`.
4. Put bit 0 of `0x37f840` back.

**(unverified on the scanner.)**

## Building and trying our firmware

Source is in `fw/`, assembled by `s1c33/asm.py` (same encoding tables as the
disassembler; the tests assemble and disassemble every form and compare):

```sh
python -m s1c33.firmware fw/lamp_blink.s v500-lamp-blink.bin
```

To try it: power-cycle the scanner, open the scanner page, Connect, drop the
`.bin` on the page (it replaces the stored firmware: drop Epson's download
again afterwards), click Scan. The page uploads it; the scan itself then
fails, because our image doesn't answer USB. Power-cycle to get back.

## Plan

1. **First image of our own, a lamp blink** (`fw/lamp_blink.s`). Reset entry
   at `0x02001000`: set `%sp`, set the trap table as the stock startup does,
   then switch the lamp on and off about once a second, forever. A blinking
   lamp proves our code runs, with no USB code needed. Steady light means a
   trap went to our fault handler. The lamp is an LED (no warm-up), so
   blinking it is harmless. **(not yet tried on the scanner)**
2. ~~A small assembler~~: `s1c33/asm.py`.
3. **USB**: receive a command, answer `1b 03` (status) and `1b 13`
   (identity). The existing page can then talk to our firmware.
4. **Scanner chip**: lamp, carriage motor with home sensor (end stops
   first), then the sensor and analog front end, then image data.
