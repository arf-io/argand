/* What a terminal holds: two screens, the lines above the main one, and what cells share. What the program's bytes do
 * is in terminal_read.c, what a person's keys and pointer become in terminal_keys.c. */
#include "terminal_internal.h"

#include "component_internal.h"

#include <argand/palette.h>

enum { MOST_CELLS = 4096, STYLES_LEAST = 1024, FIRST_ROOM = 64, ANSWERS_WAITING = 65536 };

/* ---------------------------------------------------------------- values cells share */

static uint32_t hash_of(const void *item, size_t size)
{
    const unsigned char *bytes = item;
    uint32_t hash = UINT32_C(2166136261);
    for (size_t i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * UINT32_C(16777619);
    return hash ^ hash >> 15;
}

static const char *item_at(const TermTable *table, uint32_t number)
{
    return table->items + (size_t)(number - 1) * table->size;
}

static void table_free(TermTable *table, const ArgandAllocator *allocator)
{
    argand_heap_free(allocator, table->items);
    argand_heap_free(allocator, table->next);
    argand_heap_free(allocator, table->buckets);
    argand_heap_free(allocator, table->used);
    argand_heap_free(allocator, table->kept);
    *table = (TermTable){.size = table->size, .sweep_at = STYLES_LEAST};
}

static void table_chain(TermTable *table)
{
    memset(table->buckets, 0, (size_t)table->room * 2 * sizeof *table->buckets);
    table->free = 0;
    for (uint32_t number = table->high; number; --number) {
        uint32_t *head = table->used[number - 1] ? &table->buckets[hash_of(item_at(table, number), table->size) & (2 * table->room - 1)] : &table->free;
        table->next[number - 1] = *head;
        *head = number;
    }
}

static ArgandResult table_grow(TermTable *table, const ArgandAllocator *allocator)
{
    if (table->room >= UINT32_C(1) << 26) return ARGAND_RESULT_OUT_OF_RANGE;
    const uint32_t room = table->room ? table->room * 2 : FIRST_ROOM;
    TermTable next = *table;
    next.room = room;
    next.items = argand_heap_alloc(allocator, room * table->size);
    next.next = argand_heap_alloc(allocator, room * sizeof *next.next);
    next.buckets = argand_heap_alloc(allocator, (size_t)room * 2 * sizeof *next.buckets);
    next.used = argand_heap_zalloc(allocator, room * sizeof *next.used);
    next.kept = argand_heap_zalloc(allocator, room * sizeof *next.kept);
    if (!next.items || !next.next || !next.buckets || !next.used || !next.kept) {
        table_free(&next, allocator);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (table->high) {
        memcpy(next.items, table->items, table->high * table->size);
        memcpy(next.used, table->used, table->high * sizeof *next.used);
    }
    TermTable old = *table;
    table_free(&old, allocator);
    table_chain(&next);
    *table = next;
    return ARGAND_RESULT_OK;
}

static ArgandResult table_number(TermTable *table, const ArgandAllocator *allocator, const void *item, uint32_t *out)
{
    const uint32_t hash = hash_of(item, table->size);
    for (uint32_t number = table->room ? table->buckets[hash & (2 * table->room - 1)] : 0; number; number = table->next[number - 1])
        if (!memcmp(item_at(table, number), item, table->size)) {
            *out = number;
            return ARGAND_RESULT_OK;
        }
    if (!table->free && table->high == table->room) {
        const ArgandResult result = table_grow(table, allocator);
        if (result != ARGAND_RESULT_OK) return result;
    }
    const uint32_t number = table->free ? table->free : ++table->high;
    if (table->free) table->free = table->next[number - 1];
    memcpy(table->items + (size_t)(number - 1) * table->size, item, table->size);
    uint32_t *bucket = &table->buckets[hash & (2 * table->room - 1)];
    table->next[number - 1] = *bucket;
    *bucket = number;
    table->used[number - 1] = true;
    ++table->count;
    *out = number;
    return ARGAND_RESULT_OK;
}

static void table_sweep(TermTable *table)
{
    if (!table->room) return;
    table->count = 0;
    for (uint32_t i = 0; i < table->high; ++i) {
        table->used[i] = table->used[i] && table->kept[i];
        table->kept[i] = false;
        table->count += table->used[i];
    }
    table_chain(table);
    table->sweep_at = table->count * 2 > STYLES_LEAST ? table->count * 2 : STYLES_LEAST;
}

ArgandResult argand_term_style(ArgandTerminal *t, const TermStyle *style, uint32_t *out)
{
    static const TermStyle plain = {0};
    if (memcmp(style, &plain, sizeof plain)) return table_number(&t->styles, &t->allocator, style, out);
    *out = 0;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_term_cluster(ArgandTerminal *t, const TermCluster *cluster, uint32_t *out)
{
    uint32_t number;
    const ArgandResult result = table_number(&t->clusters, &t->allocator, cluster, &number);
    if (result == ARGAND_RESULT_OK) *out = number | TERM_CLUSTER;
    return result;
}

static void keep_line(ArgandTerminal *t, const TermLine *line)
{
    for (uint32_t i = 0; i < line->held; ++i) {
        const TermCell cell = line->cells[i];
        if (cell.style) t->styles.kept[cell.style - 1] = true;
        if (cell.glyph & TERM_CLUSTER) t->clusters.kept[(cell.glyph & ~TERM_CLUSTER) - 1] = true;
    }
}

static TermLine *history_line(const ArgandTerminal *t, uint32_t index)
{
    return &t->history[((uint64_t)t->history_from + index) % t->history_room];
}

void argand_term_tidy(ArgandTerminal *t)
{
    if (t->styles.count <= t->styles.sweep_at && t->clusters.count <= t->clusters.sweep_at && !argand_links_due(&t->links)) return;
    for (uint32_t i = 0; i < t->history_count; ++i) keep_line(t, history_line(t, i));
    for (uint32_t i = 0; i < t->size.rows; ++i) {
        keep_line(t, &t->main.rows[i]);
        keep_line(t, &t->other.rows[i]);
    }
    table_sweep(&t->styles);
    table_sweep(&t->clusters);
    t->pen_style = t->ground_style = (TermStyle){0};
    t->pen_number = t->ground_number = 0;
    for (uint32_t i = 0; i < t->styles.high; ++i)
        if (t->styles.used[i]) argand_links_keep(&t->links, ((const TermStyle *)(const void *)t->styles.items)[i].link);
    argand_links_keep(&t->links, t->main.cursor.pen.link);
    argand_links_keep(&t->links, t->main.saved.pen.link);
    argand_links_keep(&t->links, t->other.cursor.pen.link);
    argand_links_keep(&t->links, t->other.saved.pen.link);
    argand_links_sweep(&t->links);
}

/* ---------------------------------------------------------------- lines */

/* How many cells of a line are in use. */
static uint32_t extent(const TermLine *line)
{
    uint32_t count = line->held;
    if (line->wraps) return count;
    while (count && !line->cells[count - 1].glyph && !line->cells[count - 1].style) --count;
    return count;
}

static ArgandResult copy_line(const ArgandTerminal *t, const TermLine *line, TermLine *out)
{
    const uint32_t count = extent(line);
    TermCell *cells = NULL;
    if (count) {
        cells = argand_heap_alloc(&t->allocator, count * sizeof *cells);
        if (!cells) return ARGAND_RESULT_ALLOCATION_FAILED;
        memcpy(cells, line->cells, count * sizeof *cells);
    }
    *out = (TermLine){.cells = cells, .held = count, .wraps = line->wraps, .revision = line->revision};
    return ARGAND_RESULT_OK;
}

/* Room in the ring for some more lines, as far as the limit goes. */
static ArgandResult history_reserve(ArgandTerminal *t, uint32_t more)
{
    const uint64_t wanted = (uint64_t)t->history_count + more;
    const uint32_t needed = wanted < t->history_limit ? (uint32_t)wanted : t->history_limit;
    if (needed <= t->history_room) return ARGAND_RESULT_OK;
    uint64_t room = t->history_room ? t->history_room : FIRST_ROOM;
    while (room < needed) room *= 2;
    if (room > t->history_limit) room = t->history_limit;
    TermLine *ring = argand_heap_alloc(&t->allocator, (size_t)room * sizeof *ring);
    if (!ring) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint32_t i = 0; i < t->history_count; ++i) ring[i] = *history_line(t, i);
    argand_heap_free(&t->allocator, t->history);
    t->history = ring;
    t->history_room = (uint32_t)room;
    t->history_from = 0;
    return ARGAND_RESULT_OK;
}

static void history_put(ArgandTerminal *t, TermLine line)
{
    if (t->history_count == t->history_limit) {
        argand_heap_free(&t->allocator, history_line(t, 0)->cells);
        t->history_from = (t->history_from + 1) % t->history_room;
        --t->history_count;
    }
    *history_line(t, t->history_count++) = line;
}

ArgandResult argand_term_keep(ArgandTerminal *t, const TermLine *line)
{
    if (t->history_limit) {
        TermLine copy;
        ArgandResult result = history_reserve(t, 1);
        if (result == ARGAND_RESULT_OK) result = copy_line(t, line, &copy);
        if (result != ARGAND_RESULT_OK) return result;
        history_put(t, copy);
    }
    ++t->top;
    return ARGAND_RESULT_OK;
}

void argand_term_forget(ArgandTerminal *t)
{
    for (uint32_t i = 0; i < t->history_count; ++i) argand_heap_free(&t->allocator, history_line(t, i)->cells);
    argand_heap_free(&t->allocator, t->history);
    t->history = NULL;
    t->history_room = t->history_from = t->history_count = 0;
    t->touched = true;
}

const TermLine *argand_term_line(const ArgandTerminal *t, uint64_t line)
{
    if (line >= t->top) return line - t->top < t->size.rows ? &t->screen->rows[line - t->top] : NULL;
    return t->top - line <= t->history_count ? history_line(t, (uint32_t)(t->history_count - (t->top - line))) : NULL;
}

void argand_term_touch_rows(ArgandTerminal *t, uint32_t first, uint32_t end)
{
    for (uint32_t i = first; i < end; ++i) argand_term_touch(t, &t->screen->rows[i]);
}

/* ---------------------------------------------------------------- screens */

static ArgandResult screen_make(const ArgandTerminal *t, ArgandCellSize size, TermScreen *out)
{
    TermLine *rows = argand_heap_alloc(&t->allocator, size.rows * sizeof *rows);
    TermCell *cells = argand_heap_zalloc(&t->allocator, (size_t)size.rows * size.columns * sizeof *cells);
    if (!rows || !cells) {
        argand_heap_free(&t->allocator, rows);
        argand_heap_free(&t->allocator, cells);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    for (uint32_t i = 0; i < size.rows; ++i)
        rows[i] = (TermLine){.cells = cells + (size_t)i * size.columns, .held = size.columns, .revision = t->revision + 1};
    out->rows = rows;
    out->cells = cells;
    out->top = 0;
    out->bottom = size.rows - 1;
    return ARGAND_RESULT_OK;
}

static void screen_free(const ArgandTerminal *t, TermScreen *screen)
{
    argand_heap_free(&t->allocator, screen->rows);
    argand_heap_free(&t->allocator, screen->cells);
    screen->rows = NULL;
    screen->cells = NULL;
}

/* A line into a row that is empty, cut where the row ends. */
static void fill_row(TermLine *row, const TermLine *line)
{
    const uint32_t count = line->held < row->held ? line->held : row->held;
    if (count) memcpy(row->cells, line->cells, count * sizeof *row->cells);
    if (count < line->held && line->cells[count].glyph == TERM_TAIL) row->cells[count - 1].glyph = TERM_EMPTY;
    row->wraps = line->wraps && line->held == row->held;
}

static void bound_cursor(TermCursor *cursor, ArgandCellSize size)
{
    if (cursor->row >= size.rows) cursor->row = size.rows - 1;
    if (cursor->column < size.columns) return;
    cursor->column = size.columns - 1;
    cursor->full = false;
}

/* How many rows of the main screen say something, the cursor's among them. */
static uint32_t rows_in_use(const ArgandTerminal *t)
{
    uint32_t rows = t->size.rows;
    while (rows > t->main.cursor.row + 1 && !extent(&t->main.rows[rows - 1])) --rows;
    return rows;
}

/* The main screen with other rows and the same columns: the first ones go above it, or come back from there. */
static ArgandResult other_rows(ArgandTerminal *t, ArgandCellSize size, TermScreen *next)
{
    const uint32_t used = rows_in_use(t), push = used > size.rows ? used - size.rows : 0;
    uint32_t pull = 0;
    if (used == t->size.rows && size.rows > used) {
        pull = size.rows - used;
        if (pull > t->history_count) pull = t->history_count;
    }
    ArgandResult result = ARGAND_RESULT_OK;
    TermLine *pushed = NULL;
    uint32_t copied = 0;
    if (push && t->history_limit) {
        pushed = argand_heap_alloc(&t->allocator, push * sizeof *pushed);
        result = pushed ? history_reserve(t, push) : ARGAND_RESULT_ALLOCATION_FAILED;
        for (; copied < push && result == ARGAND_RESULT_OK; ++copied) {
            result = copy_line(t, &t->main.rows[copied], &pushed[copied]);
            if (result != ARGAND_RESULT_OK) break;
        }
    }
    if (result != ARGAND_RESULT_OK) {
        for (uint32_t i = 0; i < copied; ++i) argand_heap_free(&t->allocator, pushed[i].cells);
        argand_heap_free(&t->allocator, pushed);
        return result;
    }
    for (uint32_t i = 0; i < copied; ++i) history_put(t, pushed[i]);
    argand_heap_free(&t->allocator, pushed);
    for (uint32_t i = 0; i < pull; ++i) {
        TermLine *line = history_line(t, t->history_count - pull + i);
        fill_row(&next->rows[i], line);
        argand_heap_free(&t->allocator, line->cells);
    }
    t->history_count -= pull;
    for (uint32_t i = push; i < used; ++i) fill_row(&next->rows[i - push + pull], &t->main.rows[i]);
    t->top += push;
    t->top -= pull;
    next->cursor.row = next->cursor.row + pull - push;
    next->saved.row = next->saved.row + pull > push ? next->saved.row + pull - push : 0;
    return ARGAND_RESULT_OK;
}

/* Lines that are being broken anew. */
typedef struct Rebreak {
    ArgandTerminal *t;
    TermLine *lines;
    uint32_t count, room, columns, filled;
    TermCell *cells;               /* The one being filled. */
} Rebreak;

static ArgandResult rebreak_end(Rebreak *b, bool wraps)
{
    if (b->count == b->room) {
        if (b->room > UINT32_MAX / 2) return ARGAND_RESULT_OUT_OF_RANGE;
        const uint32_t room = b->room ? b->room * 2 : FIRST_ROOM;
        TermLine *lines = argand_heap_resize(&b->t->allocator, b->lines, room * sizeof *lines);
        if (!lines) return ARGAND_RESULT_ALLOCATION_FAILED;
        b->lines = lines;
        b->room = room;
    }
    for (uint32_t i = b->filled; i < b->columns; ++i) b->cells[i] = (TermCell){0};
    const TermLine line = {.cells = b->cells, .held = b->columns, .wraps = wraps, .revision = b->t->revision + 1};
    const ArgandResult result = copy_line(b->t, &line, &b->lines[b->count]);
    if (result != ARGAND_RESULT_OK) return result;
    ++b->count;
    b->filled = 0;
    return ARGAND_RESULT_OK;
}

static ArgandResult rebreak_cell(Rebreak *b, TermCell cell, bool wide)
{
    if (wide && b->columns < 2) {
        cell.glyph = 0xfffd;
        wide = false;
    }
    if (b->filled + 1 + wide > b->columns) {
        if (b->filled < b->columns) b->cells[b->filled++] = (TermCell){.glyph = TERM_SPACER};
        const ArgandResult result = rebreak_end(b, true);
        if (result != ARGAND_RESULT_OK) return result;
    }
    b->cells[b->filled++] = cell;
    if (wide) b->cells[b->filled++] = (TermCell){.glyph = TERM_TAIL, .style = cell.style};
    return ARGAND_RESULT_OK;
}

/* The main screen and the lines above it with other columns. */
static ArgandResult other_columns(ArgandTerminal *t, ArgandCellSize size, TermScreen *next)
{
    const uint32_t used = rows_in_use(t), all = t->history_count + used, at = t->history_count + t->main.cursor.row;
    const uint32_t wanted = t->main.cursor.column + t->main.cursor.full;
    Rebreak b = {.t = t, .columns = size.columns, .cells = argand_heap_alloc(&t->allocator, size.columns * sizeof *b.cells)};
    ArgandResult result = b.cells ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    uint32_t seam = 0, row = 0, column = 0;
    for (uint32_t i = 0; i < all && result == ARGAND_RESULT_OK; ++i) {
        const TermLine *line = i < t->history_count ? history_line(t, i) : &t->main.rows[i - t->history_count];
        const uint32_t count = extent(line);
        if (i == t->history_count) seam = b.count;
        for (uint32_t c = 0; c < count && result == ARGAND_RESULT_OK; ++c) {
            const TermCell cell = line->cells[c];
            const bool wide = c + 1 < count && line->cells[c + 1].glyph == TERM_TAIL;
            if (cell.glyph != TERM_SPACER && cell.glyph != TERM_TAIL) result = rebreak_cell(&b, cell, wide);
            if (i == at && c == wanted) {
                row = b.count;
                column = cell.glyph == TERM_SPACER ? b.filled : b.filled - 1 - (wide && size.columns > 1);
            }
        }
        if (i == at && wanted >= count) {
            row = b.count;
            column = b.filled + (wanted - count);
        }
        if (result == ARGAND_RESULT_OK && !line->wraps) result = rebreak_end(&b, false);
    }
    if (result == ARGAND_RESULT_OK && b.filled) result = rebreak_end(&b, false);
    argand_heap_free(&t->allocator, b.cells);
    if (result != ARGAND_RESULT_OK) {
        for (uint32_t i = 0; i < b.count; ++i) argand_heap_free(&t->allocator, b.lines[i].cells);
        argand_heap_free(&t->allocator, b.lines);
        return result;
    }

    const uint64_t numbers = t->top + t->size.rows;    /* None was given out from here on. */
    uint32_t top = seam;
    if (b.count > seam + size.rows || (used == t->size.rows && b.count > size.rows)) top = b.count - size.rows;
    else if (used == t->size.rows) top = 0;
    for (uint32_t i = top; i < b.count; ++i) {
        fill_row(&next->rows[i - top], &b.lines[i]);
        argand_heap_free(&t->allocator, b.lines[i].cells);
    }
    argand_term_forget(t);
    t->history = b.lines;
    t->history_room = b.room;
    t->history_from = top > t->history_limit ? top - t->history_limit : 0;
    t->history_count = top - t->history_from;
    for (uint32_t i = 0; i < t->history_from; ++i) argand_heap_free(&t->allocator, b.lines[i].cells);
    t->top = numbers + top;
    next->cursor.full = t->main.cursor.full && column == size.columns;
    next->cursor.column = column < size.columns ? column : size.columns - 1;
    next->cursor.row = row > top ? row - top : 0;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_term_fit(ArgandTerminal *t, ArgandCellSize size)
{
    if (!size.columns || !size.rows || size.columns > MOST_CELLS || size.rows > MOST_CELLS) return ARGAND_RESULT_OUT_OF_RANGE;
    if (size.columns == t->size.columns && size.rows == t->size.rows) return ARGAND_RESULT_OK;
    TermScreen main = t->main, other = t->other;
    main.rows = other.rows = NULL;
    main.cells = other.cells = NULL;
    uint8_t *tabs = argand_heap_alloc(&t->allocator, size.columns);
    ArgandResult result = tabs ? screen_make(t, size, &main) : ARGAND_RESULT_ALLOCATION_FAILED;
    if (result == ARGAND_RESULT_OK) result = screen_make(t, size, &other);
    if (result == ARGAND_RESULT_OK) result = size.columns == t->size.columns ? other_rows(t, size, &main) : other_columns(t, size, &main);
    if (result != ARGAND_RESULT_OK) {
        screen_free(t, &main);
        screen_free(t, &other);
        argand_heap_free(&t->allocator, tabs);
        return result;
    }
    const uint32_t cut = other.cursor.row >= size.rows ? other.cursor.row - size.rows + 1 : 0;
    for (uint32_t i = 0; i < size.rows && i + cut < t->size.rows; ++i) fill_row(&other.rows[i], &t->other.rows[i + cut]);
    other.cursor.row -= cut;
    bound_cursor(&main.cursor, size);
    bound_cursor(&main.saved, size);
    bound_cursor(&other.cursor, size);
    bound_cursor(&other.saved, size);
    for (uint32_t i = 0; i < size.columns; ++i) tabs[i] = i < t->size.columns ? t->tabs[i] : !(i % 8);
    screen_free(t, &t->main);
    screen_free(t, &t->other);
    argand_heap_free(&t->allocator, t->tabs);
    t->main = main;
    t->other = other;
    t->tabs = tabs;
    t->size = size;
    t->joins = false;
    t->reported_any = false;
    t->touched = true;
    argand_term_settle(t);
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- who shows it */

void argand_term_attach(ArgandTerminal *t, TermUser *user)
{
    user->next = t->users;
    user->link = &t->users;
    if (user->next) user->next->link = &user->next;
    t->users = user;
}

void argand_term_detach(TermUser *user)
{
    if (!user->link) return;
    *user->link = user->next;
    if (user->next) user->next->link = user->link;
    user->next = NULL;
    user->link = NULL;
}

void argand_term_settle(ArgandTerminal *t)
{
    if (t->recolored) {
        for (uint32_t i = 0; i < t->history_count; ++i) argand_term_touch(t, history_line(t, i));
        argand_term_touch_rows(t, 0, t->size.rows);
        t->recolored = false;
    }
    if (!t->touched) return;
    t->touched = false;
    ++t->revision;
    for (TermUser *user = t->users, *next; user; user = next) {
        next = user->next;
        user->change(user, false);
    }
}

static ArgandResult still(const ArgandTerminal *t)
{
    if (!t) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (const TermUser *user = t->users; user; user = user->next)
        if (user->tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- making one */

static bool colors_valid(const ArgandTerminalColorScheme *colors)
{
    return colors->palette_count <= 256 && (colors->palette || !colors->palette_count);
}

static void take_colors(ArgandTerminal *t, const ArgandTerminalColorScheme *colors)
{
    t->given_foreground = colors->foreground.alpha ? colors->foreground : (ArgandRgba){220, 220, 220, 255};
    t->given_background = colors->background;
    t->given_cursor = colors->cursor;
    for (uint32_t i = 0; i < 256; ++i)
        if (i < colors->palette_count) t->given_palette[i] = colors->palette[i];
        else (void)argand_palette_xterm(i, &t->given_palette[i]);
    t->foreground = t->given_foreground;
    t->background = t->given_background;
    t->cursor_ink = t->given_cursor;
    memcpy(t->palette, t->given_palette, sizeof t->palette);
}

static void screen_clear(TermScreen *screen, ArgandCellSize size)
{
    memset(screen->cells, 0, (size_t)size.rows * size.columns * sizeof *screen->cells);
    for (uint32_t i = 0; i < size.rows; ++i) screen->rows[i].wraps = false;
    screen->cursor = screen->saved = (TermCursor){0};
    screen->top = 0;
    screen->bottom = size.rows - 1;
    screen->keyboards = 0;
    memset(screen->keyboard, 0, sizeof screen->keyboard);
}

void argand_term_begin(ArgandTerminal *t)
{
    screen_clear(&t->main, t->size);
    screen_clear(&t->other, t->size);
    t->screen = &t->main;
    t->modes = (TermModes){.wrap = true, .visible = true, .blinks = true, .wheel_keys = true};
    t->shape = ARGAND_TERMINAL_CURSOR_BLOCK;
    for (uint32_t i = 0; i < t->size.columns; ++i) t->tabs[i] = !(i % 8);
    t->last = 0;
    t->joins = false;
    t->reported_any = false;
    t->foreground = t->given_foreground;
    t->background = t->given_background;
    t->cursor_ink = t->given_cursor;
    memcpy(t->palette, t->given_palette, sizeof t->palette);
    t->recolored = true;
}

ArgandResult argand_terminal_create(const ArgandAllocator *allocator, const ArgandTerminalOptions *options, ArgandTerminal **out)
{
    static const ArgandTerminalOptions stock = {0};
    ArgandAllocator memory;
    if (!options) options = &stock;
    if (!out || !argand_allocator_get(allocator, &memory) || !colors_valid(&options->colors) || options->widths.ambiguous > ARGAND_WIDTH_TWO ||
        options->widths.emoji > ARGAND_WIDTH_TWO || (int)options->widths.ambiguous < 0 || (int)options->widths.emoji < 0)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCellSize size = options->size;
    if (!size.columns && !size.rows) size = (ArgandCellSize){80, 24};
    if (!size.columns || !size.rows || size.columns > MOST_CELLS || size.rows > MOST_CELLS ||
        (options->scrollback > ARGAND_TERMINAL_MOST_SCROLLBACK && options->scrollback != ARGAND_TERMINAL_NO_SCROLLBACK))
        return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandTerminal *t = argand_heap_zalloc(&memory, sizeof *t);
    if (!t) return ARGAND_RESULT_ALLOCATION_FAILED;
    t->allocator = memory;
    t->size = size;
    t->widths.ambiguous = options->widths.ambiguous ? options->widths.ambiguous : ARGAND_WIDTH_ONE;
    t->widths.emoji = options->widths.emoji ? options->widths.emoji : ARGAND_WIDTH_TWO;
    t->ignore_copies = options->ignore_copies;
    t->history_limit = !options->scrollback ? ARGAND_TERMINAL_SCROLLBACK : options->scrollback == ARGAND_TERMINAL_NO_SCROLLBACK ? 0 : options->scrollback;
    t->styles = (TermTable){.size = sizeof(TermStyle), .sweep_at = STYLES_LEAST};
    t->clusters = (TermTable){.size = sizeof(TermCluster), .sweep_at = STYLES_LEAST};
    argand_links_init(&t->links, &t->allocator);
    take_colors(t, &options->colors);
    t->tabs = argand_heap_alloc(&t->allocator, size.columns);
    if (!t->tabs || screen_make(t, size, &t->main) != ARGAND_RESULT_OK || screen_make(t, size, &t->other) != ARGAND_RESULT_OK) {
        argand_terminal_destroy(t);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    argand_term_begin(t);
    argand_term_settle(t);
    *out = t;
    return ARGAND_RESULT_OK;
}

void argand_terminal_destroy(ArgandTerminal *t)
{
    if (!t) return;
    while (t->users) {
        TermUser *user = t->users;
        argand_term_detach(user);
        user->change(user, true);
    }
    argand_term_forget(t);
    screen_free(t, &t->main);
    screen_free(t, &t->other);
    table_free(&t->styles, &t->allocator);
    table_free(&t->clusters, &t->allocator);
    argand_links_release(&t->links);
    argand_heap_free(&t->allocator, t->tabs);
    argand_heap_free(&t->allocator, t->reader.string);
    argand_heap_free(&t->allocator, t->title);
    argand_heap_free(&t->allocator, t->directory);
    argand_heap_free(&t->allocator, t->copied);
    argand_heap_free(&t->allocator, t->output);
    const ArgandAllocator allocator = t->allocator;
    argand_heap_free(&allocator, t);
}

/* ---------------------------------------------------------------- changing it */

ArgandResult argand_terminal_write(ArgandTerminal *t, ArgandByteView bytes, size_t *consumed)
{
    ArgandResult result = still(t);
    if (result == ARGAND_RESULT_OK && !bytes.data && bytes.count) result = ARGAND_RESULT_INVALID_ARGUMENT;
    if (result != ARGAND_RESULT_OK) return result;
    size_t taken = 0;
    result = argand_term_read(t, bytes, &taken);
    if (taken) t->touched = true;
    if (consumed) *consumed = taken;
    argand_term_settle(t);
    return result;
}

ArgandResult argand_terminal_resize(ArgandTerminal *t, ArgandCellSize size)
{
    const ArgandResult result = still(t);
    return result == ARGAND_RESULT_OK ? argand_term_fit(t, size) : result;
}

ArgandResult argand_terminal_set_colors(ArgandTerminal *t, const ArgandTerminalColorScheme *colors)
{
    const ArgandResult result = still(t);
    if (result != ARGAND_RESULT_OK) return result;
    if (!colors || !colors_valid(colors)) return ARGAND_RESULT_INVALID_ARGUMENT;
    take_colors(t, colors);
    t->recolored = true;
    argand_term_settle(t);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_terminal_reset(ArgandTerminal *t)
{
    const ArgandResult result = still(t);
    if (result != ARGAND_RESULT_OK) return result;
    argand_term_reader_reset(t);
    t->top += t->size.rows;        /* A number is not used for another line. */
    argand_term_forget(t);
    argand_term_begin(t);
    t->title_count = t->directory_count = 0;
    argand_term_settle(t);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_term_send(ArgandTerminal *t, ArgandByteView bytes, bool answer)
{
    if (answer && t->output_count > ANSWERS_WAITING) return ARGAND_RESULT_OK;
    const size_t room = t->output ? argand_heap_size(t->output) : 0;
    if (bytes.count > SIZE_MAX / 4 - t->output_count) return ARGAND_RESULT_OUT_OF_RANGE;
    if (t->output_count + bytes.count > room) {
        size_t wanted = room ? room * 2 : 256;
        while (wanted < t->output_count + bytes.count) wanted *= 2;
        char *output = argand_heap_alloc(&t->allocator, wanted);
        if (!output) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (t->output_count) memcpy(output, t->output + t->output_from, t->output_count);
        argand_heap_free(&t->allocator, t->output);
        t->output = output;
        t->output_from = 0;
    } else if (t->output_from + t->output_count + bytes.count > room) {
        memmove(t->output, t->output + t->output_from, t->output_count);
        t->output_from = 0;
    }
    if (bytes.count) memcpy(t->output + t->output_from + t->output_count, bytes.data, bytes.count);
    t->output_count += bytes.count;
    return ARGAND_RESULT_OK;
}

ArgandByteView argand_terminal_output(const ArgandTerminal *t)
{
    return t && t->output_count ? (ArgandByteView){t->output + t->output_from, t->output_count} : (ArgandByteView){0};
}

ArgandResult argand_terminal_sent(ArgandTerminal *t, size_t count)
{
    if (!t) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > t->output_count) return ARGAND_RESULT_OUT_OF_RANGE;
    t->output_count -= count;
    t->output_from = t->output_count ? t->output_from + count : 0;
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- asking it */

ArgandResult argand_terminal_info(const ArgandTerminal *t, ArgandTerminalInfo *out)
{
    if (!t || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const TermCursor *cursor = &t->screen->cursor;
    *out = (ArgandTerminalInfo){
        .size = t->size, .first = t->top - t->history_count, .top = t->top,
        .cursor = {(int32_t)cursor->column, (int32_t)cursor->row},
        .cursor_visible = t->modes.visible, .cursor_blinks = t->modes.blinks, .cursor_shape = t->shape,
        .cursor_color = t->cursor_ink.alpha ? t->cursor_ink : t->foreground,
        .alternate = t->screen == &t->other, .updating = t->modes.updating, .bracketed_paste = t->modes.paste,
        .focus_events = t->modes.focus, .wheel_keys = t->modes.wheel_keys, .mouse = (ArgandTerminalMouse)t->modes.mouse,
        .title = {t->title, t->title_count}, .directory = {t->directory, t->directory_count}, .bells = t->bells,
        .copied = {t->copied, t->copied_count}, .copies = t->copies, .revision = t->revision,
    };
    return ARGAND_RESULT_OK;
}

ArgandResult argand_terminal_line(const ArgandTerminal *t, uint64_t line, ArgandTerminalLine *out)
{
    if (!t || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const TermLine *held = argand_term_line(t, line);
    if (!held) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = (ArgandTerminalLine){.revision = held->revision, .columns = extent(held), .wraps = held->wraps};
    return ARGAND_RESULT_OK;
}

static ArgandRgba color_of(const ArgandTerminal *t, uint32_t color, ArgandRgba own)
{
    if (!color) return own;
    if (color < TERM_DIRECT) return t->palette[color & 0xff];
    return (ArgandRgba){(uint8_t)(color >> 16), (uint8_t)(color >> 8), (uint8_t)color, 255};
}

/* Black or white, for a ground there is no more to be said about. */
static ArgandRgba against(ArgandRgba ink)
{
    const uint8_t v = ink.red * 2 + ink.green * 5 + ink.blue > 4 * 255 ? 0 : 255;
    return (ArgandRgba){v, v, v, 255};
}

static TermStyle style_of(const ArgandTerminal *t, uint32_t number)
{
    return number ? ((const TermStyle *)(const void *)t->styles.items)[number - 1] : (TermStyle){0};
}

static ArgandCellStyle colors_of(const ArgandTerminal *t, const TermStyle *style)
{
    ArgandCellStyle colors = {color_of(t, style->foreground, t->foreground), color_of(t, style->background, t->background)};
    if (((style->marks & TERM_INVERSE) != 0) != t->modes.reverse) {
        const ArgandRgba ink = colors.background.alpha ? colors.background : against(colors.foreground);
        colors = (ArgandCellStyle){ink, colors.foreground};
    }
    if (style->marks & TERM_FAINT) {
        const ArgandRgba ground = colors.background.alpha ? colors.background : against(colors.foreground);
        colors.foreground.red = (uint8_t)((colors.foreground.red + ground.red) / 2);
        colors.foreground.green = (uint8_t)((colors.foreground.green + ground.green) / 2);
        colors.foreground.blue = (uint8_t)((colors.foreground.blue + ground.blue) / 2);
    }
    return colors;
}

static ArgandByteView glyph_of(const ArgandTerminal *t, uint32_t glyph, char *room)
{
    if (glyph & TERM_CLUSTER) {
        const TermCluster *cluster = argand_term_cluster_at(t, glyph);
        return (ArgandByteView){cluster->bytes, cluster->count};
    }
    return glyph && glyph < TERM_TAIL ? (ArgandByteView){room, argand_term_encode(glyph, room)} : (ArgandByteView){0};
}

ArgandResult argand_terminal_cell(const ArgandTerminal *t, uint64_t line, uint32_t column, ArgandCellView *out)
{
    if (!t || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const TermLine *held = argand_term_line(t, line);
    if (!held || column >= t->size.columns) return ARGAND_RESULT_OUT_OF_RANGE;
    const TermCell cell = column < held->held ? held->cells[column] : (TermCell){0};
    const uint32_t lead = cell.glyph == TERM_TAIL ? column - 1 : column;
    const TermStyle own = style_of(t, cell.style), style = lead == column ? own : style_of(t, held->cells[lead].style);
    *out = (ArgandCellView){.lead = {(int32_t)column, 0}, .style.background = colors_of(t, &own).background};
    if (!cell.glyph || cell.glyph == TERM_SPACER || style.marks & TERM_HIDDEN) return ARGAND_RESULT_OK;
    out->lead.x = (int32_t)lead;
    out->glyph = glyph_of(t, held->cells[lead].glyph, ((ArgandTerminal *)(uintptr_t)t)->glyph);
    out->glyph_columns = lead + 1 < held->held && held->cells[lead + 1].glyph == TERM_TAIL ? 2 : 1;
    out->style.foreground = colors_of(t, &style).foreground;
    out->letters = (style.marks & TERM_BOLD ? (uint32_t)ARGAND_LETTERS_BOLD : 0) | (style.marks & TERM_ITALIC ? (uint32_t)ARGAND_LETTERS_ITALIC : 0) |
                   (style.marks & TERM_UNDERLINE ? (uint32_t)ARGAND_LETTERS_UNDERLINE : 0) | (style.marks & TERM_STRIKE ? (uint32_t)ARGAND_LETTERS_STRIKE : 0);
    const ArgandLinkEntry *link = argand_links_find(&t->links, style.link);
    if (link) out->link = (ArgandByteView){link->address, link->bytes};
    return ARGAND_RESULT_OK;
}

/* Text that is counted always and kept as far as there is room. */
typedef struct Gather { char *text; size_t room, count; } Gather;

static void gather(Gather *g, const char *bytes, size_t count)
{
    if (g->count <= g->room && count <= g->room - g->count && count) memcpy(g->text + g->count, bytes, count);
    g->count += count;
}

static void gather_line(const ArgandTerminal *t, const TermLine *line, uint32_t first, uint32_t end, Gather *g)
{
    size_t empty = 0;
    for (uint32_t i = first; i < end && i < line->held; ++i) {
        const TermCell cell = line->cells[i];
        if (cell.glyph == TERM_TAIL || cell.glyph == TERM_SPACER) continue;
        if (!cell.glyph) {
            ++empty;
            continue;
        }
        for (; empty; --empty) gather(g, " ", 1);
        const bool wide = i + 1 < line->held && line->cells[i + 1].glyph == TERM_TAIL;
        if (style_of(t, cell.style).marks & TERM_HIDDEN) {
            empty = 1 + wide;
            continue;
        }
        char room[4];
        const ArgandByteView glyph = glyph_of(t, cell.glyph, room);
        gather(g, glyph.data, glyph.count);
    }
    if (line->wraps && end >= line->held) for (; empty; --empty) gather(g, " ", 1);
}

ArgandResult argand_terminal_text(const ArgandTerminal *t, const ArgandTerminalRange *range, char *text, size_t capacity, size_t *count)
{
    if (!t || !range || !count || (!text && capacity) || range->first_line > range->last_line ||
        (range->first_column > range->last_column && (range->block || range->first_line == range->last_line)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t kept = t->top - t->history_count, end = t->top + t->size.rows;
    const uint64_t first = range->first_line > kept ? range->first_line : kept, last = range->last_line < end ? range->last_line : end - 1;
    Gather measured = {0};
    for (int pass = 0; pass < 2; ++pass) {
        Gather g = pass ? (Gather){text, measured.count, 0} : (Gather){0};
        for (uint64_t number = first; number <= last; ++number) {
            const TermLine *line = argand_term_line(t, number);
            const uint32_t from = range->block || number == range->first_line ? range->first_column : 0;
            const uint32_t to = range->block || number == range->last_line ? range->last_column : t->size.columns;
            gather_line(t, line, from, to, &g);
            if (number < last && (range->block || !line->wraps)) gather(&g, "\n", 1);
        }
        if (pass) break;
        measured = g;
        if (measured.count > capacity || !measured.count) break;
    }
    *count = measured.count;
    return measured.count > capacity && text ? ARGAND_RESULT_INSUFFICIENT_BUFFER : ARGAND_RESULT_OK;
}

/* What a cell is a part of: a gap, a word with the marks of paths and addresses, or neither. */
static int part_of(const ArgandTerminal *t, const TermLine *line, uint32_t column)
{
    uint32_t glyph = column < line->held ? line->cells[column].glyph : 0;
    if (glyph == TERM_TAIL) glyph = line->cells[column - 1].glyph;
    if (glyph & TERM_CLUSTER) glyph = 0x80 + (uint32_t)!argand_term_cluster_at(t, glyph)->count;
    if (!glyph || glyph == ' ' || glyph == TERM_SPACER) return 0;
    if (glyph >= 0x80) return glyph >= 0x2500 && glyph < 0x25a0 ? 2 : 1;
    return (glyph >= '0' && glyph <= '9') || ((glyph | 32) >= 'a' && (glyph | 32) <= 'z') || strchr("_-./~:@%+#?&=,", (int)glyph) ? 1 : 2;
}

ArgandTerminalRange argand_term_word(const ArgandTerminal *t, uint64_t number, uint32_t column)
{
    ArgandTerminalRange range = {number, number, column, column + 1, false};
    const TermLine *line = argand_term_line(t, number);
    if (!line) return range;
    const int part = part_of(t, line, column);
    if (part == 2) {
        if (column < line->held && line->cells[column].glyph == TERM_TAIL) --range.first_column;
        if (column + 1 < line->held && line->cells[column + 1].glyph == TERM_TAIL) ++range.last_column;
        return range;
    }
    for (const TermLine *at = line;;) {
        while (range.first_column && part_of(t, at, range.first_column - 1) == part) --range.first_column;
        const TermLine *before = range.first_column || !range.first_line ? NULL : argand_term_line(t, range.first_line - 1);
        if (!part || !before || !before->wraps || part_of(t, before, t->size.columns - 1 - (before->cells[before->held - 1].glyph == TERM_SPACER)) != part) break;
        at = before;
        --range.first_line;
        range.first_column = t->size.columns - (before->cells[before->held - 1].glyph == TERM_SPACER);
    }
    for (const TermLine *at = line;;) {
        while (range.last_column < t->size.columns && part_of(t, at, range.last_column) == part) ++range.last_column;
        const bool ends = range.last_column + (at->wraps && at->cells[at->held - 1].glyph == TERM_SPACER) >= t->size.columns;
        const TermLine *after = part && ends && at->wraps ? argand_term_line(t, range.last_line + 1) : NULL;
        if (!after || part_of(t, after, 0) != part) break;
        at = after;
        ++range.last_line;
        range.last_column = 0;
    }
    return range;
}

ArgandTerminalRange argand_term_whole(const ArgandTerminal *t, uint64_t number)
{
    ArgandTerminalRange range = {number, number, 0, t->size.columns, false};
    const TermLine *line = argand_term_line(t, number), *before;
    while (range.first_line && (before = argand_term_line(t, range.first_line - 1)) && before->wraps) --range.first_line;
    while (line && line->wraps && (line = argand_term_line(t, range.last_line + 1))) ++range.last_line;
    return range;
}
