#include "vim.h"

#include <string.h>

#include "layout.h"

#define VIM_COL_END 0xFFFFFFFFu
#define NO_POS 0xFFFFFFFFu
#define MAX_COUNT 99999u

/* Two-key g commands get codes outside the character range. */
enum { KEY_GG = 0x200, KEY_GJ, KEY_GK };

typedef enum { PARSE_MORE, PARSE_BAD, PARSE_DONE } ParseResult;

/* One complete normal-mode command: [count] [op [count]] key [arg]. */
typedef struct {
    uint32_t count; /* 0 when no count was typed */
    char op;        /* 'd', 'c', 'y', or 0 */
    int key;        /* motion or command; equals op for dd / cc / yy */
    char arg;       /* the character after f F t T r */
} Cmd;

typedef struct {
    uint32_t pos;
    bool ok;        /* false: the motion failed, do nothing */
    bool linewise;  /* j k G gg + - */
    bool inclusive; /* e f t $: the target character is part of the range */
    bool vertical;  /* keep the remembered column */
} Motion;

/* -- small helpers ---------------------------------------------------------- */

static uint32_t min_u32(uint32_t a, uint32_t b) { return a < b ? a : b; }
static uint32_t max_u32(uint32_t a, uint32_t b) { return a > b ? a : b; }

/* 2d3w deletes 6 words. Counts go up to MAX_COUNT, so the product can pass
 * 2^32; operands below 2^16 cannot, and anything bigger saturates anyway. */
static uint32_t mul_count(uint32_t a, uint32_t b)
{
    if (a > 0xFFFF || b > 0xFFFF)
        return MAX_COUNT;
    return min_u32(a * b, MAX_COUNT);
}

static bool is_blank(char c) { return c == ' ' || c == '\t'; }
static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static bool is_printable(int k) { return k == VK_TAB || (k >= 0x20 && k < 0x7F); }

static bool is_word_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || is_digit(c) || c == '_' ||
           (unsigned char)c >= 0x80;
}

/* 0 = blank or newline, 1 = word, 2 = punctuation. WORDs merge 1 and 2. */
static int char_class(char c, bool bigword)
{
    if (c == ' ' || c == '\t' || c == '\n' || c == '\0')
        return 0;
    if (bigword || is_word_char(c))
        return 1;
    return 2;
}

static uint32_t first_nonblank(const Text *t, uint32_t pos)
{
    uint32_t p = line_start(t, pos);
    while (p < t->len && is_blank(t->data[p]))
        p++;
    return p;
}

/* Start of the next line, or NO_POS on the last line. */
static uint32_t next_line(const Text *t, uint32_t pos)
{
    uint32_t e = line_end(t, pos);
    return e < t->len ? e + 1 : NO_POS;
}

static uint32_t goto_line(const Text *t, uint32_t number) /* 1-based, clamped */
{
    uint32_t s = 0;
    for (uint32_t i = 1; i < number; i++) {
        uint32_t nx = next_line(t, s);
        if (nx == NO_POS)
            break;
        s = nx;
    }
    return s;
}

/* A line with no characters. `s` must be a line start. */
static bool is_empty_line(const Text *t, uint32_t s)
{
    return s >= t->len || t->data[s] == '\n';
}

static void remember_col(Vim *v)
{
    v->want_col = v->cursor - line_start(&v->text, v->cursor);
}

/* In normal mode the cursor sits on a character, never on a line's '\n'
 * (an empty line is the exception: there is nothing else to sit on). */
static void clamp_normal(Vim *v)
{
    const Text *t = &v->text;
    if (v->cursor > t->len)
        v->cursor = t->len;
    bool past_line = v->cursor == t->len || t->data[v->cursor] == '\n';
    if (past_line && v->cursor > line_start(t, v->cursor))
        v->cursor--;
}

void vim_message(Vim *v, const char *msg)
{
    uint8_t n = 0;
    while (msg[n] && n < v->cols)
        n++;
    memcpy(v->message, msg, n);
    v->message[n] = '\0';
}

static void message_with(Vim *v, const char *prefix, const char *s, uint8_t len)
{
    char buf[VIM_MAX_COLS + 1];
    uint8_t n = 0;
    while (*prefix && n < VIM_MAX_COLS)
        buf[n++] = *prefix++;
    for (uint8_t i = 0; i < len && n < VIM_MAX_COLS; i++)
        buf[n++] = s[i];
    buf[n] = '\0';
    vim_message(v, buf);
}

static bool insert_or_complain(Vim *v, uint32_t pos, const char *s, uint32_t n)
{
    if (text_insert(&v->text, pos, s, n))
        return true;
    vim_message(v, "Text is full");
    return false;
}

