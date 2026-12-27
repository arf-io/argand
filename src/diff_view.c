#include <argand/diff_view.h>

#include "controls_internal.h"
#include "heap_internal.h"
#include "property_internal.h"
#include "rows_internal.h"
#include "reading_internal.h"

#include <stdio.h>

enum { TAB_STOP = 4, WIDE = 100, SHOWN = 24, READ = 1024, SIDEWAYS = 4, MANY_ROWS = 1024 * 1024, NONE = -1 };

/* What stands beside each other. A heading has a section only, a line in one column no other. */
typedef struct Row { uint32_t section, line, other; } Row;

typedef struct Rows { Row *rows; uint32_t count; } Rows;

typedef struct Model {
    ArgandDiff *diff;
    ArgandDiffInfo info;
    bool *folded;                  /* One for each section. */
    Rows one, two;                 /* In one column, and side by side. */
    char *before, *after;          /* The texts, for when the other one is read again. */
    size_t before_count, after_count;
    ArgandRowSource *sources[2];
    ArgandDiffOptions compare;
    ArgandDiffLayout layout;
    ArgandDiffStyle style;
    char *words;                   /* Both. */
    ArgandByteView unchanged, unended;
    uint32_t tab_stop, preferred, widest, digits;
    bool patch, headings, bare, ascii;
} Model;

typedef struct View View;
typedef struct Side { ArgandRowUser user; View *view; } Side;

struct View {
    ArgandAllocator allocator;
    ArgandNodeId node;
    Model model;
    ArgandDiffState state;
    Side sides[2];
    bool reread;
    ArgandControlPress press;
    uint32_t pressed;              /* The row, and of which side. */
    bool pressed_right;
};

ARGAND_DECLARE_ALIGNMENT(View);

static const ArgandComponentOps view_ops;

static uint32_t least(uint32_t a, uint32_t b) { return a < b ? a : b; }
static uint32_t most(uint32_t a, uint32_t b) { return a > b ? a : b; }

/* ---------------------------------------------------------------- the rows */

static ArgandDiffSection section_of(const Model *model, uint32_t index)
{
    ArgandDiffSection section = {0};
    (void)argand_diff_section(model->diff, index, &section);
    return section;
}

static ArgandDiffLine line_of(const Model *model, uint32_t index)
{
    ArgandDiffLine line = {0};
    (void)argand_diff_line(model->diff, index, &line);
    return line;
}

static bool has_heading(const Model *model, ArgandDiffSectionKind kind)
{
    return kind != ARGAND_DIFF_CHANGED || model->patch || model->headings;
}

/* The lines of a changed part side by side: each pair in one row, and between pairs what was taken out beside what was put in. */
static uint32_t beside(const Model *model, uint32_t section, uint32_t begin, uint32_t end, Row *out)
{
    uint32_t count = 0;
    for (uint32_t i = begin; i < end;) {
        ArgandDiffLine line = line_of(model, i);
        if (line.kind == ARGAND_DIFF_SAME) { out[count++] = (Row){section,i,i}; ++i; continue; }
        uint32_t removed = i;
        while (i < end && line_of(model, i).kind == ARGAND_DIFF_REMOVED) ++i;
        uint32_t added = i;
        const uint32_t removed_end = i;
        while (i < end && line_of(model, i).kind == ARGAND_DIFF_ADDED) ++i;
        while (removed < removed_end || added < i) {
            const uint32_t new = removed < removed_end ? line_of(model, removed).other : ARGAND_DIFF_NONE,
                           old = added < i ? line_of(model, added).other : ARGAND_DIFF_NONE;
            /* A line with a partner waits for it. */
            const bool left = removed < removed_end && (new == ARGAND_DIFF_NONE || new == added),
                       right = added < i && (old == ARGAND_DIFF_NONE || old == removed);
            if (left && right && (new == added) != (old == removed)) {
                out[count++] = (Row){section,new == added ? ARGAND_DIFF_NONE : removed,old == removed ? ARGAND_DIFF_NONE : added};
                if (new != added) ++removed;
                if (old != removed) ++added;
                continue;
            }
            out[count++] = (Row){section,left ? removed : ARGAND_DIFF_NONE,right ? added : ARGAND_DIFF_NONE};
            removed += left;
            added += right;
        }
    }
    return count;
}

static void drop_rows(const ArgandAllocator *allocator, Rows *rows)
{
    argand_heap_free(allocator, rows->rows);
    *rows = (Rows){0};
}

static ArgandResult make_rows(const ArgandAllocator *allocator, const Model *model, bool two, Rows *out)
{
    /* A row for each line and heading, at most. */
    const size_t all = (size_t)model->info.lines + model->info.sections;
    Row *rows = argand_heap_alloc(allocator, (all ? all : 1) * sizeof *rows);
    if (!rows) return ARGAND_RESULT_ALLOCATION_FAILED;
    uint32_t count = 0;
    bool hidden = false;
    for (uint32_t s = 0; s < model->info.sections; ++s) {
        const ArgandDiffSection section = section_of(model, s);
        if (section.kind == ARGAND_DIFF_FILE) hidden = model->folded[s];
        else if (hidden) continue;
        if (has_heading(model, section.kind)) rows[count++] = (Row){s,ARGAND_DIFF_NONE,ARGAND_DIFF_NONE};
        if (model->folded[s]) continue;
        if (two) count += beside(model, s, section.first, section.first + section.count, rows + count);
        else for (uint32_t i = 0; i < section.count; ++i) rows[count++] = (Row){s,section.first + i,ARGAND_DIFF_NONE};
    }
    *out = (Rows){rows,count};
    return ARGAND_RESULT_OK;
}

/* Both kinds, or neither. */
static ArgandResult arrange(const ArgandAllocator *allocator, Model *model)
{
    Rows one, two;
    ArgandResult result = make_rows(allocator, model, false, &one);
    if (result != ARGAND_RESULT_OK) return result;
    result = make_rows(allocator, model, true, &two);
    if (result != ARGAND_RESULT_OK) { drop_rows(allocator, &one); return result; }
    drop_rows(allocator, &model->one);
    drop_rows(allocator, &model->two);
    model->one = one;
    model->two = two;
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- the model */

static void drop_model(const ArgandAllocator *allocator, Model *model)
{
    argand_diff_destroy(model->diff);
    argand_heap_free(allocator, model->folded);
    drop_rows(allocator, &model->one);
    drop_rows(allocator, &model->two);
    argand_heap_free(allocator, model->before);
    argand_heap_free(allocator, model->after);
    argand_heap_free(allocator, model->words);
    *model = (Model){0};
}

/* The first column of all rows, a line each. */
static ArgandResult read_source(const ArgandAllocator *allocator, const Model *model, ArgandRowSource *source, char **out, size_t *count)
{
    ArgandRowSourceView has = {0};
    ArgandResult result = argand_row_source_view(source, &has);
    if (result != ARGAND_RESULT_OK) return result;
    if (has.rows > MANY_ROWS) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandRowCell *cells = argand_heap_alloc(allocator, READ * sizeof *cells);
    char *text = NULL;
    size_t used = 0, room = 0;
    if (!cells) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint64_t first = 0; result == ARGAND_RESULT_OK && first < has.rows; first += READ) {
        const uint32_t rows = has.rows - first < READ ? (uint32_t)(has.rows - first) : READ;
        memset(cells, 0, READ * sizeof *cells);
        result = argand_row_source_read(source, &(ArgandRowRead){.first=first,.rows=rows,.columns=1,.cells=cells,.near_rows=has.rows});
        for (uint32_t r = 0; result == ARGAND_RESULT_OK && r < rows; ++r) {
            const ArgandByteView line = cells[r].text;
            if (model->compare.max_bytes && line.count >= model->compare.max_bytes - (used < model->compare.max_bytes ? used : model->compare.max_bytes)) {
                result = ARGAND_RESULT_OUT_OF_RANGE;
                break;
            }
            if (room - used < line.count + 1) {
                const size_t more = (used + line.count) * 2 + 1024;
                char *grown = argand_heap_resize(allocator, text, more);
                if (!grown) { result = ARGAND_RESULT_ALLOCATION_FAILED; break; }
                text = grown;
                room = more;
            }
            if (line.count) memcpy(text + used, line.data, line.count);
            text[used + line.count] = '\n';
            used += line.count + 1;
        }
    }
    argand_heap_free(allocator, cells);
    if (result == ARGAND_RESULT_OK) { *out = text; *count = used; }
    else argand_heap_free(allocator, text);
    return result;
}

