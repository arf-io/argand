#include <argand/pages.h>
#include <argand/skin.h>

#include "allocator.h"
#include "controls_internal.h"
#include "reading_internal.h"

typedef struct PagesModel {
    size_t count;
    ArgandControlStyle style;
    bool ascii;
} PagesModel;

typedef struct Pages {
    ArgandAllocator allocator;
    ArgandNodeId node;
    PagesModel model;
    size_t current;  /* the page shown */
} Pages;

ARGAND_DECLARE_ALIGNMENT(Pages);

static const ArgandComponentOps pages_ops;

static ArgandResult copy_model(const ArgandPagesOptions *options, PagesModel *out)
{
    if (!options) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle style = options->style ? *options->style : argand_control_style_default();
    if (!argand_control_style_valid(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (PagesModel){.count=options->count,.style=style,.ascii=options->ascii};
    return ARGAND_RESULT_OK;
}

static size_t page_within(size_t count, size_t page)
{
    return !count ? 0 : page < count ? page : count - 1;
}

/* ---- the row ----
 * Every slot takes a column either side of what it shows: a guillemet, a page number (counted from one) or the
 * ellipsis that stands for pages left out. */

typedef enum SlotKind { SLOT_BACK, SLOT_PAGE, SLOT_MORE, SLOT_ON } SlotKind;

typedef struct Slot {
    SlotKind kind;
    size_t page;      /* the page shown, or the one a guillemet or an ellipsis turns to */
    uint64_t x, width;
} Slot;

/* The pages from lo to hi; with ends, the first and the last page as well, and between them and the run an
 * ellipsis for more than one page left out; with arrows, the two guillemets. */
typedef struct Shown {
    size_t lo, hi;
    bool ends, arrows;
} Shown;

typedef struct Row {
    const Pages *p;
    Shown shown;
    unsigned stage;
    size_t page;
    uint64_t x;
    Slot slot;
    bool done;
} Row;

static uint32_t digits(uint64_t number)
{
    uint32_t n = 1;
    for (; number >= 10; number /= 10) ++n;
    return n;
}

static void put(Row *row, SlotKind kind, size_t page)
{
    const uint64_t width = kind == SLOT_PAGE ? (uint64_t)digits((uint64_t)page + 1) + 2 :
                           kind == SLOT_MORE && row->p->model.ascii ? 5u : 3u;
    row->slot = (Slot){.kind=kind,.page=page,.x=row->x,.width=width};
    row->x += width;
}

static void row_next(Row *row)
{
    const size_t n = row->p->model.count, current = row->p->current;
    const Shown s = row->shown;
    for (;;) {
        switch (row->stage++) {
        case 0:
            if (s.arrows) {
                put(row, SLOT_BACK, current ? current - 1 : 0);
                return;
            }
            break;
        case 1:
            if (s.ends && s.lo > 0) {
                put(row, SLOT_PAGE, 0);
                return;
            }
            break;
        case 2:
            /* Pages 1 up to lo; an ellipsis turns to the middle of them. */
            if (s.ends && s.lo > 1) {
                if (s.lo == 2) put(row, SLOT_PAGE, 1);
                else put(row, SLOT_MORE, s.lo / 2);
                return;
            }
            break;
        case 3:
            if (row->page <= s.hi) {
                put(row, SLOT_PAGE, row->page++);
                row->stage = 3;
                return;
            }
            break;
        case 4:
            /* Pages after hi up to the last, counted without passing SIZE_MAX. */
            if (s.ends && n - 1 - s.hi > 1) {
                if (n - 1 - s.hi == 2) put(row, SLOT_PAGE, n - 2);
                else put(row, SLOT_MORE, s.hi + 1 + (n - 1 - s.hi - 2) / 2);
                return;
            }
            break;
        case 5:
            if (s.ends && n - 1 - s.hi > 0) {
                put(row, SLOT_PAGE, n - 1);
                return;
            }
            break;
        case 6:
            if (s.arrows) {
                put(row, SLOT_ON, current + 1 < n ? current + 1 : current);
                return;
            }
            break;
        default:
            row->done = true;
            return;
        }
    }
}

static Row row_from(const Pages *p, Shown shown)
{
    Row row = {.p=p,.shown=shown,.page=shown.lo,.done=!p->model.count};
    if (!row.done) row_next(&row);
    return row;
}

static uint64_t shown_width(const Pages *p, Shown shown)
{
    uint64_t width = 0;
    for (Row row = row_from(p, shown); !row.done; row_next(&row)) width = row.x;
    return width;
}

/* What shows in `columns`: the run around the page shown grows a page at a time, on and back, while it fits. */
static Shown fit(const Pages *p, uint32_t columns)
{
    const size_t n = p->model.count;
    Shown s = {.lo=p->current,.hi=p->current,.ends=true,.arrows=true};
    if (!n) return s;
    if (shown_width(p, s) > columns) s.ends = false;
    if (!s.ends && shown_width(p, s) > columns) s.arrows = false;
    for (bool grew = s.ends; grew;) {
        grew = false;
        if (s.hi + 1 < n) {
            Shown t = s;
            ++t.hi;
            if (shown_width(p, t) <= columns) {
                s = t;
                grew = true;
            }
        }
        if (s.lo > 0) {
            Shown t = s;
            --t.lo;
            if (shown_width(p, t) <= columns) {
                s = t;
                grew = true;
            }
        }
    }
    return s;
}

/* Every number and both guillemets, in closed form: a count may be far wider than any screen. */
static uint64_t all_width(const Pages *p)
{
    const uint64_t n = p->model.count;
    if (!n) return 0;
    uint64_t width = 6, from = 1;
    for (uint64_t d = 1;; ++d) {
        const uint64_t top = from > UINT64_MAX / 10 ? UINT64_MAX : from * 10 - 1;
        const uint64_t last = top < n ? top : n;
        const uint64_t many = last - from + 1;
        if (many > (UINT64_MAX - width) / (d + 2)) return UINT64_MAX;
        width += many * (d + 2);
        if (last == n) return width;
        from = last + 1;
    }
}

static ArgandResult measure_pages(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)context;
    const uint64_t columns = all_width(value);
    *out = argand_control_fit((ArgandCellSize){columns > UINT32_MAX ? UINT32_MAX : (uint32_t)columns,1},bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_glyph(ArgandPaintContext *paint, uint64_t x, const char *utf8, size_t count, ArgandCellStyle colors)
{
    return argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)x,0},(ArgandByteView){.data=utf8,.count=count},1,colors);
}

