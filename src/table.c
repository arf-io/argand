#include <argand/table.h>
#include <argand/viewport.h>

#include "controls_internal.h"
#include "heap_internal.h"
#include "links_internal.h"
#include "property_internal.h"
#include "rows_internal.h"
#include "table_cells.h"
#include "reading_internal.h"

typedef struct Column {
    ArgandText *title;
    uint32_t width, title_width, decimals;
    ArgandAlign align;
    bool unsortable, numeric;
    ArgandTableKind kind;
    double minimum, maximum;
    ArgandRgba ink;
    uint32_t least, hide;
    uint32_t given;                /* The width it was configured with, when it has another one now. */
    bool resized;
} Column;

typedef struct Model {
    Column *columns;
    ArgandText **cells;
    ArgandRank *ranks;
    size_t cell_count, cell_bytes;
    uint32_t columns_count, rows, loaded, page_start, preferred_rows;
    ArgandTableStyle style;
    ArgandTableSort page_sort;
    ArgandTableReadRow read_row, read_links;
    ArgandByteView *links;         /* One per cell and their bytes behind them, or NULL. */
    ArgandRgba link_foreground;
    uint32_t header_letters;
    void *user;
    ArgandRowSource *source;
    bool paged, ascii, position, follow, sorts;   /* Sorts: the source does. */
    bool select_cells, sideways, resizable, hides, bare;   /* Hides: some column may be left out. */
    uint32_t pinned, state_count;
    ArgandTableStateMark *states;  /* With their bytes behind them, or NULL. */
    ArgandByteView *names;         /* Of the states, in the same block. */
} Model;

/* A finger scrolls a column off with so many cells of its way. */
enum { FINGER_COLUMN = 8 };

/* A drag on the end of a heading. */
typedef struct Drag {
    ArgandPointerId pointer;
    uint32_t column, width;
    int32_t x;
    bool on;
} Drag;

typedef struct Table {
    ArgandAllocator allocator;
    ArgandNodeId node;
    Model model;
    ArgandTableState state;
    ArgandControlPress press;
    uint64_t revision, pressed_revision;
    ArgandRowUser user;            /* Of the model's source. */
    ArgandRowSorter sorter;        /* Its order, when it does not sort. */
    bool sort_again;               /* Rows changed under that order. */
    Drag drag;
    int32_t finger_way;            /* Cells a finger went sideways and no column was scrolled for yet. */
    bool ahead;                    /* The selection was given with the order that is being made, as a place in it. */
} Table;

typedef struct TablePaint {
    ArgandAllocator allocator;
    uint32_t first, rows, width, first_column;
    uint64_t revision;
} TablePaint;

ARGAND_DECLARE_ALIGNMENT(Column);
typedef ArgandText *ArgandTextPointer;
ARGAND_DECLARE_ALIGNMENT(ArgandTextPointer);
ARGAND_DECLARE_ALIGNMENT(ArgandByteView);
ARGAND_DECLARE_ALIGNMENT(ArgandRank);
ARGAND_DECLARE_ALIGNMENT(Table);
ARGAND_DECLARE_ALIGNMENT(TablePaint);

static const ArgandComponentOps table_ops;

static bool same_sort(ArgandTableSort a, ArgandTableSort b)
{
    return a.order == b.order && a.column == b.column;
}

static bool valid_sort(const Model *model, ArgandTableSort sort)
{
    if (sort.order == ARGAND_TABLE_UNSORTED) return !sort.column;
    return (sort.order == ARGAND_TABLE_ASCENDING || sort.order == ARGAND_TABLE_DESCENDING) &&
           sort.column < model->columns_count && !model->columns[sort.column].unsortable;
}