/* -- parsing ---------------------------------------------------------------- */

static bool is_motion_key(int k)
{
    switch (k) {
    case 'h': case 'j': case 'k': case 'l': case '+': case '-':
    case 'w': case 'b': case 'e': case 'W': case 'B': case 'E':
    case '0': case '^': case '$': case 'G': case '{': case '}':
    case 'f': case 'F': case 't': case 'T': case ';': case ',':
    case 'n': case 'N': case KEY_GG: case KEY_GJ: case KEY_GK:
        return true;
    }
    return false;
}

static bool is_command_key(int k)
{
    switch (k) {
    case 'i': case 'a': case 'I': case 'A': case 'o': case 'O':
    case 'x': case 'X': case 'D': case 'C': case 's': case 'S': case 'Y':
    case 'p': case 'P': case 'J': case 'r': case '~': case 'u': case VK_CTRL_R:
    case ':': case '/': case '?':
        return true;
    }
    return false;
}

static bool takes_char_arg(char c)
{
    return c == 'f' || c == 'F' || c == 't' || c == 'T' || c == 'r';
}

static uint32_t read_count(const char *p, uint8_t len, uint8_t *i)
{
    uint32_t n = 0;
    if (*i < len && p[*i] >= '1' && p[*i] <= '9')
        while (*i < len && is_digit(p[*i]))
            n = min_u32(n * 10 + (uint32_t)(p[(*i)++] - '0'), MAX_COUNT);
    return n;
}

static ParseResult parse(const char *p, uint8_t len, Cmd *cmd)
{
    uint8_t i = 0;
    *cmd = (Cmd){0};

    uint32_t count = read_count(p, len, &i);
    if (i == len)
        return PARSE_MORE;

    char c = p[i];
    if (c == 'd' || c == 'c' || c == 'y') {
        cmd->op = c;
        i++;
        uint32_t count2 = read_count(p, len, &i);
        if (i == len)
            return PARSE_MORE;
        if (count2)
            count = count ? mul_count(count, count2) : count2;
        c = p[i];
    }
    cmd->count = count;

    if (cmd->op && c == cmd->op) {
        cmd->key = c; /* dd, cc, yy */
        i++;
    } else if (c == 'g') {
        if (i + 1 == len)
            return PARSE_MORE;
        switch (p[i + 1]) {
        case 'g': cmd->key = KEY_GG; break;
        case 'j': cmd->key = KEY_GJ; break;
        case 'k': cmd->key = KEY_GK; break;
        default: return PARSE_BAD;
        }
        i += 2;
    } else if (takes_char_arg(c)) {
        if (i + 1 == len)
            return PARSE_MORE;
        cmd->key = c;
        cmd->arg = p[i + 1];
        i += 2;
    } else {
        cmd->key = (unsigned char)c;
        i++;
    }

    if (i != len)
        return PARSE_BAD;
    if (cmd->op) {
        bool search = cmd->key == '/' || cmd->key == '?';
        return cmd->key == cmd->op || is_motion_key(cmd->key) || search ? PARSE_DONE : PARSE_BAD;
    }
    return is_motion_key(cmd->key) || is_command_key(cmd->key) ? PARSE_DONE : PARSE_BAD;
}

/* -- motions ---------------------------------------------------------------- */

static uint32_t word_forward(const Text *t, uint32_t p, bool big)
{
    if (p >= t->len)
        return t->len;
    int cls = char_class(t->data[p], big);
    if (cls != 0)
        while (p < t->len && char_class(t->data[p], big) == cls)
            p++;
    while (p < t->len && char_class(t->data[p], big) == 0) {
        bool newline = t->data[p] == '\n';
        p++;
        if (newline && is_empty_line(t, p))
            return p; /* an empty line counts as a word */
    }
    return p;
}

static uint32_t word_end(const Text *t, uint32_t p, bool big)
{
    if (p + 1 >= t->len)
        return p;
    p++;
    while (p < t->len && char_class(t->data[p], big) == 0)
        p++;
    if (p >= t->len)
        return t->len - 1;
    int cls = char_class(t->data[p], big);
    while (p + 1 < t->len && char_class(t->data[p + 1], big) == cls)
        p++;
    return p;
}

static uint32_t word_backward(const Text *t, uint32_t p, bool big)
{
    if (p == 0)
        return 0;
    p--;
    while (p > 0 && char_class(t->data[p], big) == 0) {
        if (t->data[p] == '\n' && t->data[p - 1] == '\n')
            return p; /* stop on an empty line */
        p--;
    }
    int cls = char_class(t->data[p], big);
    if (cls != 0)
        while (p > 0 && char_class(t->data[p - 1], big) == cls)
            p--;
    return p;
}

