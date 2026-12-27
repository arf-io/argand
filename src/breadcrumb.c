#include <argand/breadcrumb.h>
#include <argand/placement.h>
#include <argand/skin.h>

#include "allocator.h"
#include "controls_internal.h"
#include "reading_internal.h"

typedef struct Part {
    ArgandText *text;
    uint32_t columns;
} Part;

typedef struct CrumbsModel {
    Part *parts;
    size_t count;
    ArgandControlStyle style;
    bool ascii;
} CrumbsModel;

typedef struct Crumbs {
    ArgandAllocator allocator;
    ArgandNodeId node, list;
    CrumbsModel model;
    size_t current;      /* the part the keys act on */
    size_t from, to;     /* the parts in the open list: those folded when it opened */
    size_t highlighted;  /* the part lit in the open list, or ARGAND_BREADCRUMB_NONE */
    bool open;
} Crumbs;

typedef struct CrumbsList {
    ArgandAllocator allocator;
    ArgandNodeId crumbs;
} CrumbsList;

ARGAND_DECLARE_ALIGNMENT(Part);
ARGAND_DECLARE_ALIGNMENT(Crumbs);
ARGAND_DECLARE_ALIGNMENT(CrumbsList);

static const ArgandComponentOps crumbs_ops, list_ops;

/* ---- the model ---- */

static void dispose_model(const ArgandAllocator *allocator, CrumbsModel model)
{
    if (!model.parts) return;
    for (size_t i = 0; i < model.count; ++i) argand_text_destroy(model.parts[i].text);
    argand_release(allocator,model.parts,model.count*sizeof(Part),ARGAND_ALIGNMENT(Part));
}

static ArgandResult copy_part(const ArgandAllocator *allocator, ArgandByteView bytes, ArgandWidthPolicy width, Part *out)
{
    if (!bytes.count) return ARGAND_RESULT_OK;
    ArgandResult result = argand_text_create(argand_control_allocator(allocator),bytes,&out->text);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandTextLayout *layout;
    result = argand_control_text_layout(allocator,out->text,width,ARGAND_WRAP_NONE,
                                        (ArgandConstraints){.rows={.min=0,.max=1,.bounded=true}},false,&layout);
    if (result != ARGAND_RESULT_OK) return result;
    out->columns = argand_text_layout_size(layout).columns;
    argand_text_layout_destroy(layout);
    return ARGAND_RESULT_OK;
}

static ArgandResult copy_model(const ArgandAllocator *allocator, const ArgandBreadcrumbOptions *options, CrumbsModel *out)
{
    if (!options || (options->count && !options->parts)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle style = options->style ? *options->style : argand_control_style_default();
    if (!argand_control_style_valid(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < options->count; ++i)
        if (options->parts[i].count && !options->parts[i].data) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->count > INT32_MAX || options->count > SIZE_MAX / sizeof(Part)) return ARGAND_RESULT_OUT_OF_RANGE;
    CrumbsModel model = {.count=options->count,.style=style,.ascii=options->ascii};
    if (model.count) {
        model.parts = argand_allocate(allocator,model.count*sizeof(Part),ARGAND_ALIGNMENT(Part));
        if (!model.parts) return ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; i < model.count; ++i) model.parts[i] = (Part){0};
        for (size_t i = 0; i < model.count; ++i) {
            const ArgandResult result = copy_part(allocator,options->parts[i],style.width,&model.parts[i]);
            if (result != ARGAND_RESULT_OK) {
                dispose_model(allocator,model);
                return result;
            }
        }
    }
    *out = model;
    return ARGAND_RESULT_OK;
}

/* ---- the row ----
 * A part takes its text and a column either side; one column between two parts holds the guillemet. Parts that do
 * not fit fold into an ellipsis after the first. */

static uint64_t part_width(const Crumbs *c, size_t i)
{
    return (uint64_t)c->model.parts[i].columns + 2;
}

static uint32_t more_width(const Crumbs *c)
{
    return c->model.ascii ? 5u : 3u;
}