static ArgandResult validate_state(const Model *model, ArgandTableState state)
{
    if (!valid_sort(model, state.sort)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (state.selected != ARGAND_TABLE_NONE && state.selected >= model->rows) return ARGAND_RESULT_OUT_OF_RANGE;
    if (state.column >= model->columns_count || state.first_column > model->columns_count) return ARGAND_RESULT_OUT_OF_RANGE;
    return state.first_row > model->rows ? ARGAND_RESULT_OUT_OF_RANGE : ARGAND_RESULT_OK;
}

/* What the rows sort by in a column. The names are the model's. */
static ArgandRankBy rank_by(const Model *model, uint32_t c)
{
    const Column *column = &model->columns[c];
    if (column->kind == ARGAND_TABLE_KIND_STATE) return (ArgandRankBy){.names=model->names,.name_count=model->state_count};
    return (ArgandRankBy){.numeric=column->numeric,.last=column->kind == ARGAND_TABLE_KIND_SPARKLINE};
}

static ArgandResult make_ranks(const ArgandAllocator *allocator, const Model *model,
                               ArgandTableSort sort, ArgandRank **out)
{
    *out = NULL;
    if (!sort.order || !model->loaded || model->paged || model->source) return ARGAND_RESULT_OK;
    const size_t count = model->loaded;
    if (count > SIZE_MAX / sizeof(ArgandRank)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandRank *ranks = argand_allocate(allocator, count * sizeof(*ranks), ARGAND_ALIGNMENT(ArgandRank));
    if (!ranks) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandRankBy by = rank_by(model, sort.column);
    for (size_t i = 0; i < count; ++i)
        ranks[i] = argand_rank(argand_text_bytes(model->cells[i * model->columns_count + sort.column]), (uint32_t)i, by);
    qsort(ranks, count, sizeof(*ranks), argand_rank_order(by, sort.order == ARGAND_TABLE_DESCENDING));
    *out = ranks;
    return ARGAND_RESULT_OK;
}

static void release_ranks(const ArgandAllocator *allocator, const Model *model)
{
    argand_release(allocator, model->ranks, (size_t)model->loaded * sizeof(ArgandRank), ARGAND_ALIGNMENT(ArgandRank));
}

static void drop_model(const ArgandAllocator *allocator, const Model *model)
{
    release_ranks(allocator, model);
    if (model->columns) {
        for (uint32_t i = 0; i < model->columns_count; ++i) argand_text_destroy(model->columns[i].title);
        argand_release(allocator, model->columns, (size_t)model->columns_count * sizeof(Column), ARGAND_ALIGNMENT(Column));
    }
    argand_heap_free(allocator, model->links);
    argand_heap_free(allocator, model->states);
    if (model->cells) {
        for (size_t i = 0; i < model->cell_count; ++i) argand_text_destroy(model->cells[i]);
        argand_release(allocator, model->cells, model->cell_count * sizeof(ArgandText *), ARGAND_ALIGNMENT(ArgandTextPointer));
    }
}

static ArgandResult copy_text(const ArgandAllocator *allocator, size_t limit, ArgandByteView bytes, ArgandText **out)
{
    if (bytes.count > limit) return ARGAND_RESULT_OUT_OF_RANGE;
    return argand_text_create(argand_control_allocator(allocator), bytes, out);
}

static ArgandResult copy_columns(const ArgandAllocator *allocator, const ArgandTableColumn *columns, Model *model)
{
    const size_t bytes = (size_t)model->columns_count * sizeof(Column);
    model->columns = argand_allocate(allocator, bytes, ARGAND_ALIGNMENT(Column));
    if (!model->columns) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(model->columns, 0, bytes);
    for (uint32_t i = 0; i < model->columns_count; ++i) {
        Column *column = &model->columns[i];
        column->width = columns[i].columns;
        column->unsortable = columns[i].unsortable;
        column->align = columns[i].align;
        column->decimals = columns[i].decimals;
        column->kind = columns[i].kind;
        column->minimum = columns[i].minimum;
        column->maximum = columns[i].maximum;
        column->ink = columns[i].ink;
        column->least = columns[i].least;
        column->hide = columns[i].hide;
        if (column->kind > ARGAND_TABLE_KIND_STATE || !(column->minimum <= column->maximum) ||
            !(column->maximum - column->minimum <= 1e300)) return ARGAND_RESULT_INVALID_ARGUMENT;
        const bool end = column->kind == ARGAND_TABLE_KIND_NUMBER || column->kind == ARGAND_TABLE_KIND_TIME;
        if (end) column->align = ARGAND_ALIGN_END;
        column->numeric = columns[i].numeric || (column->kind != ARGAND_TABLE_KIND_TEXT && column->kind != ARGAND_TABLE_KIND_STATE);
        model->hides = model->hides || column->hide;
        if ((column->align != ARGAND_ALIGN_START && column->align != ARGAND_ALIGN_CENTER && column->align != ARGAND_ALIGN_END) ||
            (column->decimals && column->align != ARGAND_ALIGN_END)) return ARGAND_RESULT_INVALID_ARGUMENT;
        ArgandResult result = copy_text(allocator, model->cell_bytes, columns[i].title, &column->title);
        if (result == ARGAND_RESULT_OK && !columns[i].title.count) continue;
        ArgandTextLayout *layout = NULL;
        if (result == ARGAND_RESULT_OK)
            result = argand_control_text_layout(allocator, column->title, model->style.width, ARGAND_WRAP_NONE,
                                                (ArgandConstraints){.rows={.max=1,.bounded=true}}, false, &layout);
        if (result != ARGAND_RESULT_OK) return result;
        column->title_width = argand_text_layout_size(layout).columns;
        argand_text_layout_destroy(layout);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult copy_cells(const ArgandAllocator *allocator, const ArgandByteView *cells, Model *model)
{
    if (!model->cell_count) return ARGAND_RESULT_OK;
    const size_t bytes = model->cell_count * sizeof(ArgandText *);
    model->cells = argand_allocate(allocator, bytes, ARGAND_ALIGNMENT(ArgandTextPointer));
    if (!model->cells) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(model->cells, 0, bytes);
    for (size_t i = 0; i < model->cell_count; ++i) {
        const ArgandResult result = copy_text(allocator, model->cell_bytes, cells[i], &model->cells[i]);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult copy_links(const ArgandAllocator *allocator, const ArgandByteView *links, Model *model)
{
    if (!links || !model->cell_count) return ARGAND_RESULT_OK;
    size_t bytes = model->cell_count * sizeof(*links);
    for (size_t i = 0; i < model->cell_count; ++i) {
        if (!links[i].count) continue;
        if (!argand_link_valid(links[i])) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (links[i].count > SIZE_MAX - bytes) return ARGAND_RESULT_OUT_OF_RANGE;
        bytes += links[i].count;
    }
    model->links = argand_heap_alloc(allocator, bytes);
    if (!model->links) return ARGAND_RESULT_ALLOCATION_FAILED;
    char *to = (char *)(model->links + model->cell_count);
    for (size_t i = 0; i < model->cell_count; ++i) {
        model->links[i] = (ArgandByteView){links[i].count ? to : NULL, links[i].count};
        if (links[i].count) memcpy(to, links[i].data, links[i].count);
        to += links[i].count;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult copy_states(const ArgandAllocator *allocator, const ArgandTableOptions *options, Model *model)
{
    if (!options->state_count) return ARGAND_RESULT_OK;
    if (!options->states) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->state_count > 256) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t count = options->state_count;
    size_t bytes = count * (sizeof(ArgandTableStateMark) + sizeof(ArgandByteView));
    for (size_t i = 0; i < count; ++i) {
        const ArgandTableStateMark *from = &options->states[i];
        if (!from->name.count) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (from->name.count > model->cell_bytes || from->mark.count > ARGAND_MARK_BYTES) return ARGAND_RESULT_OUT_OF_RANGE;
        if (argand_utf8_validate(from->name, NULL) || argand_utf8_validate(from->mark, NULL)) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t k = 0; k < i; ++k) if (argand_bytes_same(options->states[k].name, from->name)) return ARGAND_RESULT_INVALID_ARGUMENT;
        bytes += from->name.count + from->mark.count;
    }
    model->states = argand_heap_alloc(allocator, bytes);
    if (!model->states) return ARGAND_RESULT_ALLOCATION_FAILED;
    model->names = (ArgandByteView *)(model->states + count);
    char *to = (char *)(model->names + count);
    for (size_t i = 0; i < count; ++i) {
        const ArgandTableStateMark *from = &options->states[i];
        memcpy(to, from->name.data, from->name.count);
        if (from->mark.count) memcpy(to + from->name.count, from->mark.data, from->mark.count);
        model->names[i] = (ArgandByteView){to,from->name.count};
        model->states[i] = (ArgandTableStateMark){model->names[i],{to + from->name.count,from->mark.count},from->ink};
        to += from->name.count + from->mark.count;
    }
    model->state_count = options->state_count;
    return ARGAND_RESULT_OK;
}

/* A display index has 32 bits, one of them to mean none. */
static uint32_t source_rows(uint64_t rows) { return rows < ARGAND_TABLE_NONE ? (uint32_t)rows : ARGAND_TABLE_NONE - 1; }

static ArgandResult make_model(const ArgandAllocator *allocator, const ArgandTableOptions *options,
                               ArgandTableState *state, Model *out)
{
    if (!options || !options->columns || !options->column_count ||
        (options->cell_count && !options->cells) ||
        (options->read_row && (options->cells || options->paged || options->links)) || (options->read_links && !options->read_row) ||
        (!options->paged && options->page_start) || options->cell_count % options->column_count ||
        (options->source ? options->cells || options->cell_count || options->links || options->paged || options->read_row || options->row_count :
                           options->follow))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t columns = options->column_count, loaded = options->cell_count / columns;
    if (columns > (options->max_columns ? options->max_columns : 64) ||
        columns > SIZE_MAX / sizeof(Column) || columns > SIZE_MAX / 2 / sizeof(ArgandByteView) ||
        loaded > (options->max_loaded_rows ? options->max_loaded_rows : 65536) ||
        options->cell_count > SIZE_MAX / sizeof(ArgandByteView) ||
        options->page_start > options->row_count || loaded > options->row_count - options->page_start)
        return ARGAND_RESULT_OUT_OF_RANGE;
    if (!options->read_row && !options->paged && !options->source && loaded != options->row_count) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->header_letters & ~(uint32_t)ARGAND_LETTERS_ALL) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle stock = argand_control_style_default();
    const ArgandTableStyle style = options->style ? *options->style :
        (ArgandTableStyle){stock.focused, stock.normal, stock.engaged, stock.width};
    if ((style.width.ambiguous != ARGAND_WIDTH_ONE && style.width.ambiguous != ARGAND_WIDTH_TWO) ||
        (style.width.emoji != ARGAND_WIDTH_ONE && style.width.emoji != ARGAND_WIDTH_TWO)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Model model = {.columns_count=options->column_count, .rows=options->row_count, .loaded=(uint32_t)loaded,
                   .cell_count=options->cell_count, .page_start=options->page_start, .paged=options->paged,
                   .cell_bytes=options->max_cell_bytes ? options->max_cell_bytes : 1024,
                   .preferred_rows=options->preferred_rows ? options->preferred_rows : 12,
                   .style=style, .read_row=options->read_row, .read_links=options->read_links, .user=options->user, .ascii=options->ascii,
                   .position=options->position, .link_foreground=options->link_foreground, .header_letters=options->header_letters,
                   .source=options->source, .follow=options->follow, .select_cells=options->select_cells,
                   .sideways=options->sideways, .resizable=options->resizable, .pinned=options->pinned_columns,
                   .bare=options->bare};
    if (options->pinned_columns > options->column_count) return ARGAND_RESULT_OUT_OF_RANGE;
    if (options->source) {
        ArgandRowSourceView source;
        const ArgandResult viewed = argand_row_source_view(options->source, &source);
        if (viewed != ARGAND_RESULT_OK) return viewed;
        if (source.columns < options->column_count) return ARGAND_RESULT_OUT_OF_RANGE;
        model.rows = source_rows(source.rows);
        model.sorts = source.sorts;
    }
    ArgandResult result = copy_columns(allocator, options->columns, &model);
    if (result == ARGAND_RESULT_OK) {
        if (options->state) *state = *options->state;
        else {
            if (state->selected >= model.rows) state->selected = ARGAND_TABLE_NONE;
            if (state->first_row > model.rows) state->first_row = model.rows;
            if (!valid_sort(&model, state->sort)) state->sort = (ArgandTableSort){0};
            if (state->column >= model.columns_count) state->column = 0;
            if (state->first_column > model.columns_count) state->first_column = model.columns_count;
        }
        model.page_sort = state->sort;
        result = validate_state(&model, *state);
    }
    if (result == ARGAND_RESULT_OK) result = copy_states(allocator, options, &model);
    if (result == ARGAND_RESULT_OK) result = copy_cells(allocator, options->cells, &model);
    if (result == ARGAND_RESULT_OK) result = copy_links(allocator, options->links, &model);
    if (result == ARGAND_RESULT_OK) result = make_ranks(allocator, &model, state->sort, &model.ranks);
    if (result == ARGAND_RESULT_OK) *out = model;
    else drop_model(allocator, &model);
    return result;
}

static uint32_t least(uint32_t a, uint32_t b) { return a < b ? a : b; }

/* The width the columns share: the table's, less the edge that the position's mark has to itself. */
static uint32_t inner(const Model *model, uint32_t width) { return width - (model->position && width > 1); }

/* Lines above the rows. */
static uint32_t heading(const Model *model) { return model->bare ? 0 : 1; }

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Table *table = value;
    uint64_t width = 1 + (uint64_t)table->model.position;
    for (uint32_t c = 0; c < table->model.columns_count; ++c) {
        const Column *column = &table->model.columns[c];
        width += column->width ? column->width : column->least > 12 ? column->least : 12;
    }
    const uint32_t rows = least(table->model.rows, table->model.preferred_rows);
    *out = argand_control_fit((ArgandCellSize){width > INT32_MAX ? INT32_MAX : (uint32_t)width,
                                              rows == UINT32_MAX ? rows : rows + heading(&table->model)}, bounds);
    return ARGAND_RESULT_OK;
}

/* How the columns share a width. Which ones are left out follows from the last one that was: the one with the number
 * `hide` at the place `at`, and those before it in the order of leaving. */
typedef struct Tracks {
    uint32_t x, flex, remainder;
    uint32_t hide, at;             /* No column is left out when hide is zero. */
    uint32_t first, pinned;        /* Scrolled off, after the pinned ones. */
    bool tight;                    /* Sideways, and there is not room for all. */
} Tracks;

static bool left_out(const Tracks *tracks, const Column *column, uint32_t c)
{
    return tracks->hide && column->hide && (column->hide > tracks->hide || (column->hide == tracks->hide && c >= tracks->at));
}

/* What a column needs, where columns may be left out or scrolled. */
static uint32_t needs(const Column *column)
{
    return column->width ? column->width : column->least ? column->least : column->title_width + 1;
}

static uint64_t need_all(const Model *model, const Tracks *tracks)
{
    uint64_t need = 0;
    for (uint32_t c = 0; c < model->columns_count; ++c)
        if (!left_out(tracks, &model->columns[c], c)) need += needs(&model->columns[c]);
    return need;
}

/* Leave out the next column. False when there is none that may go. */
static bool leave_out(const Model *model, Tracks *tracks)
{
    uint32_t hide = 0, at = 0;
    for (uint32_t c = 0; c < model->columns_count; ++c) {
        const Column *column = &model->columns[c];
        if (left_out(tracks, column, c) || !column->hide || column->hide < hide) continue;
        hide = column->hide;
        at = c;
    }
    if (!hide) return false;
    tracks->hide = hide;
    tracks->at = at;
    return true;
}

/* How far the columns can be scrolled at most: until the last one is seen. */
static uint32_t last_first(const Model *model, const Tracks *tracks, uint32_t room)
{
    uint64_t taken = 0;
    for (uint32_t c = 0; c < tracks->pinned; ++c)
        if (!left_out(tracks, &model->columns[c], c)) taken += needs(&model->columns[c]);
    uint32_t c = model->columns_count;
    bool some = false;
    for (; c > tracks->pinned; --c) {
        const Column *column = &model->columns[c - 1];
        if (left_out(tracks, column, c - 1)) continue;
        taken += needs(column);
        if (taken > room && some) break;
        some = true;
    }
    return c - tracks->pinned;
}

static Tracks make_tracks(const Model *model, uint32_t first, uint32_t width)
{
    const uint32_t room = width > 1 ? width - 1 : 0;
    Tracks tracks = {.x=1,.pinned=model->pinned};
    if (model->hides) while (need_all(model, &tracks) > room && leave_out(model, &tracks)) {}
    if (model->sideways && need_all(model, &tracks) > room) {
        tracks.tight = true;
        tracks.first = least(first, last_first(model, &tracks, room));
        return tracks;
    }
    uint64_t fixed = 0;
    uint32_t flexible = 0;
    for (uint32_t c = 0; c < model->columns_count; ++c) {
        if (left_out(&tracks, &model->columns[c], c)) continue;
        fixed += model->columns[c].width;
        flexible += !model->columns[c].width;
    }
    /* Whoever needs more than an equal share gets what it needs, and the others share what that leaves. */
    for (bool again = true; again && flexible;) {
        const uint32_t spare = room > fixed ? room - (uint32_t)fixed : 0;
        tracks.flex = spare / flexible;
        tracks.remainder = spare % flexible;
        uint64_t taken = 0;
        uint32_t others = 0;
        for (uint32_t c = 0; c < model->columns_count; ++c) {
            const Column *column = &model->columns[c];
            if (left_out(&tracks, column, c)) continue;
            if (column->width) taken += column->width;
            else if (column->least > tracks.flex) taken += column->least;
            else ++others;
        }
        again = others != flexible;
        fixed = taken;
        flexible = others;
    }
    return tracks;
}

/* The width of a column where it begins at tracks->x. Zero is one that is not seen. */
static uint32_t track(const Model *model, uint32_t c, uint32_t width, Tracks *tracks)
{
    const Column *column = &model->columns[c];
    if (tracks->x >= width || left_out(tracks, column, c) || (c >= tracks->pinned && c - tracks->pinned < tracks->first)) return 0;
    uint32_t preferred = column->width;
    if (!preferred && tracks->tight) preferred = needs(column);
    else if (!preferred && column->least > tracks->flex) preferred = column->least;
    else if (!preferred) {
        preferred = tracks->flex + (tracks->remainder > 0);
        if (tracks->remainder) --tracks->remainder;
    }
    return least(preferred, width - tracks->x);
}

/* Scroll the columns so far that this one is seen whole, or as much of it as there is room for. */
static uint32_t reveal_column(const Model *model, uint32_t first, uint32_t width, uint32_t column)
{
    if (!model->sideways || column < model->pinned) return first;
    Tracks tracks = make_tracks(model, first, width);
    if (!tracks.tight) return first;
    first = tracks.first;
    if (column - model->pinned < first) return column - model->pinned;
    for (; first < column - model->pinned; ++first) {
        tracks = make_tracks(model, first, width);
        for (uint32_t c = 0; c < column; ++c) tracks.x += track(model, c, width, &tracks);
        if (track(model, column, width, &tracks) == needs(&model->columns[column])) break;
    }
    return first;
}

static uint32_t resolve_first(const Model *model, uint32_t first, uint32_t page)
{
    return argand_scroll_resolve((ArgandViewportOptions){.scroll_rows=true,.requested={0,first}},
                                 (ArgandCellSize){0,page}, (ArgandCellSize){0,model->rows}).rows;
}

static uint32_t reveal(const Model *model, uint32_t first, uint32_t page, uint32_t row)
{
    if (row == ARGAND_TABLE_NONE || !page) return first;
    if (row < first) first = row;
    else if ((uint64_t)row >= (uint64_t)first + page) first = row - page + 1;
    return resolve_first(model, first, page);
}

static void drop_snapshot(void *value)
{
    TablePaint *snapshot = value;
    const ArgandAllocator allocator = snapshot->allocator;
    argand_release(&allocator, snapshot, sizeof(*snapshot), ARGAND_ALIGNMENT(TablePaint));
}

/* One line of a cell, laid out in at most `room` cells. */
static ArgandResult lay_cell(const Table *table, ArgandByteView text, uint32_t room, ArgandTextLayout **out)
{
    const ArgandTextLayoutOptions options = {.width=table->model.style.width,.ellipsis=true,.tab_stop=4,
        .bounds={.columns={.max=least(room, INT32_MAX),.bounded=true},.rows={.max=1,.bounded=true}},
        .wrap=ARGAND_WRAP_NONE,.base_direction=ARGAND_DIRECTION_AUTO};
    return argand_text_layout_create_borrowed(argand_control_allocator(&table->allocator), text, &options, out);
}

/* How many cells stand after a number's whole digits: its point, fraction and unit. */
static ArgandResult tail(const Table *table, ArgandByteView text, uint32_t room, uint32_t *out)
{
    size_t at = 0;
    while (at < text.count && !argand_rank_digit(text.data[at]) &&
           !(text.data[at] == '.' && at + 1 < text.count && argand_rank_digit(text.data[at + 1]))) ++at;
    while (at < text.count && (argand_rank_digit(text.data[at]) || text.data[at] == ',')) ++at;
    const ArgandByteView rest = {text.data + at, text.count - at};
    *out = (uint32_t)(rest.count < room ? rest.count : room);
    bool plain = true;
    for (size_t i = 0; i < rest.count; ++i) plain = plain && rest.data[i] >= ' ' && rest.data[i] <= '~';
    if (plain) return ARGAND_RESULT_OK;
    ArgandTextLayout *layout;
    const ArgandResult result = lay_cell(table, rest, room, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    *out = argand_text_layout_size(layout).columns;
    argand_text_layout_destroy(layout);
    return ARGAND_RESULT_OK;
}

/* Text at one end of its room, with an ellipsis when it is too long. */
static ArgandResult draw_text(const Table *table, ArgandPaintContext *paint, ArgandByteView text, bool end, uint32_t x, uint32_t y,
                              uint32_t room, ArgandCellStyle colors)
{
    ArgandTextLayout *layout;
    if (!text.count || !room) return ARGAND_RESULT_OK;
    ArgandResult result = lay_cell(table, text, room, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    if (end) x += room - least(argand_text_layout_size(layout).columns, room);
    const ArgandTextPaintOptions options = {.base={.color=colors}};
    result = argand_component_paint_text(paint, (ArgandCellPoint){(int32_t)x,(int32_t)y}, layout, &options);
    argand_text_layout_destroy(layout);
    return result;
}

static ArgandResult draw_sparkline(const Table *table, ArgandPaintContext *paint, ArgandByteView text, const Column *column,
                                   uint32_t x, uint32_t y, uint32_t room, ArgandCellStyle colors, bool *drawn)
{
    const ArgandRankBy number = {.numeric=true};
    double low = column->minimum, high = column->maximum;
    const bool own = low == 0 && high == 0;
    /* From the last number back, twice: to see what there is, and to draw it. */
    for (unsigned pass = 0; pass < 2; ++pass) {
        ArgandByteView left = text;
        bool some = false;
        for (uint32_t at = room; at; --at) {
            const ArgandByteView word = argand_rank_last_word(left);
            if (!word.count) break;
            left.count = (size_t)(word.data - text.data);
            const ArgandRank rank = argand_rank(word, 0, number);
            if (!rank.number) {
                if (word.count == 1 && *word.data == '-') continue;   /* There is a gap. */
                return ARGAND_RESULT_OK;
            }
            const double value = argand_rank_value(&rank);
            if (!pass) {
                if (own && (!some || value < low)) low = value;
                if (own && (!some || value > high)) high = value;
                some = true;
                continue;
            }
            const double share = high > low ? (value - low) / (high - low) : 0.5;
            const uint32_t level = share > 0 ? share < 1 ? (uint32_t)(share * 7 + 0.5) : 7 : 0;
            const ArgandResult result = argand_cells_column(paint, x + at - 1, y, level, table->model.ascii, colors);
            if (result != ARGAND_RESULT_OK) return result;
            *drawn = true;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_state(const Table *table, ArgandPaintContext *paint, const ArgandTableStateMark *state, uint32_t x, uint32_t y,
                               uint32_t room, ArgandCellStyle colors)
{
    const ArgandByteView mark = state->mark;
    if (!mark.count) return draw_text(table, paint, state->name, false, x, y, room, colors);
    ArgandTextLayout *layout, *name = NULL;
    ArgandResult result = lay_cell(table, mark, room, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    const uint32_t taken = argand_text_layout_size(layout).columns + 1;
    const ArgandTextPaintOptions options = {.base={.color=colors}};
    result = argand_component_paint_text(paint, (ArgandCellPoint){(int32_t)x,(int32_t)y}, layout, &options);
    argand_text_layout_destroy(layout);
    if (result != ARGAND_RESULT_OK || room < taken + 2) return result;
    result = lay_cell(table, state->name, room - taken, &name);
    if (result == ARGAND_RESULT_OK)
        result = argand_component_paint_text(paint, (ArgandCellPoint){(int32_t)(x + taken),(int32_t)y}, name, &options);
    argand_text_layout_destroy(name);
    return result;
}

/* A cell as its column's kind says. It leaves `drawn` false for one that has to be shown as the text it is. */
static ArgandResult draw_kind(const Table *table, ArgandPaintContext *paint, ArgandByteView text, const Column *column,
                              uint32_t x, uint32_t y, uint32_t room, ArgandCellStyle colors, bool *drawn)
{
    if (column->kind == ARGAND_TABLE_KIND_SPARKLINE) return draw_sparkline(table, paint, text, column, x, y, room, colors, drawn);
    if (column->kind == ARGAND_TABLE_KIND_STATE) {
        for (uint32_t i = 0; i < table->model.state_count; ++i) {
            if (!argand_bytes_same(table->model.names[i], text)) continue;
            *drawn = true;
            return draw_state(table, paint, &table->model.states[i], x, y, room, colors);
        }
        return ARGAND_RESULT_OK;
    }
    if (column->kind != ARGAND_TABLE_KIND_TIME && column->kind != ARGAND_TABLE_KIND_BAR) return ARGAND_RESULT_OK;
    const ArgandRank rank = argand_rank(text, 0, (ArgandRankBy){.numeric=true});
    if (!rank.number) return ARGAND_RESULT_OK;
    const double value = argand_rank_value(&rank);
    if (column->kind == ARGAND_TABLE_KIND_BAR) {
        const bool stock = column->minimum == 0 && column->maximum == 0;
        const double range = stock ? 1 : column->maximum - column->minimum;
        *drawn = true;
        return argand_cells_bar(paint, x, y, room, range > 0 ? (value - column->minimum) / range : value >= column->maximum, table->model.ascii, colors);
    }
    char time[ARGAND_TIME_BYTES];
    const uint32_t count = argand_time_text(value, column->decimals, room, time);
    if (!count) return ARGAND_RESULT_OK;
    *drawn = true;
    return draw_text(table, paint, (ArgandByteView){time,count}, true, x, y, room, colors);
}

static ArgandResult draw_cell(const Table *table, ArgandPaintContext *paint, const ArgandText *text, const Column *column,
                              uint32_t x, uint32_t y, uint32_t room, ArgandCellStyle colors)
{
    if (!text || !room) return ARGAND_RESULT_OK;
    if (column->kind != ARGAND_TABLE_KIND_TEXT && argand_text_bytes(text).count) {
        bool drawn = false;
        const ArgandResult result = draw_kind(table, paint, argand_text_bytes(text), column, x, y, room, colors, &drawn);
        if (drawn || result != ARGAND_RESULT_OK) return result;
    }
    if (column->align == ARGAND_ALIGN_START && !column->numeric)
        return argand_control_draw_label(&table->allocator, text, table->model.style.width, paint, x, y, room, colors);
    const ArgandByteView bytes = argand_text_bytes(text);
    if (!bytes.count) return ARGAND_RESULT_OK;
    ArgandTextLayout *layout;
    ArgandResult result = lay_cell(table, bytes, room, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    const uint32_t spare = room - least(argand_text_layout_size(layout).columns, room);
    if (column->align == ARGAND_ALIGN_CENTER) x += spare / 2;
    if (column->align == ARGAND_ALIGN_END) {
        uint32_t after = 0;
        const uint32_t kept = column->decimals && column->kind != ARGAND_TABLE_KIND_TIME ? least(column->decimals, room) + 1 : 0;
        if (kept) result = tail(table, bytes, room, &after);
        x += spare - least(spare, kept - least(after, kept));
    }
    const ArgandTextPaintOptions options = {.base={.color=colors}};
    if (result == ARGAND_RESULT_OK)
        result = argand_component_paint_text(paint, (ArgandCellPoint){(int32_t)x,(int32_t)y}, layout, &options);
    argand_text_layout_destroy(layout);
    return result;
}

static ArgandResult draw_header(const Table *table, ArgandPaintContext *paint, uint32_t width, uint32_t right)
{
    const Model *model = &table->model;
    ArgandCellStyle colors = model->style.header;
    ArgandResult result = argand_paint_fill(paint, (ArgandCellRect){{0,0},{width,1}}, colors.background);
    if (result == ARGAND_RESULT_OK) result = argand_paint_letters(paint, model->header_letters);
    colors.background = (ArgandRgba){0};
    width = inner(model, width);
    Tracks tracks = make_tracks(model, table->state.first_column, width);
    for (uint32_t c = 0; result == ARGAND_RESULT_OK && c < model->columns_count && tracks.x < right; ++c) {
        const uint32_t span = track(model, c, width, &tracks);
        if (!span) continue;
        const bool sorted = table->state.sort.order && table->state.sort.column == c;
        /* The mark stands beside its own title, so that it never reads as the next one's: after it, or before one at the
         * end of its column, which stays over its numbers. */
        const uint32_t room = span > 1 ? span - 1 : span, gap = room > 2, marked = sorted ? 1 + gap : 0;
        const uint32_t shown = least(model->columns[c].title_width, room - marked), spare = room - marked - shown;
        const bool end = model->columns[c].align == ARGAND_ALIGN_END;
        const uint32_t x = tracks.x + (end ? spare : model->columns[c].align == ARGAND_ALIGN_CENTER ? spare / 2 : 0);
        if (shown) result = argand_control_draw_label(&table->allocator, model->columns[c].title, model->style.width, paint,
                                                      x + (end ? marked : 0), 0, shown, colors);
        if (result == ARGAND_RESULT_OK && sorted) {
            const bool up = table->state.sort.order == ARGAND_TABLE_ASCENDING;
            const ArgandGlyph mark = argand_glyph_text(model->ascii ? (up ? "^" : "v") : (up ? "\xe2\x96\xb4" : "\xe2\x96\xbe"));
            result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)(end ? x : x + shown + gap),0},
                                        (ArgandByteView){mark.utf8,mark.length}, 1, colors);
        }
        if (result == ARGAND_RESULT_OK && model->resizable && span > 1) {
            const ArgandByteView grip = model->ascii ? (ArgandByteView){"|",1} : (ArgandByteView){"\xe2\x94\x82",3};
            result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)(tracks.x + span - 1),0}, grip, 1, colors);
        }
        tracks.x += span;
    }
    const ArgandResult plain = argand_paint_letters(paint, 0);   /* The rows below are not the titles. */
    return result == ARGAND_RESULT_OK ? plain : result;
}

static ArgandText *const *resident(const Model *model, ArgandTableSort sort, uint32_t row)
{
    if (model->paged && !same_sort(model->page_sort, sort)) return NULL;
    if (row < model->page_start || row - model->page_start >= model->loaded) return NULL;
    const uint32_t source = model->ranks ? model->ranks[row].row : row - model->page_start;
    return model->cells + (size_t)source * model->columns_count;
}

/* Whether the rows on the screen follow each other in the source, so that one read has them all. */
static bool reads_whole(const Model *model, ArgandTableSort sort) { return model->sorts || !sort.order; }

/* What a paint reads rows into, for the columns from first to end. A source gives cells; a read_row callback gives
 * views, which are put into cells. */
typedef struct Reading {
    void *block;
    size_t bytes;
    ArgandRowCell *cells;          /* NULL: the table's own rows. */
    ArgandByteView *views;
    uint32_t first, end;
} Reading;

ARGAND_DECLARE_ALIGNMENT(ArgandRowCell);

static ArgandResult start_reading(const Table *table, uint32_t width, uint32_t left, uint32_t right, uint32_t rows, Reading *out)
{
    const Model *model = &table->model;
    if ((!model->source && !model->read_row) || !rows) return ARGAND_RESULT_OK;
    Reading reading = {.end=model->columns_count};
    if (!model->source || !reads_whole(model, table->state.sort)) rows = 1;
    if (model->source) {
        /* Only the columns that are painted: one, when one cell changed. */
        width = inner(model, width);
        Tracks tracks = make_tracks(model, table->state.first_column, width);
        reading.first = reading.end = 0;
        for (uint32_t c = 0; c < model->columns_count && tracks.x < right; ++c) {
            tracks.x += track(model, c, width, &tracks);
            if (tracks.x <= left) reading.first = c + 1;
            reading.end = c + 1;
        }
        if (reading.first >= reading.end) return ARGAND_RESULT_OK;
    }
    const size_t cells = (size_t)rows * (reading.end - reading.first), views = model->source ? 0 : 2 * (size_t)model->columns_count;
    if (cells > (SIZE_MAX - views * sizeof(ArgandByteView)) / sizeof(ArgandRowCell)) return ARGAND_RESULT_OUT_OF_RANGE;
    reading.bytes = cells * sizeof(ArgandRowCell) + views * sizeof(ArgandByteView);
    reading.block = argand_allocate(&table->allocator, reading.bytes, ARGAND_ALIGNMENT(ArgandRowCell));
    if (!reading.block) return ARGAND_RESULT_ALLOCATION_FAILED;
    reading.cells = reading.block;
    if (views) reading.views = (ArgandByteView *)(reading.cells + cells);
    *out = reading;
    return ARGAND_RESULT_OK;
}

static ArgandResult read_source(const Table *table, uint32_t place, uint32_t rows, uint32_t page, const Reading *reading, ArgandRowCell *cells)
{
    const Model *model = &table->model;
    const bool whole = reads_whole(model, table->state.sort);
    ArgandRowRead read = {.first=whole ? place : argand_row_sorter_row(&table->sorter, place),.rows=rows,
                          .first_column=reading->first,.columns=reading->end - reading->first,.cells=cells};
    if (whole) {
        /* A page above and a page below: a little more. */
        read.near_first = place > page ? place - page : 0;
        const uint64_t near = place - read.near_first + rows + page, left = model->rows - read.near_first;
        read.near_rows = near < left ? near : left;
        if (table->state.sort.order) {
            read.order = table->state.sort.order == ARGAND_TABLE_ASCENDING ? ARGAND_ROWS_ASCENDING : ARGAND_ROWS_DESCENDING;
            read.sort_column = table->state.sort.column;
        }
    }
    return argand_row_source_read(model->source, &read);
}

/* The cells of one row from a read_row callback. */
static ArgandResult read_row(const Table *table, uint32_t row, const Reading *reading)
{
    const Model *model = &table->model;
    ArgandByteView *views = reading->views, *links = views + model->columns_count;
    memset(views, 0, 2 * (size_t)model->columns_count * sizeof(*views));
    ArgandResult result = model->read_row(model->user, row, table->state.sort, views, model->columns_count);
    if (result == ARGAND_RESULT_OK && model->read_links)
        result = model->read_links(model->user, row, table->state.sort, links, model->columns_count);
    for (uint32_t c = 0; c < model->columns_count; ++c) reading->cells[c] = (ArgandRowCell){.text=views[c],.link=links[c]};
    return result;
}

/* The ink a cell has from its column, or from the state that it names. */
static ArgandRgba column_ink(const Model *model, uint32_t c, ArgandByteView text)
{
    if (model->columns[c].kind == ARGAND_TABLE_KIND_STATE)
        for (uint32_t i = 0; i < model->state_count; ++i)
            if (model->states[i].ink.alpha && argand_bytes_same(model->names[i], text)) return model->states[i].ink;
    return model->columns[c].ink;
}

/* One line of the table: from cells that were read, or from its own rows. */
static ArgandResult draw_row(const Table *table, ArgandPaintContext *paint, uint32_t width, uint32_t right,
                             uint32_t y, uint32_t row, const Reading *reading, const ArgandRowCell *cells)
{
    const Model *model = &table->model;
    const bool chosen = row == table->state.selected, selected = chosen && !model->select_cells;
    ArgandCellStyle colors = selected ? model->style.selected : model->style.normal;
    ArgandResult result = ARGAND_RESULT_OK;
    width = inner(model, width);
    if (selected) result = argand_paint_fill(paint, (ArgandCellRect){{0,(int32_t)y},{width,1}}, colors.background);
    colors.background = (ArgandRgba){0};
    if (result == ARGAND_RESULT_OK && chosen)
        result = argand_paint_glyph(paint, (ArgandCellPoint){0,(int32_t)y}, (ArgandByteView){">",1}, 1, colors);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandText *const *data = cells ? NULL : resident(model, table->state.sort, row);
    if (!cells && !data) return ARGAND_RESULT_OK;
    const ArgandByteView *leads = data && model->links ? model->links + (data - model->cells) : NULL;
    Tracks tracks = make_tracks(model, table->state.first_column, width);
    for (uint32_t c = 0; result == ARGAND_RESULT_OK && c < model->columns_count && tracks.x < right; ++c) {
        const uint32_t span = track(model, c, width, &tracks), x = tracks.x;
        tracks.x += span;
        if (!span || (cells && (c < reading->first || c >= reading->end))) continue;
        const ArgandRowCell cell = cells ? cells[c - reading->first] : (ArgandRowCell){.link=leads ? leads[c] : (ArgandByteView){0}};
        ArgandText *temporary = NULL;
        ArgandCellStyle ink = colors;
        if (chosen && model->select_cells && c == table->state.column) {
            ink.foreground = model->style.selected.foreground;
            result = argand_paint_fill(paint, (ArgandCellRect){{(int32_t)x,(int32_t)y},{span,1}}, model->style.selected.background);
        } else if (!selected) {
            const ArgandRgba own = column_ink(model, c, cells ? cell.text : argand_text_bytes(data[c]));
            if (own.alpha) ink.foreground = own;
            if (cell.link.count && model->link_foreground.alpha) ink.foreground = model->link_foreground;
            if (cell.foreground.alpha) ink.foreground = cell.foreground;
            if (cell.background.alpha)
                result = argand_paint_fill(paint, (ArgandCellRect){{(int32_t)x,(int32_t)y},{span,1}}, cell.background);
        }
        if (cells && result == ARGAND_RESULT_OK) result = copy_text(&table->allocator, model->cell_bytes, cell.text, &temporary);
        if (result == ARGAND_RESULT_OK) result = argand_paint_link(paint, cell.link);
        if (result == ARGAND_RESULT_OK)
            result = draw_cell(table, paint, cells ? temporary : data[c], &model->columns[c], x, y, span > 1 ? span - 1 : span, ink);
        argand_text_destroy(temporary);
    }
    if (result == ARGAND_RESULT_OK) result = argand_paint_link(paint, (ArgandByteView){0});
    return result;
}

/* Which part of the rows is in view, to half a cell: the rows from first of a page, along the lines from top to bottom. */
static ArgandResult draw_position(const Table *table, ArgandPaintContext *paint, uint32_t width, uint32_t page,
                                  uint32_t first, uint32_t top, uint32_t bottom)
{
    const Model *model = &table->model;
    if (!model->position || width < 2 || !page || model->rows <= page) return ARGAND_RESULT_OK;
    const uint32_t halves = 2 * page, share = argand_control_ratio(halves, page, model->rows), count = share > 2 ? share : 2;
    const uint32_t start = argand_control_ratio(halves - count, first, model->rows - page);
    /* As a slider's track, halfway from the rows' text to their background. */
    const ArgandRgba fg = model->style.normal.foreground, bg = model->style.normal.background;
    const ArgandCellStyle quiet = {.foreground={(uint8_t)((fg.red + bg.red) / 2),(uint8_t)((fg.green + bg.green) / 2),
                                                (uint8_t)((fg.blue + bg.blue) / 2),fg.alpha}};
    ArgandResult result = ARGAND_RESULT_OK;
    const uint32_t above = heading(model);
    for (uint32_t y = top > above ? top : above; result == ARGAND_RESULT_OK && y < bottom; ++y) {
        const uint32_t half = 2 * (y - above);
        const bool upper = half >= start && half - start < count, lower = half + 1 >= start && half + 1 - start < count;
        if (!upper && !lower) continue;
        const char *mark = model->ascii ? "|" : upper && lower ? "\xe2\x96\x90" : upper ? "\xe2\x96\x9d" : "\xe2\x96\x97";
        result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)(width - 1),(int32_t)y}, (ArgandByteView){mark,strlen(mark)}, 1, quiet);
    }
    return result;
}

static ArgandResult paint_table(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Table *table = value;
    const Model *model = &table->model;
    const ArgandCellRect clip = argand_paint_clip(paint);
    if (!size.rows || !clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    TablePaint *snapshot = argand_allocate(&table->allocator, sizeof(*snapshot), ARGAND_ALIGNMENT(TablePaint));
    if (!snapshot) return ARGAND_RESULT_ALLOCATION_FAILED;
    const uint32_t above = heading(model), page = size.rows - above;
    const uint32_t first = resolve_first(model, table->state.first_row, page);
    *snapshot = (TablePaint){table->allocator, first, least(page, model->rows - first), size.columns,
                             make_tracks(model, table->state.first_column, inner(model, size.columns)).first, table->revision};
    argand_component_attach_paint_data(paint, snapshot, drop_snapshot);
    ArgandResult result = argand_paint_fill(paint, (ArgandCellRect){{0,0},size}, model->style.normal.background);
    const uint32_t top = (uint32_t)clip.origin.y, bottom = top + clip.size.rows;
    const uint32_t right = (uint32_t)clip.origin.x + clip.size.columns;
    if (result == ARGAND_RESULT_OK && top < above) result = draw_header(table, paint, size.columns, right);
    Reading reading = {0};
    const uint32_t from = top > above ? top : above, end = least(bottom, snapshot->rows + above), lines = end > from ? end - from : 0;
    if (result == ARGAND_RESULT_OK) result = start_reading(table, size.columns, (uint32_t)clip.origin.x, right, lines, &reading);
    const bool whole = model->source && reads_whole(model, table->state.sort);
    if (result == ARGAND_RESULT_OK && reading.cells && whole)
        result = read_source(table, first + from - above, lines, page, &reading, reading.cells);
    for (uint32_t y = from; result == ARGAND_RESULT_OK && y < end; ++y) {
        const uint32_t row = first + y - above;
        const size_t at = whole ? (size_t)(y - from) * (reading.end - reading.first) : 0;
        if (reading.cells && !whole)
            result = model->source ? read_source(table, row, 1, page, &reading, reading.cells) : read_row(table, row, &reading);
        if (result == ARGAND_RESULT_OK)
            result = draw_row(table, paint, size.columns, right, y, row, &reading, reading.cells ? reading.cells + at : NULL);
    }
    if (result == ARGAND_RESULT_OK) result = draw_position(table, paint, size.columns, page, first, top, bottom);
    argand_release(&table->allocator, reading.block, reading.bytes, ARGAND_ALIGNMENT(ArgandRowCell));
    return result;
}

/* The rows as they stand on the screen. A cell says all of its text when the table has it; of one that is read for each
 * picture, from a source or a callback, it says what was painted, since a reading asks nobody anything. */
static ArgandResult describe_table(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Table *table = value;
    const Model *model = &table->model;
    const TablePaint *shown = argand_reading_paint_data(context);
    ArgandResult result = argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_TABLE});
    argand_reading_in(context);
    const uint32_t above = heading(model), width = inner(model, size.columns);
    const ArgandTableSort sort = table->state.sort;
    for (uint32_t line = 0; shown && line < shown->rows + above && result == ARGAND_RESULT_OK; ++line) {
        const bool header = line < above;
        const uint32_t row = header ? 0 : shown->first + line - above;
        const bool chosen = !header && row == table->state.selected;
        if (!header) {
            result = argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_ROW, .state = chosen && !model->select_cells ? ARGAND_READING_SELECTED : 0,
                .bounds = {{0,(int32_t)line},{size.columns,1}}, .place = (size_t)row + 1, .places = model->rows});
            argand_reading_in(context);
        }
        ArgandText *const *own = header || model->source || model->read_row ? NULL : resident(model, sort, row);
        Tracks tracks = make_tracks(model, shown->first_column, width);
        for (uint32_t c = 0; c < model->columns_count && result == ARGAND_RESULT_OK; ++c) {
            const uint32_t span = track(model, c, width, &tracks);
            ReadingPart part = {.role = header ? ARGAND_ROLE_COLUMN_HEADER : ARGAND_ROLE_CELL, .bounds = {{(int32_t)tracks.x,(int32_t)line},{span,1}},
                                .place = (size_t)c + 1, .places = model->columns_count};
            tracks.x += span;
            if (!span) continue;
            if (header) {
                part.name = argand_reading_of(model->columns[c].title);
                if (sort.order && sort.column == c) part.state = sort.order == ARGAND_TABLE_ASCENDING ? ARGAND_READING_ASCENDING : ARGAND_READING_DESCENDING;
            } else {
                /* A time is told as it is written, 3:07 for the 187 that the cell holds. */
                if (own && model->columns[c].kind != ARGAND_TABLE_KIND_TIME) part.name = argand_reading_of(own[c]);
                else result = argand_reading_shown(context, part.bounds, &part.name);
                if (chosen && model->select_cells && c == table->state.column) part.state = ARGAND_READING_SELECTED;
            }
            if (result == ARGAND_RESULT_OK) result = argand_reading_say(context, &part);
        }
        if (!header) argand_reading_out(context);
    }
    argand_reading_out(context);
    return result;
}

