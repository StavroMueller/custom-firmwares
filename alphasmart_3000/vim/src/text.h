/* Text storage with an undo/redo journal.
 *
 * The text is one flat byte array; lines end in '\n'. All memory is supplied
 * by the caller, so this runs without malloc on the device.
 *
 * Every insert and delete is recorded in the journal. Records are grouped:
 * text_begin_change() marks the start of one user-level change (one vim
 * command, including everything typed in the insert mode it started), and
 * undo/redo move a whole group at a time. When the journal fills up, the
 * oldest groups are dropped.
 */
#ifndef VIM_TEXT_H
#define VIM_TEXT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char *data;
    uint32_t len;
    uint32_t cap;

    uint8_t *journal;
    uint32_t journal_cap;
    uint32_t journal_len;     /* bytes of recorded history */
    uint32_t journal_applied; /* bytes currently applied; the rest is redo */
    bool group_pending;       /* the next record starts a new group */
} Text;

void text_init(Text *t, char *storage, uint32_t cap, uint8_t *journal, uint32_t journal_cap);

/* Replace the whole text and forget the history. False if it doesn't fit. */
bool text_load(Text *t, const char *src, uint32_t len);

/* False (and nothing changes) if the text would exceed its capacity. */
bool text_insert(Text *t, uint32_t pos, const char *src, uint32_t n);
void text_delete(Text *t, uint32_t pos, uint32_t n);

void text_begin_change(Text *t);

/* Return where the cursor should go, or -1 if there is nothing to undo/redo. */
int32_t text_undo(Text *t);
int32_t text_redo(Text *t);

static inline char text_at(const Text *t, uint32_t pos)
{
    return pos < t->len ? t->data[pos] : '\0';
}

#endif