/* At least as many columns as the longest line takes. Counting them exactly would take longer than comparing did. */
static uint32_t columns_at_most(const Model *model, ArgandByteView text)
{
    uint64_t columns = 0;
    for (size_t i = 0; i < text.count; ++i) {
        const unsigned char c = (unsigned char)text.data[i];
        columns += c == '\t' ? model->tab_stop : c < 0x80 ? 1 : c < 0xc0 ? 0 : c < 0xe1 ? 1 : 2;
    }
    return columns > INT32_MAX ? INT32_MAX : (uint32_t)columns;
}

/* The difference with its rows, and what stays folded of the ones before it. */
static ArgandResult compare(const ArgandAllocator *allocator, Model *model, ArgandByteView patch, const Model *was)
{
    const ArgandAllocator *own = argand_allocator_arg(allocator);
    ArgandResult result = model->patch ? argand_diff_create_patch(own, patch, &model->compare, &model->diff) :
        argand_diff_create(own, (ArgandByteView){model->before,model->before_count}, (ArgandByteView){model->after,model->after_count}, &model->compare, &model->diff);
    if (result != ARGAND_RESULT_OK) return result;
    (void)argand_diff_info(model->diff, &model->info);
    model->folded = argand_heap_zalloc(allocator, (size_t)model->info.sections + 1);
    if (!model->folded) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint32_t s = 0, w = 0; s < model->info.sections; ++s) {
        const ArgandDiffSection section = section_of(model, s);
        model->folded[s] = section.kind == ARGAND_DIFF_UNCHANGED;
        if (!was || !was->diff || was->patch != model->patch) continue;
        if (model->patch) {
            /* The same file, and the same part of it. */
            for (; w < was->info.sections; ++w) {
                const ArgandDiffSection old = section_of(was, w);
                if (old.kind == section.kind && old.before == section.before && argand_bytes_same(old.title, section.title)) { model->folded[s] = was->folded[w++]; break; }
                if (section.kind != ARGAND_DIFF_FILE) break;
            }
            if (w == was->info.sections) w = 0;
            continue;
        }
        /* One that has lines of an old one. */
        for (; w < was->info.sections; ++w) {
            const ArgandDiffSection old = section_of(was, w);
            if (old.before + (old.count - old.added) <= section.before && old.before + (old.count - old.added) != old.before) continue;
            if (old.before > section.before + (section.count - section.added)) break;
            if (old.kind != section.kind) continue;
            model->folded[s] = was->folded[w];
            break;
        }
    }
    uint32_t last = 1;
    model->widest = 0;
    for (uint32_t i = 0; i < model->info.lines; ++i) {
        const ArgandDiffLine line = line_of(model, i);
        model->widest = most(model->widest, columns_at_most(model, line.text));
        last = most(last, most(line.before, line.after));
    }
    for (model->digits = 1; last > 9; last /= 10) ++model->digits;
    return arrange(allocator, model);
}

static bool width_valid(ArgandWidthChoice width) { return width == ARGAND_WIDTH_ONE || width == ARGAND_WIDTH_TWO; }

static uint8_t blend(uint8_t a, uint8_t b, uint32_t share) { return (uint8_t)((a * (100 - share) + b * share) / 100); }

static ArgandCellStyle over(ArgandCellStyle normal, ArgandRgba ink, uint32_t share)
{
    const ArgandRgba ground = normal.background;
    normal.background = (ArgandRgba){blend(ground.red, ink.red, share),blend(ground.green, ink.green, share),blend(ground.blue, ink.blue, share),255};
    return normal;
}

ArgandDiffStyle argand_diff_style_default(void)
{
    const ArgandControlStyle stock = argand_control_style_default();
    const ArgandRgba red = {230,70,80,255}, green = {60,190,110,255};
    ArgandCellStyle quiet = stock.normal;
    quiet.foreground = (ArgandRgba){140,150,168,255};
    return (ArgandDiffStyle){stock.normal,over(stock.normal, red, 22),over(stock.normal, green, 20),over(stock.normal, red, 55),over(stock.normal, green, 48),
                             quiet,{quiet.foreground,{41,49,63,255}},stock.engaged,stock.width};
}

static bool one_line(ArgandByteView text)
{
    if ((!text.data && text.count) || text.count > 256 || (text.count && argand_utf8_validate(text, NULL) != ARGAND_RESULT_OK)) return false;
    for (size_t i = 0; i < text.count; ++i) if ((unsigned char)text.data[i] < ' ' || text.data[i] == 127) return false;
    return true;
}

static bool given(ArgandByteView text) { return text.count != 0; }

