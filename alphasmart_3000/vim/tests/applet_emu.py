#!/usr/bin/env python3
"""Runs the real Vim.OS3KApp binary on an emulated 68000 and checks it.

What this proves: the m68k build works as a flash-resident applet. The
code runs at a nonzero address, keeps all state in the A5 block, never
writes flash or touches RAM outside that block and its stack, preserves
the registers a C caller expects, and draws the same screen as the host
build of the engine for the same keys.

What it cannot prove: that System 3 on a real 3000 loads OS3K applets,
hands them RAM through A5, or numbers its OS calls the way betawise found
on the NEO. The fake OS below encodes those assumptions; see ../README.md.

Usage: applet_emu.py APPLET_BIN SCREEN_DUMP_EXE   (needs: pip install unicorn)
"""
import random
import struct
import subprocess
import sys

from unicorn import (UC_ARCH_M68K, UC_HOOK_CODE, UC_HOOK_INTR, UC_MODE_BIG_ENDIAN,
                     UC_PROT_EXEC, UC_PROT_READ, UC_PROT_ALL, Uc, UcError)
from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_A5, UC_M68K_REG_A7,
                                UC_M68K_REG_PC, UC_M68K_REG_D2, UC_M68K_REG_A2)

ROWS, COLS = 4, 40
FLASH_BASE = 0x00440000  # anywhere nonzero: the build must not assume 0
RAM_END = 0x00020000     # the A5 block ends exactly here, on a page edge
STACK_TOP = 0x00030000
RETURN_MAGIC = FLASH_BASE + 0x00080000  # "OS" return address; emulation stops there

MSG_INIT, MSG_SETFOCUS, MSG_KILLFOCUS, MSG_CHAR, MSG_KEY = 0x18, 0x19, 0x1A, 0x20, 0x21
KEY_UP_BIT, KEY_CTRL = 0x0080, 0x8000

# Engine key codes (src/vim.h).
VK_BACKSPACE, VK_TAB, VK_ENTER, VK_CTRL_R, VK_ESC, VK_DELETE = 0x08, 0x09, 0x0D, 0x12, 0x1B, 0x7F
VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_HOME, VK_END = range(0x100, 0x106)

# How the OS reports each engine key: (raw key code for MSG_KEY or None,
# character for MSG_CHAR or None). Keys with both get both messages, as we
# assume the OS sends; the applet must act once.
OS_EVENTS = {
    VK_ESC: (0x48, 0x1B),
    VK_BACKSPACE: (0x03, 0x08),
    VK_DELETE: (0x50, 0x7F),
    VK_CTRL_R: (KEY_CTRL | 0x23, 0x12),
    VK_LEFT: (0x49, None), VK_RIGHT: (0x4A, None), VK_UP: (0x4B, None),
    VK_DOWN: (0x0D, None), VK_HOME: (0x1F, None), VK_END: (0x3E, None),
    VK_ENTER: (None, ord('\r')), VK_TAB: (None, ord('\t')),
}


class Fail(Exception):
    pass


