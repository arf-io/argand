#include <argand/placement.h>
#include <argand/skin.h>
#include <argand/tabs.h>

#include "allocator.h"
#include "controls_internal.h"
#include "reading_internal.h"

/* The guillemet that ends a row whose names do not all fit, with a column of room either side. */
#define MORE_COLUMNS 3u

typedef struct TabName {
    ArgandText *text;
    uint32_t columns;
} TabName;

typedef struct TabsModel {
    TabName *names;
    size_t count;
    ArgandControlStyle style;
    bool ascii;
} TabsModel;

typedef struct Tabs {
    ArgandAllocator allocator;
    ArgandNodeId node, list;
    TabsModel model;
    size_t selected;
    size_t from;         /* the first name in the open list: the first that did not fit when it opened */
    size_t highlighted;  /* the name lit in the open list, or ARGAND_TABS_NONE */
    bool open;
} Tabs;

typedef struct TabsList {
    ArgandAllocator allocator;
    ArgandNodeId tabs;
} TabsList;

ARGAND_DECLARE_ALIGNMENT(TabName);
ARGAND_DECLARE_ALIGNMENT(Tabs);
ARGAND_DECLARE_ALIGNMENT(TabsList);

static const ArgandComponentOps tabs_ops, list_ops;

/* ---- the model ---- */

static void dispose_model(const ArgandAllocator *allocator, TabsModel model)
{
    if (!model.names) return;
    for (size_t i = 0; i < model.count; ++i) argand_text_destroy(model.names[i].text);
    argand_release(allocator,model.names,model.count*sizeof(TabName),ARGAND_ALIGNMENT(TabName));
}

static ArgandResult copy_name(const ArgandAllocator *allocator, ArgandByteView bytes, ArgandWidthPolicy width, TabName *out)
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

static ArgandResult copy_model(const ArgandAllocator *allocator, const ArgandTabsOptions *options, TabsModel *out)
{
    if (!options || (options->count && !options->names)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle style = options->style ? *options->style : argand_control_style_default();
    if (!argand_control_style_valid(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->count ? options->selected >= options->count : options->selected != 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < options->count; ++i)
        if (options->names[i].count && !options->names[i].data) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->count > INT32_MAX || options->count > SIZE_MAX / sizeof(TabName)) return ARGAND_RESULT_OUT_OF_RANGE;
    TabsModel model = {.count=options->count,.style=style,.ascii=options->ascii};
    if (model.count) {
        model.names = argand_allocate(allocator,model.count*sizeof(TabName),ARGAND_ALIGNMENT(TabName));
        if (!model.names) return ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; i < model.count; ++i) model.names[i] = (TabName){0};
        for (size_t i = 0; i < model.count; ++i) {
            const ArgandResult result = copy_name(allocator,options->names[i],style.width,&model.names[i]);
            if (result != ARGAND_RESULT_OK) {
                dispose_model(allocator,model);
                return result;
            }
        }
    }
    *out = model;
    return ARGAND_RESULT_OK;
}

/* ---- geometry ---- */

static uint64_t name_width(const Tabs *tabs, size_t i)
{
    return (uint64_t)tabs->model.names[i].columns + 2;
}

/* The first name that does not fit in `columns`, the guillemet's room kept; the count when every name fits. */
static size_t first_hidden(const Tabs *tabs, uint32_t columns)
{
    uint64_t total = 0;
    for (size_t i = 0; i < tabs->model.count; ++i) total += name_width(tabs, i);
    if (total <= columns) return tabs->model.count;
    uint64_t x = 0;
    size_t i = 0;
    while (i < tabs->model.count && x + name_width(tabs, i) + MORE_COLUMNS <= columns) x += name_width(tabs, i++);
    return i;
}

static uint64_t name_x(const Tabs *tabs, size_t name)
{
    uint64_t x = 0;
    for (size_t i = 0; i < name; ++i) x += name_width(tabs, i);
    return x;
}