/* The first of the last parts shown in `columns`; the parts from 1 up to it fold into the ellipsis. 1 when nothing
 * folds, 0 when there are no parts. */
static size_t first_shown(const Crumbs *c, uint32_t columns)
{
    const size_t n = c->model.count;
    if (n < 3) return n ? 1 : 0;
    const uint64_t head = part_width(c, 0);
    uint64_t rest = 0;
    for (size_t i = 1; i < n; ++i) rest += 1 + part_width(c, i);
    if (head + rest <= columns) return 1;
    for (size_t s = 2; s < n; ++s) {
        rest -= 1 + part_width(c, s - 1);
        if (head + 1 + more_width(c) + rest <= columns) return s;
    }
    return n - 1;
}

static bool folded(size_t shown, size_t part)
{
    return shown > 1 && part >= 1 && part < shown;
}

typedef struct Slot {
    size_t part;
    bool more;
    uint64_t x, width;
} Slot;

typedef struct Row {
    const Crumbs *crumbs;
    size_t shown;
    Slot slot;
    bool done;
} Row;

static Row row_of(const Crumbs *c, uint32_t columns)
{
    Row row = {.crumbs=c,.shown=first_shown(c, columns),.done=!c->model.count};
    if (!row.done) row.slot = (Slot){.part=0,.x=0,.width=part_width(c, 0)};
    return row;
}

static void row_next(Row *row)
{
    const Crumbs *c = row->crumbs;
    Slot next = {.x = row->slot.x + row->slot.width + 1};
    if (!row->slot.more && row->slot.part == 0 && row->shown > 1) {
        next.more = true;
        next.part = 1;
        next.width = more_width(c);
    } else {
        next.part = row->slot.more ? row->shown : row->slot.part + 1;
        if (next.part >= c->model.count) {
            row->done = true;
            return;
        }
        next.width = part_width(c, next.part);
    }
    row->slot = next;
}

static bool framed(ArgandCellRect rect) { return rect.size.columns >= 3 && rect.size.rows >= 3; }

/* Where the open list goes in a node of `size`: below the ellipsis, as wide as its longest part. Nothing when the
 * list is closed or the parts that fold have changed since it opened. */
static ArgandCellRect list_rect(const Crumbs *c, ArgandCellSize size)
{
    if (!c->open || !size.columns || !size.rows || first_shown(c, size.columns) != c->to || c->from >= c->to)
        return (ArgandCellRect){{0,0},{0,0}};
    uint32_t widest = 0;
    for (size_t i = c->from; i < c->to; ++i)
        if (c->model.parts[i].columns > widest) widest = c->model.parts[i].columns;
    const uint64_t columns = (uint64_t)widest + 4, rows = (uint64_t)(c->to - c->from) + 2;
    const ArgandCellSize want = {columns > INT32_MAX ? INT32_MAX : (uint32_t)columns, rows > INT32_MAX ? INT32_MAX : (uint32_t)rows};
    const uint64_t x = part_width(c, 0) + 1;
    const ArgandCellRect anchor = {{x > INT32_MAX ? INT32_MAX : (int32_t)x,0},{more_width(c),1}};
    ArgandPlaced placed;
    if (argand_place(anchor,want,(ArgandCellRect){{0,0},size},ARGAND_PLACE_BELOW,ARGAND_ALIGN_START,&placed) != ARGAND_RESULT_OK)
        return (ArgandCellRect){{0,0},{0,0}};
    return placed.rect;
}

/* The list's first row shown, so that the lit part is in view. */
static size_t first_row(const Crumbs *c, ArgandCellRect rect)
{
    const uint32_t edge = framed(rect) ? 1 : 0;
    const size_t shown = rect.size.rows > 2*edge ? rect.size.rows - 2*edge : 0;
    const size_t row = c->highlighted != ARGAND_BREADCRUMB_NONE && c->highlighted >= c->from ? c->highlighted - c->from : 0;
    return shown && row >= shown ? row - shown + 1 : 0;
}