static ArgandResult copy_text(const ArgandAllocator *allocator, const Model *model, ArgandByteView text, ArgandRowSource *source, char **out, size_t *count)
{
    if (source) return read_source(allocator, model, source, out, count);
    *count = text.count;
    if (!text.count) return ARGAND_RESULT_OK;
    *out = argand_heap_strndup(allocator, text.data, text.count);
    return *out ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static bool state_there(const Model *model, ArgandDiffState state)
{
    if (state.section == ARGAND_DIFF_NONE) return state.line == ARGAND_DIFF_NONE;
    if (state.section >= model->info.sections) return false;
    const ArgandDiffSection section = section_of(model, state.section);
    if (state.line == ARGAND_DIFF_NONE) return has_heading(model, section.kind);
    return state.line >= section.first && state.line - section.first < section.count;
}

/* A line without its section gets it. */
static ArgandDiffState with_section(const Model *model, ArgandDiffState state)
{
    if (state.section != ARGAND_DIFF_NONE || state.line == ARGAND_DIFF_NONE) return state;
    for (uint32_t s = 0; s < model->info.sections; ++s) {
        const ArgandDiffSection section = section_of(model, s);
        if (state.line >= section.first && state.line - section.first < section.count) { state.section = s; break; }
    }
    return state;
}

/* Where a place in the old difference is in the new one: the line with the same numbers, or nothing. */
static ArgandDiffState moved(const Model *was, const Model *model, ArgandDiffState state)
{
    const ArgandDiffState nothing = {ARGAND_DIFF_NONE,ARGAND_DIFF_NONE,state.first_row,state.first_column};
    if (!was->diff || state.section == ARGAND_DIFF_NONE) return nothing;
    if (state.line == ARGAND_DIFF_NONE) {
        const ArgandDiffSection old = section_of(was, state.section);
        for (uint32_t s = 0; s < model->info.sections; ++s) {
            const ArgandDiffSection section = section_of(model, s);
            if (section.kind == old.kind && section.before == old.before && argand_bytes_same(section.title, old.title) && has_heading(model, section.kind))
                return (ArgandDiffState){s,ARGAND_DIFF_NONE,state.first_row,state.first_column};
        }
        return nothing;
    }
    const ArgandDiffLine old = line_of(was, state.line);
    for (uint32_t s = 0; s < model->info.sections; ++s) {
        const ArgandDiffSection section = section_of(model, s);
        for (uint32_t i = section.first; i < section.first + section.count; ++i) {
            const ArgandDiffLine line = line_of(model, i);
            if (line.kind == old.kind && line.before == old.before && line.after == old.after && argand_bytes_same(line.text, old.text))
                return (ArgandDiffState){s,i,state.first_row,state.first_column};
        }
    }
    return nothing;
}

static ArgandResult unfold_to(const ArgandAllocator *allocator, Model *model, ArgandDiffState state);

static ArgandResult make_model(const ArgandAllocator *allocator, const ArgandDiffViewOptions *options, const Model *was, ArgandDiffState *state, Model *out)
{
    if (!options) return ARGAND_RESULT_INVALID_ARGUMENT;
    const bool texts = given(options->before) || given(options->after) || options->before_source || options->after_source;
    if ((options->before.count && !options->before.data) || (options->after.count && !options->after.data) || (options->patch.count && !options->patch.data) ||
        (options->before_source && given(options->before)) || (options->after_source && given(options->after)) || (given(options->patch) && texts) ||
        (unsigned)options->layout > ARGAND_DIFF_BY_WIDTH || options->tab_stop > 16 || !one_line(options->unchanged) || !one_line(options->unended))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandByteView all[] = {options->before,options->after,options->patch};
    for (unsigned i = 0; i < 3; ++i)
        if (all[i].count && argand_utf8_validate(all[i], NULL) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    Model model = {.sources={options->before_source,options->after_source},.compare=options->compare,.layout=options->layout,
        .style=options->style ? *options->style : argand_diff_style_default(),.tab_stop=options->tab_stop ? options->tab_stop : TAB_STOP,.preferred=options->preferred_rows,
        .patch=given(options->patch),.headings=options->headings,.bare=options->bare,.ascii=options->ascii};
    if (!width_valid(model.style.width.ambiguous) || !width_valid(model.style.width.emoji)) return ARGAND_RESULT_INVALID_ARGUMENT;
    static const char unchanged[] = "unchanged lines", unended[] = "no line end";
    model.unchanged = given(options->unchanged) ? options->unchanged : (ArgandByteView){unchanged,sizeof unchanged - 1};
    model.unended = given(options->unended) ? options->unended : (ArgandByteView){unended,sizeof unended - 1};
    model.words = argand_heap_alloc(allocator, model.unchanged.count + model.unended.count);
    ArgandResult result = model.words ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    if (result == ARGAND_RESULT_OK) {
        memcpy(model.words, model.unchanged.data, model.unchanged.count);
        memcpy(model.words + model.unchanged.count, model.unended.data, model.unended.count);
        model.unchanged.data = model.words;
        model.unended.data = model.words + model.unchanged.count;
        result = copy_text(allocator, &model, options->before, options->before_source, &model.before, &model.before_count);
    }
    if (result == ARGAND_RESULT_OK) result = copy_text(allocator, &model, options->after, options->after_source, &model.after, &model.after_count);
    if (result == ARGAND_RESULT_OK) result = compare(allocator, &model, options->patch, was);
    if (result == ARGAND_RESULT_OK) {
        if (options->state) *state = with_section(&model, *options->state);
        else if (was) *state = moved(was, &model, *state);
        if (!state_there(&model, *state)) result = ARGAND_RESULT_OUT_OF_RANGE;
        else if (options->state) result = unfold_to(allocator, &model, *state);
    }
    if (result == ARGAND_RESULT_OK) *out = model;
    else drop_model(allocator, &model);
    return result;
}

/* ---------------------------------------------------------------- where it stands */

typedef struct Plan {
    const Rows *rows;
    uint32_t columns, height;
    uint32_t first;                /* The row at the top. */
    uint32_t gutter;               /* Before a text: numbers, a sign and spaces. */
    uint32_t right;                /* Where the second side begins; zero in one column. */
    uint32_t left_width, right_width;
    uint32_t column;               /* The first one of the texts. */
} Plan;

static Plan plan_of(const View *view, ArgandCellSize size)
{
    const Model *model = &view->model;
    const bool two = model->layout == ARGAND_DIFF_SIDE_BY_SIDE || (model->layout == ARGAND_DIFF_BY_WIDTH && size.columns >= WIDE);
    Plan plan = {.rows=two ? &model->two : &model->one,.columns=size.columns,.height=size.rows};
    plan.first = least(view->state.first_row, plan.rows->count > size.rows ? plan.rows->count - size.rows : 0);
    plan.gutter = model->bare ? 2 : (two ? model->digits : 2 * model->digits + 1) + 3;
    if (two && size.columns > 2) {
        plan.left_width = (size.columns - 1) / 2;
        plan.right = plan.left_width + 1;
        plan.right_width = size.columns - plan.right;
    } else plan.left_width = size.columns;
    /* The numbers give way before the text does. */
    if (plan.gutter + 8 > plan.left_width) plan.gutter = 2;
    const uint32_t text = plan.left_width > plan.gutter ? plan.left_width - plan.gutter : 0;
    plan.column = least(view->state.first_column, model->widest > text ? model->widest - text : 0);
    return plan;
}

static Plan plan_now(const View *view)
{
    const ArgandPlacement *place = argand_tree_placement(view->node.tree, view->node);
    return plan_of(view, place ? place->surface.bounds.size : (ArgandCellSize){0});
}

/* The row of what is selected, or NONE. */
static int64_t row_of(const Rows *rows, ArgandDiffState state)
{
    if (state.section == ARGAND_DIFF_NONE) return NONE;
    /* Sections are in order. */
    uint32_t low = 0, high = rows->count;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2;
        if (rows->rows[middle].section < state.section) low = middle + 1; else high = middle;
    }
    for (uint32_t r = low; r < rows->count && rows->rows[r].section == state.section; ++r)
        if (state.line == ARGAND_DIFF_NONE ? rows->rows[r].line == ARGAND_DIFF_NONE && rows->rows[r].other == ARGAND_DIFF_NONE :
            rows->rows[r].line == state.line || rows->rows[r].other == state.line) return r;
    return NONE;
}

static bool is_heading(Row row) { return row.line == ARGAND_DIFF_NONE && row.other == ARGAND_DIFF_NONE; }

/* What a row selects: of two lines the new one, unless it is the left one that is meant. */
static ArgandDiffState chosen(ArgandDiffState state, Row row, bool left)
{
    state.section = row.section;
    state.line = left && row.line != ARGAND_DIFF_NONE ? row.line : row.other != ARGAND_DIFF_NONE ? row.other : row.line;
    return state;
}

static ArgandDiffState revealed(const View *view, ArgandDiffState state)
{
    const Plan plan = plan_now(view);
    const int64_t row = row_of(plan.rows, state);
    if (row < 0 || !plan.height) return state;
    state.first_row = least(state.first_row, plan.rows->count > plan.height ? plan.rows->count - plan.height : 0);
    if (row < state.first_row) state.first_row = (uint32_t)row;
    if (row - state.first_row >= plan.height) state.first_row = (uint32_t)row - plan.height + 1;
    return state;
}

static uint32_t file_of(const Model *model, uint32_t section)
{
    if (!model->info.files) return ARGAND_DIFF_NONE;
    for (uint32_t s = section + 1; s-- > 0;) if (section_of(model, s).kind == ARGAND_DIFF_FILE) return s;
    return ARGAND_DIFF_NONE;
}

/* Folds and unfolds, or leaves it all as it was. */
static ArgandResult fold(const ArgandAllocator *allocator, Model *model, uint32_t section, bool folded)
{
    if (model->folded[section] == folded) return ARGAND_RESULT_OK;
    model->folded[section] = folded;
    const ArgandResult result = arrange(allocator, model);
    if (result != ARGAND_RESULT_OK) model->folded[section] = !folded;
    return result;
}

static ArgandResult unfold_to(const ArgandAllocator *allocator, Model *model, ArgandDiffState state)
{
    if (state.section == ARGAND_DIFF_NONE) return ARGAND_RESULT_OK;
    const uint32_t file = file_of(model, state.section);
    ArgandResult result = file != ARGAND_DIFF_NONE && file != state.section ? fold(allocator, model, file, false) : ARGAND_RESULT_OK;
    if (result == ARGAND_RESULT_OK && state.line != ARGAND_DIFF_NONE) result = fold(allocator, model, state.section, false);
    return result;
}

/* A line that is folded away now is not selected any more: the heading over it is. */
static void leave_folded(View *view, uint32_t section)
{
    ArgandDiffState *state = &view->state;
    if (state->section == ARGAND_DIFF_NONE || row_of(&view->model.one, *state) >= 0) return;
    state->section = section;
    state->line = ARGAND_DIFF_NONE;
}

/* ---------------------------------------------------------------- how it looks */

static ArgandResult layout_of(const View *view, ArgandByteView text, uint32_t room, ArgandTextLayout **out)
{
    const ArgandTextLayoutOptions options = {.width=view->model.style.width,.ellipsis=true,.tab_stop=TAB_STOP,
        .bounds={.columns={.max=least(room, INT32_MAX),.bounded=true},.rows={.max=1,.bounded=true}},
        .wrap=ARGAND_WRAP_NONE,.base_direction=ARGAND_DIRECTION_AUTO};
    return argand_text_layout_create_borrowed(argand_control_allocator(&view->allocator), text, &options, out);
}

/* `took` may be NULL. */
static ArgandResult draw_words(const View *view, ArgandPaintContext *paint, ArgandByteView text, uint32_t x, uint32_t y, uint32_t room,
                               ArgandRgba ink, uint32_t *took)
{
    ArgandTextLayout *layout;
    if (took) *took = 0;
    if (!text.count || !room) return ARGAND_RESULT_OK;
    ArgandResult result = layout_of(view, text, room, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    if (took) *took = argand_text_layout_size(layout).columns;
    const ArgandTextPaintOptions options = {.base={.color={ink,{0}}}};
    result = argand_component_paint_text(paint, (ArgandCellPoint){(int32_t)x,(int32_t)y}, layout, &options);
    argand_text_layout_destroy(layout);
    return result;
}

/* What of a line can be seen, from a column on: tabs as spaces, and with what is marked. */
typedef struct Cut {
    char *bytes;
    ArgandTextPaintSpan *spans;
    uint32_t count, room, span_count, span_room, columns;
} Cut;

static bool cut_room(const ArgandAllocator *allocator, Cut *cut, uint32_t more)
{
    if (cut->room - cut->count < more) {
        const uint32_t next = (cut->count + more) * 2 + 256;
        char *bytes = argand_heap_resize(allocator, cut->bytes, next);
        if (!bytes) return false;
        cut->bytes = bytes;
        cut->room = next;
    }
    if (cut->span_count == cut->span_room) {
        const uint32_t next = cut->span_room * 2 + 8;
        ArgandTextPaintSpan *spans = argand_heap_resize(allocator, cut->spans, next * sizeof *spans);
        if (!spans) return false;
        cut->spans = spans;
        cut->span_room = next;
    }
    return true;
}

static ArgandResult cut_line(const View *view, uint32_t index, const ArgandDiffLine *line, uint32_t from, uint32_t width, ArgandCellStyle mark, Cut *out)
{
    const Model *model = &view->model;
    ArgandByteView text = line->text;
    /* No more than can matter of a line without an end. A character of many marks counts as some. */
    const uint64_t far = ((uint64_t)from + width) * 64 + 256;
    if (text.count > far) {
        text.count = (size_t)far;
        while (text.count && ((unsigned char)text.data[text.count] & 0xc0) == 0x80) --text.count;
    }
    ArgandGraphemeIterator each;
    ArgandResult result = argand_grapheme_iterator_init(&each, text);
    ArgandByteSpan span, marked = {SIZE_MAX,SIZE_MAX};
    uint32_t next_mark = 0;
    uint64_t column = 0;
    bool open = false;
    if (line->marks) (void)argand_diff_mark(model->diff, index, next_mark++, &marked);
    while (result == ARGAND_RESULT_OK && column < (uint64_t)from + width) {
        bool there = false;
        result = argand_grapheme_iterator_next(&each, &span, &there);
        if (result != ARGAND_RESULT_OK || !there) break;
        while (span.begin >= marked.end) {
            marked = (ArgandByteSpan){SIZE_MAX,SIZE_MAX};
            if (next_mark < line->marks) (void)argand_diff_mark(model->diff, index, next_mark++, &marked);
        }
        /* A character is marked when any of it is: a mark can begin with what is written over a letter. */
        const bool is_marked = span.end > marked.begin;
        ArgandByteView glyph = {text.data + span.begin,span.end - span.begin};
        ArgandGlyphMetrics metrics;
        result = argand_glyph_measure(glyph, model->style.width, &metrics);
        if (result != ARGAND_RESULT_OK) break;
        uint32_t columns = metrics.columns;
        bool spaces = false;
        if (metrics.presentation == ARGAND_GLYPH_TAB) { columns = model->tab_stop - (uint32_t)(column % model->tab_stop); spaces = true; }
        else if (metrics.presentation == ARGAND_GLYPH_LINE_BREAK) {
            /* A carriage return at the end says something only when it is what changed. */
            if (span.end == line->text.count && !is_marked) break;
            glyph = model->ascii ? (ArgandByteView){"?",1} : (ArgandByteView){"\xe2\x90\x8d",3};
            columns = 1;
        }
        const uint64_t begin = column;
        column += columns;
        if (column <= from && (columns || begin < from)) continue;
        /* What is cut at an edge is empty there. */
        if (begin < from || column > (uint64_t)from + width) {
            columns = (uint32_t)((column < (uint64_t)from + width ? column : (uint64_t)from + width) - (begin > from ? begin : from));
            spaces = true;
        }
        const uint32_t bytes = spaces ? columns : (uint32_t)glyph.count;
        if (!cut_room(&view->allocator, out, bytes)) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (spaces) memset(out->bytes + out->count, ' ', columns);
        else memcpy(out->bytes + out->count, glyph.data, glyph.count);
        if (is_marked && !open) out->spans[out->span_count++] = (ArgandTextPaintSpan){{out->count,out->count + bytes},{.color=mark}};
        else if (is_marked) out->spans[out->span_count - 1].source.end = out->count + bytes;
        open = is_marked;
        out->count += bytes;
        out->columns += columns;
    }
    return result;
}

static ArgandResult draw_number(const View *view, ArgandPaintContext *paint, uint32_t number, uint32_t x, uint32_t y, ArgandRgba ink)
{
    if (!number) return ARGAND_RESULT_OK;
    char out[16];
    const int count = snprintf(out, sizeof out, "%*u", (int)view->model.digits, number);
    return draw_words(view, paint, (ArgandByteView){out,(size_t)count}, x, y, (uint32_t)count, ink, NULL);
}

/* One line in `width` cells from x on. */
static ArgandResult draw_line(const View *view, ArgandPaintContext *paint, const Plan *plan, uint32_t index, uint32_t x, uint32_t y, uint32_t width, bool selected)
{
    const Model *model = &view->model;
    const ArgandDiffStyle *style = &model->style;
    if (index == ARGAND_DIFF_NONE) return ARGAND_RESULT_OK;
    const ArgandDiffLine line = line_of(model, index);
    const ArgandCellStyle colors = line.kind == ARGAND_DIFF_REMOVED ? style->removed : line.kind == ARGAND_DIFF_ADDED ? style->added : style->normal,
                          mark = line.kind == ARGAND_DIFF_REMOVED ? style->removed_mark : style->added_mark;
    const uint32_t gutter = least(plan->gutter, width), room = width - gutter;
    ArgandResult result = argand_paint_fill(paint, (ArgandCellRect){{(int32_t)x,(int32_t)y},{width,1}}, colors.background);
    const ArgandRgba ink = selected ? style->selected.foreground : style->numbers.foreground;
    if (result == ARGAND_RESULT_OK && gutter > 2) {
        result = argand_paint_fill(paint, (ArgandCellRect){{(int32_t)x,(int32_t)y},{gutter - 2,1}}, selected ? style->selected.background : style->numbers.background);
        if (plan->right) {
            if (result == ARGAND_RESULT_OK) result = draw_number(view, paint, x ? line.after : line.before, x, y, ink);
        } else {
            if (result == ARGAND_RESULT_OK) result = draw_number(view, paint, line.before, x, y, ink);
            if (result == ARGAND_RESULT_OK) result = draw_number(view, paint, line.after, x + model->digits + 1, y, ink);
        }
    } else if (result == ARGAND_RESULT_OK && selected && gutter)
        result = argand_paint_fill(paint, (ArgandCellRect){{(int32_t)x,(int32_t)y},{1,1}}, style->selected.background);
    if (result == ARGAND_RESULT_OK && line.kind != ARGAND_DIFF_SAME && gutter > 1) {
        const ArgandCellStyle sign = {gutter == 2 && selected ? style->selected.foreground : colors.foreground,{0}};
        result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)(x + gutter - 2),(int32_t)y}, (ArgandByteView){line.kind == ARGAND_DIFF_REMOVED ? "-" : "+",1}, 1, sign);
    }
    if (result != ARGAND_RESULT_OK || !room) return result;
    Cut cut = {0};
    result = cut_line(view, index, &line, plan->column, room, mark, &cut);
    if (result == ARGAND_RESULT_OK && cut.count) {
        ArgandTextLayout *layout;
        result = layout_of(view, (ArgandByteView){cut.bytes,cut.count}, room, &layout);
        if (result == ARGAND_RESULT_OK) {
            const ArgandTextPaintOptions options = {.base={.color={colors.foreground,{0}}},.spans=cut.spans,.count=cut.span_count};
            result = argand_component_paint_text(paint, (ArgandCellPoint){(int32_t)(x + gutter),(int32_t)y}, layout, &options);
            argand_text_layout_destroy(layout);
        }
    }
    argand_heap_free(&view->allocator, cut.bytes);
    argand_heap_free(&view->allocator, cut.spans);
    if (result == ARGAND_RESULT_OK && line.unended && line.kind != ARGAND_DIFF_SAME && room > cut.columns + 2)
        result = draw_words(view, paint, model->unended, x + gutter + cut.columns + 2, y, room - cut.columns - 2, style->numbers.foreground, NULL);
    return result;
}