static bool framed(ArgandCellRect rect) { return rect.size.columns >= 3 && rect.size.rows >= 3; }

/* Where the open list goes in a node of `size`: below the guillemet, as wide as its longest name. Nothing when the
 * list is closed or the names that do not fit have changed since it opened. */
static ArgandCellRect list_rect(const Tabs *tabs, ArgandCellSize size)
{
    const size_t count = tabs->model.count;
    if (!tabs->open || !size.columns || !size.rows || first_hidden(tabs, size.columns) != tabs->from || tabs->from >= count)
        return (ArgandCellRect){{0,0},{0,0}};
    uint32_t widest = 0;
    for (size_t i = tabs->from; i < count; ++i)
        if (tabs->model.names[i].columns > widest) widest = tabs->model.names[i].columns;
    const uint64_t columns = (uint64_t)widest + 4, rows = (uint64_t)(count - tabs->from) + 2;
    const ArgandCellSize want = {columns > INT32_MAX ? INT32_MAX : (uint32_t)columns, rows > INT32_MAX ? INT32_MAX : (uint32_t)rows};
    const uint64_t x = name_x(tabs, tabs->from);
    const ArgandCellRect anchor = {{x > INT32_MAX ? INT32_MAX : (int32_t)x,0},{MORE_COLUMNS,1}};
    ArgandPlaced placed;
    if (argand_place(anchor,want,(ArgandCellRect){{0,0},size},ARGAND_PLACE_BELOW,ARGAND_ALIGN_END,&placed) != ARGAND_RESULT_OK)
        return (ArgandCellRect){{0,0},{0,0}};
    return placed.rect;
}

/* The list's first row shown, so that the lit name, or else the selected one, is in view. */
static size_t first_row(const Tabs *tabs, ArgandCellRect rect)
{
    const uint32_t edge = framed(rect) ? 1 : 0;
    const size_t shown = rect.size.rows > 2*edge ? rect.size.rows - 2*edge : 0;
    const size_t name = tabs->highlighted != ARGAND_TABS_NONE ? tabs->highlighted : tabs->selected;
    const size_t row = name >= tabs->from ? name - tabs->from : 0;
    return shown && row >= shown ? row - shown + 1 : 0;
}

static bool inside(ArgandCellRect rect, ArgandCellPoint at)
{
    return at.x >= rect.origin.x && at.y >= rect.origin.y &&
           (int64_t)at.x < (int64_t)rect.origin.x + rect.size.columns && (int64_t)at.y < (int64_t)rect.origin.y + rect.size.rows;
}

/* The name at a point in the open list, or ARGAND_TABS_NONE. */
static size_t list_name(const Tabs *tabs, ArgandCellRect rect, ArgandCellPoint at)
{
    const int64_t edge = framed(rect) ? 1 : 0;
    const int64_t row = (int64_t)at.y - rect.origin.y - edge, column = (int64_t)at.x - rect.origin.x;
    if (row < 0 || row >= (int64_t)rect.size.rows - 2*edge || column < edge || column >= (int64_t)rect.size.columns - edge)
        return ARGAND_TABS_NONE;
    const size_t name = tabs->from + first_row(tabs, rect) + (size_t)row;
    return name < tabs->model.count ? name : ARGAND_TABS_NONE;
}

/* ---- measure, layout and paint ---- */

static bool is_list(const ArgandTree *tree, ArgandNodeId node)
{
    return tree->nodes[node.slot].ops.measure == list_ops.measure;
}

