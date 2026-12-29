#include "screen.h"

#include <argand/text.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t screen_scalar(ArgandByteView glyph)
{
    uint32_t scalar;
    size_t offset = 0;
    if (argand_utf8_decode(glyph, &offset, &scalar) == ARGAND_RESULT_OK && offset == glyph.count) return scalar;
    return 0xfffd;
}

static unsigned rgb(ArgandRgba c) { return ((unsigned)c.red << 16) | ((unsigned)c.green << 8) | c.blue; }

char *screen_cells(const ArgandFrame *frame, bool lead, size_t *length)
{
    enum { LINE = 80 };     /* five numbers, or seven, of at most ten digits, and what is between them */
    const ArgandCellSize size = argand_frame_size(frame);
    const size_t capacity = (size_t)size.columns * size.rows * LINE + 1;
    char *out = malloc(capacity);
    size_t n = 0;
    if (!out) return NULL;
    out[0] = 0;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)) { free(out); return NULL; }
            const bool blank = lead && (!cell.glyph.count || cell.lead.x != x);
            const ArgandRgba f = blank ? cell.style.background : cell.style.foreground, b = cell.style.background;
            n += (size_t)snprintf(out + n, capacity - n, "%d\t%d\t%u\t%u\t%u", x, y, cell.glyph.count && !blank ? screen_scalar(cell.glyph) : 32, rgb(f), rgb(b));
            if (cell.letters && !blank) n += (size_t)snprintf(out + n, capacity - n, "\t%d\t%u", cell.lead.x == x, (unsigned)cell.letters);
            out[n++] = '\n';
            out[n] = 0;
        }
    *length = n;
    return out;
}

/* The bytes of a row, and for each the column its glyph begins in. */
static char *row_bytes(const ArgandFrame *frame, ArgandCellRect area, uint32_t row, int32_t **columns)
{
    size_t capacity = (size_t)area.size.columns * 4 + 1, n = 0;
    char *out = malloc(capacity);
    int32_t *at = columns ? malloc(capacity * sizeof *at) : NULL;
    if (!out || (columns && !at)) { free(out); free(at); return NULL; }
    for (uint32_t x = 0; x < area.size.columns; ++x) {
        const ArgandCellPoint p = {area.origin.x + (int32_t)x, area.origin.y + (int32_t)row};
        ArgandCellView cell;
        if (argand_frame_cell(frame, p, &cell)) { free(out); free(at); return NULL; }
        if (cell.glyph.count && cell.lead.x != p.x && cell.lead.x >= area.origin.x) continue;    /* the second column of one that is there */
        const bool own = cell.glyph.count && cell.lead.x == p.x;
        const size_t bytes = own ? cell.glyph.count : 1;
        if (n + bytes + 1 > capacity) {
            capacity = (n + bytes + 1) * 2;
            char *grown = realloc(out, capacity);
            if (!grown) { free(out); free(at); return NULL; }
            out = grown;
            if (at) {
                int32_t *more = realloc(at, capacity * sizeof *at);
                if (!more) { free(out); free(at); return NULL; }
                at = more;
            }
        }
        if (own) memcpy(out + n, cell.glyph.data, bytes);
        else out[n] = ' ';
        for (size_t i = 0; at && i < bytes; ++i) at[n + i] = i ? -1 : p.x;
        n += bytes;
    }
    out[n] = 0;
    if (columns) *columns = at;
    return out;
}

char *screen_row(const ArgandFrame *frame, ArgandCellRect area, uint32_t row) { return row_bytes(frame, area, row, NULL); }

bool screen_find(const ArgandFrame *frame, ArgandCellRect area, const char *text, ArgandCellPoint *at)
{
    bool found = false;
    for (uint32_t y = 0; y < area.size.rows && !found; ++y) {
        int32_t *columns;
        char *row = row_bytes(frame, area, y, &columns);
        if (!row) return false;
        /* Only from a glyph on, not from within one. */
        for (const char *hit = strstr(row, text); hit && !found; hit = strstr(hit + 1, text))
            if (columns[hit - row] >= 0) { *at = (ArgandCellPoint){columns[hit - row], area.origin.y + (int32_t)y}; found = true; }
        free(columns);
        free(row);
    }
    return found;
}

void screen_place(const char *text, size_t length, size_t offset, uint32_t *line, uint32_t *column)
{
    *line = *column = 1;
    for (size_t i = 0; i < offset && i < length; ++i) {
        if (text[i] == '\n') { ++*line; *column = 1; }
        else if (((unsigned char)text[i] & 0xc0) != 0x80) ++*column;
    }
}