static const TablePaint *published(const Table *table)
{
    const ArgandPlacement *place = argand_tree_placement(table->node.tree, table->node);
    return place ? place->paint_data : NULL;
}

/* ---------------------------------------------------------------- a source and its order */

/* Whether the table puts the rows of its source in order itself. */
static bool orders(const Table *table)
{
    return table->model.source && !table->model.sorts && table->state.sort.order;
}

/* Ask for the table's update in the next step of the tree. */
static void wake(const Table *table)
{
    ArgandNode *node = &((ArgandTree *)table->node.tree)->nodes[table->node.slot];
    node->updated = false;
}

/* Which of the table's cells show the source's rows from first on, as many as rows, and its columns up to `end`. */
static void dirty_cells(const Table *table, uint64_t first, uint64_t rows, uint32_t first_column, uint32_t end)
{
    const Model *model = &table->model;
    ArgandTree *tree = (ArgandTree *)table->node.tree;
    const uint32_t slot = table->node.slot;
    const TablePaint *shown = published(table);
    if (!shown) {
        argand_tree_dirty_node(tree, slot, ARGAND_INVALIDATE_PAINT);
        return;
    }
    const uint32_t width = inner(model, shown->width);
    Tracks tracks = make_tracks(model, table->state.first_column, width);
    uint32_t left = 0;
    for (uint32_t c = 0; c < end && c < model->columns_count; ++c) {
        if (c == first_column) left = tracks.x;
        tracks.x += track(model, c, width, &tracks);
    }
    if (first_column >= model->columns_count || tracks.x <= left) return;
    const bool ordered = orders(table);
    for (uint32_t line = 0; line < shown->rows; ++line) {
        const uint32_t place = shown->first + line, row = ordered ? argand_row_sorter_row(&table->sorter, place) : place;
        if (row < first || row - first >= rows) continue;
        argand_tree_dirty_part(tree, slot, (ArgandCellRect){{(int32_t)left,(int32_t)(line + heading(model))},{tracks.x - left,1}});
    }
}

