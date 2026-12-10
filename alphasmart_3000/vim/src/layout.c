#include "layout.h"

uint32_t line_start(const Text *t, uint32_t pos)
{
    while (pos > 0 && t->data[pos - 1] != '\n')
        pos--;
    return pos;
}

uint32_t line_end(const Text *t, uint32_t pos)
{
    while (pos < t->len && t->data[pos] != '\n')
        pos++;
    return pos;
}

Row layout_row(const Text *t, uint32_t start, uint16_t width)
{
    uint32_t end = line_end(t, start);
    if (end - start <= width)
        return (Row){start, end, end + 1};

    /* Break after the last space that still fits on the row. */
    for (uint32_t i = start + width; i > start; i--)
        if (t->data[i - 1] == ' ')
            return (Row){start, i, i};

    return (Row){start, start + width, start + width}; /* one long word */
}

Row layout_row_at(const Text *t, uint32_t pos, uint16_t width)
{
    Row row = layout_row(t, line_start(t, pos), width);
    while (pos >= row.next)
        row = layout_row(t, row.next, width);
    return row;
}

bool layout_prev_row(const Text *t, uint32_t start, uint16_t width, Row *out)
{
    if (start == 0)
        return false;
    /* start - 1 is either the previous line's '\n' or the last character of
     * the row above on the same line; either way it sits on the row we want. */
    *out = layout_row_at(t, start - 1, width);
    return true;
}