static uint32_t paragraph_forward(const Text *t, uint32_t p)
{
    uint32_t s = line_start(t, p);
    while (is_empty_line(t, s)) {
        uint32_t nx = next_line(t, s);
        if (nx == NO_POS)
            return s;
        s = nx;
    }
    while (!is_empty_line(t, s)) {
        uint32_t nx = next_line(t, s);
        if (nx == NO_POS)
            return t->len;
        s = nx;
    }
    return s;
}

static uint32_t paragraph_backward(const Text *t, uint32_t p)
{
    uint32_t s = line_start(t, p);
    while (s > 0 && is_empty_line(t, s))
        s = line_start(t, s - 1);
    while (s > 0 && !is_empty_line(t, s))
        s = line_start(t, s - 1);
    return s;
}

static char reverse_find(char kind)
{
    switch (kind) {
    case 'f': return 'F';
    case 'F': return 'f';
    case 't': return 'T';
    default: return 't';
    }
}

/* f F t T within the current line. */
static Motion find_in_line(const Text *t, uint32_t p, char kind, char ch, uint32_t n)
{
    Motion m = {p, false, false, false, false};
    bool forward = kind == 'f' || kind == 't';
    uint32_t i = p;

    if (forward) {
        uint32_t end = line_end(t, p);
        for (uint32_t k = 0; k < n; k++) {
            do i++; while (i < end && t->data[i] != ch);
            if (i >= end)
                return m;
        }
        m.pos = kind == 't' ? i - 1 : i;
        m.inclusive = true;
    } else {
        uint32_t start = line_start(t, p);
        for (uint32_t k = 0; k < n; k++) {
            do {
                if (i == start)
                    return m;
                i--;
            } while (t->data[i] != ch);
        }
        m.pos = kind == 'T' ? i + 1 : i;
    }
    m.ok = true;
    return m;
}

static bool matches_at(const Text *t, uint32_t i, const char *pat, uint8_t n)
{
    return memcmp(t->data + i, pat, n) == 0;
}

/* Substring search that wraps around the end of the text. */
static bool search(Vim *v, bool backward, uint32_t *out)
{
    const Text *t = &v->text;
    uint8_t n = v->search_len;
    if (n == 0 || n > t->len)
        return false;
    uint32_t last = t->len - n; /* last position a match can start */
    uint32_t from = v->cursor;

    if (!backward) {
        for (uint32_t i = from + 1; i <= last; i++)
            if (matches_at(t, i, v->search, n))
                return *out = i, true;
        for (uint32_t i = 0; i <= min_u32(from, last); i++)
            if (matches_at(t, i, v->search, n)) {
                vim_message(v, "search hit BOTTOM, continuing at TOP");
                return *out = i, true;
            }
    } else {
        for (uint32_t i = min_u32(from, last + 1); i-- > 0;)
            if (matches_at(t, i, v->search, n))
                return *out = i, true;
        for (uint32_t i = last + 1; i-- > from;)
            if (matches_at(t, i, v->search, n)) {
                vim_message(v, "search hit TOP, continuing at BOTTOM");
                return *out = i, true;
            }
    }
    message_with(v, "Pattern not found: ", v->search, n);
    return false;
}

static Motion vertical(Vim *v, bool down, uint32_t n)
{
    const Text *t = &v->text;
    uint32_t s = line_start(t, v->cursor);
    uint32_t moved = 0;
    while (moved < n) {
        if (down) {
            uint32_t nx = next_line(t, s);
            if (nx == NO_POS)
                break;
            s = nx;
        } else {
            if (s == 0)
                break;
            s = line_start(t, s - 1);
        }
        moved++;
    }
    uint32_t col = min_u32(v->want_col, line_end(t, s) - s);
    return (Motion){s + col, moved > 0, true, false, true};
}

static Motion visual_row(Vim *v, bool down, uint32_t n)
{
    const Text *t = &v->text;
    Row row = layout_row_at(t, v->cursor, v->cols);
    uint32_t col = v->cursor - row.start;
    uint32_t moved = 0;
    for (; moved < n; moved++) {
        if (down) {
            if (row.next > t->len)
                break;
            row = layout_row(t, row.next, v->cols);
        } else if (!layout_prev_row(t, row.start, v->cols, &row)) {
            break;
        }
    }
    uint32_t pos = row.start + min_u32(col, row.end - row.start);
    return (Motion){pos, moved > 0, false, false, false};
}