/* The page the table was last given: rows it has room for, also where there are fewer. */
static uint32_t page_shown(const Table *table)
{
    const ArgandPlacement *place = argand_tree_placement(table->node.tree, table->node);
    return place && place->surface.bounds.size.rows ? place->surface.bounds.size.rows - heading(&table->model) : 0;
}

/* The source has another count of rows. */
static void rows_changed(Table *table, uint32_t rows)
{
    Model *model = &table->model;
    ArgandTree *tree = (ArgandTree *)table->node.tree;
    const uint32_t before = model->rows, page = page_shown(table), slot = table->node.slot;
    if (rows == before) return;
    const TablePaint *shown = published(table);
    const uint32_t first = resolve_first(model, table->state.first_row, page);
    const bool at_end = page && before - first <= page;
    model->rows = rows;
    if (rows < before) {
        ArgandTableState *state = &table->state;
        const uint32_t selected = state->selected != ARGAND_TABLE_NONE && orders(table) && !table->ahead ?
            argand_row_sorter_row(&table->sorter, state->selected) : state->selected;
        argand_row_sorter_cut(&table->sorter, &table->allocator, rows);
        if (selected >= rows) state->selected = ARGAND_TABLE_NONE;
        else if (orders(table) && !table->ahead) state->selected = argand_row_sorter_place(&table->sorter, selected);
        if (state->first_row > rows) state->first_row = rows;
        ++table->revision;
    } else if (model->follow && at_end) table->state.first_row = resolve_first(model, rows, page);
    if (orders(table)) {
        table->sort_again = true;
        wake(table);
    }
    if (least(rows, model->preferred_rows) != least(before, model->preferred_rows)) {
        argand_tree_dirty_node(tree, slot, ARGAND_INVALIDATE_LAYOUT);
        return;
    }
    if (rows < before || !shown || resolve_first(model, table->state.first_row, page) != first) {
        argand_tree_dirty_node(tree, slot, ARGAND_INVALIDATE_PAINT);
        return;
    }
    /* Rows were added below: lines that were empty, and how much of the rows is in view. */
    if (shown->rows < page)
        argand_tree_dirty_part(tree, slot, (ArgandCellRect){{0,(int32_t)(shown->rows + 1)},{inner(model, shown->width),least(page, rows - first) - shown->rows}});
    if (model->position && shown->width > 1 && page)
        argand_tree_dirty_part(tree, slot, (ArgandCellRect){{(int32_t)(shown->width - 1),1},{1,page}});
}

