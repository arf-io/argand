#include <argand/lanes.h>

#include "argand_math.h"
#include "controls_internal.h"
#include "heap_internal.h"
#include "property_internal.h"
#include "rows_internal.h"
#include "table_cells.h"
#include "reading_internal.h"

#include <float.h>
#include <stdio.h>

enum { LANES = 1024, MARKS = 65536, STACK = 16, LABEL = 1024, READ = 1024 };
enum { WHEN = 3 * ARGAND_TIME_BYTES + 32 };   /* The bytes of two times and how long it is between them. */

typedef struct Lane {
    ArgandByteView name;
    ArgandRgba ink;
    uint32_t first, lines;         /* Its lines among those of all lanes. */
    uint32_t begin, end;           /* Its marks, in the order below. */
} Lane;

typedef struct Mark {
    double start, end;             /* An open one ends where it starts, as far as `end` is concerned. */
    ArgandByteView label;
    ArgandRgba ground, ink;
    uint32_t lane, line, name;     /* Name: its index among the given ones. */
    bool open;
} Mark;

/* The marks in the order of their lanes and then of time, and where the one of each name is in that order. */
typedef struct Content {
    Lane *lanes;
    Mark *marks;
    uint32_t *places;              /* ARGAND_LANES_NONE for a row that is not shown. */
    char *bytes;                   /* Of all names and labels. */
    uint32_t lane_count, mark_count, names, base, lines;   /* Base: the name of the first one. */
    double first, last;
} Content;

typedef struct Model {
    Content content;
    ArgandLane *given;             /* The lanes as they were given, for when the source is read again. */
    uint32_t given_count, stack, name_columns, name_width, preferred;
    ArgandRowSource *source;
    double first, last;
    ArgandLanesStyle style;
    bool time, follow, bare, detail, ascii;
} Model;

typedef enum Hold { FREE, PRESSED, PANNING, CURSOR } Hold;

typedef struct Lanes {
    ArgandAllocator allocator;
    ArgandNodeId node;
    Model model;
    ArgandLanesState state;
    ArgandRowUser user;
    bool reread;                   /* The source changed. */
    uint32_t pointed;
    Hold hold;
    ArgandPointerId pointer;
    int32_t held_x;
    double held_start, held_end;
    uint32_t held_mark;
} Lanes;

ARGAND_DECLARE_ALIGNMENT(Lanes);

static const ArgandComponentOps lanes_ops;

static uint32_t least(uint32_t a, uint32_t b) { return a < b ? a : b; }
static uint32_t most(uint32_t a, uint32_t b) { return a > b ? a : b; }
static bool finite_number(double x) { return x >= -DBL_MAX && x <= DBL_MAX; }

/* ---------------------------------------------------------------- what is in the lanes */

static void drop_content(const ArgandAllocator *allocator, Content *content)
{
    argand_heap_free(allocator, content->lanes);
    argand_heap_free(allocator, content->marks);
    argand_heap_free(allocator, content->places);
    argand_heap_free(allocator, content->bytes);
    *content = (Content){0};
}

static void drop_model(const ArgandAllocator *allocator, Model *model)
{
    drop_content(allocator, &model->content);
    argand_heap_free(allocator, model->given);
    *model = (Model){0};
}

static int in_time(const void *left, const void *right)
{
    const Mark *a = left, *b = right;
    if (a->lane != b->lane) return a->lane < b->lane ? -1 : 1;
    if (a->start != b->start) return a->start < b->start ? -1 : 1;
    return a->name < b->name ? -1 : a->name > b->name;
}

/* Marks are given in any order: put them in theirs, find each one's line, and how far they reach. */
static void arrange(Content *content, uint32_t stack, double first, double last)
{
    if (content->mark_count) qsort(content->marks, content->mark_count, sizeof *content->marks, in_time);
    for (uint32_t i = 0; i < content->names; ++i) content->places[i] = ARGAND_LANES_NONE;
    const bool given = first != last;
    double low = DBL_MAX, high = -DBL_MAX;
    uint32_t at = 0;
    content->lines = 0;
    for (uint32_t l = 0; l < content->lane_count; ++l) {
        Lane *lane = &content->lanes[l];
        double ends[STACK];
        uint32_t used = 0;
        lane->begin = at;
        lane->first = content->lines;
        for (; at < content->mark_count && content->marks[at].lane == l; ++at) {
            Mark *mark = &content->marks[at];
            content->places[mark->name - content->base] = at;
            if (mark->start < low) low = mark->start;
            if (mark->end > high) high = mark->end;
            uint32_t line = 0;
            while (line < used && ends[line] > mark->start) ++line;
            if (line == used && used < stack) ++used;
            if (line == used) line = used - 1;            /* No line is left: in front of the last one. */
            else ends[line] = mark->open ? DBL_MAX : mark->end;
            mark->line = line;
        }
        lane->end = at;
        lane->lines = most(used, 1);
        content->lines += lane->lines;
    }
    if (low > high) low = high = given ? first : 0;
    if (given && first < low) low = first;
    if (given && last > high) high = last;
    if (!(high > low)) {
        /* One moment, or nothing at all. */
        const double room = low < 0 ? -low : low;
        high = low + (room > 1e9 ? room * 1e-9 : 1);
    }
    content->first = low;
    content->last = high;
}

static bool one_line(ArgandByteView text)
{
    if ((!text.data && text.count) || text.count > LABEL || (text.count && argand_utf8_validate(text, NULL) != ARGAND_RESULT_OK)) return false;
    for (size_t i = 0; i < text.count; ++i) if ((unsigned char)text.data[i] < ' ' || text.data[i] == 127) return false;
    return true;
}

static ArgandByteView keep(char **to, ArgandByteView text)
{
    if (!text.count) return (ArgandByteView){0};
    memcpy(*to, text.data, text.count);
    *to += text.count;
    return (ArgandByteView){*to - text.count, text.count};
}

