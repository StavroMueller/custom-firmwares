/* How text maps onto screen rows.
 *
 * Long lines wrap at word boundaries (vim's 'wrap' + 'linebreak'), falling
 * back to a hard break for a word longer than the screen. Every screen row
 * is described by a Row; walking Rows is the only way the rest of the editor
 * reasons about the screen, so wrapping rules live here and nowhere else.
 */
#ifndef VIM_LAYOUT_H
#define VIM_LAYOUT_H

#include "text.h"

typedef struct {
    uint32_t start; /* first character on the row */
    uint32_t end;   /* one past the last character shown */
    uint32_t next;  /* where the following row starts; > text len if none */
} Row;

/* Position of the line's first character / of its '\n' (or len). */
uint32_t line_start(const Text *t, uint32_t pos);
uint32_t line_end(const Text *t, uint32_t pos);

/* The row starting at `start`, which must itself be a row start. */
Row layout_row(const Text *t, uint32_t start, uint16_t width);

/* The row that holds `pos`. A position at the end of a line (its '\n' or
 * the end of the text) belongs to that line's last row. */
Row layout_row_at(const Text *t, uint32_t pos, uint16_t width);

/* The row above the one starting at `start`. False on the first row. */
bool layout_prev_row(const Text *t, uint32_t start, uint16_t width, Row *out);

#endif