static ArgandResult draw_heading(const View *view, ArgandPaintContext *paint, const Plan *plan, uint32_t index, uint32_t y, bool selected)
{
    const Model *model = &view->model;
    const ArgandDiffStyle *style = &model->style;
    const ArgandDiffSection section = section_of(model, index);
    const ArgandCellStyle colors = selected ? style->selected : style->heading;
    const bool folded = model->folded[index], file = section.kind == ARGAND_DIFF_FILE;
    ArgandResult result = argand_paint_fill(paint, (ArgandCellRect){{0,(int32_t)y},{plan->columns,1}}, colors.background);
    const ArgandByteView sign = model->ascii ? (ArgandByteView){folded ? ">" : "v",1} : (ArgandByteView){folded ? "\xe2\x96\xb8" : "\xe2\x96\xbe",3};
    if (result == ARGAND_RESULT_OK) result = argand_paint_glyph(paint, (ArgandCellPoint){0,(int32_t)y}, sign, 1, (ArgandCellStyle){colors.foreground,{0}});
    if (plan->columns < 4) return result;
    uint32_t room = plan->columns - 2, x = 2, took = 0;
    if (section.removed + section.added) {
        char out[32];
        const int count = snprintf(out, sizeof out, "-%u +%u", section.removed, section.added);
        if (room > (uint32_t)count + 4) {
            room -= (uint32_t)count + 2;
            if (result == ARGAND_RESULT_OK)
                result = draw_words(view, paint, (ArgandByteView){out,(size_t)count}, plan->columns - (uint32_t)count - 1, y, (uint32_t)count, colors.foreground, NULL);
        }
    }
    if (!file) {
        char out[16];
        const int count = snprintf(out, sizeof out, "%u", section.kind == ARGAND_DIFF_UNCHANGED ? section.count : most(section.after, 1));
        if (result == ARGAND_RESULT_OK) result = draw_words(view, paint, (ArgandByteView){out,(size_t)count}, x, y, room, colors.foreground, &took);
        took += took != 0;
        x += took;
        room -= least(took, room);
    }
    if (result == ARGAND_RESULT_OK && file) result = argand_paint_letters(paint, ARGAND_LETTERS_BOLD);
    if (result == ARGAND_RESULT_OK)
        result = draw_words(view, paint, section.kind == ARGAND_DIFF_UNCHANGED ? model->unchanged : section.title, x, y, room, colors.foreground, &took);
    if (file) {
        const ArgandResult plain = argand_paint_letters(paint, 0);
        if (result == ARGAND_RESULT_OK) result = plain;
    }
    if (result == ARGAND_RESULT_OK && section.old_title.count && room > took + 6) {
        const ArgandByteView from = model->ascii ? (ArgandByteView){"<-",2} : (ArgandByteView){"\xe2\x86\x90",3};
        x += took + 1;
        room -= took + 1;
        result = draw_words(view, paint, from, x, y, room, colors.foreground, &took);
        if (result == ARGAND_RESULT_OK) result = draw_words(view, paint, section.old_title, x + took + 1, y, room - took - 1, colors.foreground, NULL);
    }
    return result;
}

