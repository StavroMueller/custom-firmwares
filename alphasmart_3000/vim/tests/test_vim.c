/* Keystroke-script tests for the vim engine.
 *
 * Each test loads some text, types keys in vim notation ("dw", "<Esc>",
 * "<C-r>"), and checks the resulting text, cursor and screen. A '|' in the
 * expected text marks where the cursor must be.
 */
#include <stdio.h>
#include <string.h>

#include "../src/vim.h"

static int failures, checks;

static char text_mem[4096], yank_mem[512];
static uint8_t undo_mem[2048];

static void fresh(Vim *v, const char *text, uint32_t undo_cap, uint32_t text_cap)
{
    VimMemory mem = {text_mem, text_cap, undo_mem, undo_cap, yank_mem, sizeof yank_mem};
    vim_init(v, &mem, 4, 40);
    vim_load(v, text, (uint32_t)strlen(text));
}

static int parse_special(const char **s)
{
    static const struct { const char *name; int key; } names[] = {
        {"<Esc>", VK_ESC},   {"<CR>", VK_ENTER},  {"<BS>", VK_BACKSPACE},
        {"<Del>", VK_DELETE}, {"<C-r>", VK_CTRL_R}, {"<Up>", VK_UP},
        {"<Down>", VK_DOWN}, {"<Left>", VK_LEFT}, {"<Right>", VK_RIGHT},
        {"<Home>", VK_HOME}, {"<End>", VK_END},   {"<Tab>", VK_TAB},
    };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        size_t n = strlen(names[i].name);
        if (strncmp(*s, names[i].name, n) == 0) {
            *s += n;
            return names[i].key;
        }
    }
    return *(*s)++;
}

static void type(Vim *v, const char *keys)
{
    while (*keys)
        vim_key(v, parse_special(&keys));
}

/* The text with a '|' inserted at the cursor. */
static const char *with_cursor(const Vim *v)
{
    static char buf[8192];
    uint32_t c = v->cursor;
    memcpy(buf, v->text.data, c);
    buf[c] = '|';
    memcpy(buf + c + 1, v->text.data + c, v->text.len - c);
    buf[v->text.len + 1] = '\0';
    return buf;
}

#define CHECK(cond, ...)                                                        \
    do {                                                                        \
        checks++;                                                               \
        if (!(cond)) {                                                          \
            failures++;                                                         \
            printf("FAIL %s:%d: ", __func__, __LINE__);                         \
            printf(__VA_ARGS__);                                                \
            printf("\n");                                                       \
        }                                                                       \
    } while (0)