static ArgandResult paint_slot(const Pages *p, ArgandPaintContext *paint, Slot slot, uint32_t room, ArgandCellStyle colors)
{
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{(int32_t)slot.x,0},{room,1}},colors.background);
    const bool ascii = p->model.ascii;
    char number[24];
    const char *text = number;
    size_t count = 0, each = 1;
    switch (slot.kind) {
    case SLOT_BACK: text = ascii ? "<" : "\xe2\x80\xb9"; count = 1; each = ascii ? 1 : 3; break;
    case SLOT_ON: text = ascii ? ">" : "\xe2\x80\xba"; count = 1; each = ascii ? 1 : 3; break;
    case SLOT_MORE: text = ascii ? "..." : "\xe2\x80\xa6"; count = ascii ? 3 : 1; each = ascii ? 1 : 3; break;
    case SLOT_PAGE: {
        uint64_t value = (uint64_t)slot.page + 1;
        count = digits(value);
        for (size_t i = count; i-- > 0; value /= 10) number[i] = (char)('0' + value % 10);
        break;
    }
    }
    for (size_t i = 0; i < count && i + 1 < room && result == ARGAND_RESULT_OK; ++i)
        result = paint_glyph(paint, slot.x + 1 + i, text + i * each, each, colors);
    return result;
}

