#include "text.h"

#include <string.h>

/* Journal record:  kind | pos u32 | n u32 | n bytes | record size u32
 * The trailing size lets undo walk backwards. Integers go through memcpy
 * because the 68000 faults on unaligned word access. */
enum { REC_INSERT = 1, REC_DELETE = 2, REC_GROUP_START = 0x80 };
enum { REC_HEADER = 9, REC_TRAILER = 4, REC_OVERHEAD = REC_HEADER + REC_TRAILER };

typedef struct {
    uint8_t kind; /* REC_INSERT or REC_DELETE */
    bool group_start;
    uint32_t pos;
    uint32_t n;
    const char *bytes;
    uint32_t size; /* whole record, header to trailer */
} Record;

static uint32_t get_u32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, sizeof v);
    return v;
}

static void put_u32(uint8_t *p, uint32_t v)
{
    memcpy(p, &v, sizeof v);
}

static Record read_record(const Text *t, uint32_t offset)
{
    const uint8_t *p = t->journal + offset;
    Record r;
    r.kind = p[0] & ~REC_GROUP_START;
    r.group_start = (p[0] & REC_GROUP_START) != 0;
    r.pos = get_u32(p + 1);
    r.n = get_u32(p + 5);
    r.bytes = (const char *)p + REC_HEADER;
    r.size = r.n + REC_OVERHEAD;
    return r;
}

/* -- raw edits, no journal ------------------------------------------------- */

static void raw_insert(Text *t, uint32_t pos, const char *src, uint32_t n)
{
    memmove(t->data + pos + n, t->data + pos, t->len - pos);
    memcpy(t->data + pos, src, n);
    t->len += n;
}

static void raw_delete(Text *t, uint32_t pos, uint32_t n)
{
    memmove(t->data + pos, t->data + pos + n, t->len - pos - n);
    t->len -= n;
}

/* -- journal --------------------------------------------------------------- */

static void drop_oldest_group(Text *t)
{
    uint32_t end = read_record(t, 0).size;
    while (end < t->journal_len && !read_record(t, end).group_start)
        end += read_record(t, end).size;

    memmove(t->journal, t->journal + end, t->journal_len - end);
    t->journal_len -= end;
    t->journal_applied -= end;
}

static void record(Text *t, uint8_t kind, uint32_t pos, const char *bytes, uint32_t n)
{
    uint32_t size = n + REC_OVERHEAD;

    t->journal_len = t->journal_applied; /* a new edit discards redo history */
    if (size > t->journal_cap) {         /* can't ever fit: history is lost */
        t->journal_len = t->journal_applied = 0;
        t->group_pending = true;
        return;
    }
    while (t->journal_len + size > t->journal_cap)
        drop_oldest_group(t);

    uint8_t *p = t->journal + t->journal_len;
    bool group_start = t->group_pending || t->journal_len == 0;
    p[0] = kind | (group_start ? REC_GROUP_START : 0);
    put_u32(p + 1, pos);
    put_u32(p + 5, n);
    memcpy(p + REC_HEADER, bytes, n);
    put_u32(p + REC_HEADER + n, size);

    t->journal_len += size;
    t->journal_applied = t->journal_len;
    t->group_pending = false;
}

/* -- public ---------------------------------------------------------------- */

void text_init(Text *t, char *storage, uint32_t cap, uint8_t *journal, uint32_t journal_cap)
{
    t->data = storage;
    t->len = 0;
    t->cap = cap;
    t->journal = journal;
    t->journal_cap = journal_cap;
    t->journal_len = t->journal_applied = 0;
    t->group_pending = true;
}

bool text_load(Text *t, const char *src, uint32_t len)
{
    if (len > t->cap)
        return false;
    memcpy(t->data, src, len);
    t->len = len;
    t->journal_len = t->journal_applied = 0;
    t->group_pending = true;
    return true;
}

bool text_insert(Text *t, uint32_t pos, const char *src, uint32_t n)
{
    if (n == 0)
        return true;
    if (n > t->cap - t->len)
        return false;
    raw_insert(t, pos, src, n);
    record(t, REC_INSERT, pos, t->data + pos, n);
    return true;
}

void text_delete(Text *t, uint32_t pos, uint32_t n)
{
    if (n == 0)
        return;
    record(t, REC_DELETE, pos, t->data + pos, n);
    raw_delete(t, pos, n);
}

void text_begin_change(Text *t)
{
    t->group_pending = true;
}

int32_t text_undo(Text *t)
{
    if (t->journal_applied == 0)
        return -1;

    Record r;
    do {
        uint32_t size = get_u32(t->journal + t->journal_applied - REC_TRAILER);
        t->journal_applied -= size;
        r = read_record(t, t->journal_applied);
        if (r.kind == REC_INSERT)
            raw_delete(t, r.pos, r.n);
        else
            raw_insert(t, r.pos, r.bytes, r.n);
    } while (!r.group_start);

    t->group_pending = true;
    return (int32_t)r.pos;
}

int32_t text_redo(Text *t)
{
    if (t->journal_applied == t->journal_len)
        return -1;

    uint32_t first_pos = read_record(t, t->journal_applied).pos;
    do {
        Record r = read_record(t, t->journal_applied);
        if (r.kind == REC_INSERT)
            raw_insert(t, r.pos, r.bytes, r.n);
        else
            raw_delete(t, r.pos, r.n);
        t->journal_applied += r.size;
    } while (t->journal_applied < t->journal_len &&
             !read_record(t, t->journal_applied).group_start);

    t->group_pending = true;
    return (int32_t)first_pos;
}
