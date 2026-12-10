/* Reference for the applet emulator test: runs engine keys (decimal, one
 * per line on stdin) through the engine exactly as the applet does, then
 * prints the 4x40 screen and the cursor. tests/applet_emu.py runs the
 * same keys through the real m68k applet binary and compares. */
#include <stdio.h>

#include "../src/vim.h"

/* Same sizes and screen as applet/main.c. */
enum { ROWS = 4, COLS = 40, TEXT_BYTES = 8192, UNDO_BYTES = 3072, YANK_BYTES = 1024 };

int main(void)
{
    static char text[TEXT_BYTES], yank[YANK_BYTES];
    static uint8_t undo[UNDO_BYTES];
    static Vim v;
    static VimScreen s;
    VimMemory mem = {text, sizeof text, undo, sizeof undo, yank, sizeof yank};
    vim_init(&v, &mem, ROWS, COLS);

    vim_render(&v, &s);
    int key;
    while (scanf("%d", &key) == 1) {
        vim_key(&v, key);
        /* Mirrors handle_requests() in applet/main.c. */
        uint8_t req = vim_take_requests(&v);
        if (req & VIM_REQUEST_QUIT)
            vim_message(&v, "Press Applets to leave; text is kept");
        else if (req & VIM_REQUEST_SAVE)
            vim_message(&v, "Text is kept in applet RAM");
        /* Render every key like a real front end: rendering scrolls, so
         * the scroll position depends on what was drawn along the way. */
        vim_render(&v, &s);
    }

    for (int r = 0; r < ROWS; r++)
        printf("%.*s\n", COLS, s.cells[r]);
    printf("%d %d %d\n", s.cursor_row, s.cursor_col, s.cursor_style);
    return 0;
}
