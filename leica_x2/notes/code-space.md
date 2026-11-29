# X2 1.1: where new code can live

main.bin offsets = runtime addresses (loads at 0). For the `.upd`, add 0x60.
CONFIRMED = read the instructions or data cited. UNVERIFIED = inferred.

## Layout facts (CONFIRMED)

- **Code** runs from 0 to about `0x4036C0`; the last `push {..,lr}`
  prologue is at `0x4035BC`. Above `0x400000` under 25 % of words have
  cond=AL, and from `0x410000` none do.
- **Rodata** runs to about `0x4C6000` and is read through base 0. The
  `0x50000000` view is used for `.data` from about `0x4C6000` to `0x502B9C`.
- The highest code-loaded `0x50xxxxxx` literal is `0x50502A38`, inside the
  image.
- **The code is all ARM.**
  - No pointer with bit 0 set lands on a Thumb `push {lr}`.
  - The one BLX-immediate pattern, at `0x1ED978`, is a literal-pool word.
  - No `ldrd` or `strd`, and `clz` is used 4 times. **Correction:** this
    first said there was no `blx`, but register `blx` is used: the menu
    engine calls page getters and setters with `blx r1` at `0x323EF4` and
    `blx r2` at `0x323F24`. There is no immediate `blx` (no ARM→Thumb
    call).

## Correction to earlier notes

The "variables just past the image end" (pointers to `0x50504040` and so
on) are byte patterns and constants in rodata tables at `0x40Cxxx`–`0x40Fxxx`,
e.g. `0x50504040` is "@@PP". No code addresses anything past `0x502B9C`.

## The zero runs are not free

| Run | Size | What it is | Evidence |
|---|---|---|---|
| `0x4049F8`–`0x405728` | 3376 | zero tail of a live 4 KB initializer | `0x17EE0`: `mov r2,#0x1000; ldr r1,=0x404728; …; bl 0x3AC2D0` (memcpy to `sp+0x40C`), then `ldr r1,=0x405728`, 0x400 bytes, to `sp+0xC` |
| `0x4194E4`–`0x419CE4` | 2048 | zero initializer of a 2 KB stack array | `0xD23F4`: `mov r2,#0x800; ldr r1,=0x4194E4; add r0,sp,#0x1C; bl 0x3AC2D0` |
| `0x455BD7`… | 857 | zero fields inside an array of records (`0x1B398C`, `0xFFFF`, pointer…) | neighbouring bytes |
| `0x4A3E8C`, `0x4A4F24`, `0x4A8DB4` | 762 each | GIF colour tables: each follows a `GIF89a … f7` header | neighbouring bytes |

Option: `0x4194E4` could be freed by replacing the copy at `0xD23F8`/`0xD2400`
with a zero-fill. That needs a memset routine, which hasn't been found.

## Ranked usable regions

### 1. Leica's ISP register-dump function: 5472 B in two blocks. Usable once the gate is patched

- **What it is.** `0x91EEC`–`0x9382C` (`str lr,[sp,#-4]!` … first `pop {pc}`
  at `0x93828`) is one straight-line function that calls `0x93D34` 241
  times with ISP register addresses (`0xF0000024`, `0xF0000400`…).
- **Callers.** Only 7, all `bl 0x91EEC`: `0x50F7C`, `0xAE59C`, `0x1125D8`,
  `0x1127F4`, `0x112BC4`, `0x11EFB4`, `0x11F89C`. Every one is guarded by
  `bl 0x941B4; cmp r0,#1; bne` past it. No pointer points into the range
  except two coincidental constants: rodata `0x42074C`=`0x00092086` (in a
  table of numbers) and `0x49638C`, which is in compressed image data.
- **The gate.** `0x941B4` returns byte `0x5FDB9F20`. Its only writer is
  `0x941A4`, in setter `0x94198`, which is called only from `0x117158`.
  That runs inside `0x11714C`, called from `0x220238` with the block
  `0x5FDB00A0`. That block is filled at startup by `0x2687B4`, which
  copies settings from flash `0x4FFF0000` (`bl 0x3A7D68`).
  - So the dump runs only if a **factory flag** in flash is set.
  - Its value on a given camera can't be read from the firmware file
    (UNVERIFIED that it is 0).
- **The literal pools inside the range must stay.** They are used by live
  neighbours:
  - `0x929F4`–`0x92DCC`: words `0x929F4`–`0x92A0C` are loaded by
    `0x91DD0`–`0x91E88`. The code jumps over it with `b 0x92DCC` at `0x929F0`.
  - `0x9382C`–`0x93BFC`: words `0x938A0`–`0x939E8` are loaded by
    `0x93C20`–`0x93CC0`.