class Device:
    """One applet in flash plus just enough OS to drive it."""

    def __init__(self, image, a5_end=RAM_END):
        self.image = image
        self.header = self._parse_header(image)
        self.ram_usage = self.header['ram_usage']
        self.a5 = a5_end - self.ram_usage
        if self.a5 % 2:
            raise Fail('ram_usage is odd')

        self.uc = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
        self.uc.ctl_set_cpu_model(UC_CPU_M68K_M68000)
        # Flash is read/execute only, so any write to it faults.
        self.uc.mem_map(FLASH_BASE, 0x100000, UC_PROT_READ | UC_PROT_EXEC)
        self.uc.mem_write(FLASH_BASE, image)
        # RAM: only the A5 block (ending on a page edge, so an overrun
        # faults) and the stack exist. Page 0 is unmapped: NULL faults too.
        block_start = self.a5 & ~0xFFF
        self.uc.mem_map(block_start, a5_end - block_start, UC_PROT_ALL)
        self.uc.mem_map(STACK_TOP - 0x4000, 0x4000, UC_PROT_ALL)
        # Fresh RAM is garbage, not zeros: the applet must not assume either.
        rng = random.Random(1)
        self.uc.mem_write(block_start, bytes(rng.randrange(256) for _ in range(a5_end - block_start)))

        self.uc.hook_add(UC_HOOK_INTR, self._os_call)
        self.cells = [[' '] * COLS for _ in range(ROWS)]
        self.row = self.col = 1
        self.cursor_mode = None
        self.os_calls = 0

    @staticmethod
    def _parse_header(image):
        (sig, rom, ram, _settings, flags, applet_id, _hv, _fc) = struct.unpack_from('>IIIIIHBB', image, 0)
        entry, = struct.unpack_from('>I', image, 0x84)
        footer, = struct.unpack_from('>I', image, len(image) - 4)
        if sig != 0xC0FFEEAD or footer != 0xCAFEFEED:
            raise Fail('bad signature %08x or footer %08x' % (sig, footer))
        if rom != len(image):
            raise Fail('rom_usage %d != image size %d' % (rom, len(image)))
        return dict(ram_usage=ram, entry=entry, flags=flags, id=applet_id,
                    name=image[0x18:0x18 + 36].split(b'\0')[0].decode())

    # --- the fake OS -------------------------------------------------------

    def _os_call(self, uc, intno, _user):
        pc = uc.reg_read(UC_M68K_REG_PC)
        if intno != 10:  # 10 = line-A trap; anything else is a crash
            raise Fail('exception %d at pc %#x' % (intno, pc))
        opcode, = struct.unpack('>H', uc.mem_read(pc, 2))
        sp = uc.reg_read(UC_M68K_REG_A7)
        ret, a, b, c = struct.unpack('>IIII', uc.mem_read(sp, 16))
        number = (opcode - 0xA000) // 4
        self.os_calls += 1
        if number == 0:    # ClearScreen
            self.cells = [[' '] * COLS for _ in range(ROWS)]
            self.row = self.col = 1
        elif number == 1:  # SetCursor(row, col, mode), each pushed as a long
            self.row, self.col, self.cursor_mode = a & 0xFF, b & 0xFF, c & 0xFF
        elif number == 4:  # PutChar(c)
            if not (1 <= self.row <= ROWS and 1 <= self.col <= COLS):
                raise Fail('PutChar off screen at %d,%d' % (self.row, self.col))
            self.cells[self.row - 1][self.col - 1] = chr(a & 0xFF)
            self.col += 1
        elif number == 6:  # SetCursorMode(mode)
            self.cursor_mode = a & 0xFF
        else:
            raise Fail('unexpected OS call %d at pc %#x' % (number, pc))
        # The trap stands in for the whole function: return to the caller.
        uc.reg_write(UC_M68K_REG_A7, sp + 4)
        uc.reg_write(UC_M68K_REG_PC, ret)

    # --- driving the applet ------------------------------------------------

    def send(self, message, param=0, count_instructions=False):
        uc = self.uc
        status = STACK_TOP - 0x10
        sp = STACK_TOP - 0x100
        sp -= 16
        uc.mem_write(sp, struct.pack('>IIII', RETURN_MAGIC, message, param, status))
        uc.reg_write(UC_M68K_REG_A7, sp)
        uc.reg_write(UC_M68K_REG_A5, self.a5)
        sentinels = {reg: 0x5EED0000 + i for i, reg in
                     enumerate(list(range(UC_M68K_REG_D2, UC_M68K_REG_D2 + 6)) +
                               list(range(UC_M68K_REG_A2, UC_M68K_REG_A2 + 3)))}
        for reg, value in sentinels.items():
            uc.reg_write(reg, value)

        counter = [0]
        hook = None
        if count_instructions:
            hook = uc.hook_add(UC_HOOK_CODE, lambda *_: counter.__setitem__(0, counter[0] + 1))
            uc.ctl_flush_tb()  # code translated before the hook would go uncounted
        try:
            uc.emu_start(FLASH_BASE + self.header['entry'], RETURN_MAGIC, count=50_000_000)
        except UcError as e:
            raise Fail('%s at pc %#x' % (e, uc.reg_read(UC_M68K_REG_PC)))
        finally:
            if hook is not None:
                uc.hook_del(hook)

        if uc.reg_read(UC_M68K_REG_PC) != RETURN_MAGIC:
            raise Fail('did not return (pc %#x)' % uc.reg_read(UC_M68K_REG_PC))
        if uc.reg_read(UC_M68K_REG_A7) != sp + 4:
            raise Fail('stack not balanced')
        if uc.reg_read(UC_M68K_REG_A5) != self.a5:
            raise Fail('A5 changed')
        for reg, value in sentinels.items():
            if uc.reg_read(reg) != value:
                raise Fail('callee-saved register %d clobbered' % reg)
        return counter[0]

    def key(self, vk):
        """Deliver one engine key the way the OS would, with key-up noise."""
        code, char = OS_EVENTS.get(vk, (None, vk))
        if code is not None:
            self.send(MSG_KEY, code)
        if char is not None:
            self.send(MSG_CHAR, char)
        if code is not None:
            self.send(MSG_KEY, code | KEY_UP_BIT)

    def keys(self, text):
        for vk in parse_keys(text):
            self.key(vk)

    def screen(self):
        return [''.join(row) for row in self.cells]