static bool inside(ArgandCellRect rect, ArgandCellPoint at)
{
    return at.x >= rect.origin.x && at.y >= rect.origin.y &&
           (int64_t)at.x < (int64_t)rect.origin.x + rect.size.columns && (int64_t)at.y < (int64_t)rect.origin.y + rect.size.rows;
}

/* The part at a point in the open list, or ARGAND_BREADCRUMB_NONE. */
static size_t list_part(const Crumbs *c, ArgandCellRect rect, ArgandCellPoint at)
{
    const int64_t edge = framed(rect) ? 1 : 0;
    const int64_t row = (int64_t)at.y - rect.origin.y - edge, column = (int64_t)at.x - rect.origin.x;
    if (row < 0 || row >= (int64_t)rect.size.rows - 2*edge || column < edge || column >= (int64_t)rect.size.columns - edge)
        return ARGAND_BREADCRUMB_NONE;
    const size_t part = c->from + first_row(c, rect) + (size_t)row;
    return part < c->to ? part : ARGAND_BREADCRUMB_NONE;
}

/* ---- measure, layout and paint ---- */

static bool is_list(const ArgandTree *tree, ArgandNodeId node)
{
    return tree->nodes[node.slot].ops.measure == list_ops.measure;
}

static ArgandResult measure_crumbs(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    const Crumbs *c = value;
    uint64_t columns = 0, rows = 0;
    for (size_t i = 0; i < c->model.count; ++i) columns += (i ? 1 : 0) + part_width(c, i);
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_measure_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        ArgandCellSize size;
        result = argand_measure_child(context,child,(ArgandConstraints){0},&size);
        if (result != ARGAND_RESULT_OK) return result;
        if (is_list(child.tree,child)) continue;
        if (size.columns > columns) columns = size.columns;
        if (size.rows > rows) rows = size.rows;
    }
    if (bounds.columns.bounded) columns = bounds.columns.max;
    ++rows;
    *out = argand_control_fit((ArgandCellSize){columns > UINT32_MAX ? UINT32_MAX : (uint32_t)columns,
                                               rows > UINT32_MAX ? UINT32_MAX : (uint32_t)rows},bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult arrange_crumbs(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    const Crumbs *c = value;
    const uint32_t bar = size.rows ? 1 : 0;
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        if (is_list(child.tree,child)) {
            const ArgandCellRect rect = list_rect(c, size);
            if (!rect.size.columns) continue;
            result = argand_layout_place(context,child,rect,1,NULL);
        } else {
            result = argand_layout_place(context,child,(ArgandCellRect){{0,(int32_t)bar},{size.columns,size.rows-bar}},0,NULL);
        }
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_glyph(ArgandPaintContext *paint, int32_t x, int32_t y, const ArgandGlyph *glyph, ArgandCellStyle colors)
{
    return argand_paint_glyph(paint,(ArgandCellPoint){x,y},(ArgandByteView){.data=glyph->utf8,.count=glyph->length},1,colors);
}

static ArgandResult paint_part(const Crumbs *c, ArgandPaintContext *paint, size_t i, uint32_t x, uint32_t y,
                               uint32_t columns, ArgandCellStyle colors)
{
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{(int32_t)x,(int32_t)y},{columns,1}},colors.background);
    const ArgandText *text = c->model.parts[i].text;
    if (result == ARGAND_RESULT_OK && text && columns > 1)
        result = argand_control_draw_label(&c->allocator,text,c->model.style.width,paint,x+1,y,columns-1,colors);
    return result;
}

static ArgandResult paint_more(const Crumbs *c, ArgandPaintContext *paint, uint32_t x, uint32_t columns, ArgandCellStyle colors)
{
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{(int32_t)x,0},{columns,1}},colors.background);
    const ArgandGlyph dot = argand_glyph_text(c->model.ascii ? "." : "\xe2\x80\xa6");
    const uint32_t dots = c->model.ascii ? 3u : 1u;
    for (uint32_t i = 0; i < dots && i + 1 < columns && result == ARGAND_RESULT_OK; ++i)
        result = paint_glyph(paint,(int32_t)(x+1+i),0,&dot,colors);
    return result;
}