static ArgandResult measure_tabs(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_measure_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        ArgandCellSize ignored;
        result = argand_measure_child(context,child,(ArgandConstraints){0},&ignored);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *out = (ArgandCellSize){bounds.columns.bounded ? bounds.columns.max : bounds.columns.min,
                            bounds.rows.bounded ? bounds.rows.max : bounds.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult arrange_tabs(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    const Tabs *tabs = value;
    const uint32_t bar = size.rows ? 1 : 0;
    size_t page = 0;
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        if (is_list(child.tree,child)) {
            const ArgandCellRect rect = list_rect(tabs, size);
            if (!rect.size.columns) continue;
            result = argand_layout_place(context,child,rect,1,NULL);
        } else {
            /* Only the selected page is placed: the others are neither drawn nor reached. */
            const size_t index = page++;
            if (index >= tabs->model.count || index != tabs->selected) continue;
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

static ArgandResult paint_name(const Tabs *tabs, ArgandPaintContext *paint, size_t i, uint32_t x, uint32_t y,
                               uint32_t columns, ArgandCellStyle colors)
{
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{(int32_t)x,(int32_t)y},{columns,1}},colors.background);
    const ArgandText *text = tabs->model.names[i].text;
    if (result == ARGAND_RESULT_OK && text && columns > 1)
        result = argand_control_draw_label(&tabs->allocator,text,tabs->model.style.width,paint,x+1,y,columns-1,colors);
    return result;
}

static ArgandResult paint_tabs(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Tabs *tabs = value;
    if (!size.rows || !size.columns) return ARGAND_RESULT_OK;
    const ArgandControlStyle *style = &tabs->model.style;
    const ArgandCellStyle lit = argand_control_colors(tabs->node,*style,true);
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,0},{size.columns,1}},style->normal.background);
    const size_t hidden = first_hidden(tabs, size.columns);
    uint64_t x = 0;
    for (size_t i = 0; i < hidden && x < size.columns && result == ARGAND_RESULT_OK; ++i) {
        const uint64_t width = name_width(tabs, i);
        const uint32_t room = (uint32_t)(size.columns - x < width ? size.columns - x : width);
        result = paint_name(tabs,paint,i,(uint32_t)x,0,room,i == tabs->selected ? lit : style->normal);
        x += width;
    }
    if (hidden < tabs->model.count && x < size.columns && result == ARGAND_RESULT_OK) {
        const ArgandCellStyle colors = tabs->selected >= hidden ? lit : tabs->open ? style->engaged : style->normal;
        const uint32_t room = (uint32_t)(size.columns - x < MORE_COLUMNS ? size.columns - x : MORE_COLUMNS);
        result = argand_paint_fill(paint,(ArgandCellRect){{(int32_t)x,0},{room,1}},colors.background);
        const ArgandGlyph more = argand_glyph_text(tabs->model.ascii ? ">" : "\xc2\xbb");
        if (result == ARGAND_RESULT_OK && room > 1) result = paint_glyph(paint,(int32_t)x+1,0,&more,colors);
    }
    return result;
}

static const Tabs *tabs_of(const TabsList *list)
{
    const ArgandTree *tree = list->tabs.tree;
    return tree && argand_node_live(tree,list->tabs) ? tree->nodes[list->tabs.slot].state : NULL;
}

static ArgandResult paint_frame(const Tabs *tabs, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandBorderGlyphs g = argand_border_glyphs(tabs->model.ascii ? ARGAND_BORDER_ASCII : ARGAND_BORDER_SQUARE);
    const ArgandCellStyle colors = tabs->model.style.normal;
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
    const Tabs *tabs = tabs_of(value);
    if (!tabs || !tabs->open || tabs->from >= tabs->model.count || !size.columns || !size.rows) return ARGAND_RESULT_OK;
    const ArgandControlStyle *style = &tabs->model.style;
    const ArgandCellRect rect = {{0,0},size};
    const uint32_t edge = framed(rect) ? 1 : 0;
    ArgandResult result = argand_paint_fill(paint,rect,style->normal.background);
    if (result == ARGAND_RESULT_OK && edge) result = paint_frame(tabs,paint,size);
    const size_t first = tabs->from + first_row(tabs, rect);
    for (uint32_t y = 0; y + 2*edge < size.rows && first + y < tabs->model.count && result == ARGAND_RESULT_OK; ++y) {
        const size_t name = first + y;
        const ArgandCellStyle colors = name == tabs->highlighted ? style->engaged :
                                       name == tabs->selected ? style->focused : style->normal;
        result = paint_name(tabs,paint,name,edge,y+edge,size.columns-2*edge,colors);
    }
    return result;
}