static Motion motion(Vim *v, int key, char arg, uint32_t count, bool for_operator)
{
    const Text *t = &v->text;
    uint32_t p = v->cursor;
    uint32_t n = count ? count : 1;
    Motion m = {p, true, false, false, false};

    switch (key) {
    case 'h':
        m.pos = p - min_u32(n, p - line_start(t, p));
        m.ok = m.pos != p;
        break;
    case 'l': {
        uint32_t s = line_start(t, p), e = line_end(t, p);
        uint32_t limit = for_operator || e == s ? e : e - 1;
        m.pos = min_u32(p + n, limit);
        m.ok = m.pos != p;
        break;
    }
    case 'j': case 'k':
        return vertical(v, key == 'j', n);
    case '+': case '-':
        m = vertical(v, key == '+', n);
        m.pos = first_nonblank(t, m.pos);
        m.vertical = false;
        break;
    case KEY_GJ: case KEY_GK:
        return visual_row(v, key == KEY_GJ, n);
    case 'w': case 'W':
        for (uint32_t i = 0; i < n; i++)
            m.pos = word_forward(t, m.pos, key == 'W');
        m.ok = m.pos != p;
        break;
    case 'e': case 'E':
        for (uint32_t i = 0; i < n; i++)
            m.pos = word_end(t, m.pos, key == 'E');
        m.ok = m.pos != p;
        m.inclusive = true;
        break;
    case 'b': case 'B':
        for (uint32_t i = 0; i < n; i++)
            m.pos = word_backward(t, m.pos, key == 'B');
        m.ok = m.pos != p;
        break;
    case '0':
        m.pos = line_start(t, p);
        break;
    case '^':
        m.pos = first_nonblank(t, p);
        break;
    case '$': {
        uint32_t s = line_start(t, p);
        for (uint32_t i = 1; i < n && next_line(t, s) != NO_POS; i++)
            s = next_line(t, s);
        uint32_t e = line_end(t, s);
        m.pos = e > s ? e - 1 : e; /* the last character, not the '\n' */
        m.inclusive = e > s;
        break;
    }
    case 'G':
        m.pos = first_nonblank(t, count ? goto_line(t, count) : line_start(t, t->len));
        m.linewise = true;
        break;
    case KEY_GG:
        m.pos = first_nonblank(t, goto_line(t, n));
        m.linewise = true;
        break;
    case '}':
        for (uint32_t i = 0; i < n; i++)
            m.pos = paragraph_forward(t, m.pos);
        break;
    case '{':
        for (uint32_t i = 0; i < n; i++)
            m.pos = paragraph_backward(t, m.pos);
        break;
    case 'f': case 'F': case 't': case 'T':
        v->find_kind = (char)key;
        v->find_char = arg;
        return find_in_line(t, p, (char)key, arg, n);
    case ';': case ',':
        if (!v->find_kind)
            return (Motion){p, false, false, false, false};
        return find_in_line(t, p, key == ';' ? v->find_kind : reverse_find(v->find_kind),
                            v->find_char, n);
    case 'n': case 'N':
        for (uint32_t i = 0; i < n && m.ok; i++) {
            v->cursor = m.pos; /* search() starts from the cursor */
            m.ok = search(v, v->search_backward != (key == 'N'), &m.pos);
        }
        v->cursor = p;
        break;
    default:
        m.ok = false;
    }
    return m;
}

/* -- operators -------------------------------------------------------------- */

static void set_yank(Vim *v, uint32_t from, uint32_t n, bool linewise)
{
    uint32_t total = n + (linewise ? 1 : 0); /* linewise text always ends in '\n' */
    if (total > v->yank_cap) {
        v->yank_len = 0;
        vim_message(v, "Too big to yank");
        return;
    }
    memcpy(v->yank, v->text.data + from, n);
    if (linewise)
        v->yank[n] = '\n';
    v->yank_len = total;
    v->yank_linewise = linewise;
}

