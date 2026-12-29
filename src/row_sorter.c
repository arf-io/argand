#include "rows_internal.h"

#include "heap_internal.h"

typedef struct ArgandRowKeys {
    struct ArgandRowKeys *next;
    size_t used, room;
} ArgandRowKeys;

enum { KEYS_AT_ONCE = 65536 };

static void drop_work(ArgandRowSorter *sorter, const ArgandAllocator *allocator)
{
    for (ArgandRowKeys *keys = sorter->keys, *next; keys; keys = next) {
        next = keys->next;
        argand_heap_free(allocator, keys);
    }
    argand_heap_free(allocator, sorter->ranks);
    argand_heap_free(allocator, sorter->cells);
    argand_heap_free(allocator, sorter->from);
    argand_heap_free(allocator, sorter->to);
    *sorter = (ArgandRowSorter){.shown = sorter->shown, .shown_rows = sorter->shown_rows};
}

void argand_row_sorter_start(ArgandRowSorter *sorter, const ArgandAllocator *allocator, uint32_t rows, uint32_t column,
                             ArgandRankBy by, bool descending)
{
    drop_work(sorter, allocator);
    sorter->building = true;
    sorter->rows = rows;
    sorter->column = column;
    sorter->by = by;
    sorter->order = argand_rank_order(by, descending);
}

void argand_row_sorter_drop(ArgandRowSorter *sorter, const ArgandAllocator *allocator)
{
    drop_work(sorter, allocator);
    argand_heap_free(allocator, sorter->shown);
    *sorter = (ArgandRowSorter){0};
}

/* The key's bytes, kept: what a read gives lasts until the next one. */
static bool keep(ArgandRowSorter *sorter, const ArgandAllocator *allocator, ArgandByteView *key)
{
    if (!key->count) return true;
    ArgandRowKeys *keys = sorter->keys;
    if (!keys || keys->room - keys->used < key->count) {
        const size_t room = key->count > KEYS_AT_ONCE ? key->count : KEYS_AT_ONCE;
        if (room > SIZE_MAX - sizeof *keys) return false;
        keys = argand_heap_alloc(allocator, sizeof *keys + room);
        if (!keys) return false;
        *keys = (ArgandRowKeys){sorter->keys, 0, room};
        sorter->keys = keys;
    }
    char *to = (char *)(keys + 1) + keys->used;
    memcpy(to, key->data, key->count);
    keys->used += key->count;
    key->data = to;
    return true;
}

