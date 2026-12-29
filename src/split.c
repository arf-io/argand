#include <argand/skin.h>
#include <argand/split.h>

#include <string.h>

#include "allocator.h"
#include "controls_internal.h"
#include "reading_internal.h"

/* Two presses on one edge within this put it back, unless the options say otherwise. */
#define DOUBLE_PRESS_US 400000
/* Parts worked out on the stack; more take the allocator. */
#define LOCAL_PARTS 32u

typedef struct Split {
    ArgandAllocator allocator;
    ArgandNodeId node;
    double *home, *shares;      /* the configured shares and the current ones, count of each */
    uint32_t *least;
    size_t count;
    ArgandTimeUs double_press;
    bool stacked, ascii;
    ArgandControlStyle style;
    size_t edge;                /* the edge the keys move */
    size_t dragged;             /* the edge a pointer holds, or ARGAND_SPLIT_NONE */
    ArgandPointerId pointer;
    size_t pressed;             /* the edge pressed last, for a double press, or ARGAND_SPLIT_NONE */
    ArgandTimeUs pressed_at;
} Split;

/* One part as the room is shared out. */
typedef struct Part {
    uint32_t size;
    double fraction;
    bool fixed;
} Part;

ARGAND_DECLARE_ALIGNMENT(Split);
ARGAND_DECLARE_ALIGNMENT(Part);
ARGAND_DECLARE_ALIGNMENT(double);

static const ArgandComponentOps split_ops;

static bool bounded(double x) { return x == x && x - x == 0; }

static double share_of(const double *shares, size_t count, size_t i) { return i < count ? shares[i] : 1; }
static uint32_t least_of(const Split *s, size_t i) { return i < s->count ? s->least[i] : 1; }
static size_t parts_of(const Split *s) { return s->node.tree->nodes[s->node.slot].children; }

/* ---- the parts' room ---- */

typedef struct Parts {
    Part *at;
    Part local[LOCAL_PARTS];
    size_t n;
    const ArgandAllocator *allocator;
} Parts;