static void apply_operator(Vim *v, char op, Motion m)
{
    Text *t = &v->text;
    uint32_t from = v->cursor;

    if (m.linewise) {
        uint32_t a = line_start(t, min_u32(from, m.pos));
        uint32_t e = line_end(t, max_u32(from, m.pos));
        set_yank(v, a, e - a, true);

        if (op == 'y') {
            v->cursor = min_u32(from, m.pos);
        } else if (op == 'c') {
            text_delete(t, a, e - a); /* keep the last '\n': one empty line remains */
            v->cursor = a;
            v->mode = VIM_INSERT;
        } else if (e < t->len) {
            text_delete(t, a, e + 1 - a);
            v->cursor = first_nonblank(t, a);
        } else if (a > 0) { /* last line: take the '\n' before it instead */
            text_delete(t, a - 1, e - a + 1);
            v->cursor = first_nonblank(t, a - 1);
        } else {
            text_delete(t, 0, e);
            v->cursor = 0;
        }
        return;
    }

    uint32_t a = min_u32(from, m.pos);
    uint32_t b = max_u32(from, m.pos);
    if (m.inclusive && b < t->len)
        b++;
    set_yank(v, a, b - a, false);
    if (op != 'y')
        text_delete(t, a, b - a);
    v->cursor = a;
    if (op == 'c')
        v->mode = VIM_INSERT;
}

static void open_cmdline(Vim *v, char kind)
{
    v->mode = VIM_CMDLINE;
    v->cmdline_kind = kind;
    v->cmdline_len = 0;
}

/* vim's rules for an exclusive motion that ends at the start of a later
 * line (:help exclusive): the end moves back to the line before, and if the
 * start was at or before the first non-blank the whole thing becomes
 * linewise (d} deletes whole lines). w is exempt from the linewise part:
 * dw on a line's last word keeps the line. */
static void adjust_exclusive(const Vim *v, Motion *m, int key)
{
    const Text *t = &v->text;
    if (m->linewise || m->inclusive || m->pos <= v->cursor || m->pos != line_start(t, m->pos) ||
        line_start(t, v->cursor) == m->pos)
        return;
    m->pos--;
    if (key != 'w' && key != 'W' && v->cursor <= first_nonblank(t, v->cursor))
        m->linewise = true;
}

static void run_operator(Vim *v, const Cmd *c)
{
    const Text *t = &v->text;
    Motion m;

    text_begin_change(&v->text);
    if (c->key == c->op) { /* dd cc yy: count lines from the cursor */
        uint32_t s = line_start(t, v->cursor);
        for (uint32_t i = 1; i < (c->count ? c->count : 1) && next_line(t, s) != NO_POS; i++)
            s = next_line(t, s);
        m = (Motion){s, true, true, false, false};
    } else {
        int key = c->key;
        /* cw on a word changes to its end, like ce (vim's special case) */
        if (c->op == 'c' && (key == 'w' || key == 'W') && char_class(text_at(t, v->cursor), false))
            key = key == 'w' ? 'e' : 'E';
        if (key == '/' || key == '?') { /* d/foo: finish once the pattern is typed */
            v->cmdline_op = c->op;
            open_cmdline(v, (char)key);
            return;
        }
        m = motion(v, key, c->arg, c->count, true);
        if (!m.ok)
            return;
        adjust_exclusive(v, &m, key);
    }
    apply_operator(v, c->op, m);
}

/* -- commands --------------------------------------------------------------- */

static void put(Vim *v, bool after, uint32_t n)
{
    Text *t = &v->text;
    if (v->yank_len == 0)
        return;
    text_begin_change(t);

    if (!v->yank_linewise) {
        uint32_t pos = v->cursor;
        if (after && pos < t->len && t->data[pos] != '\n')
            pos++;
        for (uint32_t i = 0; i < n; i++)
            if (!insert_or_complain(v, pos + i * v->yank_len, v->yank, v->yank_len))
                return;
        v->cursor = pos + n * v->yank_len - 1;
        return;
    }

    uint32_t pos = after ? next_line(t, v->cursor) : line_start(t, v->cursor);
    if (pos == NO_POS) { /* below the last line: add the line break first */
        if (!insert_or_complain(v, t->len, "\n", 1))
            return;
        pos = t->len;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t chunk = v->yank_len - (i + 1 == n ? 1 : 0); /* no trailing '\n' */
            if (!insert_or_complain(v, t->len, v->yank, chunk))
                break;
        }
    } else {
        for (uint32_t i = 0; i < n; i++)
            if (!insert_or_complain(v, pos + i * v->yank_len, v->yank, v->yank_len))
                break;
    }
    v->cursor = first_nonblank(t, pos);
}

static void join_lines(Vim *v, uint32_t n)
{
    Text *t = &v->text;
    text_begin_change(t);
    for (uint32_t k = 0; k < (n > 2 ? n - 1 : 1); k++) {
        uint32_t e = line_end(t, v->cursor);
        if (e >= t->len)
            break;
        uint32_t q = e + 1;
        while (q < t->len && is_blank(t->data[q]))
            q++;
        bool next_empty = q >= t->len || t->data[q] == '\n';
        bool needs_space = !next_empty && e > line_start(t, e) && !is_blank(t->data[e - 1]);
        text_delete(t, e, q - e);
        if (needs_space)
            text_insert(t, e, " ", 1); /* fits: we just deleted at least one byte */
        v->cursor = e;
    }
}