static ArgandResult paint_view(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const View *view = value;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    const Plan plan = plan_of(view, size);
    const ArgandDiffStyle *style = &view->model.style;
    const int64_t chosen_row = row_of(plan.rows, view->state);
    ArgandResult result = argand_paint_fill(paint, (ArgandCellRect){{0,0},size}, style->normal.background);
    for (uint32_t y = 0; result == ARGAND_RESULT_OK && y < size.rows && plan.first + y < plan.rows->count; ++y) {
        const Row row = plan.rows->rows[plan.first + y];
        const bool selected = chosen_row == (int64_t)plan.first + y;
        if (is_heading(row)) { result = draw_heading(view, paint, &plan, row.section, y, selected); continue; }
        result = draw_line(view, paint, &plan, row.line, 0, y, plan.left_width, selected);
        if (result != ARGAND_RESULT_OK || !plan.right) continue;
        result = draw_line(view, paint, &plan, row.other, plan.right, y, plan.right_width, selected);
        if (result == ARGAND_RESULT_OK)
            result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)plan.right - 1,(int32_t)y},
                                        view->model.ascii ? (ArgandByteView){"|",1} : (ArgandByteView){"\xe2\x94\x82",3}, 1, (ArgandCellStyle){style->numbers.foreground,{0}});
    }
    return result;
}

/* A line of one side: its text, and as its value whether it was taken out or put in. */
static ArgandResult tell_line(const View *view, ReadingContext *context, uint32_t index, uint32_t x, uint32_t y, uint32_t width, bool selected)
{
    if (index == ARGAND_DIFF_NONE) return ARGAND_RESULT_OK;
    const ArgandDiffLine line = line_of(&view->model, index);
    ArgandByteView text = line.text;
    if (text.count && text.data[text.count - 1] == '\r') --text.count;
    return argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_TEXT, .name = text, .state = selected ? ARGAND_READING_SELECTED : 0,
        .value = line.kind == ARGAND_DIFF_SAME ? (ArgandByteView){0} : (ArgandByteView){line.kind == ARGAND_DIFF_REMOVED ? "-" : "+",1},
        .bounds = {{(int32_t)x,(int32_t)y},{width,1}}});
}

