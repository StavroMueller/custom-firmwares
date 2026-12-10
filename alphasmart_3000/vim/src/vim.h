/* A vim-style modal editor engine, small enough for a 68000 with no OS.
 *
 * The engine owns no hardware and allocates nothing. A front end (the
 * AlphaSmart applet, the Linux terminal host, the tests) supplies memory,
 * feeds keys in with vim_key(), and draws whatever vim_render() fills in.
 * Call vim_render() after every key: it also scrolls the view to follow
 * the cursor, so skipping renders changes where the view ends up.
 */
#ifndef VIM_VIM_H
#define VIM_VIM_H

#include <stdbool.h>
#include <stdint.h>

#include "text.h"

#define VIM_MAX_ROWS 8
#define VIM_MAX_COLS 80

/* Keys: printable ASCII as itself, plus these. */
enum {
    VK_BACKSPACE = 0x08,
    VK_TAB = 0x09,
    VK_ENTER = 0x0D,
    VK_CTRL_R = 0x12,
    VK_ESC = 0x1B,
    VK_DELETE = 0x7F,
    VK_LEFT = 0x100,
    VK_RIGHT,
    VK_UP,
    VK_DOWN,
    VK_HOME,
    VK_END,
};

typedef enum { VIM_NORMAL, VIM_INSERT, VIM_CMDLINE } VimMode;
typedef enum { VIM_CURSOR_BLOCK, VIM_CURSOR_UNDERLINE } VimCursorStyle;

/* Things only the front end can do, raised by :w / :q / :wq / :x. */
enum { VIM_REQUEST_SAVE = 1, VIM_REQUEST_QUIT = 2 };

typedef struct {
    char *text;
    uint32_t text_cap;
    uint8_t *undo;
    uint32_t undo_cap;
    char *yank;
    uint32_t yank_cap;
} VimMemory;

typedef struct {
    char cells[VIM_MAX_ROWS][VIM_MAX_COLS];
    uint8_t rows, cols;
    uint8_t cursor_row, cursor_col;
    VimCursorStyle cursor_style;
} VimScreen;

typedef struct {
    Text text;
    uint32_t cursor;
    uint32_t top; /* first character of the top screen row */
    uint8_t rows, cols;
    VimMode mode;

    char pending[16]; /* keys of the normal-mode command typed so far */
    uint8_t pending_len;
    uint32_t want_col; /* column j/k aim for; VIM_COL_END after '$' */

    char *yank; /* the unnamed register */
    uint32_t yank_len, yank_cap;
    bool yank_linewise;

    char cmdline[VIM_MAX_COLS];
    uint8_t cmdline_len;
    char cmdline_kind; /* ':', '/' or '?' */
    char cmdline_op;   /* operator waiting for a search to finish (d/foo), or 0 */

    char search[VIM_MAX_COLS];
    uint8_t search_len;
    bool search_backward;

    char find_kind; /* last f/F/t/T, for ; and , */
    char find_char;

    char message[VIM_MAX_COLS + 1]; /* shown on the bottom row until the next key */
    uint8_t requests;
} Vim;

void vim_init(Vim *v, const VimMemory *mem, uint8_t rows, uint8_t cols);
bool vim_load(Vim *v, const char *text, uint32_t len); /* false if too big */
void vim_key(Vim *v, int key);
void vim_render(Vim *v, VimScreen *screen);

void vim_message(Vim *v, const char *msg);
uint8_t vim_take_requests(Vim *v); /* returns and clears VIM_REQUEST_* bits */

#endif