static void replace_chars(Vim *v, char ch, uint32_t n)
{
    Text *t = &v->text;
    uint32_t p = v->cursor;
    if (p + n > line_end(t, p) || ch == '\n')
        return; /* not enough characters on the line: vim does nothing too */
    text_begin_change(t);
    text_delete(t, p, n);
    for (uint32_t i = 0; i < n; i++)
        text_insert(t, p + i, &ch, 1);
    v->cursor = p + n - 1;
}

static void toggle_case(Vim *v, uint32_t n)
{
    Text *t = &v->text;
    uint32_t e = line_end(t, v->cursor);
    text_begin_change(t);
    for (uint32_t i = 0; i < n && v->cursor < e; i++, v->cursor++) {
        char c = t->data[v->cursor];
        char swapped = (c >= 'a' && c <= 'z') ? c - 32 : (c >= 'A' && c <= 'Z') ? c + 32 : c;
        if (swapped != c) {
            text_delete(t, v->cursor, 1);
            text_insert(t, v->cursor, &swapped, 1);
        }
    }
}

static void undo_redo(Vim *v, bool redo, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        int32_t pos = redo ? text_redo(&v->text) : text_undo(&v->text);
        if (pos < 0) {
            if (i == 0)
                vim_message(v, redo ? "Already at newest change" : "Already at oldest change");
            return;
        }
        v->cursor = (uint32_t)pos;
    }
}

static void start_insert(Vim *v, uint32_t pos)
{
    v->cursor = pos;
    v->mode = VIM_INSERT;
}

static void run_command(Vim *v, Cmd c)
{
    Text *t = &v->text;
    uint32_t n = c.count ? c.count : 1;

    switch (c.key) { /* shorthands for an operator and a motion */
    case 'x': c.op = 'd'; c.key = 'l'; break;
    case 'X': c.op = 'd'; c.key = 'h'; break;
    case 'D': c.op = 'd'; c.key = '$'; break;
    case 'C': c.op = 'c'; c.key = '$'; break;
    case 's': c.op = 'c'; c.key = 'l'; break;
    case 'S': c.op = 'c'; c.key = 'c'; break;
    case 'Y': c.op = 'y'; c.key = 'y'; break;
    }
    if (c.op) {
        run_operator(v, &c);
        return;
    }

    if (is_motion_key(c.key)) {
        Motion m = motion(v, c.key, c.arg, c.count, false);
        if (m.ok)
            v->cursor = m.pos;
        return;
    }

    text_begin_change(t); /* everything typed in insert mode joins this change */
    switch (c.key) {
    case 'i':
        start_insert(v, v->cursor);
        break;
    case 'a':
        start_insert(v, v->cursor < t->len && t->data[v->cursor] != '\n' ? v->cursor + 1 : v->cursor);
        break;
    case 'I':
        start_insert(v, first_nonblank(t, v->cursor));
        break;
    case 'A':
        start_insert(v, line_end(t, v->cursor));
        break;
    case 'o': {
        uint32_t e = line_end(t, v->cursor);
        if (insert_or_complain(v, e, "\n", 1))
            start_insert(v, e + 1);
        break;
    }
    case 'O': {
        uint32_t s = line_start(t, v->cursor);
        if (insert_or_complain(v, s, "\n", 1))
            start_insert(v, s);
        break;
    }
    case 'p': case 'P':
        put(v, c.key == 'p', n);
        break;
    case 'J':
        join_lines(v, n);
        break;
    case 'r':
        replace_chars(v, c.arg, n);
        break;
    case '~':
        toggle_case(v, n);
        break;
    case 'u': case VK_CTRL_R:
        undo_redo(v, c.key == VK_CTRL_R, n);
        break;
    case ':': case '/': case '?':
        v->cmdline_op = 0;
        open_cmdline(v, (char)c.key);
        break;
    }
}

/* -- command line ----------------------------------------------------------- */

static bool cmd_is(const char *s, uint8_t n, const char *word)
{
    return strlen(word) == n && memcmp(s, word, n) == 0;
}