static void source_changed(ArgandRowUser *user, const ArgandRowChange *change)
{
    Table *table = (Table *)((char *)user - offsetof(Table, user));
    Model *model = &table->model;
    ArgandTree *tree = (ArgandTree *)table->node.tree;
    ArgandRowSourceView view = {0};
    if (change->gone) {
        argand_row_sorter_drop(&table->sorter, &table->allocator);
        model->source = NULL;
        model->rows = 0;
        table->state.selected = ARGAND_TABLE_NONE;
        table->state.first_row = 0;
        table->sort_again = false;
        ++table->revision;
        argand_tree_dirty_node(tree, table->node.slot, ARGAND_INVALIDATE_LAYOUT);
        return;
    }
    (void)argand_row_source_view(model->source, &view);
    rows_changed(table, source_rows(view.rows));
    const uint32_t end = change->first_column + change->columns, by = table->state.sort.column;
    if (table->state.sort.order && model->sorts && (change->rows || view.rows != change->rows_before)) {
        /* Where it puts the row now only the source knows. */
        argand_tree_dirty_node(tree, table->node.slot, ARGAND_INVALIDATE_PAINT);
        return;
    }
    if (!change->rows) return;
    if (orders(table) && by >= change->first_column && by < end) {
        table->sort_again = true;
        wake(table);
    }
    dirty_cells(table, change->first, change->rows, change->first_column, end);
}

/* The order is another one: drop what was being made, and make this one from the next step on. */
static void sort_anew(Table *table)
{
    argand_row_sorter_start(&table->sorter, &table->allocator, table->model.rows, table->state.sort.column,
                            rank_by(&table->model, table->state.sort.column), table->state.sort.order == ARGAND_TABLE_DESCENDING);
    table->sort_again = false;
    table->ahead = true;
    wake(table);
}

/* A new order is there: the selection goes where its row went. */
static void reorder(Table *table, uint32_t selected)
{
    if (selected != ARGAND_TABLE_NONE && !table->ahead) table->state.selected = argand_row_sorter_place(&table->sorter, selected);
    table->ahead = false;
    ++table->revision;
    argand_tree_dirty_node((ArgandTree *)table->node.tree, table->node.slot, ARGAND_INVALIDATE_PAINT);
}

/* A step of the tree: a piece of the order that is being made. Changes meanwhile do not stop it, or rows that never rest
 * would never be in order; they have it made once more. */
static ArgandResult update_table(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Table *table = value;
    if (!orders(table)) return ARGAND_RESULT_OK;
    ArgandRowSorter *sorter = &table->sorter;
    if (!sorter->building && !table->sort_again) return ARGAND_RESULT_OK;
    const uint32_t old = table->state.selected;
    const bool again = !sorter->building;
    if (again) {
        const ArgandTableSort sort = table->state.sort;
        argand_row_sorter_start(sorter, &table->allocator, table->model.rows, sort.column, rank_by(&table->model, sort.column),
                                sort.order == ARGAND_TABLE_DESCENDING);
        table->sort_again = false;
    }
    /* A few rows are put in order at once, as they were the first time. */
    const uint32_t selected = old == ARGAND_TABLE_NONE ? old : argand_row_sorter_row(sorter, old);
    const ArgandResult result = argand_row_sorter_step(sorter, &table->allocator, table->model.source,
                                                       sorter->rows > ARGAND_ROWS_AT_ONCE ? ARGAND_ROWS_A_STEP : UINT64_MAX);
    if (result != ARGAND_RESULT_OK) return result;
    if (!sorter->building) reorder(table, selected);
    if (sorter->building || table->sort_again) reply->next = (ArgandDeadline){.scheduled=true,.at=info.now};
    return ARGAND_RESULT_OK;
}

/* `more` is a selected cell's column or a resized one's width, and goes along only where there is one. */
static ArgandResult emit_more(ArgandEventContext *context, ArgandTableEventKind kind, uint32_t index, ArgandTableOrder order,
                              bool has_more, uint32_t more)
{
    const ArgandIntentField fields[] = {{1,{.kind=ARGAND_VALUE_U64,.as.u64=kind}},
                                        {2,{.kind=ARGAND_VALUE_U64,.as.u64=index}},
                                        {3,{.kind=ARGAND_VALUE_U64,.as.u64=order}},
                                        {4,{.kind=ARGAND_VALUE_U64,.as.u64=more}}};
    return argand_event_emit_fields(context, ARGAND_INTENT_TABLE, fields, has_more ? 4 : 3);
}