NAMED = {'<Esc>': VK_ESC, '<CR>': VK_ENTER, '<BS>': VK_BACKSPACE, '<Del>': VK_DELETE,
         '<C-r>': VK_CTRL_R, '<Tab>': VK_TAB, '<Left>': VK_LEFT, '<Right>': VK_RIGHT,
         '<Up>': VK_UP, '<Down>': VK_DOWN, '<Home>': VK_HOME, '<End>': VK_END}


def parse_keys(text):
    out, i = [], 0
    while i < len(text):
        name = next((n for n in NAMED if text.startswith(n, i)), None)
        if name:
            out.append(NAMED[name])
            i += len(name)
        else:
            out.append(ord(text[i]))
            i += 1
    return out


def reference(dump_exe, keys):
    """The host engine's screen for the same keys (tests/screen_dump.c)."""
    out = subprocess.run([dump_exe], input='\n'.join(map(str, keys)), text=True,
                         capture_output=True, check=True).stdout.split('\n')
    row, col, style = map(int, out[ROWS].split())
    return out[:ROWS], (row, col, style)


# --- checks ------------------------------------------------------------------

CURSOR_BLOCK, CURSOR_UNDERLINE = 0x0D, 0x0E


def check(cond, what):
    if not cond:
        raise Fail(what)


def test_header(image):
    d = Device(image)
    h = d.header
    check(h['name'] == 'Vim', 'name %r' % h['name'])
    check(h['flags'] & 0xFF000000 == 0xFF000000, 'flags')
    check(h['entry'] == 0x94, 'entry point right after the header (%#x)' % h['entry'])
    check(d.ram_usage < 32768, 'ram_usage %d must stay within 16-bit A5 offsets' % d.ram_usage)
    return 'header ok: %d bytes flash, %d bytes RAM' % (len(image), d.ram_usage)


def test_session(image):
    d = Device(image)
    d.send(MSG_INIT)
    d.send(MSG_SETFOCUS)
    check(d.screen()[1].startswith('~'), 'empty buffer shows ~')

    d.keys('ihello world<Esc>')
    check(d.screen()[0].rstrip() == 'hello world', 'typed text: %r' % d.screen()[0])
    check((d.row, d.col, d.cursor_mode) == (1, 11, CURSOR_BLOCK), 'normal-mode cursor')

    d.keys('0dw')
    check(d.screen()[0].rstrip() == 'world', 'dw: %r' % d.screen()[0])
    d.keys('u')
    check(d.screen()[0].rstrip() == 'hello world', 'undo')
    d.keys('<C-r>')
    check(d.screen()[0].rstrip() == 'world', 'redo (Ctrl-R arrives as MSG_KEY and MSG_CHAR, acts once)')

    d.keys('A!')
    check(d.cursor_mode == CURSOR_UNDERLINE, 'insert-mode cursor')
    d.keys('<BS><BS><Esc>')
    check(d.screen()[0].rstrip() == 'worl', 'Backspace acts once: %r' % d.screen()[0])

    # OS messages the applet does not know must change nothing.
    before = d.screen()
    for message in (0x00, 0x3000C, 0x30020, 0x30021, 0x1000020):
        d.send(message, 0x41)
    check(d.screen() == before, 'unknown messages ignored (32-bit message compare)')

    d.keys(':w<CR>')
    check(d.screen()[3].startswith('Text is kept'), ':w message: %r' % d.screen()[3])

    # Leaving and coming back keeps the text and redraws it all.
    d.send(MSG_KILLFOCUS)
    d.cells = [['#'] * COLS for _ in range(ROWS)]  # another applet drew here
    d.send(MSG_SETFOCUS)
    check(d.screen()[0].rstrip() == 'worl', 'text kept across focus: %r' % d.screen()[0])
    check('#' not in ''.join(d.screen()[:3]), 'full redraw on focus')
    return 'scripted session ok'