static void ex_command(Vim *v, const char *s, uint8_t n)
{
    const Text *t = &v->text;
    while (n && is_blank(*s))
        s++, n--;
    while (n && is_blank(s[n - 1]))
        n--;

    bool number = n > 0;
    uint32_t line = 0;
    for (uint8_t i = 0; i < n; i++) {
        number = number && is_digit(s[i]);
        line = min_u32(line * 10 + (uint32_t)(s[i] - '0'), MAX_COUNT);
    }

    if (n == 0)
        return;
    if (number)
        v->cursor = first_nonblank(t, goto_line(t, line ? line : 1));
    else if (cmd_is(s, n, "$"))
        v->cursor = first_nonblank(t, line_start(t, t->len));
    else if (cmd_is(s, n, "w"))
        v->requests |= VIM_REQUEST_SAVE;
    else if (cmd_is(s, n, "q") || cmd_is(s, n, "q!"))
        v->requests |= VIM_REQUEST_QUIT;
    else if (cmd_is(s, n, "wq") || cmd_is(s, n, "x"))
        v->requests |= VIM_REQUEST_SAVE | VIM_REQUEST_QUIT;
    else
        message_with(v, "Not an editor command: ", s, n);
}

static void run_cmdline(Vim *v)
{
    if (v->cmdline_kind == ':') {
        ex_command(v, v->cmdline, v->cmdline_len);
        return;
    }
    if (v->cmdline_len) { /* an empty pattern reuses the last one */
        memcpy(v->search, v->cmdline, v->cmdline_len);
        v->search_len = v->cmdline_len;
    }
    v->search_backward = v->cmdline_kind == '?';
    uint32_t pos;
    bool found = search(v, v->search_backward, &pos);
    char op = v->cmdline_op;
    v->cmdline_op = 0;

    if (!found)
        return;
    if (!op) {
        v->cursor = pos;
        return;
    }
    Motion m = {pos, true, false, false, false};
    adjust_exclusive(v, &m, '/');
    apply_operator(v, op, m);
}

/* -- key handling per mode -------------------------------------------------- */

static void normal_key(Vim *v, int key)
{
    switch (key) { /* special keys behave like their vim equivalents */
    case VK_LEFT: case VK_BACKSPACE: key = 'h'; break;
    case VK_RIGHT: key = 'l'; break;
    case VK_UP: key = 'k'; break;
    case VK_DOWN: key = 'j'; break;
    case VK_HOME: key = '0'; break;
    case VK_END: key = '$'; break;
    case VK_DELETE: key = 'x'; break;
    case VK_ENTER: key = '+'; break;
    case VK_ESC:
        v->pending_len = 0;
        return;
    }
    if (key > 0xFF)
        return;
    if (v->pending_len == sizeof v->pending)
        v->pending_len = 0;
    v->pending[v->pending_len++] = (char)key;

    Cmd cmd;
    ParseResult r = parse(v->pending, v->pending_len, &cmd);
    if (r == PARSE_MORE)
        return;
    v->pending_len = 0;
    if (r == PARSE_BAD)
        return;

    run_command(v, cmd);
    if (v->mode == VIM_NORMAL)
        clamp_normal(v);

    bool keeps_col = cmd.key == 'j' || cmd.key == 'k';
    if (cmd.key == '$' && !cmd.op)
        v->want_col = VIM_COL_END;
    else if (!keeps_col || cmd.op)
        remember_col(v);
}

static void insert_key(Vim *v, int key)
{
    Text *t = &v->text;
    switch (key) {
    case VK_ESC:
        v->mode = VIM_NORMAL;
        if (v->cursor > line_start(t, v->cursor))
            v->cursor--;
        clamp_normal(v);
        break;
    case VK_BACKSPACE:
        if (v->cursor > 0)
            text_delete(t, --v->cursor, 1);
        break;
    case VK_DELETE:
        if (v->cursor < t->len)
            text_delete(t, v->cursor, 1);
        break;
    case VK_LEFT:
        if (v->cursor > 0)
            v->cursor--;
        break;
    case VK_RIGHT:
        if (v->cursor < t->len)
            v->cursor++;
        break;
    case VK_UP: case VK_DOWN:
        v->cursor = vertical(v, key == VK_DOWN, 1).pos;
        return; /* keep the remembered column */
    case VK_HOME:
        v->cursor = line_start(t, v->cursor);
        break;
    case VK_END:
        v->cursor = line_end(t, v->cursor);
        break;
    default: {
        if (key != VK_ENTER && !is_printable(key))
            return;
        char c = key == VK_ENTER ? '\n' : (char)key;
        if (insert_or_complain(v, v->cursor, &c, 1))
            v->cursor++;
    }
    }
    remember_col(v);
}