static ArgandResult room_for(const ArgandAllocator *allocator, Content *out, size_t lanes, size_t marks, size_t bytes)
{
    out->lanes = argand_heap_alloc(allocator, (lanes ? lanes : 1) * sizeof *out->lanes);
    out->marks = argand_heap_alloc(allocator, (marks ? marks : 1) * sizeof *out->marks);
    out->places = argand_heap_alloc(allocator, (marks ? marks : 1) * sizeof *out->places);
    out->bytes = argand_heap_alloc(allocator, bytes ? bytes : 1);
    return out->lanes && out->marks && out->places && out->bytes ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static ArgandResult copy_marks(const ArgandAllocator *allocator, const Model *model, const ArgandLaneMark *marks, uint32_t count, Content *out)
{
    size_t bytes = 0;
    for (uint32_t i = 0; i < model->given_count; ++i) bytes += model->given[i].name.count;
    for (uint32_t i = 0; i < count; ++i) {
        const ArgandLaneMark *mark = &marks[i];
        if (mark->lane >= model->given_count) return ARGAND_RESULT_OUT_OF_RANGE;
        if (!finite_number(mark->start) || (!mark->open && !(finite_number(mark->end) && mark->end >= mark->start)) || !one_line(mark->label))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        bytes += mark->label.count;
    }
    const ArgandResult result = room_for(allocator, out, model->given_count, count, bytes);
    if (result != ARGAND_RESULT_OK) return result;
    char *to = out->bytes;
    for (uint32_t i = 0; i < model->given_count; ++i) out->lanes[i] = (Lane){.name=keep(&to, model->given[i].name),.ink=model->given[i].ink};
    for (uint32_t i = 0; i < count; ++i)
        out->marks[i] = (Mark){marks[i].start,marks[i].open ? marks[i].start : marks[i].end,keep(&to, marks[i].label),
                               marks[i].ground,marks[i].ink,marks[i].lane,0,i,marks[i].open};
    out->lane_count = model->given_count;
    out->mark_count = out->names = count;
    return ARGAND_RESULT_OK;
}

/* A number in a cell. */
static bool number_in(ArgandByteView text, double *out)
{
    const ArgandRank rank = argand_rank(text, 0, (ArgandRankBy){.numeric=true});
    if (!rank.number) return false;
    *out = argand_rank_value(&rank);
    return true;
}

/* The lane of this name, a new one if need be, or ARGAND_LANES_NONE when there are too many. */
static uint32_t lane_of(const ArgandAllocator *allocator, Content *content, ArgandByteView name, uint32_t near, size_t *room)
{
    /* A row is mostly of the same lane as one before it. */
    if (near < content->lane_count && argand_bytes_same(content->lanes[near].name, name)) return near;
    for (uint32_t i = 0; i < content->lane_count; ++i) if (argand_bytes_same(content->lanes[i].name, name)) return i;
    if (content->lane_count == LANES) return ARGAND_LANES_NONE;
    if (content->lane_count == *room) {
        const size_t more = *room * 2 < LANES ? *room * 2 : LANES;
        Lane *lanes = argand_heap_alloc(allocator, more * sizeof *lanes);
        if (!lanes) return ARGAND_LANES_NONE - 1;
        memcpy(lanes, content->lanes, *room * sizeof *lanes);
        argand_heap_free(allocator, content->lanes);
        content->lanes = lanes;
        *room = more;
    }
    content->lanes[content->lane_count] = (Lane){.name=name};
    return content->lane_count++;
}

typedef struct Text { char *data; size_t count, room; } Text;

/* Bytes that may move: a view of them holds their place until all are there. */
static bool add_text(const ArgandAllocator *allocator, Text *all, ArgandByteView text, size_t *at)
{
    if (all->room - all->count < text.count) {
        const size_t more = (all->count + text.count) * 2 + 256;
        char *data = argand_heap_alloc(allocator, more);
        if (!data) return false;
        if (all->count) memcpy(data, all->data, all->count);
        argand_heap_free(allocator, all->data);
        all->data = data;
        all->room = more;
    }
    *at = all->count;
    if (text.count) memcpy(all->data + all->count, text.data, text.count);
    all->count += text.count;
    return true;
}

static ArgandResult read_marks(const ArgandAllocator *allocator, const Model *model, Content *out)
{
    ArgandRowSourceView has = {0};
    ArgandResult result = argand_row_source_view(model->source, &has);
    if (result != ARGAND_RESULT_OK) return result;
    if (has.columns < 3) return ARGAND_RESULT_OUT_OF_RANGE;
    if (has.rows >= ARGAND_LANES_NONE) has.rows = ARGAND_LANES_NONE - 1;
    const uint32_t columns = has.columns < 4 ? 3 : 4, count = has.rows < MARKS ? (uint32_t)has.rows : MARKS;
    size_t lanes = model->given_count + 8 < LANES ? model->given_count + 8 : LANES;
    result = room_for(allocator, out, lanes, count, 0);
    ArgandRowCell *cells = argand_heap_alloc(allocator, (size_t)READ * 4 * sizeof *cells);
    Text text = {0};
    if (!cells) result = ARGAND_RESULT_ALLOCATION_FAILED;
    if (result == ARGAND_RESULT_OK)
        for (uint32_t i = 0; i < model->given_count; ++i) out->lanes[i] = (Lane){.name=model->given[i].name,.ink=model->given[i].ink};
    out->lane_count = result == ARGAND_RESULT_OK ? model->given_count : 0;
    out->names = result == ARGAND_RESULT_OK ? count : 0;
    out->base = (uint32_t)has.rows - count;
    /* Until all is read a label's address is its place in the text, and a new lane's name lies in a text of its own. */
    size_t *offsets = argand_heap_alloc(allocator, (count ? count : 1) * sizeof *offsets);
    if (!offsets) result = ARGAND_RESULT_ALLOCATION_FAILED;
    uint32_t near = 0;
    for (uint32_t from = 0; result == ARGAND_RESULT_OK && from < count; from += READ) {
        const uint32_t rows = least(READ, count - from);
        memset(cells, 0, (size_t)READ * 4 * sizeof *cells);
        const ArgandRowRead read = {.first=(uint64_t)out->base + from,.rows=rows,.columns=columns,.cells=cells,.near_first=out->base,.near_rows=count};
        result = argand_row_source_read(model->source, &read);
        for (uint32_t r = 0; result == ARGAND_RESULT_OK && r < rows; ++r) {
            const ArgandRowCell *row = &cells[(size_t)r * columns], *label = columns > 3 ? &row[3] : NULL;
            Mark mark = {.name=out->base + from + r};
            const ArgandByteView end = row[2].text;
            if (!number_in(row[1].text, &mark.start)) continue;
            mark.end = mark.start;
            mark.open = end.count == 1 && *end.data == '+';
            if (end.count && !mark.open && (!number_in(end, &mark.end) || mark.end < mark.start)) continue;
            if (!one_line(row[0].text) || (label && !one_line(label->text))) continue;
            const uint32_t before = out->lane_count;
            mark.lane = near = lane_of(allocator, out, row[0].text, near, &lanes);
            if (mark.lane == ARGAND_LANES_NONE) continue;
            if (mark.lane == ARGAND_LANES_NONE - 1) { result = ARGAND_RESULT_ALLOCATION_FAILED; break; }
            if (out->lane_count > before) {
                /* The cell's bytes go with the next read. */
                char *name = argand_heap_alloc(allocator, row[0].text.count ? row[0].text.count : 1);
                if (!name) { --out->lane_count; result = ARGAND_RESULT_ALLOCATION_FAILED; break; }
                if (row[0].text.count) memcpy(name, row[0].text.data, row[0].text.count);
                out->lanes[mark.lane].name.data = name;
            }
            if (label) {
                mark.ground = label->background;
                mark.ink = label->foreground;
                mark.label.count = label->text.count;
                if (!add_text(allocator, &text, label->text, &offsets[out->mark_count])) { result = ARGAND_RESULT_ALLOCATION_FAILED; break; }
            }
            out->marks[out->mark_count++] = mark;
        }
    }
    size_t names = 0;
    for (uint32_t i = 0; i < out->lane_count; ++i) names += out->lanes[i].name.count;
    char *bytes = result == ARGAND_RESULT_OK ? argand_heap_alloc(allocator, names + text.count + 1) : NULL;
    if (result == ARGAND_RESULT_OK && !bytes) result = ARGAND_RESULT_ALLOCATION_FAILED;
    char *to = bytes;
    for (uint32_t i = 0; i < out->lane_count; ++i) {
        char *own = i < model->given_count ? NULL : (char *)out->lanes[i].name.data;
        if (bytes) out->lanes[i].name = keep(&to, out->lanes[i].name);
        argand_heap_free(allocator, own);
    }
    if (bytes) {
        if (text.count) memcpy(to, text.data, text.count);
        for (uint32_t i = 0; i < out->mark_count; ++i)
            out->marks[i].label.data = out->marks[i].label.count ? to + offsets[i] : NULL;
        argand_heap_free(allocator, out->bytes);
        out->bytes = bytes;
    }
    argand_heap_free(allocator, text.data);
    argand_heap_free(allocator, offsets);
    argand_heap_free(allocator, cells);
    return result;
}

/* Lanes of nothing but their names, for a source that is gone. */
static ArgandResult make_content(const ArgandAllocator *allocator, const Model *model, const ArgandLaneMark *marks, uint32_t count, Content *out)
{
    *out = (Content){0};
    const ArgandResult result = model->source ? read_marks(allocator, model, out) : copy_marks(allocator, model, marks, count, out);
    if (result != ARGAND_RESULT_OK) drop_content(allocator, out);
    else arrange(out, model->stack, model->first, model->last);
    return result;
}

static ArgandResult measure_name(const ArgandAllocator *allocator, ArgandByteView text, ArgandWidthPolicy width, uint32_t room, ArgandTextLayout **out)
{
    const ArgandTextLayoutOptions options = {.width=width,.ellipsis=true,.tab_stop=4,
        .bounds={.columns={.max=least(room, INT32_MAX),.bounded=true},.rows={.max=1,.bounded=true}},
        .wrap=ARGAND_WRAP_NONE,.base_direction=ARGAND_DIRECTION_AUTO};
    return argand_text_layout_create_borrowed(argand_control_allocator(allocator), text, &options, out);
}

static ArgandResult longest_name(const ArgandAllocator *allocator, Model *model)
{
    model->name_width = 0;
    for (uint32_t i = 0; i < model->content.lane_count; ++i) {
        const ArgandByteView name = model->content.lanes[i].name;
        ArgandTextLayout *layout;
        if (!name.count) continue;
        const ArgandResult result = measure_name(allocator, name, model->style.width, INT32_MAX, &layout);
        if (result != ARGAND_RESULT_OK) return result;
        model->name_width = most(model->name_width, argand_text_layout_size(layout).columns);
        argand_text_layout_destroy(layout);
    }
    return ARGAND_RESULT_OK;
}

static uint32_t place_of(const Content *content, uint32_t name)
{
    return name < content->base || name - content->base >= content->names ? ARGAND_LANES_NONE : content->places[name - content->base];
}

static ArgandResult check_state(const Model *model, ArgandLanesState state)
{
    const bool whole = state.start == 0 && state.end == 0;
    if (!finite_number(state.start) || !finite_number(state.end) || !finite_number(state.cursor) || (!whole && !(state.end > state.start)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    return state.selected != ARGAND_LANES_NONE && place_of(&model->content, state.selected) == ARGAND_LANES_NONE ?
        ARGAND_RESULT_OUT_OF_RANGE : ARGAND_RESULT_OK;
}

ArgandLanesStyle argand_lanes_style_default(void)
{
    const ArgandControlStyle stock = argand_control_style_default();
    return (ArgandLanesStyle){stock.normal,stock.normal,stock.normal,stock.engaged,stock.focused.foreground,stock.engaged.foreground,stock.width};
}

static ArgandResult make_model(const ArgandAllocator *allocator, const ArgandLanesOptions *options, ArgandLanesState *state, Model *out)
{
    if (!options || (options->lane_count && !options->lanes) || (options->mark_count && !options->marks) ||
        (options->source && (options->marks || options->mark_count)) || !finite_number(options->first) || !finite_number(options->last) ||
        options->first > options->last) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->lane_count > LANES || options->mark_count > MARKS || options->stack > STACK) return ARGAND_RESULT_OUT_OF_RANGE;
    Model model = {.given_count=options->lane_count,.stack=most(options->stack, 1),.name_columns=options->name_columns,.preferred=options->preferred_lines,
        .source=options->source,.first=options->first,.last=options->last,.time=options->time,.follow=options->follow,.bare=options->bare,
        .detail=options->detail,.ascii=options->ascii,
        .style=options->style ? *options->style : argand_lanes_style_default()};
    if ((model.style.width.ambiguous != ARGAND_WIDTH_ONE && model.style.width.ambiguous != ARGAND_WIDTH_TWO) ||
        (model.style.width.emoji != ARGAND_WIDTH_ONE && model.style.width.emoji != ARGAND_WIDTH_TWO)) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t bytes = 0;
    for (uint32_t i = 0; i < options->lane_count; ++i) {
        if (!one_line(options->lanes[i].name)) return ARGAND_RESULT_INVALID_ARGUMENT;
        bytes += options->lanes[i].name.count;
    }
    model.given = argand_heap_alloc(allocator, options->lane_count * sizeof *model.given + bytes + 1);
    if (!model.given) return ARGAND_RESULT_ALLOCATION_FAILED;
    char *to = (char *)(model.given + options->lane_count);
    for (uint32_t i = 0; i < options->lane_count; ++i) model.given[i] = (ArgandLane){keep(&to, options->lanes[i].name),options->lanes[i].ink};
    ArgandResult result = make_content(allocator, &model, options->marks, options->mark_count, &model.content);
    if (result == ARGAND_RESULT_OK) result = longest_name(allocator, &model);
    if (result == ARGAND_RESULT_OK) {
        if (options->state) *state = *options->state;
        else if (place_of(&model.content, state->selected) == ARGAND_LANES_NONE) state->selected = ARGAND_LANES_NONE;
        result = check_state(&model, *state);
    }
    if (result == ARGAND_RESULT_OK) *out = model;
    else drop_model(allocator, &model);
    return result;
}

/* ---------------------------------------------------------------- where it stands */

typedef struct Plan {
    uint32_t left, width;          /* The cells of time, after the names. */
    uint32_t top, rows;            /* The lines of lanes, below the axis. */
    uint32_t first;                /* The line at the top. */
    double start, end;
} Plan;

static Plan plan_of(const Lanes *lanes, ArgandCellSize size)
{
    const Model *model = &lanes->model;
    const Content *content = &model->content;
    const ArgandLanesState *state = &lanes->state;
    Plan plan = {0};
    const uint32_t names = model->name_columns ? model->name_columns : model->name_width ? least(model->name_width + 1, size.columns / 3) : 0;
    plan.left = size.columns > 1 ? least(names, size.columns - 1) : 0;
    plan.width = size.columns - plan.left;
    plan.top = !model->bare && size.rows > 1;
    plan.rows = size.rows - plan.top - (model->detail && size.rows > plan.top + 1u);
    plan.first = least(state->first_line, content->lines > plan.rows ? content->lines - plan.rows : 0);
    const bool whole = state->start == 0 && state->end == 0;
    plan.start = whole ? content->first : state->start;
    plan.end = whole ? content->last : state->end;
    return plan;
}

static Plan plan_now(const Lanes *lanes)
{
    const ArgandPlacement *place = argand_tree_placement(lanes->node.tree, lanes->node);
    return plan_of(lanes, place ? place->surface.bounds.size : (ArgandCellSize){0});
}

/* The cell of a time, as if the view had cells for every time. The end of what is in view is its last cell. */
static double cell_of(const Plan *plan, double time)
{
    if (time == plan->end) return (double)plan->width - 1;
    return floor((time - plan->start) / (plan->end - plan->start) * plan->width);
}

static double time_at(const Plan *plan, int64_t cell)
{
    return plan->start + (plan->end - plan->start) * ((double)cell / plan->width);
}

/* The cells of a mark within the view, from *from up to *to. False when it is out of it. */
static bool span_of(const Plan *plan, const Mark *mark, uint32_t *from, uint32_t *to)
{
    if (!plan->width || mark->start > plan->end || (!mark->open && mark->end < plan->start)) return false;
    if (!mark->open && mark->end == plan->start && mark->start < mark->end) return false;
    const double first = cell_of(plan, mark->start), last = mark->open ? plan->width : cell_of(plan, mark->end);
    *from = first > 0 ? (uint32_t)first : 0;
    *to = last < plan->width ? (uint32_t)last : plan->width;
    if (!mark->open && mark->end == plan->end && mark->end > mark->start) *to = plan->width;
    if (*to <= *from) *to = *from + 1;
    return true;
}

static uint32_t lane_at(const Content *content, uint32_t line)
{
    uint32_t low = 0, high = content->lane_count;
    while (low + 1 < high) {
        const uint32_t middle = (low + high) / 2;
        if (content->lanes[middle].first <= line) low = middle; else high = middle;
    }
    return low;
}

/* The mark that a cell shows, the last one drawn there. */
static uint32_t mark_at(const Lanes *lanes, const Plan *plan, ArgandCellPoint at)
{
    const Content *content = &lanes->model.content;
    if (at.x < (int32_t)plan->left || at.y < (int32_t)plan->top || at.y >= (int32_t)(plan->top + plan->rows)) return ARGAND_LANES_NONE;
    const uint32_t line = plan->first + (uint32_t)at.y - plan->top, x = (uint32_t)at.x - plan->left;
    if (line >= content->lines || x >= plan->width) return ARGAND_LANES_NONE;
    const Lane *lane = &content->lanes[lane_at(content, line)];
    for (uint32_t i = lane->end; i-- > lane->begin;) {
        uint32_t from, to;
        if (content->marks[i].line == line - lane->first && span_of(plan, &content->marks[i], &from, &to) && x >= from && x < to) return i;
    }
    return ARGAND_LANES_NONE;
}

/* ---------------------------------------------------------------- how it looks */

static ArgandResult draw_line(const Lanes *lanes, ArgandPaintContext *paint, ArgandByteView text, uint32_t x, uint32_t y, uint32_t room, ArgandCellStyle colors)
{
    ArgandTextLayout *layout;
    if (!text.count || !room) return ARGAND_RESULT_OK;
    ArgandResult result = measure_name(&lanes->allocator, text, lanes->model.style.width, room, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandTextPaintOptions options = {.base={.color=colors}};
    result = argand_component_paint_text(paint, (ArgandCellPoint){(int32_t)x,(int32_t)y}, layout, &options);
    argand_text_layout_destroy(layout);
    return result;
}

/* The step between two ticks that are at least `room` apart, and how many digits after the point it needs. */
static double tick_step(double least_step, bool time, uint32_t *decimals)
{
    static const double steps[] = {1,2,5,10,15,30,60,120,300,600,900,1800,3600,7200,10800,21600,43200,86400};
    *decimals = 0;
    if (time && least_step > 0.5) {
        for (size_t i = 0; i < sizeof steps / sizeof *steps; ++i) if (steps[i] >= least_step) return steps[i];
        double day = 1;
        while (day * 86400 < least_step) day *= day * 86400 * 2 >= least_step ? 2 : day * 86400 * 5 >= least_step ? 5 : 10;
        return day * 86400;
    }
    int power = 0;
    double unit = 1;
    while (unit > least_step && power > -300) { unit /= 10; --power; }
    while (unit * 10 <= least_step && power < 300) { unit *= 10; ++power; }
    double step = unit >= least_step ? unit : unit * 2 >= least_step ? unit * 2 : unit * 5 >= least_step ? unit * 5 : unit * 10;
    if (step >= unit * 10) ++power;
    if (power < 0) *decimals = (uint32_t)-power;
    return step;
}

static ArgandByteView say_time(const Lanes *lanes, double time, uint32_t decimals, uint32_t room, char out[ARGAND_TIME_BYTES])
{
    uint32_t count = 0;
    if (lanes->model.time) count = argand_time_text(time, decimals, room, out);
    if (!count) {
        const int wrote = decimals > 15 || time > 1e15 || time < -1e15 ? snprintf(out, ARGAND_TIME_BYTES, "%.6g", time) :
                                                                      snprintf(out, ARGAND_TIME_BYTES, "%.*f", (int)decimals, time);
        count = wrote > 0 && wrote < ARGAND_TIME_BYTES ? (uint32_t)wrote : 0;
        if (count > 1 && *out == '-' && strspn(out + 1, "0.") == count - 1) memmove(out, out + 1, count--);   /* No minus zero. */
    }
    return (ArgandByteView){out, count};
}

static ArgandByteView glyph_of(const Lanes *lanes, const char *fine, const char *plain)
{
    const char *glyph = lanes->model.ascii ? plain : fine;
    return (ArgandByteView){glyph, strlen(glyph)};
}

static ArgandResult draw_axis(const Lanes *lanes, ArgandPaintContext *paint, const Plan *plan)
{
    const ArgandLanesStyle *style = &lanes->model.style;
    ArgandResult result = argand_paint_fill(paint, (ArgandCellRect){{0,0},{plan->left + plan->width,1}}, style->axis.background);
    ArgandCellStyle colors = style->axis;
    colors.background = (ArgandRgba){0};
    const double span = plan->end - plan->start;
    /* A tick is as wide as what it says: that is known once there is a step, so a wider room asks once more. */
    uint32_t room = 8, decimals = 0;
    double step = 0;
    for (unsigned round = 0; round < 4; ++round) {
        step = tick_step(span * room / plan->width, lanes->model.time, &decimals);
        char a[ARGAND_TIME_BYTES], b[ARGAND_TIME_BYTES];
        const size_t first = say_time(lanes, floor(plan->start / step) * step, decimals, 14, a).count, last = say_time(lanes, floor(plan->end / step) * step, decimals, 14, b).count;
        const uint32_t needs = (uint32_t)(first > last ? first : last) + 3;
        if (needs <= room) break;
        room = needs;
    }
    uint32_t free_from = 0;
    const double before = floor(plan->start / step);
    for (uint32_t i = 0; result == ARGAND_RESULT_OK && i <= plan->width; ++i) {
        const double time = (before + i) * step;
        if (time < plan->start) continue;
        if (time >= plan->end) break;
        const double cell = cell_of(plan, time);
        if (cell < free_from || cell >= plan->width) continue;
        const uint32_t x = (uint32_t)cell;
        char out[ARGAND_TIME_BYTES];
        const ArgandByteView says = say_time(lanes, time, decimals, 14, out);
        result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)(plan->left + x),0}, glyph_of(lanes, "\xe2\x95\xb7", "|"), 1, colors);
        if (result == ARGAND_RESULT_OK && x + 1 + says.count <= plan->width)
            result = draw_line(lanes, paint, says, plan->left + x + 1, 0, plan->width - x - 1, colors);
        free_from = x + (uint32_t)says.count + 2;
    }
    return result;
}