/* ---- what is read ---- */

static ArgandResult describe_name(const Tabs *tabs, ReadingContext *context, size_t i, ArgandCellRect bounds)
{
    return argand_reading_say(context,&(ReadingPart){
        .role=ARGAND_ROLE_TAB,.name=argand_reading_of(tabs->model.names[i].text),.place=i+1,.places=tabs->model.count,.bounds=bounds,
        .state=(i == tabs->selected ? ARGAND_READING_SELECTED : 0) | (i == tabs->highlighted ? ARGAND_READING_HIGHLIGHTED : 0)});
}

/* The names, then the page. Those that do not fit are behind the guillemet, in a list that opens. */
static ArgandResult describe_tabs(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Tabs *tabs = value;
    ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_TAB_LIST,.bounds={{0,0},{size.columns,1}}});
    argand_reading_in(context);
    const size_t hidden = first_hidden(tabs, size.columns);
    uint64_t x = 0;
    for (size_t i = 0; i < hidden && x < size.columns && result == ARGAND_RESULT_OK; x += name_width(tabs, i++))
        result = describe_name(tabs,context,i,(ArgandCellRect){{(int32_t)x,0},{(uint32_t)name_width(tabs, i),1}});
    if (hidden < tabs->model.count && x < size.columns && result == ARGAND_RESULT_OK) {
        ReadingPart more = {.role=ARGAND_ROLE_SELECT,.state=tabs->open ? ARGAND_READING_EXPANDED : ARGAND_READING_COLLAPSED,
                            .bounds={{(int32_t)x,0},{MORE_COLUMNS,1}}};
        if (tabs->selected >= hidden && tabs->selected < tabs->model.count) more.value = argand_reading_of(tabs->model.names[tabs->selected].text);
        result = argand_reading_say(context,&more);
        argand_reading_in(context);
        if (result == ARGAND_RESULT_OK) result = argand_reading_child(context,tabs->list);
        argand_reading_out(context);
    }
    argand_reading_out(context);
    return result;
}

static ArgandResult describe_list(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Tabs *tabs = tabs_of(value);
    if (!tabs || !tabs->open || tabs->from >= tabs->model.count) return ARGAND_RESULT_OK;
    const ArgandCellRect rect = {{0,0},size};
    const uint32_t edge = framed(rect) ? 1 : 0;
    const size_t first = tabs->from + first_row(tabs, rect);
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t y = 0; y + 2*edge < size.rows && first + y < tabs->model.count && result == ARGAND_RESULT_OK; ++y)
        result = describe_name(tabs,context,first + y,(ArgandCellRect){{(int32_t)edge,(int32_t)(y+edge)},{size.columns-2*edge,1}});
    return result;
}

/* ---- input ---- */

static void close_list(Tabs *tabs, ArgandEventReply *reply)
{
    if (!tabs->open) return;
    tabs->open = false;
    tabs->highlighted = ARGAND_TABS_NONE;
    if (reply) reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
}

static void open_list(Tabs *tabs, size_t hidden, ArgandEventReply *reply)
{
    tabs->open = true;
    tabs->from = hidden;
    tabs->highlighted = tabs->selected >= hidden ? tabs->selected : hidden;
    reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
}

/* A person's selection: the intent is staged before anything changes. */
static ArgandResult select_page(Tabs *tabs, size_t index, ArgandEventContext *context, ArgandEventReply *reply)
{
    if (index != tabs->selected) {
        unsigned char payload[8];
        for (int i = 0; i < 8; ++i) payload[i] = (unsigned char)((uint64_t)index >> (8*i));
        const ArgandResult result = argand_event_emit(context,ARGAND_INTENT_TABS,(ArgandByteView){.data=(const char *)payload,.count=sizeof payload});
        if (result != ARGAND_RESULT_OK) return result;
        tabs->selected = index;
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
    }
    close_list(tabs, reply);
    return ARGAND_RESULT_OK;
}

