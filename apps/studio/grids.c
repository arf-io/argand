/* A resource that holds columns by rows of something: an image its pixels, a
 * frame or a drawing its cells. The scene takes it only when its list has exactly that
 * many, so Argand Stage changes the two together, in one step: a smaller size
 * cuts what is outside it, a larger one is filled with what is at its edge. */
#include "studio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The most one holds here: each change writes it anew. */
enum { GRID_MAX = 16384 };

const char *grid_list(const char *op)
{
    return !op ? NULL : !strcmp(op, "image") ? "pixels" : !strcmp(op, "frame") || !strcmp(op, "art") ? "cells" : NULL;
}

bool grid_size(const char *command, int *columns, int *rows)
{
    double c = 0, r = 0;
    char *size = sj_get(command, "size"), *across = size ? sj_get(size, "columns") : NULL, *down = size ? sj_get(size, "rows") : NULL;
    const bool ok = across && down && sj_number(across, &c) && sj_number(down, &r) && c >= 1 && r >= 1 && c <= GRID_MAX && r <= GRID_MAX;
    free(size);
    free(across);
    free(down);
    if (ok) { *columns = (int)c; *rows = (int)r; }
    return ok;
}

/* Where each entry of a list's text starts and ends, read once: up to capacity of them. Returns how many there are. */
typedef struct Span { const char *text; size_t count; } Span;
static int spans(const char *list, Span *out, int capacity)
{
    int n = 0, depth = 0;
    bool quoted = false;
    const char *from = NULL;
    for (const char *p = list; *p; ++p) {
        if (quoted) {
            if (*p == '\\' && p[1]) ++p;
            else if (*p == '"') quoted = false;
            continue;
        }
        const bool opens = *p == '[' || *p == '{', closes = *p == ']' || *p == '}';
        if (closes) --depth;
        if ((closes && !depth) || (*p == ',' && depth == 1)) {
            if (from && n < capacity) out[n] = (Span){from, (size_t)(p - from)};
            n += from != NULL;
            from = NULL;
        } else if (depth == 1 && !from && *p != ' ' && *p != '\n' && *p != '\t' && *p != '\r') from = p;
        else if (!depth && !opens) return 0;
        if (*p == '"') quoted = true;
        if (opens) ++depth;
    }
    return n;
}

int grid_room(int other) { return other > 0 ? GRID_MAX / other : GRID_MAX; }

bool grid_fit(char **command, const char *op, int columns, int rows, char *said, size_t capacity)
{
    const char *name = grid_list(op);
    int was_columns, was_rows;
    if (!name || columns < 1 || rows < 1 || (long long)columns * rows > GRID_MAX || !grid_size(*command, &was_columns, &was_rows)) return false;
    char *list = sj_get(*command, name);
    Span *had = list ? calloc((size_t)was_columns * (size_t)was_rows, sizeof *had) : NULL;
    const int n = had ? spans(list, had, was_columns * was_rows) : 0;
    if (n != was_columns * was_rows) { free(list); free(had); return false; }
    SjBuffer out = {0};
    sj_puts(&out, "[");
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c) {
            const Span *at = &had[(r < was_rows ? r : was_rows - 1) * was_columns + (c < was_columns ? c : was_columns - 1)];
            if (r || c) sj_puts(&out, ",");
            sj_put(&out, at->text, at->count);
        }
    sj_puts(&out, "]");
    free(list);
    free(had);
    char *filled = sj_take(&out), size[64];
    snprintf(size, sizeof size, "{\"columns\":%d,\"rows\":%d}", columns, rows);
    char *sized = filled ? sj_set(*command, "size", size) : NULL, *whole = sized ? sj_set(sized, name, filled) : NULL;
    free(filled);
    free(sized);
    if (!whole) return false;
    free(*command);
    *command = whole;
    const int kept = (columns < was_columns ? columns : was_columns) * (rows < was_rows ? rows : was_rows);
    const int cut = was_columns * was_rows - kept, added = columns * rows - kept;
    int used = snprintf(said, capacity, "Now %d by %d:", columns, rows);
    if (cut) used += snprintf(said + used, capacity - (size_t)used, " %d %s cut%s", cut, name, added ? "," : ". Undo brings them back.");
    if (added) snprintf(said + used, capacity - (size_t)used, " %d %s added, each like the one at the edge beside it.", added, name);
    return true;
}
