/* Vim as an OS3K SmartApplet: turns OS messages into engine keys and
 * engine screens into OS text calls.
 *
 * All mutable state lives in one AppState that the OS gives us through
 * register A5 (sized by the header's ram_usage). We keep nothing in .data
 * or .bss: the applet runs in place from flash, and A5-relative access is
 * the convention betawise found on the NEO. UNVERIFIED on a 3000.
 */
#include "os3k.h"
#include "../src/vim.h"

#ifndef TEXT_BYTES
#define TEXT_BYTES 8192
#endif
#ifndef UNDO_BYTES
#define UNDO_BYTES 3072
#endif
#ifndef YANK_BYTES
#define YANK_BYTES 1024
#endif

enum { ROWS = 4, COLS = 40 }; /* the 3000's text screen */
#define STATE_MAGIC 0x56494D31u /* "VIM1"; bump when AppState changes */

typedef struct {
    uint32_t magic;
    void *self; /* where the state was built: the engine holds pointers into it */
    Vim vim;
    VimScreen want;  /* what the engine asked for; here, not on the OS stack */
    VimScreen shown; /* what is on the LCD */
    bool shown_valid;
    char swallow; /* MSG_CHAR the OS may send for a key we took as MSG_KEY */
    char text[TEXT_BYTES];
    uint8_t undo[UNDO_BYTES];
    char yank[YANK_BYTES];
} AppState;

register AppState *app __asm__("a5");

static void state_init(void)
{
    VimMemory mem = {
        .text = app->text, .text_cap = sizeof app->text,
        .undo = app->undo, .undo_cap = sizeof app->undo,
        .yank = app->yank, .yank_cap = sizeof app->yank,
    };
    vim_init(&app->vim, &mem, ROWS, COLS);
    app->self = app;
    app->shown_valid = false;
    app->swallow = 0;
    app->magic = STATE_MAGIC;
}

/* Draw only the cells that changed; each OS call is slow on a 16 MHz part.
 * The bottom-right cell is never written, in case the OS scrolls after
 * writing it; vim rarely needs that cell. */
static void draw(void)
{
    VimScreen *w = &app->want, *s = &app->shown;
    vim_render(&app->vim, w);

    for (uint8_t r = 0; r < ROWS; r++) {
        bool seek = true; /* the OS cursor is not right after the last cell drawn */
        for (uint8_t c = 0; c < COLS; c++) {
            bool same = app->shown_valid && w->cells[r][c] == s->cells[r][c];
            if (same || (r == ROWS - 1 && c == COLS - 1)) {
                seek = true;
                continue;
            }
            if (seek)
                SetCursor(r + 1, c + 1, CURSOR_HIDE);
            seek = false;
            PutChar(w->cells[r][c]);
            s->cells[r][c] = w->cells[r][c];
        }
    }
    app->shown_valid = true;
    SetCursor(w->cursor_row + 1, w->cursor_col + 1,
              w->cursor_style == VIM_CURSOR_BLOCK ? CURSOR_BLOCK : CURSOR_UNDERLINE);
}

/* :w and :q have nothing to act on yet: the text already lives in applet
 * RAM, and leaving an applet is the OS's job. Say so rather than pretend. */
static void handle_requests(void)
{
    uint8_t req = vim_take_requests(&app->vim);
    if (req & VIM_REQUEST_QUIT)
        vim_message(&app->vim, "Press Applets to leave; text is kept");
    else if (req & VIM_REQUEST_SAVE)
        vim_message(&app->vim, "Text is kept in applet RAM");
}

/* MSG_KEY carries keys that make no character. Returns the engine key, or
 * -1 to leave the key to the OS. */
static int key_from_code(uint32_t param, char *also_sent_as_char)
{
    uint16_t mods = param & ~(uint32_t)(KEY_CODE_MASK | KEY_MOD_CAPS_LOCK);
    *also_sent_as_char = 0;
    if (mods & KEY_MOD_KEY_UP)
        return -1;
    if (mods & KEY_MOD_CTRL) {
        if ((param & KEY_CODE_MASK) == KEY_R && !(mods & ~KEY_MOD_CTRL)) {
            *also_sent_as_char = 0x12;
            return VK_CTRL_R;
        }
        return -1;
    }
    switch (param & KEY_CODE_MASK) {
    case KEY_ESC:       *also_sent_as_char = 0x1B; return VK_ESC;
    case KEY_BACKSPACE: *also_sent_as_char = 0x08; return VK_BACKSPACE;
    case KEY_DELETE:    *also_sent_as_char = 0x7F; return VK_DELETE;
    case KEY_LEFT:  return VK_LEFT;
    case KEY_RIGHT: return VK_RIGHT;
    case KEY_UP:    return VK_UP;
    case KEY_DOWN:  return VK_DOWN;
    case KEY_HOME:  return VK_HOME;
    case KEY_END:   return VK_END;
    default:        return -1;
    }
}

static int key_from_char(uint32_t param)
{
    char c = (char)param;
    if (c == '\r')
        return VK_ENTER;
    if (c == '\t' || c == 0x08 || c == 0x12 || c == 0x1B || c == 0x7F)
        return c;
    return (c >= 0x20 && c < 0x7F) ? c : -1;
}

static void feed(int key)
{
    if (key < 0)
        return;
    vim_key(&app->vim, key);
    handle_requests();
    draw();
}

/* Placed right after the header by the linker script. The message is a
 * full 32-bit value (USB messages look like 0x3000C), not a Message: with
 * -fshort-enums that enum is one byte and would alias them. */
__attribute__((section(".text.entry")))
void ProcessMessage(uint32_t message, uint32_t param, uint32_t *status)
{
    *status = 0;

    /* Keep the text across messages unless the RAM is new or has moved. */
    if (app->magic != STATE_MAGIC || app->self != app)
        state_init();

    switch (message) {
    case MSG_INIT:
        break;
    case MSG_SETFOCUS:
        ClearScreen();
        app->shown_valid = false;
        draw();
        break;
    case MSG_KEY: {
        char as_char;
        int key = key_from_code(param, &as_char);
        if (key >= 0)
            app->swallow = as_char;
        feed(key);
        break;
    }
    case MSG_CHAR: {
        char c = (char)param;
        bool echo = app->swallow && c == app->swallow;
        app->swallow = 0;
        if (!echo)
            feed(key_from_char(param));
        break;
    }
    default:
        break;
    }
}

extern char __rom_size[];

__attribute__((section("os3k_header"), used))
const AppletHeader applet_header = {
    .signature = 0xC0FFEEAD,
    .rom_usage = (uint32_t)__rom_size,
    .ram_usage = sizeof(AppState),
    .flags = 0xFF000000,
    .id = 0xA17E,
    .header_version = 1,
    .name = "Vim",
    .version_major = 0,
    .version_minor = 1,
    .version_revision = 'a',
    .language_id = 1,
    .info = "vim-style editing for the AlphaSmart",
    .entry_point = (void *)ProcessMessage,
    .magic = {0, 1, 2},
};

__attribute__((section("os3k_footer"), used))
const uint32_t applet_footer = 0xCAFEFEED;