/* The width the node was last published at: what the person sees. */
static uint32_t shown_columns(const Tabs *tabs)
{
    const ArgandPlacement *placement = argand_tree_placement(tabs->node.tree, tabs->node);
    return placement ? placement->surface.bounds.size.columns : 0;
}

static ArgandResult key_tabs(Tabs *tabs, ArgandEventContext *context, const ArgandKeyInput *key, ArgandEventReply *reply)
{
    const size_t count = tabs->model.count;
    if (!count) return ARGAND_RESULT_OK;
    if (tabs->open) {
        /* The open list takes every key but Tab, which closes it and moves the focus on. */
        if (key->key == ARGAND_KEY_TAB) {
            close_list(tabs, reply);
            return ARGAND_RESULT_OK;
        }
        reply->consume = true;
        if (key->state == ARGAND_KEY_RELEASE) return ARGAND_RESULT_OK;
        size_t lit = tabs->highlighted;
        switch (key->key) {
        case ARGAND_KEY_ESCAPE: close_list(tabs, reply); return ARGAND_RESULT_OK;
        case ARGAND_KEY_HOME: lit = tabs->from; break;
        case ARGAND_KEY_END: lit = count - 1; break;
        case ARGAND_KEY_UP: lit = lit == ARGAND_TABS_NONE || lit <= tabs->from ? count - 1 : lit - 1; break;
        case ARGAND_KEY_DOWN: lit = lit == ARGAND_TABS_NONE || lit + 1 >= count ? tabs->from : lit + 1; break;
        case ARGAND_KEY_ENTER: case ' ':
            return lit == ARGAND_TABS_NONE ? ARGAND_RESULT_OK : select_page(tabs, lit, context, reply);
        default: return ARGAND_RESULT_OK;
        }
        tabs->highlighted = lit;
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        return ARGAND_RESULT_OK;
    }
    /* Only keys to the tabs themselves turn the pages: a key from inside a page stays the page's, and focus,
     * which only the target of an event may take, is never left on a page that is no longer placed. */
    if (key->state == ARGAND_KEY_RELEASE || argand_event_phase(context) != ARGAND_EVENT_TARGET || key->modifiers)
        return ARGAND_RESULT_OK;
    const size_t at = tabs->selected;
    size_t next;
    switch (key->key) {
    case ARGAND_KEY_LEFT: next = at ? at - 1 : count - 1; break;
    case ARGAND_KEY_RIGHT: next = at + 1 < count ? at + 1 : 0; break;
    case ARGAND_KEY_HOME: next = 0; break;
    case ARGAND_KEY_END: next = count - 1; break;
    case ARGAND_KEY_DOWN: {
        const size_t hidden = first_hidden(tabs, shown_columns(tabs));
        if (hidden >= count) return ARGAND_RESULT_OK;
        reply->consume = true;
        open_list(tabs, hidden, reply);
        return ARGAND_RESULT_OK;
    }
    default: return ARGAND_RESULT_OK;
    }
    reply->consume = true;
    return select_page(tabs, next, context, reply);
}

