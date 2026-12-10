/* The slice of the OS3K SmartApplet ABI this applet uses.
 *
 * Every number here comes from betawise (github.com/isotherm/betawise,
 * MIT, Alpaxo Software), which reverse engineered the ABI on the NEO.
 * We do not link betawise's runtime: it drives the NEO's graphic LCD
 * directly, and those addresses mean nothing on a 3000. Only text-level
 * OS calls are used here, so the OS draws on whatever screen it has.
 */
#ifndef APPLET_OS3K_H
#define APPLET_OS3K_H

#include <stdint.h>

typedef struct {
    uint32_t signature; /* 0xC0FFEEAD */
    uint32_t rom_usage; /* bytes of flash, header to footer */
    uint32_t ram_usage; /* bytes of RAM the OS gives us, reached via A5 */
    uint32_t settings_offset;
    uint32_t flags; /* 0xFF000000 | APPLET_FLAG_* */
    uint16_t id;
    uint8_t header_version;
    uint8_t file_count;
    char name[36];
    uint8_t version_major;
    uint8_t version_minor;
    char version_revision;
    uint8_t language_id; /* 1 = US English */
    char info[60];
    uint32_t min_asm_version;
    uint32_t file_usage;
    void *entry_point;
    uint32_t magic[3]; /* 0, 1, 2 */
} AppletHeader;

typedef enum {
    MSG_INIT = 0x18,
    MSG_SETFOCUS = 0x19,
    MSG_KILLFOCUS = 0x1A,
    MSG_CHAR = 0x20, /* param: the character; Enter is '\r', Tab is '\t' */
    MSG_KEY = 0x21,  /* param: key code | KEY_MOD_* bits */
} Message;

/* Raw key codes (low 7 bits of a MSG_KEY param). */
enum {
    KEY_BACKSPACE = 0x03,
    KEY_DOWN = 0x0D,
    KEY_HOME = 0x1F,
    KEY_R = 0x23,
    KEY_END = 0x3E,
    KEY_ESC = 0x48,
    KEY_LEFT = 0x49,
    KEY_RIGHT = 0x4A,
    KEY_UP = 0x4B,
    KEY_DELETE = 0x50,
};

enum {
    KEY_CODE_MASK = 0x007F,
    KEY_MOD_KEY_UP = 0x0080,
    KEY_MOD_CAPS_LOCK = 0x0200,
    KEY_MOD_LEFTSHIFT = 0x0400,
    KEY_MOD_RIGHTSHIFT = 0x0800,
    KEY_MOD_ALT = 0x1000,
    KEY_MOD_CMD = 0x4000,
    KEY_MOD_CTRL = 0x8000,
};

/* SetCursorMode values. betawise documents 0x0C (hidden) and 0x0F (shown).
 * They are HD44780 "display control" bytes, which is the controller the
 * 3000 has, so 0x0D (blinking block) and 0x0E (underline) should give vim's
 * two cursor shapes. Unverified: if either misbehaves, use 0x0F for both. */
enum {
    CURSOR_HIDE = 0x0C,
    CURSOR_UNDERLINE = 0x0E,
    CURSOR_BLOCK = 0x0D,
};

/* OS calls (A-line traps). Rows and columns count from 1. */
void ClearScreen(void);
void SetCursor(uint8_t row, uint8_t col, uint8_t cursor_mode);
void PutChar(char c);
void SetCursorMode(uint8_t cursor_mode);

#endif