static ArgandRgba readable(ArgandRgba ground)
{
    const uint32_t light = 299u * ground.red + 587u * ground.green + 114u * ground.blue;
    return light > 140000 ? (ArgandRgba){16,16,20,255} : (ArgandRgba){245,245,250,255};
}

static bool shows_pointed(const Lanes *lanes)
{
    return lanes->pointed != ARGAND_LANES_NONE && argand_node_same(argand_tree_hover(lanes->node.tree), lanes->node);
}

/* The cell of the cursor in a line, over the filling of a mark and under its label. Out of [from, to) there is none. */
static ArgandResult draw_cursor(const Lanes *lanes, ArgandPaintContext *paint, const Plan *plan, uint32_t y, uint32_t from, uint32_t to)
{
    const ArgandLanesState *state = &lanes->state;
    if (!state->has_cursor || state->cursor < plan->start || state->cursor > plan->end || !plan->width) return ARGAND_RESULT_OK;
    const uint32_t x = (uint32_t)cell_of(plan, state->cursor);
    if (x < from || x >= to) return ARGAND_RESULT_OK;
    const bool axis = y < plan->top;
    return argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)(plan->left + x),(int32_t)y},
                              axis ? glyph_of(lanes, "\xe2\x96\xbe", "v") : glyph_of(lanes, "\xe2\x94\x82", "|"), 1, (ArgandCellStyle){lanes->model.style.cursor,{0}});
}

