/* Try the engine in a terminal, on a screen the size of the AlphaSmart's.
 *
 *   vimhost [-r rows] [-c cols] [file]
 *
 * Draws a framed rows x cols "LCD" (4 x 40 by default, like the 3000) with
 * the same memory limits as the applet. :w writes the file, :q leaves, and
 * Ctrl-C always leaves (without saving), in case something goes wrong.
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "../src/vim.h"

/* Same as applet/main.c, so what fits here fits on the device. */
enum { TEXT_BYTES = 8192, UNDO_BYTES = 3072, YANK_BYTES = 1024 };

static struct termios saved_termios;

static void restore_terminal(void)
{
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_termios);
    fputs("\033[0 q\033[?25h\n", stdout); /* default cursor, visible */
    fflush(stdout);
}

static void raw_terminal(void)
{
    struct termios t;
    tcgetattr(STDIN_FILENO, &saved_termios);
    atexit(restore_terminal);
    t = saved_termios;
    t.c_lflag &= ~(tcflag_t)(ECHO | ICANON | ISIG | IEXTEN);
    t.c_iflag &= ~(tcflag_t)(IXON | ICRNL | BRKINT | INPCK | ISTRIP);
    t.c_oflag &= ~(tcflag_t)OPOST;
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &t);
}

/* A byte, or -1 if none arrives within timeout_ms (-1 waits forever). */
static int read_byte(int timeout_ms)
{
    struct pollfd p = {STDIN_FILENO, POLLIN, 0};
    unsigned char c;
    if (poll(&p, 1, timeout_ms) <= 0 || read(STDIN_FILENO, &c, 1) != 1)
        return -1;
    return c;
}

/* Terminal escape sequences for the keys the AlphaSmart has. A lone Esc is
 * told apart from the start of a sequence by a short wait. */
static int read_key(void)
{
    int c = read_byte(-1);
    if (c == 0x7F)
        return VK_BACKSPACE; /* most terminals send DEL for Backspace */
    if (c != VK_ESC)
        return c;
    int c1 = read_byte(30);
    if (c1 != '[' && c1 != 'O')
        return VK_ESC; /* a following byte, if any, is dropped */
    int c2 = read_byte(30);
    switch (c2) {
    case 'A': return VK_UP;
    case 'B': return VK_DOWN;
    case 'C': return VK_RIGHT;
    case 'D': return VK_LEFT;
    case 'H': return VK_HOME;
    case 'F': return VK_END;
    }
    if (c2 >= '0' && c2 <= '9' && read_byte(30) == '~') {
        switch (c2) {
        case '1': case '7': return VK_HOME;
        case '4': case '8': return VK_END;
        case '3': return VK_DELETE;
        }
    }
    return -1; /* some other key: ignore it */
}

static void draw(Vim *v, const char *name)
{
    VimScreen s;
    vim_render(v, &s);
    printf("\033[H\033[2J%s (%dx%d)\r\n+", name, s.rows, s.cols);
    for (int c = 0; c < s.cols; c++)
        putchar('-');
    fputs("+\r\n", stdout);
    for (int r = 0; r < s.rows; r++)
        printf("|%.*s|\r\n", s.cols, s.cells[r]);
    putchar('+');
    for (int c = 0; c < s.cols; c++)
        putchar('-');
    fputs("+\r\nCtrl-C quits without saving\r\n", stdout);
    /* Frame offsets: one title row and one border row, one border column. */
    printf("\033[%d;%dH\033[%d q", s.cursor_row + 3, s.cursor_col + 2,
           s.cursor_style == VIM_CURSOR_BLOCK ? 2 : 4);
    fflush(stdout);
}

static bool save(Vim *v, const char *path)
{
    char msg[VIM_MAX_COLS + 1];
    FILE *f = path ? fopen(path, "wb") : NULL;
    if (!path) {
        vim_message(v, "No file name");
        return false;
    }
    if (!f || fwrite(v->text.data, 1, v->text.len, f) != v->text.len || fclose(f) != 0) {
        snprintf(msg, sizeof msg, "Can't write: %s", strerror(errno));
        vim_message(v, msg);
        return false;
    }
    snprintf(msg, sizeof msg, "\"%s\" %luB written", path, (unsigned long)v->text.len);
    vim_message(v, msg);
    return true;
}

static void load(Vim *v, const char *path)
{
    static char buf[TEXT_BYTES + 1];
    FILE *f = fopen(path, "rb");
    if (!f) {
        vim_message(v, "[New file]");
        return;
    }
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (n > TEXT_BYTES || !vim_load(v, buf, (uint32_t)n))
        vim_message(v, "File too big for the device's 8 KB");
}

static int usage(void)
{
    fputs("usage: vimhost [-r rows] [-c cols] [file]\n", stderr);
    return 2;
}

int main(int argc, char **argv)
{
    int rows = 4, cols = 40, opt;
    while ((opt = getopt(argc, argv, "r:c:")) != -1) {
        if (opt == 'r')
            rows = atoi(optarg);
        else if (opt == 'c')
            cols = atoi(optarg);
        else
            return usage();
    }
    if (argc - optind > 1 || rows < 2 || rows > VIM_MAX_ROWS || cols < 10 || cols > VIM_MAX_COLS)
        return usage();
    const char *path = optind < argc ? argv[optind] : NULL;

    static char text[TEXT_BYTES], yank[YANK_BYTES];
    static uint8_t undo[UNDO_BYTES];
    static Vim v;
    VimMemory mem = {text, sizeof text, undo, sizeof undo, yank, sizeof yank};
    vim_init(&v, &mem, (uint8_t)rows, (uint8_t)cols);
    if (path)
        load(&v, path);

    if (!isatty(STDIN_FILENO)) {
        fputs("vimhost needs a terminal\n", stderr);
        return 1;
    }
    raw_terminal();
    for (;;) {
        draw(&v, path ? path : "[No Name]");
        int key = read_key();
        if (key == 0x03) /* Ctrl-C */
            return 0;
        if (key < 0)
            continue;
        vim_key(&v, key);
        uint8_t req = vim_take_requests(&v);
        bool saved = (req & VIM_REQUEST_SAVE) && save(&v, path);
        if ((req & VIM_REQUEST_QUIT) && (saved || !(req & VIM_REQUEST_SAVE)))
            return 0;
    }
}