static ArgandResult emit(ArgandEventContext *context, ArgandTableEventKind kind, uint32_t index, ArgandTableOrder order)
{
    return emit_more(context, kind, index, order, false, 0);
}

static ArgandResult select_row(Table *table, ArgandEventContext *context, ArgandEventReply *reply,
                               uint32_t index, uint32_t column, uint32_t page)
{
    const bool cells = table->model.select_cells;
    reply->consume = true;
    if (index == table->state.selected && (!cells || column == table->state.column)) return ARGAND_RESULT_OK;
    const ArgandResult result = emit_more(context, ARGAND_TABLE_SELECTED, index, ARGAND_TABLE_UNSORTED, cells, column);
    if (result == ARGAND_RESULT_OK) {
        const TablePaint *shown = published(table);
        if (cells) {
            table->state.column = column;
            if (shown) table->state.first_column = reveal_column(&table->model, table->state.first_column, inner(&table->model, shown->width), column);
        }
        table->state.selected = index;
        table->ahead = false;
        table->state.first_row = reveal(&table->model, table->state.first_row, page, index);
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    return result;
}

static ArgandResult sort_column(Table *table, ArgandEventContext *context, ArgandEventReply *reply, uint32_t column)
{
    if (table->model.columns[column].unsortable) return ARGAND_RESULT_OK;
    if (table->revision == UINT64_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandTableSort current = table->state.sort;
    const ArgandTableOrder order = current.column == column && current.order == ARGAND_TABLE_ASCENDING ?
        ARGAND_TABLE_DESCENDING : ARGAND_TABLE_ASCENDING;
    const ArgandTableSort next = {order, column};
    ArgandRank *ranks;
    ArgandResult result = make_ranks(&table->allocator, &table->model, next, &ranks);
    if (result != ARGAND_RESULT_OK) return result;
    /* A source's rows keep their order until the new one is there: with few rows, by the next step of the tree. */
    result = emit(context, ARGAND_TABLE_SORTED, column, order);
    if (result != ARGAND_RESULT_OK) {
        argand_release(&table->allocator, ranks, (size_t)table->model.loaded * sizeof(ArgandRank), ARGAND_ALIGNMENT(ArgandRank));
        return result;
    }
    release_ranks(&table->allocator, &table->model);
    table->model.ranks = ranks;
    table->state = (ArgandTableState){.selected=ARGAND_TABLE_NONE,.sort=next,.column=table->state.column,.first_column=table->state.first_column};
    if (orders(table)) sort_anew(table);
    ++table->revision;
    reply->consume = true;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

/* The column under a cell of the last published frame. `end`: and that cell is its last one. */
static uint32_t column_at(const Table *table, const TablePaint *shown, uint32_t x, bool *end)
{
    const Model *model = &table->model;
    const uint32_t width = inner(model, shown->width);
    Tracks tracks = make_tracks(model, shown->first_column, width);
    for (uint32_t c = 0; c < model->columns_count && tracks.x <= x && tracks.x < width; ++c) {
        const uint32_t span = track(model, c, width, &tracks);
        tracks.x += span;
        if (x >= tracks.x) continue;
        if (end) *end = x + 1 == tracks.x && span > 1;
        return c;
    }
    return ARGAND_TABLE_NONE;
}

static uint32_t width_of(const Table *table, const TablePaint *shown, uint32_t column)
{
    const uint32_t width = inner(&table->model, shown->width);
    Tracks tracks = make_tracks(&table->model, shown->first_column, width);
    for (uint32_t c = 0; c < column; ++c) tracks.x += track(&table->model, c, width, &tracks);
    return track(&table->model, column, width, &tracks);
}

static void give_width(Column *column, uint32_t width)
{
    if (!column->resized) column->given = column->width;
    column->resized = width != 0;
    column->width = width ? width : column->given;
}

static ArgandResult resize_column(Table *table, ArgandEventContext *context, ArgandEventReply *reply, uint32_t index, uint32_t width)
{
    Column *column = &table->model.columns[index];
    if (width < 2) width = 2;      /* A letter, and the end that it is dragged by. */
    reply->consume = true;
    if (column->width == width) return ARGAND_RESULT_OK;
    const ArgandResult result = emit_more(context, ARGAND_TABLE_RESIZED, index, ARGAND_TABLE_UNSORTED, true, width);
    if (result != ARGAND_RESULT_OK) return result;
    give_width(column, width);
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

/* A drag on the end of a heading. False for an event that is not part of one. */
static bool drag_column(Table *table, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply,
                        const TablePaint *shown, ArgandResult *result)
{
    Drag *drag = &table->drag;
    const ArgandPointerInput *pointer = &event->data.pointer;
    if (event->kind == ARGAND_EVENT_POINTER_CANCEL && drag->on && drag->pointer == event->data.pointer_cancel.id) {
        drag->on = false;
        return true;
    }
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        ArgandCellPoint point;
        bool end = false;
        if (drag->on || table->press.tracking || !table->model.resizable || pointer->button != ARGAND_BUTTON_PRIMARY || !pointer->has_position ||
            !argand_control_pointer_inside(table->node, pointer) || !argand_event_local_position(context, &point) || point.y || point.x < 0 ||
            table->model.bare) return false;
        const uint32_t column = column_at(table, shown, (uint32_t)point.x, &end);
        if (column == ARGAND_TABLE_NONE || !end) return false;
        *drag = (Drag){pointer->id,column,width_of(table, shown, column),pointer->position.x,true};
        reply->capture = ARGAND_CAPTURE_TAKE;
        reply->focus = table->node.tree->nodes[table->node.slot].options.focusable;
        reply->consume = true;
        return true;
    }
    if ((event->kind != ARGAND_EVENT_POINTER_MOVE && event->kind != ARGAND_EVENT_POINTER_UP) || !drag->on || drag->pointer != pointer->id) return false;
    reply->consume = true;
    if (pointer->has_position && drag->column < table->model.columns_count && pointer->position.x != drag->x) {
        const int64_t width = (int64_t)drag->width + pointer->position.x - drag->x;
        *result = resize_column(table, context, reply, drag->column, width < 0 ? 0 : (uint32_t)width);
    }
    if (event->kind == ARGAND_EVENT_POINTER_UP && pointer->button == ARGAND_BUTTON_PRIMARY) {
        drag->on = false;
        reply->capture = ARGAND_CAPTURE_RELEASE;
    }
    return true;
}

/* The next column that is not left out, this way or that. The same one when there is none. */
static uint32_t beside(const Table *table, const TablePaint *shown, uint32_t column, bool right)
{
    const Model *model = &table->model;
    const Tracks tracks = make_tracks(model, shown->first_column, inner(model, shown->width));
    for (uint32_t c = column; right ? c + 1 < model->columns_count : c > 0;) {
        c = right ? c + 1 : c - 1;
        if (!left_out(&tracks, &model->columns[c], c)) return c;
    }
    return column;
}

static ArgandResult scroll_columns(Table *table, ArgandEventContext *context, ArgandEventReply *reply, const TablePaint *shown, int32_t delta)
{
    const Model *model = &table->model;
    const uint32_t width = inner(model, shown->width), before = make_tracks(model, table->state.first_column, width).first;
    const int64_t wanted = (int64_t)before + delta;
    const uint32_t first = make_tracks(model, wanted <= 0 ? 0 : wanted > UINT32_MAX ? UINT32_MAX : (uint32_t)wanted, width).first;
    if (first == before) return ARGAND_RESULT_OK;
    const ArgandResult result = emit(context, ARGAND_TABLE_MOVED_SIDEWAYS, first, ARGAND_TABLE_UNSORTED);
    if (result == ARGAND_RESULT_OK) {
        table->state.first_column = first;
        reply->consume = true;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    return result;
}

static ArgandResult click_table(Table *table, ArgandEventContext *context, ArgandEventReply *reply,
                                const TablePaint *snapshot)
{
    ArgandCellPoint point;
    if (snapshot->revision != table->revision || table->pressed_revision != table->revision ||
        !argand_event_local_position(context, &point) || point.x < 0 || point.y < 0) return ARGAND_RESULT_OK;
    const uint32_t above = heading(&table->model);
    if ((uint32_t)point.y < above) {
        const uint32_t column = column_at(table, snapshot, (uint32_t)point.x, NULL);
        return column == ARGAND_TABLE_NONE ? ARGAND_RESULT_OK : sort_column(table, context, reply, column);
    }
    const uint32_t line = (uint32_t)point.y - above;
    if (line >= snapshot->rows) return ARGAND_RESULT_OK;
    uint32_t column = 0;
    if (table->model.select_cells) {
        column = column_at(table, snapshot, point.x ? (uint32_t)point.x : 1, NULL);
        if (column == ARGAND_TABLE_NONE) column = table->state.column;
    }
    return select_row(table, context, reply, snapshot->first + line, column, snapshot->rows);
}

static ArgandResult scroll_table(Table *table, ArgandEventContext *context, ArgandEventReply *reply,
                                 uint32_t page, int32_t delta)
{
    const uint32_t before = resolve_first(&table->model, table->state.first_row, page);
    const int64_t next = (int64_t)before + delta;
    const uint32_t first = resolve_first(&table->model, next <= 0 ? 0 :
                                      next > UINT32_MAX ? UINT32_MAX : (uint32_t)next, page);
    if (first == before) return ARGAND_RESULT_OK;
    const ArgandResult result = emit(context, ARGAND_TABLE_SCROLLED, first, ARGAND_TABLE_UNSORTED);
    if (result == ARGAND_RESULT_OK) {
        table->state.first_row = first;
        reply->consume = true;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    return result;
}

static ArgandResult event_table(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    Table *table = value;
    const TablePaint *snapshot = published(table);
    ArgandResult dragged = ARGAND_RESULT_OK;
    if (snapshot && drag_column(table, context, event, reply, snapshot, &dragged)) return dragged;
    const bool click = argand_control_press(table->node, &table->press, event, reply);
    if (reply->capture == ARGAND_CAPTURE_TAKE) {
        table->pressed_revision = table->revision;
        table->finger_way = 0;
        reply->yield = ARGAND_PRESS_YIELDS;
    }
    if (!snapshot) return ARGAND_RESULT_OK;
    if (click) return click_table(table, context, reply, snapshot);
    if (event->kind == ARGAND_EVENT_WHEEL && event->data.wheel.cells && event->data.wheel.dx && table->model.sideways) {
        const int64_t way = (int64_t)table->finger_way + event->data.wheel.dx, columns = way / FINGER_COLUMN;
        table->finger_way = (int32_t)(way % FINGER_COLUMN);
        const ArgandResult result = columns ? scroll_columns(table, context, reply, snapshot, columns > INT32_MAX ? INT32_MAX : columns < INT32_MIN ? INT32_MIN : (int32_t)columns) : ARGAND_RESULT_OK;
        reply->consume = true;
        if (result != ARGAND_RESULT_OK || !event->data.wheel.dy) return result;
    } else if (event->kind == ARGAND_EVENT_WHEEL && event->data.wheel.dx && !event->data.wheel.dy && table->model.sideways)
        return scroll_columns(table, context, reply, snapshot, event->data.wheel.dx > 0 ? 1 : -1);
    if (event->kind == ARGAND_EVENT_WHEEL && event->data.wheel.dy && snapshot->rows)
        return scroll_table(table, context, reply, snapshot->rows, event->data.wheel.dy);
    const uint32_t key = argand_control_key(event, true);
    const uint32_t chosen = table->state.column;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && table->model.resizable && table->model.select_cells &&
        (event->data.key.key == ARGAND_KEY_LEFT || event->data.key.key == ARGAND_KEY_RIGHT) &&
        (event->data.key.modifiers & ~(uint32_t)(ARGAND_MOD_NUM_LOCK | ARGAND_MOD_CAPS_LOCK)) == ARGAND_MOD_SHIFT) {
        const uint32_t width = width_of(table, snapshot, chosen);
        if (width) return resize_column(table, context, reply, chosen, event->data.key.key == ARGAND_KEY_RIGHT ? width + 1 : width - 1);
    }
    if ((key == ARGAND_KEY_LEFT || key == ARGAND_KEY_RIGHT) && !table->model.select_cells && table->model.sideways)
        return scroll_columns(table, context, reply, snapshot, key == ARGAND_KEY_RIGHT ? 1 : -1);
    if (key == ARGAND_KEY_ENTER && table->model.bare) return ARGAND_RESULT_OK;
    if (key == ARGAND_KEY_ENTER && event->data.key.state == ARGAND_KEY_PRESS && table->model.select_cells && table->state.selected != ARGAND_TABLE_NONE)
        return sort_column(table, context, reply, chosen);
    if (key == ARGAND_KEY_ENTER && event->data.key.state == ARGAND_KEY_PRESS) {
        if (table->state.sort.order) return sort_column(table, context, reply, table->state.sort.column);
        for (uint32_t c = 0; c < table->model.columns_count; ++c)
            if (!table->model.columns[c].unsortable) return sort_column(table, context, reply, c);
    }
    if (!table->model.rows) return ARGAND_RESULT_OK;
    const uint32_t last = table->model.rows - 1, step = snapshot->rows ? snapshot->rows : 1;
    const uint32_t old = table->state.selected;
    uint32_t column = chosen;
    uint32_t index = old == ARGAND_TABLE_NONE ? resolve_first(&table->model, table->state.first_row, step) : old;
    switch (key) {
    case ARGAND_KEY_HOME: index = 0; break;
    case ARGAND_KEY_END: index = last; break;
    case ARGAND_KEY_UP: if (old != ARGAND_TABLE_NONE && index) --index; break;
    case ARGAND_KEY_DOWN: if (old != ARGAND_TABLE_NONE && index < last) ++index; break;
    case ARGAND_KEY_PAGE_UP: index = index > step ? index - step : 0; break;
    case ARGAND_KEY_PAGE_DOWN: index += least(step, last - index); break;
    case ARGAND_KEY_LEFT: case ARGAND_KEY_RIGHT:
        if (!table->model.select_cells) return ARGAND_RESULT_OK;
        if (old != ARGAND_TABLE_NONE) column = beside(table, snapshot, chosen, key == ARGAND_KEY_RIGHT);
        break;
    default: return ARGAND_RESULT_OK;
    }
    return select_row(table, context, reply, index, column, step);
}

static void dispose(void *value)
{
    Table *table = value;
    const ArgandAllocator allocator = table->allocator;
    argand_row_source_detach(&table->user);
    argand_row_sorter_drop(&table->sorter, &allocator);
    drop_model(&allocator, &table->model);
    argand_release(&allocator, table, sizeof(*table), ARGAND_ALIGNMENT(Table));
}

static const ArgandComponentOps table_ops = {
    .measure=measure, .layout=argand_control_leaf, .paint=paint_table, .event=event_table, .update=update_table, .dispose=dispose,
};

static ArgandResult selected_read(const void *value, ArgandValue *out)
{
    const Table *table = value;
    const uint32_t row = table->state.selected;
    *out = (ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=row == ARGAND_TABLE_NONE ? UINT64_MAX : row};
    return ARGAND_RESULT_OK;
}

static ArgandResult selected_prepare(const void *value, ArgandValue selection, void **prepared)
{
    (void)prepared;
    const Table *table = value;
    return selection.as.u64 == UINT64_MAX || selection.as.u64 < table->model.rows ?
        ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

static void selected_finish(void *value, ArgandValue selection, void *prepared, bool commit)
{
    (void)prepared;
    Table *table = value;
    if (!commit) return;
    table->state.selected = selection.as.u64 == UINT64_MAX ? ARGAND_TABLE_NONE : (uint32_t)selection.as.u64;
    table->ahead = false;
}

static ArgandResult offset_read(const void *value, ArgandValue *out)
{
    const Table *table = value;
    *out = (ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=table->state.first_row};
    return ARGAND_RESULT_OK;
}

static ArgandResult offset_prepare(const void *value, ArgandValue offset, void **prepared)
{
    (void)prepared;
    const Table *table = value;
    return offset.as.u64 <= table->model.rows ? ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

static void offset_finish(void *value, ArgandValue offset, void *prepared, bool commit)
{
    (void)prepared;
    Table *table = value;
    if (commit) table->state.first_row = (uint32_t)offset.as.u64;
}

static const ArgandPropertyDescriptor properties[] = {
    {ARGAND_PROPERTY_SELECTED,ARGAND_VALUE_U64,ARGAND_INVALIDATE_PAINT,selected_read,selected_prepare,selected_finish},
    {ARGAND_PROPERTY_OFFSET,ARGAND_VALUE_U64,ARGAND_INVALIDATE_PAINT,offset_read,offset_prepare,offset_finish},
};

/* The order that goes with a model and a sort that are not the table's yet. Few rows are put in order here, so that a
 * failure changes nothing; many from the next step on. */
static ArgandResult make_order(const Table *table, const Model *model, ArgandTableSort sort, ArgandRowSorter *out)
{
    *out = (ArgandRowSorter){0};
    if (!model->source || model->sorts || !sort.order || model->rows > ARGAND_ROWS_AT_ONCE) return ARGAND_RESULT_OK;
    argand_row_sorter_start(out, &table->allocator, model->rows, sort.column, rank_by(model, sort.column),
                            sort.order == ARGAND_TABLE_DESCENDING);
    const ArgandResult result = argand_row_sorter_step(out, &table->allocator, model->source, UINT64_MAX);
    if (result != ARGAND_RESULT_OK) argand_row_sorter_drop(out, &table->allocator);
    return result;
}

/* The table has its new model and state: take the order made for them. `same`: many rows of this very source are in this
 * order already, or on their way to it. */
static void take_order(Table *table, ArgandRowSorter made, bool same)
{
    if (orders(table) && table->model.rows > ARGAND_ROWS_AT_ONCE) {
        table->sorter.by = rank_by(&table->model, table->state.sort.column);   /* The names are another model's now. */
        if (!same) sort_anew(table);
        else if (table->sorter.building || table->sort_again) wake(table);
        return;
    }
    argand_row_sorter_drop(&table->sorter, &table->allocator);
    table->sorter = made;
    table->sort_again = table->ahead = false;
}

/* What a table with this model shows at a place, for the comparison below. False where only the application knows. */
static bool shown_cell(const Model *model, const ArgandRowSorter *sorter, ArgandTableSort sort, uint32_t place, uint32_t column, ArgandRowCell *out)
{
    *out = (ArgandRowCell){0};
    if (model->source) {
        ArgandRowSourceView view = {0};
        (void)argand_row_source_view(model->source, &view);
        const ArgandRowRead read = {.first=sort.order ? argand_row_sorter_row(sorter, place) : place,.rows=1,
                                    .first_column=column,.columns=1,.cells=out};
        return view.holds && argand_row_source_read(model->source, &read) == ARGAND_RESULT_OK;
    }
    ArgandText *const *data = resident(model, sort, place);
    if (!data) return true;
    out->text = argand_text_bytes(data[column]);
    if (model->links) out->link = model->links[data - model->cells + column];
    return true;
}

static bool same_bytes(ArgandByteView a, ArgandByteView b) { return a.count == b.count && (!a.count || !memcmp(a.data, b.data, a.count)); }

/* Whether two models differ in nothing but their rows, so that what is shown of those decides what has to be drawn. */
static bool same_look(const Model *a, const Model *b)
{
    if (a->read_row || b->read_row || a->columns_count != b->columns_count || a->paged != b->paged || a->ascii != b->ascii ||
        a->position != b->position || a->follow != b->follow || a->header_letters != b->header_letters || a->cell_bytes != b->cell_bytes ||
        a->preferred_rows != b->preferred_rows || memcmp(&a->link_foreground, &b->link_foreground, sizeof a->link_foreground) ||
        memcmp(&a->style, &b->style, sizeof a->style) || a->select_cells != b->select_cells || a->sideways != b->sideways ||
        a->resizable != b->resizable || a->bare != b->bare || a->pinned != b->pinned || a->state_count != b->state_count) return false;
    for (uint32_t i = 0; i < a->state_count; ++i)
        if (!argand_bytes_same(a->names[i], b->names[i]) || !argand_bytes_same(a->states[i].mark, b->states[i].mark) ||
            memcmp(&a->states[i].ink, &b->states[i].ink, sizeof a->states[i].ink)) return false;
    for (uint32_t c = 0; c < a->columns_count; ++c) {
        const Column *x = &a->columns[c], *y = &b->columns[c];
        if (x->width != y->width || x->decimals != y->decimals || x->align != y->align || x->unsortable != y->unsortable ||
            x->numeric != y->numeric || x->kind != y->kind || !(x->minimum == y->minimum) || !(x->maximum == y->maximum) ||
            memcmp(&x->ink, &y->ink, sizeof x->ink) || x->least != y->least || x->hide != y->hide || !same_bytes(argand_text_bytes(x->title), argand_text_bytes(y->title))) return false;
    }
    return true;
}

/* Name the cells on the screen that a new model with the same look shows otherwise. False when the table cannot tell,
 * and has to be drawn whole. */
static bool name_changes(const Table *table, const Model *model, const ArgandRowSorter *sorter, ArgandTableState state)
{
    const Model *was = &table->model;
    const TablePaint *shown = published(table);
    if (!shown || shown->revision != table->revision || !same_look(was, model) || !same_sort(state.sort, table->state.sort) ||
        state.selected != table->state.selected || state.column != table->state.column || state.first_column != table->state.first_column ||
        state.first_row != table->state.first_row || model->rows < was->rows) return false;
    if (was->source && was->source == model->source) return model->rows == was->rows;
    /* A new order also moves rows; the many rows that are put in order in steps are drawn as they come. */
    if (state.sort.order && (model->rows != was->rows || model->rows > ARGAND_ROWS_AT_ONCE || table->sorter.building || table->sort_again)) return false;
    const uint32_t width = inner(model, shown->width);
    for (uint32_t line = 0; line < shown->rows; ++line) {
        Tracks tracks = make_tracks(model, table->state.first_column, width);
        for (uint32_t c = 0; c < model->columns_count; ++c) {
            const uint32_t x = tracks.x, span = track(model, c, width, &tracks);
            tracks.x += span;
            ArgandRowCell a, b;
            if (!span) continue;
            if (!shown_cell(was, &table->sorter, state.sort, shown->first + line, c, &a) ||
                !shown_cell(model, sorter, state.sort, shown->first + line, c, &b)) return false;
            if (!same_bytes(a.text, b.text) || !same_bytes(a.link, b.link) || memcmp(&a.foreground, &b.foreground, sizeof a.foreground) ||
                memcmp(&a.background, &b.background, sizeof a.background))
                argand_tree_dirty_part((ArgandTree *)table->node.tree, table->node.slot,
                                       (ArgandCellRect){{(int32_t)x,(int32_t)(line + 1)},{span,1}});
        }
    }
    return true;
}

/* Whether the rows sort by the same in both. */
static bool same_rank(const Model *a, const Model *b, uint32_t c)
{
    const ArgandRankBy x = rank_by(a, c), y = rank_by(b, c);
    if (x.numeric != y.numeric || x.last != y.last || !x.names != !y.names || x.name_count != y.name_count) return false;
    for (size_t i = 0; i < x.name_count; ++i) if (!argand_bytes_same(x.names[i], y.names[i])) return false;
    return true;
}

/* A width that a person gave a column stays while the column is configured as it was. */
static void keep_widths(const Model *was, Model *model)
{
    for (uint32_t c = 0; c < model->columns_count && c < was->columns_count; ++c) {
        const Column *old = &was->columns[c];
        Column *column = &model->columns[c];
        if (old->resized && old->given == column->width && argand_bytes_same(argand_text_bytes(old->title), argand_text_bytes(column->title)))
            give_width(column, old->width);
    }
}

static void attach(Table *table)
{
    table->user.tree = table->node.tree;
    table->user.change = source_changed;
    if (table->model.source) argand_row_source_attach(table->model.source, &table->user);
}

ArgandResult argand_table_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                const ArgandTableOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    Table *table = argand_allocate(&tree->allocator, sizeof(*table), ARGAND_ALIGNMENT(Table));
    if (table) {
        *table = (Table){.allocator=tree->allocator,.state={.selected=ARGAND_TABLE_NONE}};
        result = make_model(&table->allocator, options, &table->state, &table->model);
        if (result == ARGAND_RESULT_OK) result = make_order(table, &table->model, table->state.sort, &table->sorter);
        if (result != ARGAND_RESULT_OK) dispose(table);
    } else result = ARGAND_RESULT_ALLOCATION_FAILED;
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_tree_mount(tree, parent, &table_ops, table, mount, &table->node);
    if (result == ARGAND_RESULT_OK) {
        ArgandNode *node = &tree->nodes[table->node.slot];
        node->closed = !table->model.read_row;
        node->updated = true;      /* There is nothing to do until a source's rows have to be put in order. */
        node->updated_at = tree->watermark;
        attach(table);
        if (orders(table) && table->model.rows > ARGAND_ROWS_AT_ONCE) sort_anew(table);
        argand_tree_describes(tree, table->node, describe_table);
        argand_property_stock_table(tree, table->node, properties, sizeof properties / sizeof properties[0]);
        *out = table->node;
    } else {
        tree->busy = true;
        dispose(table);
        tree->busy = false;
    }
    return result;
}

ArgandResult argand_table_configure(ArgandTree *tree, ArgandNodeId node, const ArgandTableOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *value;
    ArgandResult result = argand_control_lookup(tree, node, &table_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    Table *table = value;
    if (table->revision == UINT64_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    Model model;
    ArgandTableState state = table->state;
    ArgandRowSorter sorter = {0};
    tree->busy = true;
    result = make_model(&table->allocator, options, &state, &model);
    if (result == ARGAND_RESULT_OK) {
        result = make_order(table, &model, state.sort, &sorter);
        if (result != ARGAND_RESULT_OK) drop_model(&table->allocator, &model);
    }
    if (result == ARGAND_RESULT_OK) {
        keep_widths(&table->model, &model);
        const bool named = name_changes(table, &model, &sorter, state);
        const bool same = model.source == table->model.source && model.rows == table->model.rows && same_sort(state.sort, table->state.sort) &&
                          (!state.sort.order || same_rank(&model, &table->model, state.sort.column));
        const uint32_t rows = model.rows, before = table->model.rows, page = page_shown(table);
        /* What is given with a state is where it is to stand; else a table that follows goes on doing so. */
        const bool at_end = model.follow && table->model.follow && page && rows > before && state.first_row == table->state.first_row &&
                            before - resolve_first(&table->model, table->state.first_row, page) <= page;
        argand_row_source_detach(&table->user);
        drop_model(&table->allocator, &table->model);
        table->model = model;
        table->state = state;
        if (!named && at_end) table->state.first_row = resolve_first(&table->model, rows, page);
        attach(table);
        take_order(table, sorter, same);
        tree->nodes[node.slot].closed = !model.read_row;
        /* A press that began on what was there is no click on what is there now. */
        table->pressed_revision = UINT64_MAX;
        if (named) {
            if (rows > before) {
                table->model.rows = before;
                rows_changed(table, rows);
            }
            if (tree->nodes[node.slot].dirty) tree->dirty_stock = true;
        } else {
            ++table->revision;
            argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_LAYOUT);
        }
    }
    tree->busy = false;
    return result;
}

ArgandResult argand_table_set(ArgandTree *tree, ArgandNodeId node, ArgandTableState state)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *value;
    ArgandResult result = argand_control_lookup(tree, node, &table_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    Table *table = value;
    result = validate_state(&table->model, state);
    if (result != ARGAND_RESULT_OK) return result;
    if (!same_sort(table->state.sort, state.sort)) {
        if (table->revision == UINT64_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
        ArgandRank *ranks;
        ArgandRowSorter sorter = {0};
        tree->busy = true;
        result = make_ranks(&table->allocator, &table->model, state.sort, &ranks);
        if (result == ARGAND_RESULT_OK) result = make_order(table, &table->model, state.sort, &sorter);   /* One of the two is empty. */
        if (result == ARGAND_RESULT_OK) {
            release_ranks(&table->allocator, &table->model);
            table->model.ranks = ranks;
            table->state.sort = state.sort;
            take_order(table, sorter, false);
            ++table->revision;
        }
        tree->busy = false;
        if (result != ARGAND_RESULT_OK) return result;
    } else if (state.selected != table->state.selected) table->ahead = false;
    const TablePaint *snapshot = published(table);
    if (snapshot && state.selected != table->state.selected)
        state.first_row = reveal(&table->model, state.first_row, snapshot->rows, state.selected);
    if (snapshot && table->model.select_cells && state.column != table->state.column)
        state.first_column = reveal_column(&table->model, state.first_column, inner(&table->model, snapshot->width), state.column);
    table->state = state;
    argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_table_resize(ArgandTree *tree, ArgandNodeId node, uint32_t column, uint32_t width)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *value;
    const ArgandResult result = argand_control_lookup(tree, node, &table_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    Table *table = value;
    if (column >= table->model.columns_count) return ARGAND_RESULT_OUT_OF_RANGE;
    const uint32_t before = table->model.columns[column].width;
    give_width(&table->model.columns[column], width);
    if (table->model.columns[column].width != before) argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_table_widths(const ArgandTree *tree, ArgandNodeId node, uint32_t *out, uint32_t count)
{
    if (!out && count) return ARGAND_RESULT_INVALID_ARGUMENT;
    void *value;
    const ArgandResult result = argand_control_lookup(tree, node, &table_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    const Table *table = value;
    if (count > table->model.columns_count) return ARGAND_RESULT_OUT_OF_RANGE;
    const TablePaint *shown = published(table);
    const uint32_t width = shown ? inner(&table->model, shown->width) : 0;
    Tracks tracks = make_tracks(&table->model, shown ? shown->first_column : 0, width);
    for (uint32_t c = 0; c < count; ++c) {
        out[c] = track(&table->model, c, width, &tracks);
        tracks.x += out[c];
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_table_view(const ArgandTree *tree, ArgandNodeId node, ArgandTableView *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    void *value;
    const ArgandResult result = argand_control_lookup(tree, node, &table_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    const Table *table = value;
    const TablePaint *snapshot = published(table);
    *out = (ArgandTableView){table->state, snapshot ? snapshot->first : 0, snapshot ? snapshot->rows : 0, table->model.rows,
                             orders(table) && (table->sorter.building || table->sort_again)};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_table_row(const ArgandTree *tree, ArgandNodeId node, uint32_t index, uint32_t *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    void *value;
    const ArgandResult result = argand_control_lookup(tree, node, &table_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    const Table *table = value;
    if (index >= table->model.rows) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = table->model.ranks ? table->model.ranks[index].row : orders(table) ? argand_row_sorter_row(&table->sorter, index) : index;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_table_row_(const ArgandTree *tree, ArgandNodeId node, uint32_t row, ArgandByteView **out, uint32_t *count)
{
    void *value;
    *out = NULL;
    *count = 0;
    const ArgandResult result = argand_control_lookup(tree, node, &table_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    const Table *table = value;
    const Model *model = &table->model;
    ArgandText *const *data = row < model->rows ? resident(model, table->state.sort, row) : NULL;
    if (row >= model->rows || (!data && !model->read_row && !model->source)) return ARGAND_RESULT_OK;
    const size_t bytes = (size_t)model->columns_count * sizeof(ArgandByteView);
    ArgandByteView *cells = argand_allocate(&tree->allocator, bytes, ARGAND_ALIGNMENT(ArgandByteView));
    if (!cells) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(cells, 0, bytes);
    /* A source that has no answer now is a row of which nothing is known, as an unloaded page is. */
    if (model->source) {
        const Reading all = {.end=model->columns_count};
        ArgandRowCell *read = argand_allocate(&tree->allocator, (size_t)all.end * sizeof(*read), ARGAND_ALIGNMENT(ArgandRowCell));
        const ArgandResult got = !read ? ARGAND_RESULT_ALLOCATION_FAILED : (memset(read, 0, (size_t)all.end * sizeof(*read)), read_source(table, row, 1, 0, &all, read));
        for (uint32_t c = 0; got == ARGAND_RESULT_OK && c < all.end; ++c) cells[c] = read[c].text;
        if (read) argand_release(&tree->allocator, read, (size_t)all.end * sizeof(*read), ARGAND_ALIGNMENT(ArgandRowCell));
        if (got != ARGAND_RESULT_OK) {
            argand_release(&tree->allocator, cells, bytes, ARGAND_ALIGNMENT(ArgandByteView));
            return got == ARGAND_RESULT_ALLOCATION_FAILED ? got : ARGAND_RESULT_OK;
        }
    } else if (model->read_row && model->read_row(model->user, row, table->state.sort, cells, model->columns_count) != ARGAND_RESULT_OK) {
        argand_release(&tree->allocator, cells, bytes, ARGAND_ALIGNMENT(ArgandByteView));
        return ARGAND_RESULT_OK;
    } else if (data) for (uint32_t c = 0; c < model->columns_count; ++c) cells[c] = argand_text_bytes(data[c]);
    *out = cells;
    *count = model->columns_count;
    return ARGAND_RESULT_OK;
}

void argand_table_row_free_(const ArgandTree *tree, ArgandByteView *cells, uint32_t count)
{
    if (cells) argand_release(&tree->allocator, cells, (size_t)count * sizeof(*cells), ARGAND_ALIGNMENT(ArgandByteView));
}

ArgandResult argand_table_event_decode(ArgandEventIntentView intent, ArgandTableEvent *out)
{
    if (!out || intent.intent.kind != ARGAND_INTENT_TABLE || intent.payload_kind != ARGAND_INTENT_FIELDS ||
        !intent.fields || (intent.field_count != 3 && intent.field_count != 4)) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (unsigned i = 0; i < intent.field_count; ++i)
        if (intent.fields[i].id != i + 1 || intent.fields[i].value.kind != ARGAND_VALUE_U64) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t kind = intent.fields[0].value.as.u64, index = intent.fields[1].value.as.u64, order = intent.fields[2].value.as.u64;
    const bool has_more = intent.field_count == 4;
    const uint64_t more = has_more ? intent.fields[3].value.as.u64 : 0;
    if (kind > ARGAND_TABLE_MOVED_SIDEWAYS || index >= ARGAND_TABLE_NONE || more >= ARGAND_TABLE_NONE ||
        (kind == ARGAND_TABLE_SORTED ? !order || order > ARGAND_TABLE_DESCENDING : order != ARGAND_TABLE_UNSORTED) ||
        (kind == ARGAND_TABLE_RESIZED ? !more : has_more && kind != ARGAND_TABLE_SELECTED))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandTableEvent){.kind=(ArgandTableEventKind)kind,.index=(uint32_t)index,.order=(ArgandTableOrder)order,
                              .column=kind == ARGAND_TABLE_SELECTED ? (uint32_t)more : 0,.width=kind == ARGAND_TABLE_RESIZED ? (uint32_t)more : 0};
    return ARGAND_RESULT_OK;
}