/* The rows that show; the lines of a section stand in it, and the sections of a file in the file. */
static ArgandResult describe_view(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const View *view = value;
    const Model *model = &view->model;
    ArgandResult result = argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_GROUP});
    if (!size.columns || !size.rows) return result;
    argand_reading_in(context);
    const Plan plan = plan_of(view, size);
    const int64_t chosen_row = row_of(plan.rows, view->state);
    bool in_file = false;
    uint32_t inside = ARGAND_DIFF_NONE;   /* The section with a heading that is open. */
    for (uint32_t y = 0; result == ARGAND_RESULT_OK && y < size.rows && plan.first + y < plan.rows->count; ++y) {
        const Row row = plan.rows->rows[plan.first + y];
        const bool selected = chosen_row == (int64_t)plan.first + y;
        if (inside != ARGAND_DIFF_NONE && inside != row.section) {
            argand_reading_out(context);
            inside = ARGAND_DIFF_NONE;
        }
        if (!is_heading(row)) {
            result = tell_line(view, context, row.line, 0, y, plan.right ? plan.left_width : size.columns, selected && (!plan.right || view->state.line == row.line));
            if (result == ARGAND_RESULT_OK && plan.right && row.other != row.line)
                result = tell_line(view, context, row.other, plan.right, y, plan.right_width, selected && view->state.line == row.other);
            continue;
        }
        const bool file = section_of(model, row.section).kind == ARGAND_DIFF_FILE;
        if (file && in_file) argand_reading_out(context);
        ReadingPart part = {.role = ARGAND_ROLE_SECTION, .bounds = {{0,(int32_t)y},{size.columns,1}},
                            .state = (model->folded[row.section] ? ARGAND_READING_COLLAPSED : ARGAND_READING_EXPANDED) | (selected ? ARGAND_READING_SELECTED : 0)};
        result = argand_reading_shown(context, (ArgandCellRect){{2,(int32_t)y},{size.columns > 2 ? size.columns - 2 : 0,1}}, &part.name);
        if (result == ARGAND_RESULT_OK) result = argand_reading_say(context, &part);
        argand_reading_in(context);
        if (!file) inside = row.section;
        in_file |= file;
    }
    if (inside != ARGAND_DIFF_NONE) argand_reading_out(context);
    if (in_file) argand_reading_out(context);
    argand_reading_out(context);
    return result;
}

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Model *model = &((const View *)value)->model;
    const uint32_t rows = model->preferred ? model->preferred : least(most(model->layout == ARGAND_DIFF_SIDE_BY_SIDE ? model->two.count : model->one.count, 1), SHOWN);
    const bool two = model->layout != ARGAND_DIFF_ONE_COLUMN;
    const uint32_t text = most(least(model->widest, 100), 20) + model->digits + 4;
    *out = argand_control_fit((ArgandCellSize){two ? 2 * text + 1 : text + model->digits + 1,least(rows, INT32_MAX)}, bounds);
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- the sources */

static ArgandInvalidation as_high(const View *view) { return view->model.preferred ? ARGAND_INVALIDATE_PAINT : ARGAND_INVALIDATE_LAYOUT; }

static void source_changed(ArgandRowUser *user, const ArgandRowChange *change)
{
    View *view = ((Side *)((char *)user - offsetof(Side, user)))->view;
    if (change->gone) view->model.sources[user == &view->sides[1].user] = NULL;
    /* Its rows are gone as well, and that is another text: an empty one. */
    if (change->gone) {
        Model *model = &view->model;
        const bool second = user == &view->sides[1].user;
        *(second ? &model->after_count : &model->before_count) = 0;
    }
    view->reread = true;
    ((ArgandTree *)view->node.tree)->nodes[view->node.slot].updated = false;
}

/* As it is now, compared again. */
static ArgandResult reread(View *view)
{
    const ArgandAllocator *allocator = &view->allocator;
    const Model *was = &view->model;
    Model model = *was;
    model.diff = NULL;
    model.folded = NULL;
    model.one = model.two = (Rows){0};
    model.before = model.after = NULL;
    ArgandResult result = copy_text(allocator, was, (ArgandByteView){was->before,was->before_count}, was->sources[0], &model.before, &model.before_count);
    if (result == ARGAND_RESULT_OK) result = copy_text(allocator, was, (ArgandByteView){was->after,was->after_count}, was->sources[1], &model.after, &model.after_count);
    if (result == ARGAND_RESULT_OK) result = compare(allocator, &model, (ArgandByteView){0}, was);
    if (result != ARGAND_RESULT_OK) {
        model.words = NULL;
        drop_model(allocator, &model);
        return result;
    }
    view->state = moved(was, &model, view->state);
    view->model.words = NULL;
    drop_model(allocator, &view->model);
    view->model = model;
    return ARGAND_RESULT_OK;
}