static void cmdline_key(Vim *v, int key)
{
    switch (key) {
    case VK_ESC:
        v->mode = VIM_NORMAL;
        v->cmdline_op = 0;
        return;
    case VK_BACKSPACE:
        if (v->cmdline_len == 0) {
            v->mode = VIM_NORMAL;
            v->cmdline_op = 0;
        } else {
            v->cmdline_len--;
        }
        return;
    case VK_ENTER:
        v->mode = VIM_NORMAL;
        run_cmdline(v); /* may enter insert mode: c/foo */
        if (v->mode == VIM_NORMAL)
            clamp_normal(v);
        remember_col(v);
        return;
    }
    if (is_printable(key) && v->cmdline_len + 2 < v->cols)
        v->cmdline[v->cmdline_len++] = (char)key;
}

/* -- public ----------------------------------------------------------------- */

void vim_init(Vim *v, const VimMemory *mem, uint8_t rows, uint8_t cols)
{
    memset(v, 0, sizeof *v);
    text_init(&v->text, mem->text, mem->text_cap, mem->undo, mem->undo_cap);
    v->yank = mem->yank;
    v->yank_cap = mem->yank_cap;
    v->rows = rows < VIM_MAX_ROWS ? rows : VIM_MAX_ROWS;
    v->cols = cols < VIM_MAX_COLS ? cols : VIM_MAX_COLS;
    v->mode = VIM_NORMAL;
}

bool vim_load(Vim *v, const char *text, uint32_t len)
{
    if (!text_load(&v->text, text, len))
        return false;
    v->cursor = v->top = 0;
    v->want_col = 0;
    v->mode = VIM_NORMAL;
    v->pending_len = 0;
    return true;
}

void vim_key(Vim *v, int key)
{
    v->message[0] = '\0';
    switch (v->mode) {
    case VIM_NORMAL: normal_key(v, key); break;
    case VIM_INSERT: insert_key(v, key); break;
    case VIM_CMDLINE: cmdline_key(v, key); break;
    }
}

uint8_t vim_take_requests(Vim *v)
{
    uint8_t r = v->requests;
    v->requests = 0;
    return r;
}

/* Move `top` so the cursor's row is one of the first `rows` rows. */
static void scroll_to_cursor(Vim *v, uint8_t rows)
{
    const Text *t = &v->text;
    v->top = layout_row_at(t, min_u32(v->top, t->len), v->cols).start; /* edits may have moved it */
    if (v->cursor < v->top) {
        v->top = layout_row_at(t, v->cursor, v->cols).start;
        return;
    }

    Row row = layout_row(t, v->top, v->cols);
    for (uint8_t i = 0; i < rows; i++) {
        if (v->cursor < row.next)
            return; /* already on screen */
        row = layout_row(t, row.next, v->cols);
    }

    /* Below the screen: put the cursor's row at the bottom. */
    Row r = layout_row_at(t, v->cursor, v->cols);
    for (uint8_t i = 1; i < rows && layout_prev_row(t, r.start, v->cols, &r); i++)
        ;
    v->top = r.start;
}

void vim_render(Vim *v, VimScreen *s)
{
    const Text *t = &v->text;
    bool bottom_line = v->mode == VIM_CMDLINE || v->message[0];
    uint8_t text_rows = v->rows - (bottom_line && v->rows > 1 ? 1 : 0);

    scroll_to_cursor(v, text_rows);
    memset(s->cells, ' ', sizeof s->cells);
    s->rows = v->rows;
    s->cols = v->cols;
    s->cursor_row = s->cursor_col = 0;
    s->cursor_style = v->mode == VIM_INSERT ? VIM_CURSOR_UNDERLINE : VIM_CURSOR_BLOCK;

    uint32_t start = v->top;
    for (uint8_t i = 0; i < text_rows; i++) {
        if (start > t->len) {
            s->cells[i][0] = '~'; /* past the end of the text, as in vim */
            continue;
        }
        Row row = layout_row(t, start, v->cols);
        for (uint32_t p = row.start; p < row.end; p++)
            s->cells[i][p - row.start] = t->data[p] == '\t' ? ' ' : t->data[p];
        if (v->cursor >= row.start && v->cursor < row.next) {
            s->cursor_row = i;
            s->cursor_col = (uint8_t)min_u32(v->cursor - row.start, v->cols - 1u);
        }
        start = row.next;
    }

    uint8_t last = v->rows - 1;
    if (v->mode == VIM_CMDLINE) {
        s->cells[last][0] = v->cmdline_kind;
        memcpy(&s->cells[last][1], v->cmdline, v->cmdline_len);
        s->cursor_row = last;
        s->cursor_col = 1 + v->cmdline_len;
    } else if (v->message[0]) {
        memcpy(s->cells[last], v->message, strlen(v->message));
    }
}
