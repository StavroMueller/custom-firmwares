# Vim for the AlphaSmart

Vim-style modal editing for the AlphaSmart 3000, built as an OS3K
SmartApplet. It runs next to AlphaWord and flashes nothing outside the
applet area, so there's no brick risk. **It has not run on a real unit yet**;
see [What is unverified](#what-is-unverified).

| Path | What |
|---|---|
| `src/` | the editor engine: portable C99, no OS calls, no `malloc`, no static data |
| `applet/` | the SmartApplet: OS3K header, OS-call stubs, key and screen glue, libc/libgcc stand-ins |
| `host/vimhost.c` | the same engine in a terminal, on a 4×40 "LCD", for trying it out |
| `tests/test_vim.c` | engine tests (vim key notation) plus a 600k-check undo/redo fuzzer |
| `tests/test_runtime.c` | the applet's `memmove`, `__mulsi3`, etc. against the host's |
| `tests/applet_emu.py` | runs the real applet binary on an emulated 68000 (see below) |

## What it does

- **Motions:** `h j k l` `w b e W B E` `0 ^ $` `gg G` `gj gk` `{ }` `+ -`
  `f F t T ; ,` `/ ? n N`, arrows, Home/End, Enter.
- **Operators:** `d c y` with any motion above (including `d/foo`), `dd cc yy`,
  counts anywhere (`2d3w`).
- **Commands:** `i a I A o O` `x X D C s S Y` `p P` `J` `r` `~` `u` `Ctrl-R`.
- **Ex:** `:N` `:$` `:w` `:q` `:q!` `:wq` `:x`.
- **Screen:** word-wrapped lines, `~` past the end, block cursor in normal
  mode, underline in insert mode, command line and messages on the bottom row.

Not there (yet): visual mode, registers other than the unnamed one, `.`,
macros, text objects (`diw`), and `:s`. `:q` does not check for unsaved
changes.

On the applet the text lives in applet RAM (8 KB, plus 3 KB undo history
and a 1 KB yank buffer). `:w` and `:q` only show a message there: there's
no known applet API for saving a file, and you leave with the Applets key.
Getting text out (to AlphaWord or over USB) is the next thing to solve.

## Try it in a terminal

```sh
make test              # engine + runtime tests, under ASan/UBSan
make vimhost
build/vimhost notes.txt
```

`vimhost` uses the device's limits (4×40, 8 KB). `-r` and `-c` change the
screen size. Ctrl-C quits without saving.

## Build the applet

Any m68k gcc works. We use Bootlin's prebuilt one (gcc 15.3, x86-64 Linux):

```sh
curl -LO https://toolchains.bootlin.com/downloads/releases/toolchains/m68k-68xxx/tarballs/m68k-68xxx--uclibc--stable-2026.08-1.tar.xz
curl -LO https://toolchains.bootlin.com/downloads/releases/toolchains/m68k-68xxx/tarballs/m68k-68xxx--uclibc--stable-2026.08-1.sha256
sha256sum -c m68k-68xxx--uclibc--stable-2026.08-1.sha256
tar xf m68k-68xxx--uclibc--stable-2026.08-1.tar.xz

TC=$PWD/m68k-68xxx--uclibc--stable-2026.08-1/bin/m68k-linux-
make applet CROSS_COMPILE=$TC        # -> applet/build/Vim.OS3KApp (~11 KB)
pip install unicorn
make applet-test CROSS_COMPILE=$TC   # run it on an emulated 68000
```

Things the build has to get right, and how it checks them:

- **The 68000 only.** That toolchain targets the 68040 by default, so we
  pass `-m68000` and never link its libgcc. `applet/runtime.c` supplies the
  few helpers gcc calls (`memcpy`, `__mulsi3`, ...).
- **Runs in place from flash.** Code and constants are PC-relative
  (`-mpcrel`). There is no `.data` or `.bss`: every mutable byte is in one
  `AppState` reached through register A5. `applet/check.sh` fails the build
  if a global, a pointer table, or an absolute address outside the header
  sneaks in.

`tests/applet_emu.py` loads the binary at a nonzero flash address that
faults on write, maps only the A5 block and a stack, fills RAM with
garbage, and fakes the four OS calls the applet uses. It checks:

- the header;
- a scripted editing session;
- that unknown OS messages are ignored;
- that text survives leaving and re-entering the applet, and that the
  applet starts clean if the RAM block moves;
- that callee-saved registers and A5 are preserved;
- 40 random 250-key sessions, screen for screen against the host engine;
- the slowest key, about 45k instructions (roughly 20–25 ms on the
  16.6 MHz part).

## Putting it on the AlphaSmart

1. Your 3000 needs **System 3** (2005 or later), the first OS for the 3000
   that loads SmartApplets. `as3k info` or the unit's About screen shows
   the version.
2. In AlphaSmart Manager 2 (Windows; an XP VM is fine), add
   `Vim.OS3KApp` as a SmartApplet and send it to the unit.
3. On the unit, press Applets and pick **Vim**.

To remove it, delete the applet in AlphaSmart Manager. The applet never
writes flash itself.

## What is unverified

These are assumptions taken from betawise's work on the NEO, not facts
about the 3000:

| Assumption | If wrong |
|---|---|
| System 3 on the 3000 loads OS3K applets | Manager refuses the file; nothing happens |
| The OS points A5 at `ram_usage` bytes of applet RAM | most likely a crash or a reset; the safest first test is with no important files on the unit |
| OS calls 0, 1, 4 and 6 are ClearScreen, SetCursor, PutChar and SetCursorMode, as on the NEO | garbage on screen |
| Keys arrive as on the NEO: printable keys as `MSG_CHAR`, the rest as `MSG_KEY` | some keys do nothing; Esc is the one that matters |
| Cursor modes 0x0D (block) and 0x0E (underline) work, being HD44780 display-control bytes | set both to 0x0F in `applet/os3k.h` |

The OS3K header layout, message numbers, key codes and A-line call
mechanism come from betawise (MIT, Alpaxo Software). We don't use its
runtime, which drives the NEO's graphic LCD directly.