/* `room`: how many cells are free from the mark on, for the label of a moment. */
static ArgandResult draw_mark(const Lanes *lanes, ArgandPaintContext *paint, const Plan *plan, const Lane *lane, const Mark *mark, uint32_t y,
                              uint32_t from, uint32_t to, uint32_t room)
{
    const ArgandLanesStyle *style = &lanes->model.style;
    const bool chosen = mark->name == lanes->state.selected, moment = !mark->open && mark->end == mark->start;
    const ArgandRgba ground = mark->ground.alpha ? mark->ground : lane->ink.alpha ? lane->ink : style->mark;
    ArgandCellStyle colors = {mark->ink.alpha ? mark->ink : readable(ground),ground};
    const uint32_t x = plan->left + from, width = to - from;
    ArgandResult result = ARGAND_RESULT_OK;
    if (chosen) colors = style->selected;
    if (chosen || (shows_pointed(lanes) && mark->name == lanes->pointed)) result = argand_paint_letters(paint, chosen ? ARGAND_LETTERS_BOLD : ARGAND_LETTERS_UNDERLINE);
    if (result == ARGAND_RESULT_OK && moment) {
        if (!chosen) colors = (ArgandCellStyle){ground,{0}};
        else result = argand_paint_fill(paint, (ArgandCellRect){{(int32_t)x,(int32_t)y},{1,1}}, colors.background);
        const ArgandCellStyle plain = {chosen ? colors.foreground : colors.foreground,{0}};
        if (result == ARGAND_RESULT_OK) result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)x,(int32_t)y}, glyph_of(lanes, "\xe2\x97\x86", "*"), 1, plain);
        const ArgandCellStyle letters = {mark->ink.alpha ? mark->ink : style->normal.foreground,{0}};
        if (result == ARGAND_RESULT_OK && room > 4) result = draw_line(lanes, paint, mark->label, x + 2, y, room - 3, letters);
    } else if (result == ARGAND_RESULT_OK) {
        result = argand_paint_fill(paint, (ArgandCellRect){{(int32_t)x,(int32_t)y},{width,1}}, colors.background);
        if (result == ARGAND_RESULT_OK) result = draw_cursor(lanes, paint, plan, y, from, to);
        colors.background = (ArgandRgba){0};
        if (result == ARGAND_RESULT_OK && mark->open)
            result = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)(x + width - 1),(int32_t)y}, glyph_of(lanes, "\xe2\x96\xb8", ">"), 1, colors);
        const uint32_t taken = mark->open ? 2 : 0;
        if (result == ARGAND_RESULT_OK && width > taken + 2) result = draw_line(lanes, paint, mark->label, x + 1, y, width - taken - 1, colors);
    }
    const ArgandResult plain = argand_paint_letters(paint, 0);
    return result == ARGAND_RESULT_OK ? plain : result;
}