static ArgandResult pointer_tabs(Tabs *tabs, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const ArgandPlacement *placement = argand_tree_placement(tabs->node.tree, tabs->node);
    ArgandCellPoint at;
    if (!placement || !argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
    const ArgandCellSize size = placement->surface.bounds.size;
    const size_t hidden = first_hidden(tabs, size.columns);
    if (tabs->open && hidden != tabs->from) close_list(tabs, reply);
    const ArgandCellRect rect = list_rect(tabs, size);
    if (tabs->open && inside(rect, at)) {
        reply->consume = true;
        const size_t name = list_name(tabs, rect, at);
        if (event->kind == ARGAND_EVENT_POINTER_DOWN && name != ARGAND_TABS_NONE) return select_page(tabs, name, context, reply);
        if (event->kind == ARGAND_EVENT_POINTER_MOVE && name != ARGAND_TABS_NONE && name != tabs->highlighted) {
            tabs->highlighted = name;
            reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        }
        return ARGAND_RESULT_OK;
    }
    if (event->kind != ARGAND_EVENT_POINTER_DOWN) return ARGAND_RESULT_OK;
    if (size.rows && at.y == 0 && at.x >= 0 && (uint32_t)at.x < size.columns) {
        const bool focus = argand_event_phase(context) == ARGAND_EVENT_TARGET &&
                           tabs->node.tree->nodes[tabs->node.slot].options.focusable &&
                           !argand_node_same(argand_tree_focus(tabs->node.tree), tabs->node);
        uint64_t x = 0;
        for (size_t i = 0; i < hidden; x += name_width(tabs, i), ++i)
            if ((uint64_t)at.x >= x && (uint64_t)at.x < x + name_width(tabs, i)) {
                reply->consume = true;
                const ArgandResult result = select_page(tabs, i, context, reply);
                if (result == ARGAND_RESULT_OK && focus) reply->focus = true;
                return result;
            }
        if (hidden < tabs->model.count && (uint64_t)at.x >= x && (uint64_t)at.x < x + MORE_COLUMNS) {
            reply->consume = true;
            if (tabs->open) close_list(tabs, reply);
            else open_list(tabs, hidden, reply);
            if (focus) reply->focus = true;
            return ARGAND_RESULT_OK;
        }
    }
    if (tabs->open) {
        reply->consume = true;
        close_list(tabs, reply);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult event_tabs(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Tabs *tabs = value;
    const ArgandEventPhase phase = argand_event_phase(context);
    if (phase == ARGAND_EVENT_BUBBLE) return ARGAND_RESULT_OK;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
        return key_tabs(tabs, context, &event->data.key, reply);
    case ARGAND_EVENT_TEXT: case ARGAND_EVENT_PASTE:
        if (tabs->open) reply->consume = true;
        return ARGAND_RESULT_OK;
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP:
        return pointer_tabs(tabs, context, event, reply);
    case ARGAND_EVENT_FOCUS_GAIN: case ARGAND_EVENT_FOCUS_LOSS:
        if (phase != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
        if (event->kind == ARGAND_EVENT_FOCUS_LOSS) close_list(tabs, reply);
        if (reply->invalidate == ARGAND_INVALIDATE_NONE) reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return ARGAND_RESULT_OK;
    default:
        return ARGAND_RESULT_OK;
    }
}

/* ---- lifetime ---- */

static void dispose_tabs(void *value)
{
    Tabs *tabs = value;
    const ArgandAllocator allocator = tabs->allocator;
    dispose_model(&allocator,tabs->model);
    argand_release(&allocator,tabs,sizeof(*tabs),ARGAND_ALIGNMENT(Tabs));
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
    TabsList *list = value;
    const ArgandAllocator allocator = list->allocator;
    argand_release(&allocator,list,sizeof(*list),ARGAND_ALIGNMENT(TabsList));
}

static const ArgandComponentOps tabs_ops = {.measure=measure_tabs,.layout=arrange_tabs,.update=NULL,.paint=paint_tabs,.event=event_tabs,.dispose=dispose_tabs};
static const ArgandComponentOps list_ops = {.measure=measure_list,.layout=argand_control_leaf,.update=NULL,.paint=paint_list,.event=NULL,.dispose=dispose_list};

/* Allocations made outside callbacks are marked busy, as the other stock parts do. */
static void *take(ArgandTree *tree, const ArgandAllocator *allocator, size_t size, size_t alignment)
{
    tree->busy = true;
    void *memory = argand_allocate(allocator,size,alignment);
    tree->busy = false;
    return memory;
}

static ArgandResult new_model(ArgandTree *tree, const ArgandAllocator *allocator, const ArgandTabsOptions *options, TabsModel *out)
{
    tree->busy = true;
    const ArgandResult result = copy_model(allocator,options,out);
    tree->busy = false;
    return result;
}

static void drop_model(ArgandTree *tree, const ArgandAllocator *allocator, TabsModel model)
{
    tree->busy = true;
    dispose_model(allocator,model);
    tree->busy = false;
}

ArgandResult argand_tabs_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               const ArgandTabsOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    TabsModel model;
    if ((result = new_model(tree,&tree->allocator,options,&model)) != ARGAND_RESULT_OK) return result;
    Tabs *tabs = take(tree,&tree->allocator,sizeof(*tabs),ARGAND_ALIGNMENT(Tabs));
    TabsList *list = take(tree,&tree->allocator,sizeof(*list),ARGAND_ALIGNMENT(TabsList));
    if (!tabs || !list) {
        tree->busy = true;
        if (tabs) argand_release(&tree->allocator,tabs,sizeof(*tabs),ARGAND_ALIGNMENT(Tabs));
        if (list) argand_release(&tree->allocator,list,sizeof(*list),ARGAND_ALIGNMENT(TabsList));
        dispose_model(&tree->allocator,model);
        tree->busy = false;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *tabs = (Tabs){.allocator=tree->allocator,.model=model,.selected=options->selected,.highlighted=ARGAND_TABS_NONE};
    *list = (TabsList){.allocator=tree->allocator};
    ArgandNodeId node;
    result = argand_tree_mount(tree,parent,&tabs_ops,tabs,mount,&node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_tabs(tabs);
        dispose_list(list);
        tree->busy = false;
        return result;
    }
    tabs->node = node;
    list->tabs = node;
    result = argand_tree_mount(tree,node,&list_ops,list,(ArgandMountOptions){.enabled=true,.hit_testable=true},&tabs->list);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_list(list);
        tree->busy = false;
        (void)argand_tree_remove(tree,node);
        return result;
    }
    argand_tree_describes(tree,node,describe_tabs);
    argand_tree_describes(tree,tabs->list,describe_list);
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_tabs(const ArgandTree *tree, ArgandNodeId node, Tabs **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&tabs_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_tabs_configure(ArgandTree *tree, ArgandNodeId node, const ArgandTabsOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Tabs *tabs;
    ArgandResult result = get_tabs(tree,node,&tabs);
    if (result != ARGAND_RESULT_OK) return result;
    TabsModel model;
    if ((result = new_model(tree,&tabs->allocator,options,&model)) != ARGAND_RESULT_OK) return result;
    drop_model(tree,&tabs->allocator,tabs->model);
    tabs->model = model;
    tabs->selected = options->selected;
    tabs->open = false;
    tabs->highlighted = ARGAND_TABS_NONE;
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_tabs_select(ArgandTree *tree, ArgandNodeId node, size_t index)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Tabs *tabs;
    const ArgandResult result = get_tabs(tree,node,&tabs);
    if (result != ARGAND_RESULT_OK) return result;
    if (index >= tabs->model.count) return ARGAND_RESULT_OUT_OF_RANGE;
    tabs->selected = index;
    close_list(tabs, NULL);
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_tabs_get(const ArgandTree *tree, ArgandNodeId node, ArgandTabsState *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Tabs *tabs;
    const ArgandResult result = get_tabs(tree,node,&tabs);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandPlacement *placement = argand_tree_placement(tree,node);
    *out = (ArgandTabsState){.selected=tabs->selected,.open=tabs->open,
        .hidden=placement ? first_hidden(tabs, placement->surface.bounds.size.columns) : tabs->model.count,
        .highlighted=tabs->open ? tabs->highlighted : ARGAND_TABS_NONE};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tabs_selected_decode(ArgandIntentView intent, size_t *out)
{
    if (!out || intent.kind != ARGAND_INTENT_TABS || intent.payload.count != 8 || !intent.payload.data)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *bytes = (const unsigned char *)intent.payload.data;
    uint64_t index = 0;
    for (int i = 7; i >= 0; --i) index = index << 8 | bytes[i];
    if (index > SIZE_MAX) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (size_t)index;
    return ARGAND_RESULT_OK;
}