static ArgandResult update_view(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    (void)info;
    (void)reply;
    View *view = value;
    if (!view->reread) return ARGAND_RESULT_OK;
    const ArgandResult result = reread(view);
    if (result != ARGAND_RESULT_OK) return result;
    view->reread = false;
    argand_tree_dirty_node((ArgandTree *)view->node.tree, view->node.slot, as_high(view));
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- what a person does */

static ArgandResult emit(ArgandEventContext *context, ArgandDiffEventKind kind, uint32_t section, uint32_t line, uint32_t row, uint32_t column)
{
    const uint64_t values[] = {kind,section,line,row,column};
    ArgandIntentField fields[5];
    for (uint32_t i = 0; i < 5; ++i) fields[i] = (ArgandIntentField){i + 1,{.kind=ARGAND_VALUE_U64,.as.u64=values[i]}};
    return argand_event_emit_fields(context, ARGAND_INTENT_DIFF, fields, 5);
}

static ArgandResult select_row(View *view, ArgandEventContext *context, ArgandEventReply *reply, uint32_t row, bool left)
{
    const Plan plan = plan_now(view);
    ArgandDiffState state = chosen(view->state, plan.rows->rows[row], left);
    reply->consume = true;
    if (state.section == view->state.section && state.line == view->state.line) return ARGAND_RESULT_OK;
    state = revealed(view, state);
    ArgandResult result = emit(context, ARGAND_DIFF_SELECTED, state.section, state.line, 0, 0);
    if (result == ARGAND_RESULT_OK && state.first_row != plan.first) result = emit(context, ARGAND_DIFF_SCROLLED, ARGAND_DIFF_NONE, ARGAND_DIFF_NONE, state.first_row, plan.column);
    if (result != ARGAND_RESULT_OK) return result;
    view->state = state;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult scroll(View *view, ArgandEventContext *context, ArgandEventReply *reply, int64_t rows, int64_t columns)
{
    const Plan plan = plan_now(view);
    const uint32_t text = plan.left_width > plan.gutter ? plan.left_width - plan.gutter : 0;
    const int64_t last_row = plan.rows->count > plan.height ? plan.rows->count - plan.height : 0, last_column = view->model.widest > text ? view->model.widest - text : 0;
    int64_t row = plan.first + rows, column = plan.column + columns;
    row = row < 0 ? 0 : row > last_row ? last_row : row;
    column = column < 0 ? 0 : column > last_column ? last_column : column;
    if (row == plan.first && column == plan.column) return ARGAND_RESULT_OK;       /* What is around it may have use for it. */
    reply->consume = true;
    const ArgandResult result = emit(context, ARGAND_DIFF_SCROLLED, ARGAND_DIFF_NONE, ARGAND_DIFF_NONE, (uint32_t)row, (uint32_t)column);
    if (result != ARGAND_RESULT_OK) return result;
    view->state.first_row = (uint32_t)row;
    view->state.first_column = (uint32_t)column;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult fold_by_hand(View *view, ArgandEventContext *context, ArgandEventReply *reply, uint32_t section, bool folded)
{
    reply->consume = true;
    if (view->model.folded[section] == folded) return ARGAND_RESULT_OK;
    ArgandResult result = emit(context, folded ? ARGAND_DIFF_FOLDED : ARGAND_DIFF_UNFOLDED, section, ARGAND_DIFF_NONE, 0, 0);
    if (result == ARGAND_RESULT_OK) result = fold(&view->allocator, &view->model, section, folded);
    if (result != ARGAND_RESULT_OK) return result;
    leave_folded(view, section);
    reply->invalidate = as_high(view);
    return ARGAND_RESULT_OK;
}

static ArgandResult act(View *view, ArgandEventContext *context, ArgandEventReply *reply)
{
    const ArgandDiffState state = view->state;
    if (state.section == ARGAND_DIFF_NONE) return ARGAND_RESULT_OK;
    reply->consume = true;
    if (state.line == ARGAND_DIFF_NONE) return fold_by_hand(view, context, reply, state.section, !view->model.folded[state.section]);
    return emit(context, ARGAND_DIFF_ACTIVATED, state.section, state.line, 0, 0);
}

/* Whether the left line is the one that is selected, so that it stays with its side. */
static bool on_left(const View *view, const Plan *plan)
{
    const int64_t row = row_of(plan->rows, view->state);
    return row >= 0 && view->state.line != ARGAND_DIFF_NONE && plan->rows->rows[row].line == view->state.line && plan->rows->rows[row].other != view->state.line;
}

static ArgandResult key_view(View *view, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const uint32_t key = argand_control_key(event, true);
    const Plan plan = plan_now(view);
    const int64_t at = row_of(plan.rows, view->state), last = (int64_t)plan.rows->count - 1, page = most(plan.height, 2) - 1;
    const bool heading = at >= 0 && is_heading(plan.rows->rows[at]);
    int64_t to;
    if (!plan.rows->count) return ARGAND_RESULT_OK;
    switch (key) {
    case ARGAND_KEY_UP: to = at < 0 ? plan.first : at - 1; break;
    case ARGAND_KEY_DOWN: to = at < 0 ? plan.first : at + 1; break;
    case ARGAND_KEY_PAGE_UP: to = (at < 0 ? plan.first : at) - page; break;
    case ARGAND_KEY_PAGE_DOWN: to = (at < 0 ? plan.first : at) + page; break;
    case ARGAND_KEY_HOME: to = 0; break;
    case ARGAND_KEY_END: to = last; break;
    case ARGAND_KEY_LEFT: case ARGAND_KEY_RIGHT:
        if (heading) return fold_by_hand(view, context, reply, view->state.section, key == ARGAND_KEY_LEFT);
        return scroll(view, context, reply, 0, key == ARGAND_KEY_LEFT ? -SIDEWAYS : SIDEWAYS);
    case ARGAND_KEY_ENTER: case ' ':
        return event->data.key.state == ARGAND_KEY_PRESS ? act(view, context, reply) : ARGAND_RESULT_OK;
    default: return ARGAND_RESULT_OK;
    }
    return select_row(view, context, reply, (uint32_t)(to < 0 ? 0 : to > last ? last : to), on_left(view, &plan));
}

static bool changed_row(const Model *model, Row row)
{
    return !is_heading(row) && line_of(model, row.line != ARGAND_DIFF_NONE ? row.line : row.other).kind != ARGAND_DIFF_SAME;
}

/* The first row of the next change, or of the one before. */
static ArgandResult next_change(View *view, ArgandEventContext *context, ArgandEventReply *reply, bool back)
{
    const Plan plan = plan_now(view);
    const Row *rows = plan.rows->rows;
    const int64_t count = plan.rows->count, at = row_of(plan.rows, view->state);
    int64_t to = at;
    reply->consume = true;
    if (back) {
        for (to = at < 0 ? count : at; --to >= 0;)
            if (changed_row(&view->model, rows[to]) && (!to || !changed_row(&view->model, rows[to - 1]))) break;
    } else {
        for (to = at + 1; to < count; ++to)
            if (changed_row(&view->model, rows[to]) && (!to || !changed_row(&view->model, rows[to - 1]))) break;
    }
    return to < 0 || to >= count ? ARGAND_RESULT_OK : select_row(view, context, reply, (uint32_t)to, false);
}

static ArgandResult point_view(View *view, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const Plan plan = plan_now(view);
    ArgandCellPoint at;
    const bool there = event->kind != ARGAND_EVENT_POINTER_CANCEL && event->data.pointer.has_position && argand_event_local_position(context, &at) &&
                       at.y >= 0 && (uint32_t)at.y < plan.height && plan.first + (uint32_t)at.y < plan.rows->count;
    const uint32_t row = there ? plan.first + (uint32_t)at.y : ARGAND_DIFF_NONE;
    const bool right = there && plan.right && at.x >= (int32_t)plan.right;
    const bool clicked = argand_control_press(view->node, &view->press, event, reply);
    if (reply->capture == ARGAND_CAPTURE_TAKE) reply->yield = ARGAND_PRESS_YIELDS;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && view->press.tracking) {
        view->pressed = row;
        view->pressed_right = right;
    }
    if (!clicked || !there || row != view->pressed || right != view->pressed_right) return ARGAND_RESULT_OK;
    const Row meant = plan.rows->rows[row];
    /* Beside a line that is not on this side there is nothing. */
    if (plan.right && !is_heading(meant) && (right ? meant.other : meant.line) == ARGAND_DIFF_NONE) return ARGAND_RESULT_OK;
    const ArgandResult result = select_row(view, context, reply, row, !right);
    return result == ARGAND_RESULT_OK ? act(view, context, reply) : result;
}

static ArgandResult event_view(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    View *view = value;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    switch (event->kind) {
    case ARGAND_EVENT_KEY: return key_view(view, context, event, reply);
    case ARGAND_EVENT_TEXT:
        if (event->data.text.count != 1 || (*event->data.text.data != 'n' && *event->data.text.data != 'p')) return ARGAND_RESULT_OK;
        return next_change(view, context, reply, *event->data.text.data == 'p');
    case ARGAND_EVENT_WHEEL: {
        const ArgandWheelInput *wheel = &event->data.wheel;
        if (wheel->cells) return scroll(view, context, reply, wheel->dy, wheel->dx);
        const bool turned = !wheel->dx && wheel->modifiers & ARGAND_MOD_SHIFT;
        return scroll(view, context, reply, turned ? 0 : wheel->dy, (int64_t)(turned ? wheel->dy : wheel->dx) * SIDEWAYS);
    }
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP: case ARGAND_EVENT_POINTER_CANCEL:
        return point_view(view, context, event, reply);
    default: return ARGAND_RESULT_OK;
    }
}

static void dispose(void *value)
{
    View *view = value;
    const ArgandAllocator allocator = view->allocator;
    argand_row_source_detach(&view->sides[0].user);
    argand_row_source_detach(&view->sides[1].user);
    drop_model(&allocator, &view->model);
    argand_release(&allocator, view, sizeof *view, ARGAND_ALIGNMENT(View));
}

static const ArgandComponentOps view_ops = {
    .measure=measure, .layout=argand_control_leaf, .paint=paint_view, .event=event_view, .update=update_view, .dispose=dispose,
};

/* ---------------------------------------------------------------- the calls */

static ArgandResult selected_read(const void *value, ArgandValue *out)
{
    const uint32_t line = ((const View *)value)->state.line;
    *out = (ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=line == ARGAND_DIFF_NONE ? UINT64_MAX : line};
    return ARGAND_RESULT_OK;
}

/* The section a line is in, if it can be seen. */
static uint32_t shown_in(const Model *model, uint64_t line)
{
    for (uint32_t r = 0; r < model->one.count; ++r) if (model->one.rows[r].line == line) return model->one.rows[r].section;
    return ARGAND_DIFF_NONE;
}

static ArgandResult selected_prepare(const void *value, ArgandValue line, void **prepared)
{
    (void)prepared;
    if (line.as.u64 == UINT64_MAX) return ARGAND_RESULT_OK;
    return line.as.u64 < ARGAND_DIFF_NONE && shown_in(&((const View *)value)->model, line.as.u64) != ARGAND_DIFF_NONE ? ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

static void selected_finish(void *value, ArgandValue line, void *prepared, bool commit)
{
    (void)prepared;
    if (!commit) return;
    View *view = value;
    ArgandDiffState state = view->state;
    state.line = line.as.u64 == UINT64_MAX ? ARGAND_DIFF_NONE : (uint32_t)line.as.u64;
    state.section = state.line == ARGAND_DIFF_NONE ? ARGAND_DIFF_NONE : shown_in(&view->model, state.line);
    view->state = revealed(view, state);
}

static const ArgandPropertyDescriptor properties[] = {
    {ARGAND_PROPERTY_SELECTED,ARGAND_VALUE_U64,ARGAND_INVALIDATE_PAINT,selected_read,selected_prepare,selected_finish},
};

static void attach(View *view)
{
    for (unsigned i = 0; i < 2; ++i) {
        view->sides[i].view = view;
        view->sides[i].user.tree = view->node.tree;
        view->sides[i].user.change = source_changed;
        if (view->model.sources[i]) argand_row_source_attach(view->model.sources[i], &view->sides[i].user);
    }
}

ArgandResult argand_diff_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandDiffViewOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    View *view = argand_allocate(&tree->allocator, sizeof *view, ARGAND_ALIGNMENT(View));
    if (view) {
        *view = (View){.allocator=tree->allocator,.state={ARGAND_DIFF_NONE,ARGAND_DIFF_NONE,0,0}};
        result = make_model(&view->allocator, options, NULL, &view->state, &view->model);
        if (result != ARGAND_RESULT_OK) dispose(view);
    } else result = ARGAND_RESULT_ALLOCATION_FAILED;
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_tree_mount(tree, parent, &view_ops, view, mount, &view->node);
    if (result == ARGAND_RESULT_OK) {
        ArgandNode *node = &tree->nodes[view->node.slot];
        node->closed = true;
        node->updated = true;      /* There is nothing to do until a source changes. */
        node->updated_at = tree->watermark;
        attach(view);
        argand_tree_describes(tree, view->node, describe_view);
        argand_property_stock_table(tree, view->node, properties, sizeof properties / sizeof properties[0]);
        *out = view->node;
    } else {
        tree->busy = true;
        dispose(view);
        tree->busy = false;
    }
    return result;
}

static ArgandResult find(const ArgandTree *tree, ArgandNodeId node, View **out)
{
    void *value;
    const ArgandResult result = argand_control_lookup(tree, node, &view_ops, &value);
    if (result == ARGAND_RESULT_OK) *out = value;
    return result;
}

static ArgandResult find_free(ArgandTree *tree, ArgandNodeId node, View **out)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    return tree->busy ? ARGAND_RESULT_WRONG_PHASE : find(tree, node, out);
}

ArgandResult argand_diff_view_configure(ArgandTree *tree, ArgandNodeId node, const ArgandDiffViewOptions *options)
{
    View *view;
    ArgandResult result = find_free(tree, node, &view);
    if (result != ARGAND_RESULT_OK) return result;
    Model model;
    ArgandDiffState state = view->state;
    tree->busy = true;
    result = make_model(&view->allocator, options, &view->model, &state, &model);
    if (result == ARGAND_RESULT_OK) {
        argand_row_source_detach(&view->sides[0].user);
        argand_row_source_detach(&view->sides[1].user);
        drop_model(&view->allocator, &view->model);
        view->model = model;
        view->state = state;
        view->reread = false;
        view->pressed = ARGAND_DIFF_NONE;       /* A press on what was there is no click on what is there now. */
        attach(view);
        argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_LAYOUT);
    }
    tree->busy = false;
    return result;
}