static ArgandResult draw_lane(const Lanes *lanes, ArgandPaintContext *paint, const Plan *plan, const Lane *lane)
{
    const Content *content = &lanes->model.content;
    const ArgandLanesStyle *style = &lanes->model.style;
    ArgandResult result = ARGAND_RESULT_OK;
    const uint32_t end = plan->first + plan->rows;
    if (lane->first >= plan->first && plan->left > 1)
        result = draw_line(lanes, paint, lane->name, 0, plan->top + lane->first - plan->first, plan->left - 1, (ArgandCellStyle){style->names.foreground,{0}});
    for (uint32_t i = lane->begin; result == ARGAND_RESULT_OK && i < lane->end; ++i) {
        const Mark *mark = &content->marks[i];
        const uint32_t line = lane->first + mark->line;
        uint32_t from, to, room = 0;
        if (line < plan->first || line >= end || !span_of(plan, mark, &from, &to)) continue;
        if (mark->end == mark->start && !mark->open && mark->label.count) {
            room = plan->width - from;
            for (uint32_t k = i + 1; k < lane->end; ++k) {
                uint32_t next, after;
                if (content->marks[k].line != mark->line) continue;
                if (span_of(plan, &content->marks[k], &next, &after)) room = next > from ? least(room, next - from) : 0;
                break;
            }
            room += room == plan->width - from && room;     /* The edge needs no gap. */
        }
        result = draw_mark(lanes, paint, plan, lane, mark, plan->top + line - plan->first, from, to, room);
    }
    return result;
}

/* From when to when a mark lasts, and how long. */
static ArgandByteView say_when(const Lanes *lanes, const Plan *plan, const Mark *mark, char when[static WHEN])
{
    char a[ARGAND_TIME_BYTES], b[ARGAND_TIME_BYTES], d[ARGAND_TIME_BYTES];
    /* As many digits as tell two cells apart, or the ends of a mark that is shorter than one. */
    double apart = (plan->end - plan->start) / plan->width;
    if (mark->end > mark->start && mark->end - mark->start < apart) apart = (mark->end - mark->start) / 2;
    uint32_t decimals;
    (void)tick_step(apart, lanes->model.time, &decimals);
    if (decimals > 9) decimals = 9;
    const ArgandByteView first = say_time(lanes, mark->start, decimals, 20, a), last = say_time(lanes, mark->end, decimals, 20, b),
                         took = say_time(lanes, mark->end - mark->start, decimals, 20, d);
    const char *to = lanes->model.ascii ? "-" : "\xe2\x80\x93";
    if (mark->open) snprintf(when, WHEN, "%.*s %s", (int)first.count, a, to);
    else if (mark->end == mark->start) snprintf(when, WHEN, "%.*s", (int)first.count, a);
    else snprintf(when, WHEN, "%.*s %s %.*s (%.*s)", (int)first.count, a, to, (int)last.count, b, (int)took.count, d);
    return (ArgandByteView){when, strlen(when)};
}

static ArgandResult draw_detail(const Lanes *lanes, ArgandPaintContext *paint, const Plan *plan, uint32_t columns)
{
    const Content *content = &lanes->model.content;
    const uint32_t name = shows_pointed(lanes) ? lanes->pointed : lanes->state.selected;
    const uint32_t place = name == ARGAND_LANES_NONE ? name : place_of(content, name), y = plan->top + plan->rows;
    if (place == ARGAND_LANES_NONE) return ARGAND_RESULT_OK;
    const Mark *mark = &content->marks[place];
    char when[WHEN];
    const ArgandByteView says = say_when(lanes, plan, mark, when);
    ArgandTextLayout *layout;
    const ArgandLanesStyle *style = &lanes->model.style;
    ArgandResult result = measure_name(&lanes->allocator, says, style->width, columns, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    const uint32_t width = argand_text_layout_size(layout).columns;
    argand_text_layout_destroy(layout);
    result = draw_line(lanes, paint, says, columns - least(width, columns), y, columns, (ArgandCellStyle){style->axis.foreground,{0}});
    if (result == ARGAND_RESULT_OK && columns > width + 1)
        result = draw_line(lanes, paint, mark->label, 0, y, columns - width - 1, (ArgandCellStyle){style->normal.foreground,{0}});
    return result;
}

static ArgandResult paint_lanes(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Lanes *lanes = value;
    const Content *content = &lanes->model.content;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    const Plan plan = plan_of(lanes, size);
    ArgandResult result = argand_paint_fill(paint, (ArgandCellRect){{0,0},size}, lanes->model.style.normal.background);
    if (result == ARGAND_RESULT_OK && plan.top) result = draw_axis(lanes, paint, &plan);
    if (result == ARGAND_RESULT_OK && plan.left && plan.rows)
        result = argand_paint_fill(paint, (ArgandCellRect){{0,(int32_t)plan.top},{plan.left,plan.rows}}, lanes->model.style.names.background);
    for (uint32_t y = 0; result == ARGAND_RESULT_OK && y < plan.top + plan.rows; ++y) result = draw_cursor(lanes, paint, &plan, y, 0, plan.width);
    for (uint32_t l = content->lane_count ? lane_at(content, plan.first) : 0; result == ARGAND_RESULT_OK && l < content->lane_count; ++l) {
        if (content->lanes[l].first >= plan.first + plan.rows) break;
        result = draw_lane(lanes, paint, &plan, &content->lanes[l]);
    }
    if (result == ARGAND_RESULT_OK && plan.top + plan.rows < size.rows) result = draw_detail(lanes, paint, &plan, size.columns);
    return result;
}

/* The lanes that show, and in each its marks in the order of time. */
static ArgandResult describe_lanes(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Lanes *lanes = value;
    const Content *content = &lanes->model.content;
    ArgandResult result = argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_GROUP});
    if (!size.columns || !size.rows) return result;
    argand_reading_in(context);
    const Plan plan = plan_of(lanes, size);
    const uint32_t bottom = plan.first + plan.rows;
    for (uint32_t l = content->lane_count ? lane_at(content, plan.first) : 0; result == ARGAND_RESULT_OK && l < content->lane_count; ++l) {
        const Lane *lane = &content->lanes[l];
        if (lane->first >= bottom) break;
        const uint32_t top = most(lane->first, plan.first), end = least(lane->first + lane->lines, bottom);
        if (top >= end) continue;
        result = argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_LIST, .name = lane->name, .place = (size_t)l + 1, .places = content->lane_count,
            .bounds = {{0,(int32_t)(plan.top + top - plan.first)},{size.columns,end - top}}});
        argand_reading_in(context);
        for (uint32_t i = lane->begin; result == ARGAND_RESULT_OK && i < lane->end; ++i) {
            const Mark *mark = &content->marks[i];
            const uint32_t line = lane->first + mark->line;
            uint32_t from, to;
            char when[WHEN];
            if (line < plan.first || line >= bottom || !span_of(&plan, mark, &from, &to)) continue;
            result = argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_LIST_ITEM, .name = mark->label, .value = say_when(lanes, &plan, mark, when),
                .state = mark->name == lanes->state.selected ? ARGAND_READING_SELECTED : 0, .place = (size_t)(i - lane->begin) + 1, .places = lane->end - lane->begin,
                .bounds = {{(int32_t)(plan.left + from),(int32_t)(plan.top + line - plan.first)},{to - from,1}}});
        }
        argand_reading_out(context);
    }
    argand_reading_out(context);
    return result;
}

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Model *model = &((const Lanes *)value)->model;
    const uint32_t lines = model->preferred ? model->preferred : least(most(model->content.lines, 1), 24);
    const uint32_t names = model->name_columns ? model->name_columns : model->name_width + 1;
    const uint64_t rows = (uint64_t)lines + !model->bare + model->detail, columns = (uint64_t)names + 60;
    *out = argand_control_fit((ArgandCellSize){columns > INT32_MAX ? INT32_MAX : (uint32_t)columns,rows > INT32_MAX ? INT32_MAX : (uint32_t)rows}, bounds);
    return ARGAND_RESULT_OK;
}

/* ---------------------------------------------------------------- the source */

static void source_changed(ArgandRowUser *user, const ArgandRowChange *change)
{
    Lanes *lanes = (Lanes *)((char *)user - offsetof(Lanes, user));
    ArgandTree *tree = (ArgandTree *)lanes->node.tree;
    if (change->gone) {
        /* The lanes that only its rows had stay, empty: there may be no room now to make others. */
        Content *content = &lanes->model.content;
        lanes->model.source = NULL;
        content->mark_count = content->names = 0;
        arrange(content, lanes->model.stack, lanes->model.first, lanes->model.last);
        lanes->state.selected = lanes->pointed = ARGAND_LANES_NONE;
        lanes->reread = false;
        argand_tree_dirty_node(tree, lanes->node.slot, ARGAND_INVALIDATE_LAYOUT);
        return;
    }
    lanes->reread = true;
    tree->nodes[lanes->node.slot].updated = false;
}

/* A view that saw the end of everything goes on doing so. */
static void follow(Lanes *lanes, double before)
{
    ArgandLanesState *state = &lanes->state;
    const double after = lanes->model.content.last;
    if (!lanes->model.follow || (state->start == 0 && state->end == 0) || state->end < before || after <= state->end) return;
    state->start += after - state->end;
    state->end = after;
}