/* Load `before`, type `keys`, expect `after` (with '|' at the cursor). */
#define EXPECT(before, keys, after)                                             \
    do {                                                                        \
        Vim v_;                                                                 \
        fresh(&v_, before, sizeof undo_mem, sizeof text_mem);                   \
        type(&v_, keys);                                                        \
        const char *got_ = with_cursor(&v_);                                    \
        CHECK(strcmp(got_, after) == 0, "%s  [%s]\n    want: %s\n    got:  %s", \
              #before, keys, after, got_);                                      \
    } while (0)

static void render_rows(Vim *v, char rows[][41])
{
    VimScreen s;
    vim_render(v, &s);
    for (int r = 0; r < s.rows; r++) {
        memcpy(rows[r], s.cells[r], 40);
        int end = 40;
        while (end > 0 && rows[r][end - 1] == ' ')
            end--;
        rows[r][end] = '\0';
    }
}

/* -- motions ------------------------------------------------------------- */

static void test_word_motions(void)
{
    EXPECT("one two three", "w", "one |two three");
    EXPECT("one two three", "2w", "one two |three");
    EXPECT("one two three", "e", "on|e two three");
    EXPECT("one two three", "$b", "one two |three");
    EXPECT("foo.bar baz", "w", "foo|.bar baz");
    EXPECT("foo.bar baz", "W", "foo.bar |baz");
    EXPECT("foo.bar baz", "E", "foo.ba|r baz");
    EXPECT("end\n\nnext", "w", "end\n|\nnext");   /* an empty line is a word */
    EXPECT("end\n\nnext", "ww", "end\n\n|next");
    EXPECT("one\ntwo", "w", "one\n|two");
}

static void test_line_motions(void)
{
    EXPECT("  indented", "$0", "|  indented");
    EXPECT("  indented", "$^", "  |indented");
    EXPECT("abc def", "$", "abc de|f");
    EXPECT("a,b,c,d", "f,", "a|,b,c,d");
    EXPECT("a,b,c,d", "2f,", "a,b|,c,d");
    EXPECT("a,b,c,d", "f,;;", "a,b,c|,d");
    EXPECT("a,b,c,d", "$F,", "a,b,c|,d");
    EXPECT("a,b,c,d", "t,", "|a,b,c,d");          /* already just before it */
    EXPECT("a,b,c,d", "lt,", "a,|b,c,d");
    EXPECT("a,b,c,d", "f,;,", "a|,b,c,d");
    EXPECT("abc", "fz", "|abc");                  /* not found: no move */
}

static void test_vertical_motions(void)
{
    EXPECT("long line\nab\nlong line", "6ljj", "long line\nab\nlong l|ine");
    EXPECT("abc\ndefgh", "$j", "abc\ndefg|h");     /* $ sticks to line end */
    EXPECT("one\ntwo\nthree", "G", "one\ntwo\n|three");
    EXPECT("one\ntwo\nthree", "Ggg", "|one\ntwo\nthree");
    EXPECT("one\ntwo\nthree", "2G", "one\n|two\nthree");
    EXPECT("one\n  two", "<CR>", "one\n  |two");
    EXPECT("one\ntwo", "<Down>", "one\n|two");
    EXPECT("a\nb\nc", "99j", "a\nb\n|c");
}

static void test_paragraph_motions(void)
{
    EXPECT("p1 a\np1 b\n\np2", "}", "p1 a\np1 b\n|\np2");
    EXPECT("p1 a\np1 b\n\np2", "}}", "p1 a\np1 b\n\np|2");   /* last } ends on the last char */
    EXPECT("p1\n\np2 a\np2 b", "G{", "p1\n|\np2 a\np2 b");
}

/* -- operators ----------------------------------------------------------- */

static void test_delete(void)
{
    EXPECT("abc", "x", "|bc");
    EXPECT("abc", "$x", "a|b");
    EXPECT("abc", "3x", "|");
    EXPECT("abc", "$X", "a|c");
    EXPECT("one two three", "dw", "|two three");
    EXPECT("one two three", "d2w", "|three");
    EXPECT("one two three", "2dw", "|three");
    EXPECT("one two three", "65536d65536l", "|"); /* product would wrap to 0 */
    EXPECT("one two\nnext", "wdw", "one| \nnext");  /* dw keeps the line break */
    EXPECT("one two three", "wde", "one | three");
    EXPECT("one two three", "wD", "one| ");
    EXPECT("one two three", "$db", "one two |e");
    EXPECT("a,b,c", "dt,", "|,b,c");
    EXPECT("a,b,c", "df,", "|b,c");
}

static void test_delete_lines(void)
{
    EXPECT("one\ntwo\nthree", "dd", "|two\nthree");
    EXPECT("one\ntwo\nthree", "jdd", "one\n|three");
    EXPECT("one\ntwo\nthree", "Gdd", "one\n|two");
    EXPECT("one\ntwo\nthree", "2dd", "|three");
    EXPECT("one\ntwo\nthree", "dj", "|three");
    EXPECT("one\ntwo\nthree", "jdk", "|three");
    EXPECT("one\ntwo\nthree", "dG", "|");
    EXPECT("only", "dd", "|");
    EXPECT("p1 a\np1 b\n\np2", "d}", "|\np2");      /* exclusive -> linewise */
}

static void test_change(void)
{
    EXPECT("one two", "cwONE<Esc>", "ON|E two");    /* cw acts like ce */
    EXPECT("one two", "ccnew<Esc>", "ne|w");
    EXPECT("one\ntwo", "ccnew<Esc>", "ne|w\ntwo");
    EXPECT("one two", "wCend<Esc>", "one en|d");
    EXPECT("abc", "sX<Esc>", "|Xbc");
    EXPECT("one two", "Snew<Esc>", "ne|w");
    EXPECT("a(bc)d", "lct)X<Esc>", "a|X)d");
}

static void test_yank_put(void)
{
    EXPECT("one\ntwo", "yyp", "one\n|one\ntwo");
    EXPECT("one\ntwo", "yyjp", "one\ntwo\n|one");    /* below the last line */
    EXPECT("one\ntwo", "jyyP", "one\n|two\ntwo");
    EXPECT("one\ntwo", "yy2p", "one\n|one\none\ntwo");
    EXPECT("one two", "ywP", "one| one two");
    EXPECT("one two", "yw$p", "one twoone| ");
    EXPECT("abc", "xp", "b|ac");                     /* classic swap */
    EXPECT("one\ntwo", "ddp", "two\n|one");
    EXPECT("abc", "p", "|abc");                      /* empty register */
}

/* -- other commands ------------------------------------------------------ */

static void test_insert_commands(void)
{
    EXPECT("bc", "ia<Esc>", "|abc");
    EXPECT("ac", "ab<Esc>", "a|bc");
    EXPECT("  x", "$I-<Esc>", "  |-x");
    EXPECT("ab", "Ac<Esc>", "ab|c");
    EXPECT("one\nthree", "otwo<Esc>", "one\ntw|o\nthree");
    EXPECT("two", "Oone<Esc>", "on|e\ntwo");
    EXPECT("", "ihi<CR>there<Esc>", "hi\nther|e");
    EXPECT("abc", "A<BS><BS>X<Esc>", "a|X");
    EXPECT("abc", "i<Del><Esc>", "|bc");
    EXPECT("ab", "i<Right>X<Esc>", "a|Xb");
    EXPECT("", "i<Esc>", "|");
}

static void test_misc_commands(void)
{
    EXPECT("one\n  two", "J", "one| two");
    EXPECT("a\nb\nc", "3J", "a b| c");
    EXPECT("one\n\nx", "J", "on|e\nx");
    EXPECT("abc", "rx", "|xbc");
    EXPECT("abc", "2rx", "x|xc");
    EXPECT("abc", "5rx", "|abc");                    /* too few chars: no-op */
    EXPECT("aBc", "~~", "Ab|c");
    EXPECT("q", "zq", "|q");                         /* unknown: ignored */
    EXPECT("q", "d<Esc>x", "|");                     /* Esc cancels a pending op */
}

static void test_undo_redo(void)
{
    EXPECT("abc", "xu", "|abc");
    EXPECT("abc", "xxuu", "|abc");
    EXPECT("abc", "xxuu<C-r>", "|bc");
    EXPECT("abc", "3xu", "|abc");                    /* one change, one undo */
    EXPECT("x", "ahello<CR>world<Esc>u", "|x");      /* insert session = one change */
    EXPECT("x", "ahello<Esc>u<C-r>", "x|hello");
    EXPECT("abc", "u", "|abc");
    EXPECT("abc", "xuix<Esc><C-r>", "|xabc");        /* a new edit drops redo */
    EXPECT("one two", "cwX<Esc>u", "|one two");
    EXPECT("a\nb", "ddpu", "|b");
}

static void test_search(void)
{
    EXPECT("one two one", "/one<CR>", "one two |one");
    EXPECT("one two one", "/one<CR>n", "|one two one");   /* wraps */
    EXPECT("one two one", "$?one<CR>n", "|one two one");
    EXPECT("one two one", "/one<CR>N", "|one two one");
    EXPECT("one two one", "/zzz<CR>", "|one two one");
    EXPECT("one two one", "d/two<CR>", "|two one");
    EXPECT("abc", "/<Esc>", "|abc");
    EXPECT("one two one", "c/one<CR>X<Esc>", "|Xone");
    EXPECT("one two one", "y/two<CR>P", "one| one two one");
    EXPECT("one two", "d/zzz<CR>", "|one two");           /* not found: nothing */
    EXPECT("one two", "d/<Esc>x", "|ne two");             /* Esc drops the operator */
}

static void test_ex_commands(void)
{
    EXPECT("one\ntwo\nthree", ":3<CR>", "one\ntwo\n|three");
    EXPECT("one\ntwo\nthree", ":$<CR>", "one\ntwo\n|three");
    EXPECT("one\ntwo", ":<BS>j", "one\n|two");       /* BS on empty line cancels */

    Vim v;
    fresh(&v, "x", sizeof undo_mem, sizeof text_mem);
    type(&v, ":w<CR>");
    CHECK(vim_take_requests(&v) == VIM_REQUEST_SAVE, ":w requests save");
    CHECK(vim_take_requests(&v) == 0, "requests clear after taking");
    type(&v, ":wq<CR>");
    CHECK(vim_take_requests(&v) == (VIM_REQUEST_SAVE | VIM_REQUEST_QUIT), ":wq");
    type(&v, ":q<CR>");
    CHECK(vim_take_requests(&v) == VIM_REQUEST_QUIT, ":q");
    type(&v, ":bogus<CR>");
    CHECK(strcmp(v.message, "Not an editor command: bogus") == 0, "msg: %s", v.message);
    type(&v, "l");
    CHECK(v.message[0] == '\0', "message clears on the next key");
}

/* -- screen ---------------------------------------------------------------- */

static void test_render_word_wrap(void)
{
    Vim v;
    char rows[4][41];
    fresh(&v, "The quick brown fox jumps over the lazy dog and keeps running.", sizeof undo_mem,
          sizeof text_mem);
    render_rows(&v, rows);
    CHECK(strcmp(rows[0], "The quick brown fox jumps over the lazy") == 0, "row0 '%s'", rows[0]);
    CHECK(strcmp(rows[1], "dog and keeps running.") == 0, "row1 '%s'", rows[1]);
    CHECK(strcmp(rows[2], "~") == 0 && strcmp(rows[3], "~") == 0, "tildes past the end");

    type(&v, "gj");
    CHECK(strcmp(with_cursor(&v) + 40, "|dog and keeps running.") == 0, "gj -> %s", with_cursor(&v));
    type(&v, "gk");
    CHECK(v.cursor == 0, "gk back to the top row");
}

static void test_render_hard_wrap_and_cursor(void)
{
    Vim v;
    VimScreen s;
    char word[61];
    memset(word, 'x', 60);
    word[60] = '\0';
    fresh(&v, word, sizeof undo_mem, sizeof text_mem);
    type(&v, "$");
    vim_render(&v, &s);
    CHECK(s.cursor_row == 1 && s.cursor_col == 19, "cursor %d,%d", s.cursor_row, s.cursor_col);
    CHECK(s.cursor_style == VIM_CURSOR_BLOCK, "block cursor in normal mode");
    type(&v, "a");
    vim_render(&v, &s);
    CHECK(s.cursor_style == VIM_CURSOR_UNDERLINE, "underline cursor in insert mode");
}

static void test_render_scrolls(void)
{
    Vim v;
    char rows[4][41];
    fresh(&v, "1\n2\n3\n4\n5\n6\n7", sizeof undo_mem, sizeof text_mem);
    type(&v, "4j");
    render_rows(&v, rows);
    CHECK(strcmp(rows[0], "2") == 0 && strcmp(rows[3], "5") == 0, "scrolled to %s..%s", rows[0], rows[3]);
    type(&v, "G");
    render_rows(&v, rows);
    CHECK(strcmp(rows[0], "4") == 0 && strcmp(rows[3], "7") == 0, "G shows the end");
    type(&v, "gg");
    render_rows(&v, rows);
    CHECK(strcmp(rows[0], "1") == 0, "gg scrolls back");
}

static void test_render_command_line(void)
{
    Vim v;
    VimScreen s;
    char rows[4][41];
    fresh(&v, "1\n2\n3\n4\n5", sizeof undo_mem, sizeof text_mem);
    type(&v, "3j:12");
    vim_render(&v, &s);
    render_rows(&v, rows);
    CHECK(strcmp(rows[3], ":12") == 0, "cmdline row '%s'", rows[3]);
    CHECK(s.cursor_row == 3 && s.cursor_col == 3, "cursor on cmdline");
    CHECK(strcmp(rows[2], "4") == 0, "text scrolled above the cmdline: '%s'", rows[2]);
}

/* -- memory limits --------------------------------------------------------- */

static void test_undo_journal_overflow(void)
{
    Vim v;
    fresh(&v, "abcdefghij", 64, sizeof text_mem); /* room for ~4 one-byte records */
    type(&v, "xxxxxx");
    type(&v, "uuuuuu");
    CHECK(v.text.len < 10 && v.text.len >= 6, "oldest changes dropped, len %u", v.text.len);
    CHECK(strcmp(v.message, "Already at oldest change") == 0, "msg: %s", v.message);
}

static void test_text_full(void)
{
    Vim v;
    fresh(&v, "abc", sizeof undo_mem, 5);
    type(&v, "Axyz");
    CHECK(strcmp(v.message, "Text is full") == 0, "msg: %s", v.message);
    type(&v, "<Esc>");
    CHECK(strcmp(with_cursor(&v), "abcx|y") == 0, "fills to capacity: %s", with_cursor(&v));
}

/* -- fuzz ------------------------------------------------------------------ */

static uint32_t rng_state = 12345;

static uint32_t rng(void) /* xorshift32: deterministic, so failures reproduce */
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static int random_key(void)
{
    static const char keys[] = "hjklwbeWBE0^$Ggfjk;,nN{}xXdDcCsSyYpPJr~uiaIAoO/?:123 abc,.\n";
    static const int special[] = {VK_ESC, VK_ESC, VK_ENTER, VK_BACKSPACE, VK_DELETE, VK_CTRL_R,
                                  VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_HOME, VK_END};
    if (rng() % 6 == 0)
        return special[rng() % (sizeof special / sizeof special[0])];
    return keys[rng() % (sizeof keys - 1)];
}

static void check_invariants(Vim *v, int session, int step)
{
    VimScreen s;
    bool ok = v->cursor <= v->text.len;
    if (ok && v->mode == VIM_NORMAL && v->cursor < v->text.len && v->text.data[v->cursor] == '\n')
        ok = v->cursor == 0 || v->text.data[v->cursor - 1] == '\n'; /* only on empty lines */
    vim_render(v, &s);
    ok = ok && s.cursor_row < s.rows && s.cursor_col < s.cols;
    CHECK(ok, "session %d step %d: cursor %u len %u mode %d screen %d,%d", session, step,
          v->cursor, v->text.len, v->mode, s.cursor_row, s.cursor_col);
}

static void test_fuzz(void)
{
    static char text[2048], yank[256], start[2048], end[2048];
    static uint8_t undo[1 << 20]; /* big enough that no history is dropped */
    const char *seed = "The quick brown fox\n\njumps over the lazy dog, again and again.\nend";

    for (int session = 0; session < 3000; session++) {
        Vim v;
        VimMemory mem = {text, sizeof text, undo, sizeof undo, yank, sizeof yank};
        vim_init(&v, &mem, 4, 40);
        vim_load(&v, seed, (uint32_t)strlen(seed));
        uint32_t start_len = v.text.len;
        memcpy(start, v.text.data, start_len);

        for (int step = 0; step < 200; step++) {
            vim_key(&v, random_key());
            vim_take_requests(&v);
            check_invariants(&v, session, step);
        }
        type(&v, "<Esc><Esc><Esc>");
        uint32_t end_len = v.text.len;
        memcpy(end, v.text.data, end_len);

        int undone = 0;
        for (; undone < 1000; undone++) {
            type(&v, "u");
            if (strcmp(v.message, "Already at oldest change") == 0)
                break;
        }
        CHECK(v.text.len == start_len && memcmp(v.text.data, start, start_len) == 0,
              "session %d: undoing everything did not restore the original", session);

        /* Redo exactly what was undone. (Redoing *everything* can go further:
         * the session may have ended with redo history of its own.) */
        for (int i = 0; i < undone; i++)
            type(&v, "<C-r>");
        CHECK(v.text.len == end_len && memcmp(v.text.data, end, end_len) == 0,
              "session %d: redo did not return to the final text", session);
        if (failures)
            return; /* the first failing session is the useful one */
    }
}

int main(void)
{
    test_word_motions();
    test_line_motions();
    test_vertical_motions();
    test_paragraph_motions();
    test_delete();
    test_delete_lines();
    test_change();
    test_yank_put();
    test_insert_commands();
    test_misc_commands();
    test_undo_redo();
    test_search();
    test_ex_commands();
    test_render_word_wrap();
    test_render_hard_wrap_and_cursor();
    test_render_scrolls();
    test_render_command_line();
    test_undo_journal_overflow();
    test_text_full();
    test_fuzz();

    printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