- **Usable blocks:**
  - **A: `0x91EF0`–`0x929F0`, 2816 B** (from after the entry word up to the
    jump over the pool).
  - **B: `0x92DCC`–`0x9382C`, 2656 B.**
- **The helpers stay.** `0x91DB4` and `0x91ED8` are also called from
  `0x93DEC`, `0x93DFC` and `0x94188`, and `0x93D34` has 241 callers.

**Required with any use, in the same firmware:**

| Offset | Old | New | Why |
|---|---|---|---|
| `0x941B4` | `04 80 2d e5 f4 80 9f e5` | `00 00 a0 e3 1e ff 2f e1` | `mov r0,#0; bx lr`: the dump gate always says "off" |
| `0x91EEC` | `04 e0 2d e5` | `1e ff 2f e1` | `bx lr`: a stray call returns at once |

Effect: Leica's factory register dump is disabled. No user feature uses it.

Confidence: the range, its callers and the pools are CONFIRMED. That
nothing jumps to it at runtime through a computed address is CONFIRMED for
every absolute pointer, ADR and B/BL in the image. A pointer built by
arithmetic was not searched for (none is plausible for a function this
large with a single entry).

### 2. Uncalled leftover functions: about 6.5 KB in 35 pieces of 124–644 B

Each range is between two prologues. For each one:

- no B/BL, ADR or absolute pointer (either base, bit 0 masked) lands anywhere
  inside it;
- no literal in it is loaded by a neighbour;
- the word before it ends a function (return, or the end of a literal pool).

| Range | Size |
|---|---|
| `0x10368C`–`0x103910` | 644 |
| `0x1A7360`–`0x1A7524` | 452 |
| `0x0A7C80`–`0x0A7E40` | 448 |
| `0x11734C`–`0x1174A0` | 340 |
| `0x0A96A0`–`0x0A97D8` (two adjacent) | 312 |
| `0x327730`–`0x327860` (two adjacent) | 304 |
| `0x112F24`–`0x113048` (two adjacent) | 292 |
| `0x3C8D00`–`0x3C8E24` (two adjacent) | 292 |
| `0x22CF6C`–`0x22D064` (two adjacent) | 248 |
| `0x27B2BC`–`0x27B380` | 196 |
| `0x1229C8`–`0x122A80` | 184 |
| `0x2C5DB0`–`0x2C5E68` | 184 |
| `0x34226C`–`0x342320` | 180 |

Plus about 20 more of 124–168 B (`dead.py`). Good for trampolines and small
hooks with no gate patch needed. Confidence: CONFIRMED by the static checks
above; each should be re-read by hand before use.

Excluded from the automatic list:

- `0xD8AF4`, `0xCF1B4`, `0x26C2CC`: neighbours load literals there.
- `0x36F04C`, `0x372660`: a `mov ip,sp; push {r1-r3}` varargs prologue
  precedes them, so they aren't function starts.
- `0x18D36C`: only `0x18D36C`–`0x18D42C` (192 B) is uncalled. `0x18D42C` is
  a live function, called from `0x1268A8` and `0x18D498`.

### 3. Growing the image: not recommended (UNVERIFIED)

- No code-loaded literal addresses anything from `0x502B9C` up to the
  buffers at `0x5F8E8800` (the only values in that span are division
  magics `0x51EB851F` and `0x55555556`, fills, and buffers
  `0x5F8E8800`/`0x5FB48000`/`0x5FB49000`).
- But DRAM size and aliasing between the cached `0x5…` and uncached `0x6…`
  views aren't visible.
- Whether the bootloader (not in any `.upd`) accepts and loads a longer
  main section is unknown.

### 4. Thumb

The firmware has no Thumb code. The core is ARM946E-class, judging by the
c6 MPU region writes at `0x410`–`0x448`. That class implements Thumb and
`blx rN` (ARMv5TE). The firmware uses `blx rN` for ARM-to-ARM calls
through pointers, but never enters Thumb. Use ARM
unless space forces Thumb; if so, enter with `blx rN` and return with
`bx lr` (LIKELY to work, untested here).

## How this was checked

Every 4-byte word in main was indexed, along with every B/BL target, ADR
result and pc-relative literal load, and checked against each candidate
region. Pointers built by arithmetic were not searched.