static ArgandResult read_keys(ArgandRowSorter *sorter, const ArgandAllocator *allocator, ArgandRowSource *source, uint64_t *steps)
{
    if (!sorter->from) {
        if ((uint64_t)sorter->rows * sizeof(ArgandRank) > SIZE_MAX / 2) return ARGAND_RESULT_OUT_OF_RANGE;
        if (!sorter->ranks) sorter->ranks = argand_heap_alloc(allocator, (size_t)sorter->rows * sizeof *sorter->ranks);
        if (!sorter->cells) sorter->cells = argand_heap_alloc(allocator, ARGAND_ROWS_A_READ * sizeof *sorter->cells);
        if (!sorter->to) sorter->to = argand_heap_alloc(allocator, (size_t)sorter->rows * sizeof *sorter->to);
        if (!sorter->ranks || !sorter->cells || !sorter->to) return ARGAND_RESULT_ALLOCATION_FAILED;
        sorter->from = argand_heap_alloc(allocator, (size_t)sorter->rows * sizeof *sorter->from);
        if (!sorter->from) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    while (sorter->read < sorter->rows && *steps) {
        uint32_t rows = sorter->rows - sorter->read;
        if (rows > ARGAND_ROWS_A_READ) rows = ARGAND_ROWS_A_READ;
        if (rows > *steps) rows = (uint32_t)*steps;
        const uint32_t next = sorter->rows - sorter->read - rows;
        const ArgandRowRead read = {.first = sorter->read, .rows = rows, .first_column = sorter->column, .columns = 1, .cells = sorter->cells,
                                    .near_first = sorter->read, .near_rows = rows + (next < ARGAND_ROWS_A_READ ? next : ARGAND_ROWS_A_READ)};
        const ArgandResult result = argand_row_source_read(source, &read);
        if (result != ARGAND_RESULT_OK) return result;
        for (uint32_t i = 0; i < rows; ++i) {
            const uint32_t row = sorter->read;
            const ArgandByteView text = sorter->cells[i].text;
            if (text.count && !text.data) return ARGAND_RESULT_INVALID_ARGUMENT;
            sorter->ranks[row] = argand_rank(text, row, sorter->by);
            /* What is no number has its place already: last, as its row stands. */
            if (sorter->by.numeric && !sorter->ranks[row].number) sorter->ranks[row].key = (ArgandByteView){0};
            if (!keep(sorter, allocator, &sorter->ranks[row].key)) return ARGAND_RESULT_ALLOCATION_FAILED;
            sorter->from[row] = row;
            ++sorter->read;
        }
        *steps -= rows;
    }
    return ARGAND_RESULT_OK;
}

static uint64_t least(uint64_t a, uint64_t b) { return a < b ? a : b; }

ArgandResult argand_row_sorter_step(ArgandRowSorter *sorter, const ArgandAllocator *allocator, ArgandRowSource *source, uint64_t steps)
{
    if (!sorter->building) return ARGAND_RESULT_OK;
    if (sorter->read < sorter->rows) {
        const ArgandResult result = read_keys(sorter, allocator, source, &steps);
        if (result != ARGAND_RESULT_OK || sorter->read < sorter->rows) return result;
        sorter->width = 1;
        sorter->b = 1;
    }
    const uint64_t rows = sorter->rows;
    while (sorter->width && sorter->width < rows) {
        const uint64_t middle = least(sorter->left + sorter->width, rows), end = least(middle + sorter->width, rows);
        for (; sorter->at < end; ++sorter->at, --steps) {
            if (!steps) return ARGAND_RESULT_OK;
            const bool first = sorter->a < middle && (sorter->b >= end ||
                sorter->order(&sorter->ranks[sorter->from[sorter->a]], &sorter->ranks[sorter->from[sorter->b]]) <= 0);
            sorter->to[sorter->at] = first ? sorter->from[sorter->a++] : sorter->from[sorter->b++];
        }
        sorter->left = end;
        if (end == rows) {
            uint32_t *const merged = sorter->to;
            sorter->to = sorter->from;
            sorter->from = merged;
            sorter->width *= 2;
            sorter->left = 0;
        }
        sorter->a = sorter->at = sorter->left;
        sorter->b = least(sorter->left + sorter->width, rows);
    }
    argand_heap_free(allocator, sorter->shown);
    sorter->shown = sorter->from;
    sorter->shown_rows = sorter->rows;
    sorter->from = NULL;
    drop_work(sorter, allocator);
    return ARGAND_RESULT_OK;
}

void argand_row_sorter_cut(ArgandRowSorter *sorter, const ArgandAllocator *allocator, uint32_t rows)
{
    drop_work(sorter, allocator);
    uint32_t kept = 0;
    for (uint32_t i = 0; i < sorter->shown_rows; ++i)
        if (sorter->shown[i] < rows) sorter->shown[kept++] = sorter->shown[i];
    sorter->shown_rows = kept;
}

uint32_t argand_row_sorter_row(const ArgandRowSorter *sorter, uint32_t place)
{
    return place < sorter->shown_rows ? sorter->shown[place] : place;
}

uint32_t argand_row_sorter_place(const ArgandRowSorter *sorter, uint32_t row)
{
    if (row >= sorter->shown_rows) return row;
    uint32_t place = 0;
    while (sorter->shown[place] != row) ++place;
    return place;
}