static ArgandResult paint_crumbs(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Crumbs *c = value;
    if (!size.rows || !size.columns) return ARGAND_RESULT_OK;
    const ArgandControlStyle *style = &c->model.style;
    const bool focused = argand_node_same(argand_tree_focus(c->node.tree), c->node);
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,0},{size.columns,1}},style->normal.background);
    const ArgandGlyph between = argand_glyph_text(c->model.ascii ? ">" : "\xe2\x80\xba");
    for (Row row = row_of(c, size.columns); !row.done && row.slot.x < size.columns && result == ARGAND_RESULT_OK; row_next(&row)) {
        const Slot slot = row.slot;
        const uint32_t room = (uint32_t)(size.columns - slot.x < slot.width ? size.columns - slot.x : slot.width);
        const bool keys = slot.more ? folded(row.shown, c->current) : slot.part == c->current;
        const bool last = !slot.more && slot.part + 1 == c->model.count;
        const ArgandCellStyle colors = keys && focused ? style->focused :
                                       (slot.more && c->open) || last ? style->engaged : style->normal;
        result = slot.more ? paint_more(c,paint,(uint32_t)slot.x,room,colors)
                           : paint_part(c,paint,slot.part,(uint32_t)slot.x,0,room,colors);
        if (result == ARGAND_RESULT_OK && !last && slot.x + slot.width < size.columns)
            result = paint_glyph(paint,(int32_t)(slot.x + slot.width),0,&between,style->normal);
    }
    return result;
}

static const Crumbs *crumbs_of(const CrumbsList *list)
{
    const ArgandTree *tree = list->crumbs.tree;
    return tree && argand_node_live(tree,list->crumbs) ? tree->nodes[list->crumbs.slot].state : NULL;
}

static ArgandResult paint_frame(const Crumbs *c, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandBorderGlyphs g = argand_border_glyphs(c->model.ascii ? ARGAND_BORDER_ASCII : ARGAND_BORDER_SQUARE);
    const ArgandCellStyle colors = c->model.style.normal;
    const int32_t right = (int32_t)size.columns - 1, bottom = (int32_t)size.rows - 1;
    ArgandResult result = ARGAND_RESULT_OK;
    for (int32_t x = 1; x < right && result == ARGAND_RESULT_OK; ++x) {
        result = paint_glyph(paint,x,0,&g.horizontal,colors);
        if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,x,bottom,&g.horizontal,colors);
    }
    for (int32_t y = 1; y < bottom && result == ARGAND_RESULT_OK; ++y) {
        result = paint_glyph(paint,0,y,&g.vertical,colors);
        if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,right,y,&g.vertical,colors);
    }
    if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,0,0,&g.top_left,colors);
    if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,right,0,&g.top_right,colors);
    if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,0,bottom,&g.bottom_left,colors);
    if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,right,bottom,&g.bottom_right,colors);
    return result;
}

static ArgandResult paint_list(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Crumbs *c = crumbs_of(value);
    if (!c || !c->open || c->from >= c->to || !size.columns || !size.rows) return ARGAND_RESULT_OK;
    const ArgandControlStyle *style = &c->model.style;
    const ArgandCellRect rect = {{0,0},size};
    const uint32_t edge = framed(rect) ? 1 : 0;
    ArgandResult result = argand_paint_fill(paint,rect,style->normal.background);
    if (result == ARGAND_RESULT_OK && edge) result = paint_frame(c,paint,size);
    const size_t first = c->from + first_row(c, rect);
    for (uint32_t y = 0; y + 2*edge < size.rows && first + y < c->to && result == ARGAND_RESULT_OK; ++y) {
        const size_t part = first + y;
        result = paint_part(c,paint,part,edge,y+edge,size.columns-2*edge,part == c->highlighted ? style->engaged : style->normal);
    }
    return result;
}