static ArgandResult update_lanes(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    (void)info;
    (void)reply;
    Lanes *lanes = value;
    Model *model = &lanes->model;
    if (!lanes->reread || !model->source) return ARGAND_RESULT_OK;
    Content content;
    const ArgandResult result = make_content(&lanes->allocator, model, NULL, 0, &content);
    if (result != ARGAND_RESULT_OK) return result;
    const uint32_t lines = model->content.lines, width = model->name_width;
    const double last = model->content.last;
    drop_content(&lanes->allocator, &model->content);
    model->content = content;
    lanes->reread = false;
    if (place_of(&content, lanes->state.selected) == ARGAND_LANES_NONE) lanes->state.selected = ARGAND_LANES_NONE;
    if (place_of(&content, lanes->pointed) == ARGAND_LANES_NONE) lanes->pointed = ARGAND_LANES_NONE;
    follow(lanes, last);
    const ArgandResult measured = longest_name(&lanes->allocator, model);
    argand_tree_dirty_node((ArgandTree *)lanes->node.tree, lanes->node.slot,
                           lines != content.lines || width != model->name_width ? ARGAND_INVALIDATE_LAYOUT : ARGAND_INVALIDATE_PAINT);
    return measured;
}

/* ---------------------------------------------------------------- what a person does */

static ArgandResult emit(ArgandEventContext *context, ArgandLanesEventKind kind, uint32_t which, double start, double end)
{
    const ArgandIntentField fields[] = {{1,{.kind=ARGAND_VALUE_U64,.as.u64=kind}},{2,{.kind=ARGAND_VALUE_U64,.as.u64=which}},
                                        {3,{.kind=ARGAND_VALUE_REAL,.as.real=start}},{4,{.kind=ARGAND_VALUE_REAL,.as.real=end}}};
    return argand_event_emit_fields(context, ARGAND_INTENT_LANES, fields, 4);
}

/* Bring a mark into view: its line, and its start, or its end where that is nearer. */
static ArgandLanesState revealed(const Lanes *lanes, ArgandLanesState state)
{
    const Content *content = &lanes->model.content;
    const uint32_t place = state.selected == ARGAND_LANES_NONE ? state.selected : place_of(content, state.selected);
    const Plan plan = plan_now(lanes);
    if (place == ARGAND_LANES_NONE || !plan.rows) return state;
    const Mark *mark = &content->marks[place];
    const uint32_t line = content->lanes[mark->lane].first + mark->line;
    state.first_line = least(state.first_line, content->lines > plan.rows ? content->lines - plan.rows : 0);
    if (line < state.first_line) state.first_line = line;
    if (line - state.first_line >= plan.rows) state.first_line = line - plan.rows + 1;
    if (state.start == 0 && state.end == 0) return state;
    const double span = state.end - state.start;
    const double start = mark->end < state.start || (mark->end > mark->start && mark->end == state.start) ? mark->start - span / 8 :
                         mark->start > state.end || (mark->start == state.end) ? mark->start - span * 7 / 8 : state.start;
    if (start == state.start || !finite_number(start) || !(start + span > start)) return state;
    state.start = start;
    state.end = start + span;
    return state;
}