static ArgandResult paint_pages(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Pages *p = value;
    if (!size.rows || !size.columns) return ARGAND_RESULT_OK;
    const ArgandControlStyle *style = &p->model.style;
    const bool focused = argand_node_same(argand_tree_focus(p->node.tree), p->node);
    /* A guillemet with no page to go to is dimmed halfway to the background, as the slider's track is. */
    const ArgandRgba fg = style->normal.foreground, bg = style->normal.background;
    const ArgandCellStyle dim = {.foreground={(uint8_t)((fg.red + bg.red) / 2),(uint8_t)((fg.green + bg.green) / 2),
                                              (uint8_t)((fg.blue + bg.blue) / 2),fg.alpha},.background=bg};
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,0},{size.columns,1}},bg);
    for (Row row = row_from(p, fit(p, size.columns)); !row.done && row.slot.x < size.columns && result == ARGAND_RESULT_OK; row_next(&row)) {
        const Slot slot = row.slot;
        const uint32_t room = (uint32_t)(size.columns - slot.x < slot.width ? size.columns - slot.x : slot.width);
        const bool shown = slot.kind == SLOT_PAGE && slot.page == p->current;
        const bool stuck = (slot.kind == SLOT_BACK || slot.kind == SLOT_ON) && slot.page == p->current;
        const ArgandCellStyle colors = shown ? (focused ? style->focused : style->engaged) : stuck ? dim : style->normal;
        result = paint_slot(p, paint, slot, room, colors);
    }
    return result;
}

/* ---- input ---- */

static void raise_to(ArgandEventReply *reply, ArgandInvalidation level)
{
    if (reply->invalidate < level) reply->invalidate = level;
}