static ArgandResult parts_open(Parts *p, const ArgandAllocator *allocator, size_t n)
{
    p->n = n;
    p->allocator = allocator;
    p->at = n <= LOCAL_PARTS ? p->local : argand_allocate(allocator, n * sizeof(Part), ARGAND_ALIGNMENT(Part));
    return p->at ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static void parts_close(Parts *p)
{
    if (p->at && p->at != p->local) argand_release(p->allocator, p->at, p->n * sizeof(Part), ARGAND_ALIGNMENT(Part));
}

/* Share `length` cells out among n parts and the edges between them. Each part gets its share of what the edges
 * leave, never less than its least size, the cells that do not divide going to the largest fractions, the first
 * among equals. When there is not room for every least size, the first parts keep theirs and the last give way. */
static void share_out(const Split *s, const double *shares, size_t count, uint32_t length, Part *part, size_t n)
{
    if (!n) return;
    uint64_t need = n - 1;
    for (size_t i = 0; i < n; ++i) need += least_of(s, i);
    if (length < need) {
        uint32_t left = length;
        for (size_t i = 0; i < n; ++i) {
            part[i] = (Part){0};
            if (i) {
                if (!left) continue;
                --left;
            }
            const uint32_t least = least_of(s, i);
            part[i].size = least < left ? least : left;
            left -= part[i].size;
        }
        return;
    }
    const uint64_t room = length - (uint64_t)(n - 1);
    for (size_t i = 0; i < n; ++i) part[i] = (Part){0};
    uint64_t rest = room;
    for (bool fixed = true; fixed;) {
        fixed = false;
        double total = 0;
        for (size_t i = 0; i < n; ++i)
            if (!part[i].fixed) total += share_of(shares, count, i);
        for (size_t i = 0; i < n; ++i) {
            if (part[i].fixed) continue;
            const double ideal = total > 0 ? share_of(shares, count, i) * (double)rest / total : 0;
            if (ideal < least_of(s, i)) {
                part[i].fixed = true;
                part[i].size = least_of(s, i);
                rest -= part[i].size;
                fixed = true;
            }
        }
    }
    double total = 0;
    for (size_t i = 0; i < n; ++i)
        if (!part[i].fixed) total += share_of(shares, count, i);
    uint64_t given = 0;
    for (size_t i = 0; i < n; ++i) {
        if (part[i].fixed) continue;
        const double ideal = total > 0 ? share_of(shares, count, i) * (double)rest / total : 0;
        double whole = (double)(uint64_t)ideal;
        if (whole > ideal) whole -= 1;
        part[i].size = (uint32_t)whole;
        part[i].fraction = ideal - whole;
        given += part[i].size;
    }
    /* The cells that do not divide: one each to the largest fractions. A part that took its least size takes none;
     * when every part did, the last takes them. */
    bool any = false;
    for (size_t i = 0; i < n; ++i) any = any || !part[i].fixed;
    for (uint64_t left = rest > given ? rest - given : 0; left; --left) {
        size_t best = n - 1;
        double most = -1;
        for (size_t i = 0; i < n; ++i)
            if ((!any || !part[i].fixed) && part[i].fraction > most) {
                most = part[i].fraction;
                best = i;
            }
        part[best].size++;
        part[best].fraction = -1;
    }
}

/* Where part i starts along the split, and so where edge i - 1 stands, one cell before it. */
static uint64_t start_of(const Part *part, size_t i)
{
    uint64_t at = 0;
    for (size_t k = 0; k < i; ++k) at += part[k].size + 1;
    return at;
}

static uint32_t along_of(const Split *s, ArgandCellSize size) { return s->stacked ? size.rows : size.columns; }

/* ---- measure, layout and paint ---- */

static ArgandResult measure_split(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds,
                                  ArgandCellSize *out)
{
    const Split *s = value;
    uint64_t along = 0;
    uint32_t across = 0;
    ArgandNodeId child = {0};
    size_t n = 0;
    for (;;) {
        ArgandResult result = argand_measure_child_after(context, child, &child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        ArgandCellSize preferred;
        if ((result = argand_measure_child(context, child, bounds, &preferred)) != ARGAND_RESULT_OK) return result;
        along += (s->stacked ? preferred.rows : preferred.columns) + (n ? 1u : 0u);
        const uint32_t cross = s->stacked ? preferred.columns : preferred.rows;
        if (cross > across) across = cross;
        ++n;
    }
    const uint32_t a = along > UINT32_MAX ? UINT32_MAX : (uint32_t)along;
    *out = argand_control_fit(s->stacked ? (ArgandCellSize){across, a} : (ArgandCellSize){a, across}, bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult layout_split(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    const Split *s = value;
    const size_t n = argand_layout_child_count(context);
    Parts parts;
    ArgandResult result = parts_open(&parts, &s->allocator, n);
    if (result != ARGAND_RESULT_OK) return result;
    share_out(s, s->shares, s->count, along_of(s, assigned), parts.at, n);
    uint64_t at = 0;
    for (size_t i = 0; i < n && result == ARGAND_RESULT_OK; ++i) {
        ArgandNodeId child;
        if ((result = argand_layout_child_at(context, i, &child)) != ARGAND_RESULT_OK) break;
        if (i) ++at;
        const uint32_t size = parts.at[i].size;
        if (size) {
            const ArgandCellRect rect = s->stacked ? (ArgandCellRect){{0, (int32_t)at}, {assigned.columns, size}}
                                                   : (ArgandCellRect){{(int32_t)at, 0}, {size, assigned.rows}};
            result = argand_layout_place(context, child, rect, 0, NULL);
        }
        at += size;
    }
    parts_close(&parts);
    return result;
}

static ArgandResult paint_split(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Split *s = value;
    const size_t n = parts_of(s);
    if (n < 2 || !size.columns || !size.rows) return ARGAND_RESULT_OK;
    Parts parts;
    ArgandResult result = parts_open(&parts, &s->allocator, n);
    if (result != ARGAND_RESULT_OK) return result;
    const uint32_t along = along_of(s, size), across = s->stacked ? size.columns : size.rows;
    share_out(s, s->shares, s->count, along, parts.at, n);
    const ArgandControlStyle *style = &s->style;
    const ArgandRgba fg = style->normal.foreground, bg = style->normal.background;
    const ArgandCellStyle line = {.foreground={(uint8_t)((fg.red + bg.red) / 2),(uint8_t)((fg.green + bg.green) / 2),
                                               (uint8_t)((fg.blue + bg.blue) / 2),fg.alpha},.background=bg};
    const ArgandCellStyle held = {.foreground=style->engaged.background,.background=bg};
    const bool focused = argand_node_same(argand_tree_focus(s->node.tree), s->node);
    const char *glyph = s->ascii ? (s->stacked ? "-" : "|") : (s->stacked ? "\xe2\x94\x80" : "\xe2\x94\x82");
    const ArgandByteView view = {.data=glyph,.count=strlen(glyph)};
    for (size_t e = 0; e + 1 < n && result == ARGAND_RESULT_OK; ++e) {
        const uint64_t at = start_of(parts.at, e + 1);
        if (!at || at > along) break;
        const uint32_t edge = (uint32_t)(at - 1);
        const ArgandCellStyle colors = e == s->dragged ? held : focused && e == s->edge ? style->focused : line;
        for (uint32_t k = 0; k < across && result == ARGAND_RESULT_OK; ++k) {
            const ArgandCellPoint p = s->stacked ? (ArgandCellPoint){(int32_t)k,(int32_t)edge} : (ArgandCellPoint){(int32_t)edge,(int32_t)k};
            result = argand_paint_glyph(paint, p, view, 1, colors);
        }
    }
    parts_close(&parts);
    return result;
}

/* ---- moving an edge ---- */

static ArgandResult emit_move(ArgandEventContext *context, size_t edge, uint32_t at, bool done)
{
    unsigned char payload[13];
    const uint64_t e = edge;
    for (int i = 0; i < 8; ++i) payload[i] = (unsigned char)(e >> (8*i));
    for (int i = 0; i < 4; ++i) payload[8+i] = (unsigned char)(at >> (8*i));
    payload[12] = done ? 1 : 0;
    return argand_event_emit(context, ARGAND_INTENT_SPLIT, (ArgandByteView){.data=(const char *)payload,.count=sizeof payload});
}

/* Room for the shares and least sizes of n parts, the ones past count taking share 1 and least 1. */
static ArgandResult reserve(Split *s, size_t n)
{
    if (n <= s->count) return ARGAND_RESULT_OK;
    if (n > SIZE_MAX / (2 * sizeof(double) + sizeof(uint32_t))) return ARGAND_RESULT_OUT_OF_RANGE;
    unsigned char *block = argand_allocate(&s->allocator, n * (2 * sizeof(double) + sizeof(uint32_t)), ARGAND_ALIGNMENT(double));
    if (!block) return ARGAND_RESULT_ALLOCATION_FAILED;
    double *home = (double *)block, *shares = home + n;
    uint32_t *least = (uint32_t *)(shares + n);
    for (size_t i = 0; i < n; ++i) {
        home[i] = share_of(s->home, s->count, i);
        shares[i] = share_of(s->shares, s->count, i);
        least[i] = least_of(s, i);
    }
    if (s->home) argand_release(&s->allocator, s->home, s->count * (2 * sizeof(double) + sizeof(uint32_t)), ARGAND_ALIGNMENT(double));
    s->home = home;
    s->shares = shares;
    s->least = least;
    s->count = n;
    return ARGAND_RESULT_OK;
}

/* Move edge e to stand on cell `to` along the split, between its neighbours' least sizes. Every share becomes its
 * part's size, so the parts stay where the person put them. Staged before anything changes; nothing is told when
 * nothing moves, except the end of a drag. */
static ArgandResult move_edge(Split *s, size_t e, int64_t to, bool done, bool end, ArgandEventContext *context,
                              ArgandEventReply *reply)
{
    const size_t n = parts_of(s);
    const ArgandPlacement *placement = argand_tree_placement(s->node.tree, s->node);
    if (e + 1 >= n || !placement) return ARGAND_RESULT_OK;
    const uint32_t along = along_of(s, placement->surface.bounds.size);
    Parts parts;
    ArgandResult result = parts_open(&parts, &s->allocator, n);
    if (result != ARGAND_RESULT_OK) return result;
    share_out(s, s->shares, s->count, along, parts.at, n);
    const uint64_t a = start_of(parts.at, e);
    const uint32_t first = parts.at[e].size, second = parts.at[e + 1].size;
    if (a + first >= along) {
        parts_close(&parts);
        return ARGAND_RESULT_OK;
    }
    const int64_t total = (int64_t)first + second, low = least_of(s, e), high = total - least_of(s, e + 1);
    int64_t size = to - (int64_t)a;
    if (size > high) size = high;
    if (size < low) size = low;
    if (low > high) size = first;
    if (size == first && !end) {
        parts_close(&parts);
        return ARGAND_RESULT_OK;
    }
    if ((result = reserve(s, n)) == ARGAND_RESULT_OK &&
        (result = emit_move(context, e, (uint32_t)(a + (uint64_t)size), done)) == ARGAND_RESULT_OK) {
        for (size_t i = 0; i < n; ++i) s->shares[i] = parts.at[i].size;
        s->shares[e] = (double)size;
        s->shares[e + 1] = (double)(total - size);
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
    }
    parts_close(&parts);
    return result;
}

/* Where edge e stands now, or where the configured shares put it, at the split's size. */
static ArgandResult edge_at(const Split *s, size_t e, bool home, int64_t *out)
{
    const size_t n = parts_of(s);
    const ArgandPlacement *placement = argand_tree_placement(s->node.tree, s->node);
    *out = -1;
    if (e + 1 >= n || !placement) return ARGAND_RESULT_OK;
    Parts parts;
    const ArgandResult result = parts_open(&parts, &s->allocator, n);
    if (result != ARGAND_RESULT_OK) return result;
    share_out(s, home ? s->home : s->shares, s->count, along_of(s, placement->surface.bounds.size), parts.at, n);
    *out = (int64_t)start_of(parts.at, e + 1) - 1;
    parts_close(&parts);
    return ARGAND_RESULT_OK;
}

static ArgandResult put_back(Split *s, size_t e, ArgandEventContext *context, ArgandEventReply *reply)
{
    int64_t to;
    const ArgandResult result = edge_at(s, e, true, &to);
    if (result != ARGAND_RESULT_OK || to < 0) return result;
    return move_edge(s, e, to, true, false, context, reply);
}

/* ---- input ---- */

static ArgandResult key_split(Split *s, ArgandEventContext *context, const ArgandKeyInput *key, ArgandEventReply *reply)
{
    if (key->state == ARGAND_KEY_RELEASE || key->modifiers & ~(uint32_t)(ARGAND_MOD_NUM_LOCK | ARGAND_MOD_CAPS_LOCK))
        return ARGAND_RESULT_OK;
    const size_t n = parts_of(s);
    if (n < 2) return ARGAND_RESULT_OK;
    if (s->edge > n - 2) s->edge = n - 2;
    const uint32_t back = s->stacked ? ARGAND_KEY_UP : ARGAND_KEY_LEFT, on = s->stacked ? ARGAND_KEY_DOWN : ARGAND_KEY_RIGHT;
    int64_t at;
    ArgandResult result = edge_at(s, s->edge, false, &at);
    if (result != ARGAND_RESULT_OK || at < 0) return result;
    int64_t to;
    if (key->key == back) to = at - 1;
    else if (key->key == on) to = at + 1;
    else if (key->key == ARGAND_KEY_HOME) to = INT32_MIN;
    else if (key->key == ARGAND_KEY_END) to = INT64_MAX / 2;
    else if (key->key == ' ') {
        s->edge = s->edge + 2 < n ? s->edge + 1 : 0;
        reply->consume = true;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return ARGAND_RESULT_OK;
    } else if (key->key == ARGAND_KEY_ENTER) {
        reply->consume = true;
        return put_back(s, s->edge, context, reply);
    } else return ARGAND_RESULT_OK;
    reply->consume = true;
    return move_edge(s, s->edge, to, true, false, context, reply);
}

/* The edge on a cell along the split, or ARGAND_SPLIT_NONE. */
static ArgandResult edge_on(const Split *s, int64_t along, size_t *out)
{
    *out = ARGAND_SPLIT_NONE;
    const size_t n = parts_of(s);
    for (size_t e = 0; e + 1 < n; ++e) {
        int64_t at;
        const ArgandResult result = edge_at(s, e, false, &at);
        if (result != ARGAND_RESULT_OK) return result;
        if (at == along) {
            *out = e;
            break;
        }
        if (at < 0 || at > along) break;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult pointer_split(Split *s, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const ArgandPointerInput *pointer = &event->data.pointer;
    ArgandCellPoint at;
    if (!argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
    const int64_t along = s->stacked ? at.y : at.x;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        if (pointer->button != ARGAND_BUTTON_PRIMARY || s->dragged != ARGAND_SPLIT_NONE) return ARGAND_RESULT_OK;
        size_t e;
        ArgandResult result = edge_on(s, along, &e);
        if (result != ARGAND_RESULT_OK || e == ARGAND_SPLIT_NONE) return result;
        reply->consume = true;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        if (s->pressed == e && event->at >= s->pressed_at && event->at - s->pressed_at <= s->double_press) {
            if ((result = put_back(s, e, context, reply)) != ARGAND_RESULT_OK) return result;
            s->pressed = ARGAND_SPLIT_NONE;
            s->edge = e;
            return ARGAND_RESULT_OK;
        }
        s->pressed = e;
        s->pressed_at = event->at;
        s->edge = e;
        s->dragged = e;
        s->pointer = pointer->id;
        reply->capture = ARGAND_CAPTURE_TAKE;
        return ARGAND_RESULT_OK;
    }
    if (s->dragged == ARGAND_SPLIT_NONE || s->pointer != pointer->id) return ARGAND_RESULT_OK;
    reply->consume = true;
    if (event->kind == ARGAND_EVENT_POINTER_MOVE) return move_edge(s, s->dragged, along, false, false, context, reply);
    if (event->kind != ARGAND_EVENT_POINTER_UP) return ARGAND_RESULT_OK;
    const ArgandResult result = move_edge(s, s->dragged, along, true, true, context, reply);
    if (result != ARGAND_RESULT_OK) return result;
    s->dragged = ARGAND_SPLIT_NONE;
    reply->capture = ARGAND_CAPTURE_RELEASE;
    if (reply->invalidate < ARGAND_INVALIDATE_PAINT) reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult event_split(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Split *s = value;
    /* Keys and presses inside a part are the part's. */
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
        return key_split(s, context, &event->data.key, reply);
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP:
        return pointer_split(s, context, event, reply);
    case ARGAND_EVENT_POINTER_CANCEL: {
        if (s->dragged == ARGAND_SPLIT_NONE || s->pointer != event->data.pointer_cancel.id) return ARGAND_RESULT_OK;
        /* The drag is over where it stands, whatever else happens, since a cancel cannot be refused. */
        const size_t e = s->dragged;
        s->dragged = ARGAND_SPLIT_NONE;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        int64_t at;
        const ArgandResult result = edge_at(s, e, false, &at);
        if (result != ARGAND_RESULT_OK || at < 0) return result;
        return emit_move(context, e, (uint32_t)at, true);
    }
    case ARGAND_EVENT_FOCUS_GAIN: case ARGAND_EVENT_FOCUS_LOSS:
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return ARGAND_RESULT_OK;
    default:
        return ARGAND_RESULT_OK;
    }
}

/* ---- lifetime ---- */

static void release_arrays(Split *s)
{
    if (s->home) argand_release(&s->allocator, s->home, s->count * (2 * sizeof(double) + sizeof(uint32_t)), ARGAND_ALIGNMENT(double));
    s->home = s->shares = NULL;
    s->least = NULL;
    s->count = 0;
}

static void dispose_split(void *value)
{
    Split *s = value;
    release_arrays(s);
    const ArgandAllocator allocator = s->allocator;
    argand_release(&allocator, s, sizeof(*s), ARGAND_ALIGNMENT(Split));
}

static const ArgandComponentOps split_ops = {.measure=measure_split,.layout=layout_split,.update=NULL,.paint=paint_split,
                                              .event=event_split,.dispose=dispose_split};

static bool shares_valid(const double *shares, size_t count)
{
    for (size_t i = 0; shares && i < count; ++i)
        if (!bounded(shares[i]) || !(shares[i] > 0)) return false;
    return true;
}

/* A new split, or the replacement of one's settings, from the options: everything is checked and copied before
 * anything changes. */
static ArgandResult read_options(const ArgandAllocator *allocator, const ArgandSplitOptions *o, Split *out)
{
    if (!o || !shares_valid(o->shares, o->count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle style = o->style ? *o->style : argand_control_style_default();
    if (!argand_control_style_valid(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (Split){.allocator=*allocator,.double_press=o->double_press_us ? o->double_press_us : DOUBLE_PRESS_US,
                   .stacked=o->stacked,.ascii=o->ascii,.style=style,.dragged=ARGAND_SPLIT_NONE,.pressed=ARGAND_SPLIT_NONE};
    if (!o->count) return ARGAND_RESULT_OK;
    const ArgandResult result = reserve(out, o->count);
    if (result != ARGAND_RESULT_OK) return result;
    for (size_t i = 0; i < o->count; ++i) {
        out->home[i] = out->shares[i] = o->shares ? o->shares[i] : 1;
        out->least[i] = o->least ? o->least[i] : 1;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_split_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                const ArgandSplitOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK) return result;
    Split settings;
    tree->busy = true;
    result = read_options(&tree->allocator, options, &settings);
    Split *s = result == ARGAND_RESULT_OK ? argand_allocate(&tree->allocator, sizeof(*s), ARGAND_ALIGNMENT(Split)) : NULL;
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    if (!s) {
        tree->busy = true;
        release_arrays(&settings);
        tree->busy = false;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *s = settings;
    ArgandNodeId node;
    result = argand_tree_mount(tree, parent, &split_ops, s, mount, &node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_split(s);
        tree->busy = false;
        return result;
    }
    s->node = node;
    argand_tree_describes(tree, node, argand_reading_holder);
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_split(const ArgandTree *tree, ArgandNodeId node, Split **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree, node, &split_ops, &state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_split_configure(ArgandTree *tree, ArgandNodeId node, const ArgandSplitOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Split *s;
    ArgandResult result = get_split(tree, node, &s);
    if (result != ARGAND_RESULT_OK) return result;
    Split settings;
    tree->busy = true;
    result = read_options(&tree->allocator, options, &settings);
    if (result == ARGAND_RESULT_OK) release_arrays(s);
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    settings.node = s->node;
    settings.allocator = s->allocator;
    *s = settings;
    return argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_split_set(ArgandTree *tree, ArgandNodeId node, const double *shares, size_t count)
{
    if (!tree || (count && !shares) || !shares_valid(shares, count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Split *s;
    ArgandResult result = get_split(tree, node, &s);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    result = reserve(s, count);
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    for (size_t i = 0; i < s->count; ++i) s->shares[i] = i < count ? shares[i] : 1;
    return argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_split_get(const ArgandTree *tree, ArgandNodeId node, ArgandSplitState *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Split *s;
    const ArgandResult result = get_split(tree, node, &s);
    if (result != ARGAND_RESULT_OK) return result;
    const size_t n = parts_of(s);
    *out = (ArgandSplitState){.parts=n,.edge=n < 2 ? 0 : s->edge < n - 1 ? s->edge : n - 2,.dragged=s->dragged};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_split_sizes(const ArgandTree *tree, ArgandNodeId node, uint32_t *out, size_t capacity, size_t *count)
{
    if (!tree || !count || (capacity && !out)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Split *s;
    ArgandResult result = get_split(tree, node, &s);
    if (result != ARGAND_RESULT_OK) return result;
    const size_t n = parts_of(s);
    const ArgandPlacement *placement = argand_tree_placement(tree, node);
    Parts parts;
    if ((result = parts_open(&parts, &s->allocator, n)) != ARGAND_RESULT_OK) return result;
    share_out(s, s->shares, s->count, placement ? along_of(s, placement->surface.bounds.size) : 0, parts.at, n);
    for (size_t i = 0; i < n && i < capacity; ++i) out[i] = parts.at[i].size;
    *count = n;
    parts_close(&parts);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_split_move_decode(ArgandIntentView intent, ArgandSplitMove *out)
{
    if (!out || intent.kind != ARGAND_INTENT_SPLIT || intent.payload.count != 13 || !intent.payload.data)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *bytes = (const unsigned char *)intent.payload.data;
    uint64_t edge = 0;
    uint32_t at = 0;
    for (int i = 7; i >= 0; --i) edge = edge << 8 | bytes[i];
    for (int i = 3; i >= 0; --i) at = at << 8 | bytes[8+i];
    if (bytes[12] > 1 || edge > SIZE_MAX) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandSplitMove){.edge=(size_t)edge,.at=at,.done=bytes[12] == 1};
    return ARGAND_RESULT_OK;
}