static ArgandResult select_mark(Lanes *lanes, ArgandEventContext *context, ArgandEventReply *reply, uint32_t place)
{
    const uint32_t name = lanes->model.content.marks[place].name;
    reply->consume = true;
    if (name == lanes->state.selected) return ARGAND_RESULT_OK;
    const ArgandLanesState before = lanes->state;
    ArgandLanesState state = before;
    state.selected = name;
    state = revealed(lanes, state);
    ArgandResult result = emit(context, ARGAND_LANES_SELECTED, name, 0, 0);
    if (result == ARGAND_RESULT_OK && (state.start != before.start || state.end != before.end)) result = emit(context, ARGAND_LANES_VIEWED, 0, state.start, state.end);
    if (result == ARGAND_RESULT_OK && state.first_line != plan_now(lanes).first) result = emit(context, ARGAND_LANES_SCROLLED, state.first_line, 0, 0);
    if (result != ARGAND_RESULT_OK) return result;
    lanes->state = state;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

/* Have this in view. A person does not leave what there is, and sees no more than all of it. */
static ArgandResult view(Lanes *lanes, ArgandEventContext *context, ArgandEventReply *reply, double start, double end)
{
    const Content *content = &lanes->model.content;
    const Plan plan = plan_now(lanes);
    const double all = content->last - content->first;
    double span = end - start;
    const double large = fabs(content->first) > fabs(content->last) ? fabs(content->first) : fabs(content->last);
    const double smallest = large * 1e-12 > all * 1e-9 ? large * 1e-12 : all * 1e-9;
    reply->consume = true;
    if (span < smallest) { start += (span - smallest) / 2; span = smallest; }
    ArgandLanesState state = lanes->state;
    if (span >= all * (1 - 1e-9)) state.start = state.end = 0;      /* Zoomed out as often as in it is all again. */
    else {
        if (start < content->first) start = content->first;
        if (start > content->last - span) start = content->last - span;
        state.start = start;
        state.end = start + span;
        if (state.end > content->last) state.end = content->last;
        if (!(state.end > state.start)) return ARGAND_RESULT_OK;
    }
    const bool whole = state.start == 0 && state.end == 0;
    const double from = whole ? content->first : state.start, to = whole ? content->last : state.end;
    if (from == plan.start && to == plan.end) return ARGAND_RESULT_OK;
    const ArgandResult result = emit(context, ARGAND_LANES_VIEWED, 0, from, to);
    if (result != ARGAND_RESULT_OK) return result;
    lanes->state = state;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult zoom(Lanes *lanes, ArgandEventContext *context, ArgandEventReply *reply, double by, double around)
{
    const Plan plan = plan_now(lanes);
    return view(lanes, context, reply, around - (around - plan.start) / by, around + (plan.end - around) / by);
}

/* Around the selected mark, if it can be seen. */
static double middle(const Lanes *lanes)
{
    const Plan plan = plan_now(lanes);
    const uint32_t place = lanes->state.selected == ARGAND_LANES_NONE ? ARGAND_LANES_NONE : place_of(&lanes->model.content, lanes->state.selected);
    if (place != ARGAND_LANES_NONE) {
        const Mark *mark = &lanes->model.content.marks[place];
        const double from = mark->start > plan.start ? mark->start : plan.start, end = mark->open ? plan.end : mark->end, to = end < plan.end ? end : plan.end;
        if (from <= to) return from + (to - from) / 2;
    }
    return plan.start + (plan.end - plan.start) / 2;
}

static ArgandResult move_along(Lanes *lanes, ArgandEventContext *context, ArgandEventReply *reply, double share)
{
    const Plan plan = plan_now(lanes);
    const double by = (plan.end - plan.start) * share;
    return view(lanes, context, reply, plan.start + by, plan.end + by);
}

static ArgandResult scroll(Lanes *lanes, ArgandEventContext *context, ArgandEventReply *reply, int32_t by)
{
    const Plan plan = plan_now(lanes);
    const uint32_t end = lanes->model.content.lines > plan.rows ? lanes->model.content.lines - plan.rows : 0;
    const int64_t wanted = (int64_t)plan.first + by;
    const uint32_t line = wanted < 0 ? 0 : wanted > end ? end : (uint32_t)wanted;
    if (line == plan.first) return ARGAND_RESULT_OK;       /* What is around the lanes may have use for it. */
    reply->consume = true;
    const ArgandResult result = emit(context, ARGAND_LANES_SCROLLED, line, 0, 0);
    if (result != ARGAND_RESULT_OK) return result;
    lanes->state.first_line = line;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult put_cursor(Lanes *lanes, ArgandEventContext *context, ArgandEventReply *reply, int64_t cell)
{
    const Plan plan = plan_now(lanes);
    if (cell < 0) cell = 0;
    if (cell > plan.width) cell = plan.width;
    const double at = time_at(&plan, cell);
    if (lanes->state.has_cursor && at == lanes->state.cursor) return ARGAND_RESULT_OK;
    const ArgandResult result = emit(context, ARGAND_LANES_CURSOR, 0, at, 0);
    if (result != ARGAND_RESULT_OK) return result;
    lanes->state.has_cursor = true;
    lanes->state.cursor = at;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

/* The mark a key goes to. */
static uint32_t next_mark(const Lanes *lanes, uint32_t key)
{
    const Content *content = &lanes->model.content;
    const uint32_t place = lanes->state.selected == ARGAND_LANES_NONE ? ARGAND_LANES_NONE : place_of(content, lanes->state.selected);
    const Plan plan = plan_now(lanes);
    if (!content->mark_count) return ARGAND_LANES_NONE;
    if (place == ARGAND_LANES_NONE) {
        /* Nothing is selected: the first one that can be seen. */
        uint32_t from, to;
        for (uint32_t i = 0; i < content->mark_count; ++i) {
            const Mark *mark = &content->marks[i];
            const uint32_t line = content->lanes[mark->lane].first + mark->line;
            if (line >= plan.first && line < plan.first + plan.rows && span_of(&plan, mark, &from, &to)) return i;
        }
        return 0;
    }
    const Mark *mark = &content->marks[place];
    const Lane *lane = &content->lanes[mark->lane];
    switch (key) {
    case ARGAND_KEY_LEFT: return place > lane->begin ? place - 1 : place;
    case ARGAND_KEY_RIGHT: return place + 1 < lane->end ? place + 1 : place;
    case ARGAND_KEY_HOME: return lane->begin;
    case ARGAND_KEY_END: return lane->end - 1;
    default: break;
    }
    uint32_t to = mark->lane;
    do {
        if (key == ARGAND_KEY_UP ? !to : to + 1 == content->lane_count) return place;
        if (key == ARGAND_KEY_UP) --to; else ++to;
    } while (content->lanes[to].begin == content->lanes[to].end);
    /* The nearest: one that goes on at that time, or whose start or end is not far. */
    uint32_t best = content->lanes[to].begin;
    double least_far = DBL_MAX;
    for (uint32_t i = content->lanes[to].begin; i < content->lanes[to].end; ++i) {
        const Mark *other = &content->marks[i];
        const double far = other->start > mark->start ? other->start - mark->start : !other->open && other->end < mark->start ? mark->start - other->end : 0;
        if (far < least_far) { least_far = far; best = i; }
    }
    return best;
}

static ArgandResult key_lanes(Lanes *lanes, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const uint32_t key = argand_control_key(event, true);
    switch (key) {
    case ARGAND_KEY_LEFT: case ARGAND_KEY_RIGHT: case ARGAND_KEY_UP: case ARGAND_KEY_DOWN: case ARGAND_KEY_HOME: case ARGAND_KEY_END: {
        const uint32_t place = next_mark(lanes, key);
        return place == ARGAND_LANES_NONE ? ARGAND_RESULT_OK : select_mark(lanes, context, reply, place);
    }
    case ARGAND_KEY_PAGE_UP: return move_along(lanes, context, reply, -0.75);
    case ARGAND_KEY_PAGE_DOWN: return move_along(lanes, context, reply, 0.75);
    case ARGAND_KEY_ENTER: case ' ':
        if (event->data.key.state != ARGAND_KEY_PRESS || lanes->state.selected == ARGAND_LANES_NONE) return ARGAND_RESULT_OK;
        reply->consume = true;
        return emit(context, ARGAND_LANES_ACTIVATED, lanes->state.selected, 0, 0);
    default: return ARGAND_RESULT_OK;
    }
}

static ArgandResult type_lanes(Lanes *lanes, ArgandEventContext *context, ArgandByteView text, ArgandEventReply *reply)
{
    const Content *content = &lanes->model.content;
    if (text.count != 1) return ARGAND_RESULT_OK;
    switch (*text.data) {
    case '+': case '=': return zoom(lanes, context, reply, 1.5, middle(lanes));
    case '-': return zoom(lanes, context, reply, 1 / 1.5, middle(lanes));
    case '0': return view(lanes, context, reply, content->first, content->last);
    default: return ARGAND_RESULT_OK;
    }
}

static ArgandResult point_at(Lanes *lanes, ArgandEventContext *context, ArgandEventReply *reply, uint32_t place)
{
    const uint32_t name = place == ARGAND_LANES_NONE ? place : lanes->model.content.marks[place].name;
    if (name == lanes->pointed) return ARGAND_RESULT_OK;
    const ArgandResult result = emit(context, ARGAND_LANES_POINTED, name, 0, 0);
    if (result != ARGAND_RESULT_OK) return result;
    lanes->pointed = name;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult point_lanes(Lanes *lanes, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const ArgandPointerInput *pointer = &event->data.pointer;
    const Plan plan = plan_now(lanes);
    ArgandCellPoint at;
    const bool there = pointer->has_position && argand_event_local_position(context, &at), held = lanes->hold != FREE && lanes->pointer == pointer->id;
    if (!plan.width) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        if (lanes->hold != FREE || !there || pointer->button != ARGAND_BUTTON_PRIMARY || !argand_control_pointer_inside(lanes->node, pointer)) return ARGAND_RESULT_OK;
        const bool axis = plan.top && !at.y;
        lanes->hold = axis ? CURSOR : PRESSED;
        lanes->pointer = pointer->id;
        lanes->held_x = pointer->position.x;
        lanes->held_start = plan.start;
        lanes->held_end = plan.end;
        const uint32_t place = mark_at(lanes, &plan, at);
        lanes->held_mark = place == ARGAND_LANES_NONE ? place : lanes->model.content.marks[place].name;
        reply->capture = ARGAND_CAPTURE_TAKE;
        reply->yield = ARGAND_PRESS_YIELDS_TWO;
        reply->focus = lanes->node.tree->nodes[lanes->node.slot].options.focusable;
        reply->consume = true;
        return axis ? put_cursor(lanes, context, reply, (int64_t)at.x - plan.left) : ARGAND_RESULT_OK;
    }
    if (!held) return event->kind == ARGAND_EVENT_POINTER_MOVE && there ? point_at(lanes, context, reply, mark_at(lanes, &plan, at)) : ARGAND_RESULT_OK;
    reply->consume = true;
    ArgandResult result = ARGAND_RESULT_OK;
    if (there && lanes->hold == CURSOR) result = put_cursor(lanes, context, reply, (int64_t)at.x - plan.left);
    else if (there && (lanes->hold == PANNING || pointer->position.x != lanes->held_x)) {
        const double by = (lanes->held_end - lanes->held_start) * ((double)lanes->held_x - pointer->position.x) / plan.width;
        lanes->hold = PANNING;
        result = view(lanes, context, reply, lanes->held_start + by, lanes->held_end + by);
    }
    if (event->kind != ARGAND_EVENT_POINTER_UP || pointer->button != ARGAND_BUTTON_PRIMARY) return result;
    const bool click = lanes->hold == PRESSED && there;
    lanes->hold = FREE;
    reply->capture = ARGAND_CAPTURE_RELEASE;
    if (result != ARGAND_RESULT_OK || !click || lanes->held_mark == ARGAND_LANES_NONE) return result;
    const uint32_t place = mark_at(lanes, &plan, at);
    if (place == ARGAND_LANES_NONE || lanes->model.content.marks[place].name != lanes->held_mark) return ARGAND_RESULT_OK;
    result = select_mark(lanes, context, reply, place);
    return result == ARGAND_RESULT_OK ? emit(context, ARGAND_LANES_ACTIVATED, lanes->held_mark, 0, 0) : result;
}

static ArgandResult event_lanes(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Lanes *lanes = value;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    switch (event->kind) {
    case ARGAND_EVENT_KEY: return key_lanes(lanes, context, event, reply);
    case ARGAND_EVENT_TEXT: return type_lanes(lanes, context, event->data.text, reply);
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP: return point_lanes(lanes, context, event, reply);
    case ARGAND_EVENT_POINTER_CANCEL:
        if (lanes->hold != FREE && lanes->pointer == event->data.pointer_cancel.id) lanes->hold = FREE;
        return ARGAND_RESULT_OK;
    case ARGAND_EVENT_WHEEL: {
        const ArgandWheelInput *wheel = &event->data.wheel;
        const Plan plan = plan_now(lanes);
        ArgandCellPoint at;
        if (!plan.width) return ARGAND_RESULT_OK;
        const int32_t along = wheel->dx ? wheel->dx : wheel->modifiers & ARGAND_MOD_SHIFT ? wheel->dy : 0;
        if (wheel->dy && wheel->modifiers & ARGAND_MOD_CONTROL && argand_event_local_position(context, &at))
            return zoom(lanes, context, reply, wheel->dy < 0 ? 1.25 : 0.8, time_at(&plan, at.x > (int32_t)plan.left ? (int64_t)at.x - plan.left : 0));
        if (wheel->cells) {
            ArgandResult result = wheel->dy ? scroll(lanes, context, reply, wheel->dy) : ARGAND_RESULT_OK;
            if (result == ARGAND_RESULT_OK && wheel->dx) result = move_along(lanes, context, reply, (double)wheel->dx / plan.width);
            return result;
        }
        if (along) return move_along(lanes, context, reply, along < 0 ? -0.1 : 0.1);
        return wheel->dy ? scroll(lanes, context, reply, wheel->dy) : ARGAND_RESULT_OK;
    }
    case ARGAND_EVENT_FOCUS_GAIN: case ARGAND_EVENT_FOCUS_LOSS:
        if (event->kind == ARGAND_EVENT_FOCUS_LOSS) lanes->hold = FREE;
        return ARGAND_RESULT_OK;
    default: return ARGAND_RESULT_OK;
    }
}

static void dispose(void *value)
{
    Lanes *lanes = value;
    const ArgandAllocator allocator = lanes->allocator;
    argand_row_source_detach(&lanes->user);
    drop_model(&allocator, &lanes->model);
    argand_release(&allocator, lanes, sizeof *lanes, ARGAND_ALIGNMENT(Lanes));
}

static const ArgandComponentOps lanes_ops = {
    .measure=measure, .layout=argand_control_leaf, .paint=paint_lanes, .event=event_lanes, .update=update_lanes, .dispose=dispose,
};

/* ---------------------------------------------------------------- the calls */

static ArgandResult selected_read(const void *value, ArgandValue *out)
{
    const uint32_t mark = ((const Lanes *)value)->state.selected;
    *out = (ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=mark == ARGAND_LANES_NONE ? UINT64_MAX : mark};
    return ARGAND_RESULT_OK;
}

static ArgandResult selected_prepare(const void *value, ArgandValue selection, void **prepared)
{
    (void)prepared;
    const Lanes *lanes = value;
    if (selection.as.u64 == UINT64_MAX) return ARGAND_RESULT_OK;
    return selection.as.u64 < ARGAND_LANES_NONE && place_of(&lanes->model.content, (uint32_t)selection.as.u64) != ARGAND_LANES_NONE ?
        ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

static void selected_finish(void *value, ArgandValue selection, void *prepared, bool commit)
{
    (void)prepared;
    if (commit) ((Lanes *)value)->state.selected = selection.as.u64 == UINT64_MAX ? ARGAND_LANES_NONE : (uint32_t)selection.as.u64;
}

static const ArgandPropertyDescriptor properties[] = {
    {ARGAND_PROPERTY_SELECTED,ARGAND_VALUE_U64,ARGAND_INVALIDATE_PAINT,selected_read,selected_prepare,selected_finish},
};

static void attach(Lanes *lanes)
{
    lanes->user.tree = lanes->node.tree;
    lanes->user.change = source_changed;
    if (lanes->model.source) argand_row_source_attach(lanes->model.source, &lanes->user);
}

ArgandResult argand_lanes_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandLanesOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    Lanes *lanes = argand_allocate(&tree->allocator, sizeof *lanes, ARGAND_ALIGNMENT(Lanes));
    if (lanes) {
        *lanes = (Lanes){.allocator=tree->allocator,.state={.selected=ARGAND_LANES_NONE},.pointed=ARGAND_LANES_NONE};
        result = make_model(&lanes->allocator, options, &lanes->state, &lanes->model);
        if (result != ARGAND_RESULT_OK) dispose(lanes);
    } else result = ARGAND_RESULT_ALLOCATION_FAILED;
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_tree_mount(tree, parent, &lanes_ops, lanes, mount, &lanes->node);
    if (result == ARGAND_RESULT_OK) {
        ArgandNode *node = &tree->nodes[lanes->node.slot];
        node->closed = true;
        node->updated = true;      /* There is nothing to do until a source changes. */
        node->updated_at = tree->watermark;
        attach(lanes);
        argand_tree_describes(tree, lanes->node, describe_lanes);
        argand_property_stock_table(tree, lanes->node, properties, sizeof properties / sizeof properties[0]);
        *out = lanes->node;
    } else {
        tree->busy = true;
        dispose(lanes);
        tree->busy = false;
    }
    return result;
}

ArgandResult argand_lanes_configure(ArgandTree *tree, ArgandNodeId node, const ArgandLanesOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *value;
    ArgandResult result = argand_control_lookup(tree, node, &lanes_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    Lanes *lanes = value;
    Model model;
    ArgandLanesState state = lanes->state;
    tree->busy = true;
    result = make_model(&lanes->allocator, options, &state, &model);
    if (result == ARGAND_RESULT_OK) {
        const double last = lanes->model.content.last;
        argand_row_source_detach(&lanes->user);
        drop_model(&lanes->allocator, &lanes->model);
        lanes->model = model;
        lanes->state = state;
        lanes->reread = false;
        lanes->held_mark = ARGAND_LANES_NONE;       /* A press on what was there is no click on what is there now. */
        if (place_of(&model.content, lanes->pointed) == ARGAND_LANES_NONE) lanes->pointed = ARGAND_LANES_NONE;
        if (!options->state) follow(lanes, last);
        attach(lanes);
        argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_LAYOUT);
    }
    tree->busy = false;
    return result;
}

ArgandResult argand_lanes_set(ArgandTree *tree, ArgandNodeId node, ArgandLanesState state)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *value;
    ArgandResult result = argand_control_lookup(tree, node, &lanes_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    Lanes *lanes = value;
    if ((result = check_state(&lanes->model, state)) != ARGAND_RESULT_OK) return result;
    lanes->state = state.selected != lanes->state.selected ? revealed(lanes, state) : state;
    argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_lanes_view(const ArgandTree *tree, ArgandNodeId node, ArgandLanesView *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    void *value;
    const ArgandResult result = argand_control_lookup(tree, node, &lanes_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    const Lanes *lanes = value;
    const Content *content = &lanes->model.content;
    const Plan plan = plan_now(lanes);
    *out = (ArgandLanesView){lanes->state,plan.start,plan.end,content->first,content->last,content->lane_count,
                             lanes->model.source ? content->names : content->mark_count,content->lines,least(plan.rows, content->lines),lanes->pointed};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_lanes_place(const ArgandTree *tree, ArgandNodeId node, uint32_t mark, bool *visible, ArgandCellRect *out)
{
    if (!visible || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    void *value;
    const ArgandResult result = argand_control_lookup(tree, node, &lanes_ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    const Lanes *lanes = value;
    const Content *content = &lanes->model.content;
    const uint32_t place = place_of(content, mark);
    if (place == ARGAND_LANES_NONE) return ARGAND_RESULT_OUT_OF_RANGE;
    const Plan plan = plan_now(lanes);
    const uint32_t line = content->lanes[content->marks[place].lane].first + content->marks[place].line;
    uint32_t from, to;
    *visible = line >= plan.first && line < plan.first + plan.rows && span_of(&plan, &content->marks[place], &from, &to);
    *out = *visible ? (ArgandCellRect){{(int32_t)(plan.left + from),(int32_t)(plan.top + line - plan.first)},{to - from,1}} : (ArgandCellRect){0};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_lanes_event_decode(ArgandEventIntentView intent, ArgandLanesEvent *out)
{
    if (!out || intent.intent.kind != ARGAND_INTENT_LANES || intent.payload_kind != ARGAND_INTENT_FIELDS || !intent.fields || intent.field_count != 4)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    for (unsigned i = 0; i < 4; ++i)
        if (intent.fields[i].id != i + 1 || intent.fields[i].value.kind != (i < 2 ? ARGAND_VALUE_U64 : ARGAND_VALUE_REAL)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t kind = intent.fields[0].value.as.u64, which = intent.fields[1].value.as.u64;
    const double start = intent.fields[2].value.as.real, end = intent.fields[3].value.as.real;
    if (kind > ARGAND_LANES_SCROLLED || which > ARGAND_LANES_NONE || !finite_number(start) || !finite_number(end) ||
        (which == ARGAND_LANES_NONE && kind != ARGAND_LANES_POINTED) || (kind == ARGAND_LANES_VIEWED && !(end > start))) return ARGAND_RESULT_INVALID_ARGUMENT;
    const bool names = kind <= ARGAND_LANES_POINTED;
    *out = (ArgandLanesEvent){.kind=(ArgandLanesEventKind)kind,.mark=names ? (uint32_t)which : ARGAND_LANES_NONE,
                              .line=kind == ARGAND_LANES_SCROLLED ? (uint32_t)which : 0,.start=start,.end=end};
    return ARGAND_RESULT_OK;
}