/* A person's turn: the intent is staged before anything changes. */
static ArgandResult turn(Pages *p, size_t page, ArgandEventContext *context, ArgandEventReply *reply)
{
    if (page == p->current || page >= p->model.count) return ARGAND_RESULT_OK;
    unsigned char payload[8];
    for (int i = 0; i < 8; ++i) payload[i] = (unsigned char)((uint64_t)page >> (8*i));
    const ArgandResult result = argand_event_emit(context,ARGAND_INTENT_PAGES,(ArgandByteView){.data=(const char *)payload,.count=sizeof payload});
    if (result != ARGAND_RESULT_OK) return result;
    p->current = page;
    raise_to(reply, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

static ArgandResult key_pages(Pages *p, ArgandEventContext *context, const ArgandKeyInput *key, ArgandEventReply *reply)
{
    const size_t n = p->model.count, at = p->current;
    if (!n || key->state == ARGAND_KEY_RELEASE || argand_event_phase(context) != ARGAND_EVENT_TARGET || key->modifiers)
        return ARGAND_RESULT_OK;
    size_t next;
    switch (key->key) {
    case ARGAND_KEY_LEFT: case ARGAND_KEY_PAGE_UP:
        if (!at) return ARGAND_RESULT_OK;
        next = at - 1;
        break;
    case ARGAND_KEY_RIGHT: case ARGAND_KEY_PAGE_DOWN:
        if (at + 1 >= n) return ARGAND_RESULT_OK;
        next = at + 1;
        break;
    case ARGAND_KEY_HOME: next = 0; break;
    case ARGAND_KEY_END: next = n - 1; break;
    default: return ARGAND_RESULT_OK;
    }
    reply->consume = true;
    return turn(p, next, context, reply);
}

static ArgandResult press_pages(Pages *p, ArgandEventContext *context, ArgandEventReply *reply)
{
    const ArgandPlacement *placement = argand_tree_placement(p->node.tree, p->node);
    ArgandCellPoint at;
    if (!placement || !argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
    const ArgandCellSize size = placement->surface.bounds.size;
    if (!size.rows || at.y != 0 || at.x < 0 || (uint32_t)at.x >= size.columns) return ARGAND_RESULT_OK;
    const bool focus = argand_event_phase(context) == ARGAND_EVENT_TARGET &&
                       p->node.tree->nodes[p->node.slot].options.focusable &&
                       !argand_node_same(argand_tree_focus(p->node.tree), p->node);
    for (Row row = row_from(p, fit(p, size.columns)); !row.done; row_next(&row)) {
        if ((uint64_t)at.x < row.slot.x || (uint64_t)at.x >= row.slot.x + row.slot.width) continue;
        reply->consume = true;
        const ArgandResult result = turn(p, row.slot.page, context, reply);
        if (result == ARGAND_RESULT_OK && focus) reply->focus = true;
        return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult event_pages(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Pages *p = value;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
        return key_pages(p, context, &event->data.key, reply);
    case ARGAND_EVENT_POINTER_DOWN:
        return press_pages(p, context, reply);
    case ARGAND_EVENT_FOCUS_GAIN: case ARGAND_EVENT_FOCUS_LOSS:
        raise_to(reply, ARGAND_INVALIDATE_PAINT);
        return ARGAND_RESULT_OK;
    default:
        return ARGAND_RESULT_OK;
    }
}

/* ---- lifetime ---- */

static void dispose_pages(void *value)
{
    Pages *p = value;
    const ArgandAllocator allocator = p->allocator;
    argand_release(&allocator,p,sizeof(*p),ARGAND_ALIGNMENT(Pages));
}

/* The numbers that show, each with its place among all; what turns a page has the one it leads to as its value. */
static ArgandResult describe_pages(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Pages *p = value;
    ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_LIST});
    argand_reading_in(context);
    for (Row row = row_from(p, fit(p, size.columns)); !row.done && row.slot.x < size.columns && result == ARGAND_RESULT_OK; row_next(&row)) {
        const Slot slot = row.slot;
        ReadingPart part = {.role=slot.kind == SLOT_PAGE ? ARGAND_ROLE_LIST_ITEM : ARGAND_ROLE_BUTTON,
                            .bounds={{(int32_t)slot.x,0},{(uint32_t)(size.columns - slot.x < slot.width ? size.columns - slot.x : slot.width),1}}};
        char number[20];
        if (slot.kind == SLOT_PAGE) {
            part.place = slot.page + 1;
            part.places = p->model.count;
        } else part.value = argand_reading_number(slot.page + 1,number);
        if (slot.page == p->current) part.state = slot.kind == SLOT_PAGE ? ARGAND_READING_SELECTED : ARGAND_READING_DISABLED;
        result = argand_reading_shown(context,part.bounds,&part.name);
        if (result == ARGAND_RESULT_OK) result = argand_reading_say(context,&part);
    }
    argand_reading_out(context);
    return result;
}

static const ArgandComponentOps pages_ops = {.measure=measure_pages,.layout=argand_control_leaf,.update=NULL,.paint=paint_pages,
                                             .event=event_pages,.dispose=dispose_pages};

ArgandResult argand_pages_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                const ArgandPagesOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    PagesModel model;
    if ((result = copy_model(options,&model)) != ARGAND_RESULT_OK) return result;
    /* Allocations made outside callbacks are marked busy, as the other stock parts do. */
    tree->busy = true;
    Pages *p = argand_allocate(&tree->allocator,sizeof(*p),ARGAND_ALIGNMENT(Pages));
    tree->busy = false;
    if (!p) return ARGAND_RESULT_ALLOCATION_FAILED;
    *p = (Pages){.allocator=tree->allocator,.model=model,.current=page_within(model.count,options->current)};
    ArgandNodeId node;
    result = argand_tree_mount(tree,parent,&pages_ops,p,mount,&node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_pages(p);
        tree->busy = false;
        return result;
    }
    p->node = node;
    argand_tree_describes(tree,node,describe_pages);
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_pages(const ArgandTree *tree, ArgandNodeId node, Pages **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&pages_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_pages_configure(ArgandTree *tree, ArgandNodeId node, const ArgandPagesOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Pages *p;
    ArgandResult result = get_pages(tree,node,&p);
    if (result != ARGAND_RESULT_OK) return result;
    PagesModel model;
    if ((result = copy_model(options,&model)) != ARGAND_RESULT_OK) return result;
    p->model = model;
    p->current = page_within(model.count,options->current);
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_pages_set(ArgandTree *tree, ArgandNodeId node, size_t page)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Pages *p;
    const ArgandResult result = get_pages(tree,node,&p);
    if (result != ARGAND_RESULT_OK) return result;
    if (page >= p->model.count) return ARGAND_RESULT_OUT_OF_RANGE;
    p->current = page;
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_PAINT);
}

ArgandResult argand_pages_get(const ArgandTree *tree, ArgandNodeId node, ArgandPagesState *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Pages *p;
    const ArgandResult result = get_pages(tree,node,&p);
    if (result != ARGAND_RESULT_OK) return result;
    *out = (ArgandPagesState){.current=p->current,.count=p->model.count};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_pages_chosen_decode(ArgandIntentView intent, size_t *out)
{
    if (!out || intent.kind != ARGAND_INTENT_PAGES || intent.payload.count != 8 || !intent.payload.data)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *bytes = (const unsigned char *)intent.payload.data;
    uint64_t index = 0;
    for (int i = 7; i >= 0; --i) index = index << 8 | bytes[i];
    if (index > SIZE_MAX) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (size_t)index;
    return ARGAND_RESULT_OK;
}