def test_moved_ram(image):
    """If the OS hands us the block at a new address, start clean, don't crash."""
    d = Device(image)
    d.send(MSG_INIT)
    d.keys('ikept?<Esc>')
    old = bytes(d.uc.mem_read(d.a5, d.ram_usage))
    moved = Device(image, a5_end=RAM_END + 0x8000)
    moved.uc.mem_write(moved.a5, old)
    moved.send(MSG_SETFOCUS)
    check(moved.screen()[0].strip() == '', 'moved state reinitialised: %r' % moved.screen()[0])
    moved.keys('iok<Esc>')
    check(moved.screen()[0].rstrip() == 'ok', 'usable after move')
    return 'moved RAM ok'


ALPHABET = (list('hjklwbeWBE0^$GxXdcyDCsSYpPJ~{}+-;,nNuoOiaIArfFtTg/?:123 ') +
            list('abc xyz.\n') + [VK_ESC] * 12 + [VK_ENTER, VK_BACKSPACE, VK_DELETE,
            VK_CTRL_R, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_HOME, VK_END, VK_TAB])


def test_differential(image, dump_exe, sessions=40, length=250):
    """Random keys on the m68k applet and on the host engine: same screen."""
    rng = random.Random(4242)
    for n in range(sessions):
        keys = [ord(k) if isinstance(k, str) else k for k in
                (rng.choice(ALPHABET) for _ in range(length))]
        keys = [VK_ENTER if k == ord('\n') else k for k in keys]
        d = Device(image)
        d.send(MSG_INIT)
        d.send(MSG_SETFOCUS)
        for k in keys:
            d.key(k)
        want, (row, col, style) = reference(dump_exe, keys)
        got = d.screen()
        # The applet never draws the bottom-right cell.
        want[ROWS - 1] = want[ROWS - 1][:COLS - 1] + ' '
        got[ROWS - 1] = got[ROWS - 1][:COLS - 1] + ' '
        mode = CURSOR_BLOCK if style == 0 else CURSOR_UNDERLINE
        if got != want or (d.row, d.col, d.cursor_mode) != (row + 1, col + 1, mode):
            raise Fail('session %d differs\nkeys %r\nwant %r cursor %s\ngot  %r cursor %s' % (
                n, keys, want, (row + 1, col + 1, mode), got, (d.row, d.col, d.cursor_mode)))
    return 'differential ok: %d sessions x %d keys match the host engine' % (sessions, length)


def test_speed(image):
    """Instruction counts for heavy keys on a nearly full buffer."""
    d = Device(image)
    d.send(MSG_INIT)
    d.send(MSG_SETFOCUS)
    d.keys('i' + 'The quick brown fox jumps over the dog.' + '<Esc>yy')
    d.keys('180p')  # about 7 KB of the 8 KB buffer
    results = []
    # Each case: keys to type, of which only the last is timed.
    for label, keys in (('gg', 'gg'), ('x at top', 'x'), ('u', 'u'), ('G', 'G'),
                        ('insert a char at top', 'ggiZ')):
        vks = parse_keys(keys)
        for vk in vks[:-1]:
            d.key(vk)
        results.append((label, d.send(MSG_CHAR, vks[-1], count_instructions=True)))
        d.keys('<Esc>')
    worst = max(c for _, c in results)
    # ~8 cycles per instruction is typical 68000 code; 16.58 MHz clock.
    ms = worst * 8 / 16.58e3
    check(ms < 500, 'slowest key would take ~%.0f ms' % ms)
    detail = ', '.join('%s %dk' % (label, c // 1000) for label, c in results)
    return 'speed ok: %s instructions; slowest ~%.0f ms on the device' % (detail, ms)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    image = open(sys.argv[1], 'rb').read()
    dump_exe = sys.argv[2]
    failed = False
    for test in (lambda: test_header(image), lambda: test_session(image),
                 lambda: test_moved_ram(image), lambda: test_differential(image, dump_exe),
                 lambda: test_speed(image)):
        try:
            print(test())
        except Fail as e:
            print('FAIL:', e)
            failed = True
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