/* ---- input ---- */

static void raise_to(ArgandEventReply *reply, ArgandInvalidation level)
{
    if (reply->invalidate < level) reply->invalidate = level;
}

static void close_list(Crumbs *c, ArgandEventReply *reply)
{
    if (!c->open) return;
    c->open = false;
    c->highlighted = ARGAND_BREADCRUMB_NONE;
    if (reply) raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
}

static void open_list(Crumbs *c, size_t shown, ArgandEventReply *reply)
{
    c->open = true;
    c->from = 1;
    c->to = shown;
    c->highlighted = folded(shown, c->current) ? c->current : 1;
    raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
}

/* A person's choice: the intent is staged before anything changes. */
static ArgandResult choose(Crumbs *c, size_t index, ArgandEventContext *context, ArgandEventReply *reply)
{
    unsigned char payload[8];
    for (int i = 0; i < 8; ++i) payload[i] = (unsigned char)((uint64_t)index >> (8*i));
    const ArgandResult result = argand_event_emit(context,ARGAND_INTENT_BREADCRUMB,(ArgandByteView){.data=(const char *)payload,.count=sizeof payload});
    if (result != ARGAND_RESULT_OK) return result;
    c->current = index;
    close_list(c, reply);
    raise_to(reply, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

/* The width the node was last published at: what the person sees. */
static uint32_t shown_columns(const Crumbs *c)
{
    const ArgandPlacement *placement = argand_tree_placement(c->node.tree, c->node);
    return placement ? placement->surface.bounds.size.columns : 0;
}

static ArgandResult key_list(Crumbs *c, ArgandEventContext *context, const ArgandKeyInput *key, ArgandEventReply *reply)
{
    /* The open list takes every key but Tab, which closes it and moves the focus on. */
    if (key->key == ARGAND_KEY_TAB) {
        close_list(c, reply);
        return ARGAND_RESULT_OK;
    }
    reply->consume = true;
    if (key->state == ARGAND_KEY_RELEASE) return ARGAND_RESULT_OK;
    size_t lit = c->highlighted;
    switch (key->key) {
    case ARGAND_KEY_ESCAPE: close_list(c, reply); return ARGAND_RESULT_OK;
    case ARGAND_KEY_HOME: lit = c->from; break;
    case ARGAND_KEY_END: lit = c->to - 1; break;
    case ARGAND_KEY_UP: lit = lit == ARGAND_BREADCRUMB_NONE || lit <= c->from ? c->to - 1 : lit - 1; break;
    case ARGAND_KEY_DOWN: lit = lit == ARGAND_BREADCRUMB_NONE || lit + 1 >= c->to ? c->from : lit + 1; break;
    case ARGAND_KEY_ENTER: case ' ':
        return lit == ARGAND_BREADCRUMB_NONE ? ARGAND_RESULT_OK : choose(c, lit, context, reply);
    default: return ARGAND_RESULT_OK;
    }
    c->highlighted = lit;
    raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

static ArgandResult key_crumbs(Crumbs *c, ArgandEventContext *context, const ArgandKeyInput *key, ArgandEventReply *reply)
{
    const size_t count = c->model.count;
    if (!count) return ARGAND_RESULT_OK;
    if (c->open) return key_list(c, context, key, reply);
    /* Only keys to the breadcrumb itself: a key from inside the content stays the content's. */
    if (key->state == ARGAND_KEY_RELEASE || argand_event_phase(context) != ARGAND_EVENT_TARGET || key->modifiers)
        return ARGAND_RESULT_OK;
    const size_t shown = first_shown(c, shown_columns(c)), at = c->current;
    const bool more = folded(shown, at);
    size_t next;
    switch (key->key) {
    case ARGAND_KEY_LEFT:
        if (!at) return ARGAND_RESULT_OK;
        next = more ? 0 : shown > 1 && at == shown ? 1 : at - 1;
        break;
    case ARGAND_KEY_RIGHT:
        if (!more && at + 1 >= count) return ARGAND_RESULT_OK;
        next = more ? shown : at + 1;
        break;
    case ARGAND_KEY_HOME: next = 0; break;
    case ARGAND_KEY_END: next = count - 1; break;
    case ARGAND_KEY_DOWN:
        if (!more) return ARGAND_RESULT_OK;
        reply->consume = true;
        open_list(c, shown, reply);
        return ARGAND_RESULT_OK;
    case ARGAND_KEY_ENTER: case ' ':
        reply->consume = true;
        if (more) {
            open_list(c, shown, reply);
            return ARGAND_RESULT_OK;
        }
        return choose(c, at, context, reply);
    default: return ARGAND_RESULT_OK;
    }
    reply->consume = true;
    if (next != at) {
        c->current = next;
        raise_to(reply, ARGAND_INVALIDATE_PAINT);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult pointer_crumbs(Crumbs *c, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const ArgandPlacement *placement = argand_tree_placement(c->node.tree, c->node);
    ArgandCellPoint at;
    if (!placement || !argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
    const ArgandCellSize size = placement->surface.bounds.size;
    const size_t shown = first_shown(c, size.columns);
    if (c->open && shown != c->to) close_list(c, reply);
    const ArgandCellRect rect = list_rect(c, size);
    if (c->open && inside(rect, at)) {
        reply->consume = true;
        const size_t part = list_part(c, rect, at);
        if (event->kind == ARGAND_EVENT_POINTER_DOWN && part != ARGAND_BREADCRUMB_NONE) return choose(c, part, context, reply);
        if (event->kind == ARGAND_EVENT_POINTER_MOVE && part != ARGAND_BREADCRUMB_NONE && part != c->highlighted) {
            c->highlighted = part;
            raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
        }
        return ARGAND_RESULT_OK;
    }
    if (event->kind != ARGAND_EVENT_POINTER_DOWN) return ARGAND_RESULT_OK;
    if (size.rows && at.y == 0 && at.x >= 0 && (uint32_t)at.x < size.columns) {
        const bool focus = argand_event_phase(context) == ARGAND_EVENT_TARGET &&
                           c->node.tree->nodes[c->node.slot].options.focusable &&
                           !argand_node_same(argand_tree_focus(c->node.tree), c->node);
        for (Row row = row_of(c, size.columns); !row.done; row_next(&row)) {
            if ((uint64_t)at.x < row.slot.x || (uint64_t)at.x >= row.slot.x + row.slot.width) continue;
            reply->consume = true;
            ArgandResult result = ARGAND_RESULT_OK;
            if (!row.slot.more) {
                result = choose(c, row.slot.part, context, reply);
            } else if (c->open) {
                close_list(c, reply);
            } else {
                open_list(c, shown, reply);
            }
            if (result == ARGAND_RESULT_OK && focus) reply->focus = true;
            return result;
        }
    }
    if (c->open) {
        reply->consume = true;
        close_list(c, reply);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult event_crumbs(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Crumbs *c = value;
    const ArgandEventPhase phase = argand_event_phase(context);
    if (phase == ARGAND_EVENT_BUBBLE) return ARGAND_RESULT_OK;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
        return key_crumbs(c, context, &event->data.key, reply);
    case ARGAND_EVENT_TEXT: case ARGAND_EVENT_PASTE:
        if (c->open) reply->consume = true;
        return ARGAND_RESULT_OK;
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP:
        return pointer_crumbs(c, context, event, reply);
    case ARGAND_EVENT_FOCUS_GAIN: case ARGAND_EVENT_FOCUS_LOSS:
        if (phase != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
        if (event->kind == ARGAND_EVENT_FOCUS_LOSS) close_list(c, reply);
        raise_to(reply, ARGAND_INVALIDATE_PAINT);
        return ARGAND_RESULT_OK;
    default:
        return ARGAND_RESULT_OK;
    }
}

/* ---- lifetime ---- */

static void dispose_crumbs(void *value)
{
    Crumbs *c = value;
    const ArgandAllocator allocator = c->allocator;
    dispose_model(&allocator,c->model);
    argand_release(&allocator,c,sizeof(*c),ARGAND_ALIGNMENT(Crumbs));
}

static ArgandResult measure_list(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = argand_control_fit((ArgandCellSize){0,0},bounds);
    return ARGAND_RESULT_OK;
}

static void dispose_list(void *value)
{
    CrumbsList *list = value;
    const ArgandAllocator allocator = list->allocator;
    argand_release(&allocator,list,sizeof(*list),ARGAND_ALIGNMENT(CrumbsList));
}

/* The parts one after another; those that are folded are in the list that their ellipsis opens. The last is where one is. */
static ArgandResult describe_crumbs(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Crumbs *c = value;
    const bool focused = argand_node_same(argand_tree_focus(c->node.tree), c->node);
    ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_GROUP,.bounds={{0,0},{size.columns,1}}});
    argand_reading_in(context);
    for (Row row = row_of(c, size.columns); !row.done && row.slot.x < size.columns && result == ARGAND_RESULT_OK; row_next(&row)) {
        const Slot slot = row.slot;
        const uint32_t room = (uint32_t)(size.columns - slot.x < slot.width ? size.columns - slot.x : slot.width);
        const bool keys = slot.more ? folded(row.shown, c->current) : slot.part == c->current;
        ReadingPart part = {.role=slot.more ? ARGAND_ROLE_SELECT : ARGAND_ROLE_LINK,.state=keys && focused ? ARGAND_READING_HIGHLIGHTED : 0,
                            .bounds={{(int32_t)slot.x,0},{room,1}}};
        if (slot.more) part.state |= c->open ? ARGAND_READING_EXPANDED : ARGAND_READING_COLLAPSED;
        else {
            part.name = argand_reading_of(c->model.parts[slot.part].text);
            part.place = slot.part + 1;
            part.places = c->model.count;
            if (part.place == part.places) part.state |= ARGAND_READING_SELECTED;
        }
        result = argand_reading_say(context,&part);
        if (!slot.more || result != ARGAND_RESULT_OK) continue;
        argand_reading_in(context);
        result = argand_reading_child(context,c->list);
        argand_reading_out(context);
    }
    argand_reading_out(context);
    return result;
}

static ArgandResult describe_list(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Crumbs *c = crumbs_of(value);
    if (!c || !c->open || c->from >= c->to) return ARGAND_RESULT_OK;
    const ArgandCellRect rect = {{0,0},size};
    const uint32_t edge = framed(rect) ? 1 : 0;
    const size_t first = c->from + first_row(c, rect);
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t y = 0; y + 2*edge < size.rows && first + y < c->to && result == ARGAND_RESULT_OK; ++y)
        result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_LINK,.name=argand_reading_of(c->model.parts[first + y].text),
            .state=first + y == c->highlighted ? ARGAND_READING_HIGHLIGHTED : 0,.bounds={{(int32_t)edge,(int32_t)(y + edge)},{size.columns - 2*edge,1}},
            .place=first + y + 1,.places=c->model.count});
    return result;
}

static const ArgandComponentOps crumbs_ops = {.measure=measure_crumbs,.layout=arrange_crumbs,.update=NULL,.paint=paint_crumbs,
                                              .event=event_crumbs,.dispose=dispose_crumbs};
static const ArgandComponentOps list_ops = {.measure=measure_list,.layout=argand_control_leaf,.update=NULL,.paint=paint_list,
                                            .event=NULL,.dispose=dispose_list};

/* Allocations made outside callbacks are marked busy, as the other stock parts do. */
static void *take(ArgandTree *tree, const ArgandAllocator *allocator, size_t size, size_t alignment)
{
    tree->busy = true;
    void *memory = argand_allocate(allocator,size,alignment);
    tree->busy = false;
    return memory;
}

static ArgandResult new_model(ArgandTree *tree, const ArgandAllocator *allocator, const ArgandBreadcrumbOptions *options,
                              CrumbsModel *out)
{
    tree->busy = true;
    const ArgandResult result = copy_model(allocator,options,out);
    tree->busy = false;
    return result;
}

ArgandResult argand_breadcrumb_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                     const ArgandBreadcrumbOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    CrumbsModel model;
    if ((result = new_model(tree,&tree->allocator,options,&model)) != ARGAND_RESULT_OK) return result;
    Crumbs *c = take(tree,&tree->allocator,sizeof(*c),ARGAND_ALIGNMENT(Crumbs));
    CrumbsList *list = take(tree,&tree->allocator,sizeof(*list),ARGAND_ALIGNMENT(CrumbsList));
    if (!c || !list) {
        tree->busy = true;
        if (c) argand_release(&tree->allocator,c,sizeof(*c),ARGAND_ALIGNMENT(Crumbs));
        if (list) argand_release(&tree->allocator,list,sizeof(*list),ARGAND_ALIGNMENT(CrumbsList));
        dispose_model(&tree->allocator,model);
        tree->busy = false;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *c = (Crumbs){.allocator=tree->allocator,.model=model,.current=model.count ? model.count - 1 : 0,
                  .highlighted=ARGAND_BREADCRUMB_NONE};
    *list = (CrumbsList){.allocator=tree->allocator};
    ArgandNodeId node;
    result = argand_tree_mount(tree,parent,&crumbs_ops,c,mount,&node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_crumbs(c);
        dispose_list(list);
        tree->busy = false;
        return result;
    }
    c->node = node;
    list->crumbs = node;
    argand_tree_describes(tree,node,describe_crumbs);
    result = argand_tree_mount(tree,node,&list_ops,list,(ArgandMountOptions){.enabled=true,.hit_testable=true},&c->list);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_list(list);
        tree->busy = false;
        (void)argand_tree_remove(tree,node);
        return result;
    }
    argand_tree_describes(tree,c->list,describe_list);
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_crumbs(const ArgandTree *tree, ArgandNodeId node, Crumbs **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&crumbs_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_breadcrumb_configure(ArgandTree *tree, ArgandNodeId node, const ArgandBreadcrumbOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Crumbs *c;
    ArgandResult result = get_crumbs(tree,node,&c);
    if (result != ARGAND_RESULT_OK) return result;
    CrumbsModel model;
    if ((result = new_model(tree,&c->allocator,options,&model)) != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    dispose_model(&c->allocator,c->model);
    tree->busy = false;
    c->model = model;
    c->current = model.count ? model.count - 1 : 0;
    c->open = false;
    c->highlighted = ARGAND_BREADCRUMB_NONE;
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_breadcrumb_get(const ArgandTree *tree, ArgandNodeId node, ArgandBreadcrumbState *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Crumbs *c;
    const ArgandResult result = get_crumbs(tree,node,&c);
    if (result != ARGAND_RESULT_OK) return result;
    const size_t shown = first_shown(c, shown_columns(c));
    *out = (ArgandBreadcrumbState){.current=c->current,.hidden_from=shown > 1 ? 1 : c->model.count,
        .hidden_to=shown > 1 ? shown : c->model.count,.highlighted=c->open ? c->highlighted : ARGAND_BREADCRUMB_NONE,
        .open=c->open};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_breadcrumb_chosen_decode(ArgandIntentView intent, size_t *out)
{
    if (!out || intent.kind != ARGAND_INTENT_BREADCRUMB || intent.payload.count != 8 || !intent.payload.data)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *bytes = (const unsigned char *)intent.payload.data;
    uint64_t index = 0;
    for (int i = 7; i >= 0; --i) index = index << 8 | bytes[i];
    if (index > SIZE_MAX) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (size_t)index;
    return ARGAND_RESULT_OK;
}
