#include "rows_internal.h"

#include "component_internal.h"
#include "heap_internal.h"
#include "links_internal.h"

/* A cell the source holds: the bytes of its text and then of its address in one block, or none. */
typedef struct Held {
    char *bytes;
    uint32_t text, link;
    ArgandRgba foreground, background;
} Held;

struct ArgandRowSource {
    ArgandAllocator allocator;
    ArgandRowSourceOptions options;
    uint64_t rows, revision, room;     /* Room: how many rows the block below is for. */
    Held *held;
    ArgandRowUser *users;
    bool reading;
};

/* ---------------------------------------------------------------- who shows it */

void argand_row_source_attach(ArgandRowSource *source, ArgandRowUser *user)
{
    user->next = source->users;
    user->link = &source->users;
    if (user->next) user->next->link = &user->next;
    source->users = user;
}

void argand_row_source_detach(ArgandRowUser *user)
{
    if (!user->link) return;
    *user->link = user->next;
    if (user->next) user->next->link = user->link;
    user->next = NULL;
    user->link = NULL;
}

static void tell(ArgandRowSource *source, ArgandRowChange change)
{
    for (ArgandRowUser *user = source->users, *next; user; user = next) {
        next = user->next;
        user->change(user, &change);
    }
}

/* Whether the source may change now. */
static ArgandResult still(const ArgandRowSource *source)
{
    if (!source) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (source->reading) return ARGAND_RESULT_WRONG_PHASE;
    for (const ArgandRowUser *user = source->users; user; user = user->next)
        if (user->tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- rows it holds */

static ArgandResult make_room(ArgandRowSource *source, uint64_t rows)
{
    if (rows <= source->room) return ARGAND_RESULT_OK;
    const uint64_t most = SIZE_MAX / 2 / sizeof(Held) / source->options.columns;
    if (rows > most) return ARGAND_RESULT_OUT_OF_RANGE;
    uint64_t room = source->room < most / 2 ? source->room * 2 : most;
    if (room < rows) room = rows;
    Held *held = argand_heap_resize(&source->allocator, source->held, (size_t)room * source->options.columns * sizeof(Held));
    if (!held) return ARGAND_RESULT_ALLOCATION_FAILED;
    source->held = held;
    source->room = room;
    return ARGAND_RESULT_OK;
}

static void drop_held(const ArgandAllocator *allocator, Held *held, size_t count)
{
    for (size_t i = 0; i < count; ++i) argand_heap_free(allocator, held[i].bytes);
}

static bool same_colour(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

static bool same_bytes(const char *held, size_t count, ArgandByteView other)
{
    return count == other.count && (!count || !memcmp(held, other.data, count));
}

static bool same_cell(const Held *held, const ArgandRowCell *cell)
{
    return same_bytes(held->bytes, held->text, cell->text) && same_bytes(held->bytes + held->text, held->link, cell->link) &&
           same_colour(held->foreground, cell->foreground) && same_colour(held->background, cell->background);
}

static ArgandResult check_cell(const ArgandRowSource *source, const ArgandRowCell *cell)
{
    const size_t most = source->options.max_cell_bytes;
    if ((cell->text.count && !cell->text.data) || (cell->link.count && !argand_link_valid(cell->link))) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (cell->text.count > most || cell->link.count > most) return ARGAND_RESULT_OUT_OF_RANGE;
    return argand_utf8_validate(cell->text, NULL);
}

/* A checked cell, copied. */
static ArgandResult hold(const ArgandRowSource *source, const ArgandRowCell *cell, Held *out)
{
    *out = (Held){.text = (uint32_t)cell->text.count, .link = (uint32_t)cell->link.count,
                  .foreground = cell->foreground, .background = cell->background};
    if (!out->text && !out->link) return ARGAND_RESULT_OK;
    out->bytes = argand_heap_alloc(&source->allocator, (size_t)out->text + out->link);
    if (!out->bytes) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (out->text) memcpy(out->bytes, cell->text.data, out->text);
    if (out->link) memcpy(out->bytes + out->text, cell->link.data, out->link);
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- the calls */

ArgandResult argand_row_source_create(const ArgandAllocator *allocator, const ArgandRowSourceOptions *options, ArgandRowSource **out)
{
    ArgandAllocator owned = {0};
    if (!out || !options || !options->columns || (options->sorts && !options->read) || !argand_allocator_get(allocator, &owned))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->max_cell_bytes >= UINT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE; /* That one marks a cell that stays, below. */
    ArgandRowSource *source = argand_heap_zalloc(&owned, sizeof *source);
    if (!source) return ARGAND_RESULT_ALLOCATION_FAILED;
    source->allocator = owned;
    source->options = *options;
    if (!source->options.max_cell_bytes) source->options.max_cell_bytes = 1024;
    if (!options->read) {
        const ArgandResult result = make_room(source, options->rows);
        if (result != ARGAND_RESULT_OK) {
            argand_heap_free(&owned, source);
            return result;
        }
        if (options->rows) memset(source->held, 0, (size_t)options->rows * options->columns * sizeof(Held));
    }
    source->rows = options->rows;
    *out = source;
    return ARGAND_RESULT_OK;
}

void argand_row_source_destroy(ArgandRowSource *source)
{
    if (!source) return;
    const uint64_t rows = source->rows;
    source->rows = 0;
    while (source->users) {
        ArgandRowUser *user = source->users;
        argand_row_source_detach(user);
        const ArgandRowChange change = {.rows_before = rows, .gone = true};
        user->change(user, &change);
    }
    const ArgandAllocator allocator = source->allocator;
    if (source->held) drop_held(&allocator, source->held, (size_t)rows * source->options.columns);
    argand_heap_free(&allocator, source->held);
    argand_heap_free(&allocator, source);
}

ArgandResult argand_row_source_view(const ArgandRowSource *source, ArgandRowSourceView *out)
{
    if (!source || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandRowSourceView){.rows = source->rows, .revision = source->revision, .columns = source->options.columns,
                                 .holds = !source->options.read, .sorts = source->options.sorts};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_row_source_resize(ArgandRowSource *source, uint64_t rows)
{
    ArgandResult result = still(source);
    if (result != ARGAND_RESULT_OK || rows == source->rows) return result;
    const uint64_t before = source->rows;
    const size_t columns = source->options.columns;
    if (!source->options.read) {
        result = make_room(source, rows);
        if (result != ARGAND_RESULT_OK) return result;
        if (rows > before) memset(source->held + (size_t)before * columns, 0, (size_t)(rows - before) * columns * sizeof(Held));
        else drop_held(&source->allocator, source->held + (size_t)rows * columns, (size_t)(before - rows) * columns);
    }
    source->rows = rows;
    ++source->revision;
    tell(source, (ArgandRowChange){.rows_before = before});
    return ARGAND_RESULT_OK;
}

ArgandResult argand_row_source_changed(ArgandRowSource *source, uint64_t first, uint64_t rows, uint32_t first_column, uint32_t columns)
{
    const ArgandResult result = still(source);
    if (result != ARGAND_RESULT_OK) return result;
    if (!source->options.read) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (first > source->rows || rows > source->rows - first || first_column >= source->options.columns ||
        columns > source->options.columns - first_column) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!rows) return ARGAND_RESULT_OK;
    ++source->revision;
    tell(source, (ArgandRowChange){source->rows, first, rows, first_column, columns ? columns : source->options.columns - first_column, false});
    return ARGAND_RESULT_OK;
}

ArgandResult argand_row_source_write(ArgandRowSource *source, uint64_t first, const ArgandRowCell *cells, size_t count)
{
    ArgandResult result = still(source);
    if (result != ARGAND_RESULT_OK) return result;
    const uint32_t columns = source->options.columns;
    if (source->options.read || (count && !cells) || count % columns) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t rows = count / columns, before = source->rows;
    if (first > before || rows > UINT64_MAX - first || count > SIZE_MAX / 2 / sizeof(Held)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!count) return ARGAND_RESULT_OK;

    /* What is new is made first, beside what there is. A cell that stays has the mark of a text longer than any. */
    Held *made = argand_heap_zalloc(&source->allocator, count * sizeof *made);
    if (!made) return ARGAND_RESULT_ALLOCATION_FAILED;
    const size_t start = (size_t)first * columns, there = (size_t)before * columns;
    size_t done = 0, stays = 0;
    for (; done < count && result == ARGAND_RESULT_OK; ++done) {
        result = check_cell(source, &cells[done]);
        if (result != ARGAND_RESULT_OK) break;
        if (start + done < there && same_cell(&source->held[start + done], &cells[done])) {
            made[done].text = UINT32_MAX;
            ++stays;
        } else {
            result = hold(source, &cells[done], &made[done]);
        }
    }
    if (result == ARGAND_RESULT_OK && first + rows > before) result = make_room(source, first + rows);
    if (result != ARGAND_RESULT_OK || stays == count) {
        drop_held(&source->allocator, made, done);
        argand_heap_free(&source->allocator, made);
        return result;
    }
    for (size_t i = 0; i < count; ++i) {
        if (made[i].text == UINT32_MAX) continue;
        Held *held = &source->held[start + i];
        if (start + i < there) argand_heap_free(&source->allocator, held->bytes);
        *held = made[i];
    }
    ++source->revision;
    if (first + rows > before) {
        source->rows = first + rows;
        tell(source, (ArgandRowChange){.rows_before = before});
    }
    for (uint64_t row = 0; row < rows && first + row < before; ++row)
        for (uint32_t c = 0, next; c < columns; c = next) {
            const Held *line = made + (size_t)row * columns;
            next = c + 1;
            if (line[c].text == UINT32_MAX) continue;
            while (next < columns && line[next].text != UINT32_MAX) ++next;
            tell(source, (ArgandRowChange){source->rows, first + row, 1, c, next - c, false});
        }
    argand_heap_free(&source->allocator, made);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_row_source_read(ArgandRowSource *source, const ArgandRowRead *read)
{
    if (!source || !read) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (source->reading) return ARGAND_RESULT_WRONG_PHASE;
    const uint32_t columns = source->options.columns;
    if ((read->order != ARGAND_ROWS_AS_THEY_ARE && read->order != ARGAND_ROWS_ASCENDING && read->order != ARGAND_ROWS_DESCENDING) ||
        (read->order ? read->sort_column >= columns : read->sort_column != 0)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (read->order && !source->options.sorts) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (read->first > source->rows || read->rows > source->rows - read->first || read->first_column > columns ||
        read->columns > columns - read->first_column || read->near_first > source->rows ||
        read->near_rows > source->rows - read->near_first) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!read->rows || !read->columns) return ARGAND_RESULT_OK;
    if (!read->cells) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (read->rows > SIZE_MAX / sizeof(ArgandRowCell) / read->columns) return ARGAND_RESULT_OUT_OF_RANGE;
    memset(read->cells, 0, (size_t)read->rows * read->columns * sizeof *read->cells);
    if (source->options.read) {
        source->reading = true;
        const ArgandResult result = source->options.read(source->options.user, read);
        source->reading = false;
        return result;
    }
    for (uint32_t row = 0; row < read->rows; ++row)
        for (uint32_t c = 0; c < read->columns; ++c) {
            const Held *held = &source->held[(size_t)(read->first + row) * columns + read->first_column + c];
            read->cells[(size_t)row * read->columns + c] = (ArgandRowCell){
                .text = {held->text ? held->bytes : NULL, held->text}, .link = {held->link ? held->bytes + held->text : NULL, held->link},
                .foreground = held->foreground, .background = held->background};
        }
    return ARGAND_RESULT_OK;
}