ArgandResult argand_diff_view_set(ArgandTree *tree, ArgandNodeId node, ArgandDiffState state)
{
    View *view;
    ArgandResult result = find_free(tree, node, &view);
    if (result != ARGAND_RESULT_OK) return result;
    state = with_section(&view->model, state);
    if (!state_there(&view->model, state)) return ARGAND_RESULT_OUT_OF_RANGE;
    tree->busy = true;
    const uint32_t rows = view->model.one.count;
    result = unfold_to(&view->allocator, &view->model, state);
    if (result == ARGAND_RESULT_OK) view->state = state.section != view->state.section || state.line != view->state.line ? revealed(view, state) : state;
    argand_tree_dirty_stock(tree, node.slot, rows != view->model.one.count ? as_high(view) : ARGAND_INVALIDATE_PAINT);
    tree->busy = false;
    return result;
}

ArgandResult argand_diff_view_fold(ArgandTree *tree, ArgandNodeId node, uint32_t section, bool folded)
{
    View *view;
    ArgandResult result = find_free(tree, node, &view);
    if (result != ARGAND_RESULT_OK) return result;
    Model *model = &view->model;
    const bool all = section == ARGAND_DIFF_NONE;
    if (!all && section >= model->info.sections) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!all && !has_heading(model, section_of(model, section).kind)) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    if (!all) result = fold(&view->allocator, model, section, folded);
    else {
        bool *before = argand_heap_alloc(&view->allocator, (size_t)model->info.sections + 1);
        if (before) {
            memcpy(before, model->folded, model->info.sections);
            for (uint32_t s = 0; s < model->info.sections; ++s) if (has_heading(model, section_of(model, s).kind)) model->folded[s] = folded;
            result = arrange(&view->allocator, model);
            if (result != ARGAND_RESULT_OK) memcpy(model->folded, before, model->info.sections);
            argand_heap_free(&view->allocator, before);
        } else result = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (result == ARGAND_RESULT_OK) {
        if (view->state.section != ARGAND_DIFF_NONE) {
            const uint32_t file = file_of(model, view->state.section);
            leave_folded(view, file != ARGAND_DIFF_NONE && model->folded[file] ? file : view->state.section);
        }
        argand_tree_dirty_stock(tree, node.slot, as_high(view));
    }
    tree->busy = false;
    return result;
}

ArgandResult argand_diff_view_folded(const ArgandTree *tree, ArgandNodeId node, uint32_t section, bool *out)
{
    View *view;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = find(tree, node, &view);
    if (result != ARGAND_RESULT_OK) return result;
    if (section >= view->model.info.sections) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = view->model.folded[section];
    return ARGAND_RESULT_OK;
}

ArgandResult argand_diff_view_shown(const ArgandTree *tree, ArgandNodeId node, ArgandDiffShown *out)
{
    View *view;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = find(tree, node, &view);
    if (result != ARGAND_RESULT_OK) return result;
    const Plan plan = plan_now(view);
    *out = (ArgandDiffShown){view->state,view->model.info,plan.rows->count,least(plan.height, plan.rows->count),view->model.widest,plan.right != 0};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_diff_view_diff(const ArgandTree *tree, ArgandNodeId node, const ArgandDiff **out)
{
    View *view;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = find(tree, node, &view);
    if (result == ARGAND_RESULT_OK) *out = view->model.diff;
    return result;
}

ArgandResult argand_diff_event_decode(ArgandEventIntentView intent, ArgandDiffEvent *out)
{
    if (!out || intent.intent.kind != ARGAND_INTENT_DIFF || intent.payload_kind != ARGAND_INTENT_FIELDS || !intent.fields || intent.field_count != 5)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    uint64_t values[5];
    for (unsigned i = 0; i < 5; ++i) {
        values[i] = intent.fields[i].value.as.u64;
        if (intent.fields[i].id != i + 1 || intent.fields[i].value.kind != ARGAND_VALUE_U64 || values[i] > UINT32_MAX) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (values[0] > ARGAND_DIFF_SCROLLED || (values[1] == ARGAND_DIFF_NONE) != (values[0] == ARGAND_DIFF_SCROLLED) ||
        (values[0] == ARGAND_DIFF_ACTIVATED && values[2] == ARGAND_DIFF_NONE)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandDiffEvent){(ArgandDiffEventKind)values[0],(uint32_t)values[1],(uint32_t)values[2],(uint32_t)values[3],(uint32_t)values[4]};
    return ARGAND_RESULT_OK;
}
