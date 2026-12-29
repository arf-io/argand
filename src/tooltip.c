#include <argand/text.h>
#include <argand/text_layout.h>
#include <argand/tooltip.h>

#include <string.h>

#include "allocator.h"
#include "controls_internal.h"
#include "event_internal.h"
#include "reading_internal.h"

/* How long the pointer rests on an anchor before its tip shows, and the most columns of a tip, unless the options
 * say otherwise. */
#define DELAY_US 500000
#define WIDTH 40

typedef struct Tip {
    ArgandNodeId anchor;
    ArgandText *text;
    ArgandCellSize size;     /* the text's, wrapped at the host's width */
} Tip;

typedef struct Tooltips {
    ArgandAllocator allocator;
    ArgandNodeId node, tip;  /* the host, and the node above its children that draws the tip */
    Tip *tips;
    size_t count, capacity;
    ArgandTimeUs delay;
    uint32_t width;
    bool below;
    ArgandControlStyle style;
    ArgandNodeId showing, waiting, quiet;  /* quiet: the anchor pressed or escaped, which shows nothing until left */
    ArgandTimeUs since;      /* when the wait began */
    bool look;               /* a key went by: the next update looks at the focus */
} Tooltips;

/* The state of the node that draws the tip: the host it draws for, and what to release itself with, since the
 * host may be gone when it is disposed. */
typedef struct TipNode {
    Tooltips *host;
    ArgandAllocator allocator;
} TipNode;

ARGAND_DECLARE_ALIGNMENT(Tooltips);
ARGAND_DECLARE_ALIGNMENT(Tip);
ARGAND_DECLARE_ALIGNMENT(TipNode);

static const ArgandComponentOps tooltips_ops, tip_ops;

static bool same(ArgandNodeId a, ArgandNodeId b) { return argand_node_same(a, b); }
static bool none(ArgandNodeId a) { return argand_node_null(a); }

/* The tip of an anchor, or NULL. */
static const Tip *tip_of(const Tooltips *s, ArgandNodeId anchor)
{
    for (size_t i = 0; !none(anchor) && i < s->count; ++i)
        if (same(s->tips[i].anchor, anchor)) return &s->tips[i];
    return NULL;
}

/* The anchor a node is, or is inside, within the host; a zero id when there is none. */
static ArgandNodeId anchor_of(const Tooltips *s, ArgandNodeId node)
{
    const ArgandTree *tree = s->node.tree;
    if (none(node) || node.tree != tree || !argand_node_live(tree, node)) return (ArgandNodeId){0};
    for (uint32_t slot = node.slot; slot != ARGAND_NO_SLOT && slot != s->node.slot; slot = tree->nodes[slot].parent) {
        const ArgandNodeId at = argand_node_ref(tree, slot);
        if (tip_of(s, at)) {
            for (uint32_t up = tree->nodes[slot].parent; up != ARGAND_NO_SLOT; up = tree->nodes[up].parent)
                if (up == s->node.slot) return at;
            return (ArgandNodeId){0};
        }
    }
    return (ArgandNodeId){0};
}

/* ---- the text of a tip ---- */

static ArgandResult measure_text(const Tooltips *s, ArgandText *text, ArgandCellSize *out)
{
    ArgandTextLayout *layout;
    const ArgandConstraints bounds = {.columns={.min=0,.max=s->width,.bounded=true}};
    const ArgandResult result = argand_control_text_layout(&s->allocator, text, s->style.width, ARGAND_WRAP_WORD, bounds,
                                                           false, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    *out = argand_text_layout_size(layout);
    argand_text_layout_destroy(layout);
    return ARGAND_RESULT_OK;
}

/* Where a tip goes, in the host's cells: beside its anchor, a column of room on either side of its text. */
static bool tip_between(const Tooltips *s, const Tip *tip, const ArgandPlacement *host, const ArgandPlacement *at, ArgandCellRect *out)
{
    if (!host || !at || !tip->size.columns || !tip->size.rows) return false;
    const ArgandCellRect box = {{0,0}, host->surface.bounds.size};
    const ArgandCellRect anchor = {{at->surface.bounds.origin.x - host->surface.bounds.origin.x,
                                    at->surface.bounds.origin.y - host->surface.bounds.origin.y}, at->surface.bounds.size};
    const ArgandCellSize want = {tip->size.columns + 2, tip->size.rows};
    ArgandPlaced placed;
    if (!box.size.columns || !box.size.rows ||
        argand_place(anchor, want, box, s->below ? ARGAND_PLACE_BELOW : ARGAND_PLACE_ABOVE, ARGAND_ALIGN_START, &placed) != ARGAND_RESULT_OK)
        return false;
    *out = placed.rect;
    return true;
}

static bool tip_rect(const Tooltips *s, const Tip *tip, const ArgandPaintContext *paint, ArgandCellRect *out)
{
    /* Where this publication places the host and the anchor, not where the last one did. */
    return tip_between(s, tip, argand_paint_placement(paint, s->node), argand_paint_placement(paint, tip->anchor), out);
}

/* ---- the host ---- */

static ArgandResult measure_tooltips(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds,
                                     ArgandCellSize *out)
{
    const Tooltips *s = value;
    ArgandCellSize most = {0,0};
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_measure_child_after(context, child, &child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        ArgandCellSize preferred;
        if ((result = argand_measure_child(context, child, bounds, &preferred)) != ARGAND_RESULT_OK) return result;
        if (same(child, s->tip)) continue;   /* measured, as every child is before it is placed, but it takes no room */
        if (preferred.columns > most.columns) most.columns = preferred.columns;
        if (preferred.rows > most.rows) most.rows = preferred.rows;
    }
    *out = argand_control_fit(most, bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult layout_tooltips(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    const Tooltips *s = value;
    const size_t n = argand_layout_child_count(context);
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t i = 0; i < n && result == ARGAND_RESULT_OK; ++i) {
        ArgandNodeId child;
        if ((result = argand_layout_child_at(context, i, &child)) != ARGAND_RESULT_OK) break;
        /* The tip's node lies over everything and draws only the tip, where its anchor is when it paints. */
        result = argand_layout_place(context, child, (ArgandCellRect){{0,0}, assigned}, same(child, s->tip) ? 1 : 0, NULL);
    }
    return result;
}

static void hide(Tooltips *s, ArgandEventReply *reply)
{
    if (!none(s->showing) && reply->invalidate < ARGAND_INVALIDATE_PAINT) reply->invalidate = ARGAND_INVALIDATE_PAINT;
    s->showing = s->waiting = (ArgandNodeId){0};
}

/* The next tick runs the host's update, which shows a tip whose wait is over or looks at the focus. */
static void wake(ArgandEventContext *context, const Tooltips *s)
{
    context->tree->nodes[s->node.slot].updated = false;
}

static void dirty_tip(ArgandEventContext *context, const Tooltips *s)
{
    if (argand_node_live(context->tree, s->tip)) argand_tree_dirty_node(context->tree, s->tip.slot, ARGAND_INVALIDATE_PAINT);
}

static ArgandResult event_tooltips(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Tooltips *s = value;
    const bool shown = !none(s->showing);
    switch (event->kind) {
    case ARGAND_EVENT_POINTER_MOVE: {
        if (event->data.pointer.pressed) return ARGAND_RESULT_OK;
        const ArgandNodeId anchor = anchor_of(s, argand_tree_hover(context->tree));
        if (!same(anchor, s->quiet)) s->quiet = (ArgandNodeId){0};
        if (none(anchor) || same(anchor, s->quiet)) hide(s, reply);
        else if (shown && !same(anchor, s->showing)) {
            s->showing = anchor;
            s->waiting = (ArgandNodeId){0};
        } else if (!shown && !same(anchor, s->waiting)) {
            s->waiting = anchor;
            s->since = event->at;
            wake(context, s);
        }
        break;
    }
    case ARGAND_EVENT_POINTER_DOWN:
        s->quiet = anchor_of(s, argand_tree_hover(context->tree));
        hide(s, reply);
        break;
    case ARGAND_EVENT_KEY:
        if (event->data.key.state == ARGAND_KEY_RELEASE) return ARGAND_RESULT_OK;
        if (event->data.key.key == ARGAND_KEY_ESCAPE) {
            s->quiet = none(s->showing) ? s->waiting : s->showing;
            hide(s, reply);
        } else {
            /* Where the focus goes is known only after the key: the next update looks. */
            s->look = true;
            wake(context, s);
        }
        break;
    default:
        break;
    }
    if (shown || !none(s->showing)) dirty_tip(context, s);
    return ARGAND_RESULT_OK;
}

static ArgandResult update_tooltips(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Tooltips *s = value;
    if (s->look) {
        s->look = false;
        const ArgandNodeId anchor = anchor_of(s, argand_tree_focus(s->node.tree));
        if (!same(anchor, s->showing) && !none(s->showing)) {
            s->showing = (ArgandNodeId){0};
            reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        }
        if (!none(anchor) && !same(anchor, s->showing) && !same(anchor, s->waiting)) {
            s->waiting = anchor;
            s->since = info.now;
        }
    }
    if (!none(s->waiting) && !tip_of(s, s->waiting)) s->waiting = (ArgandNodeId){0};
    if (none(s->waiting)) return ARGAND_RESULT_OK;
    const ArgandTimeUs due = s->since > UINT64_MAX - s->delay ? UINT64_MAX : s->since + s->delay;
    if (info.now >= due) {
        s->showing = s->waiting;
        s->waiting = (ArgandNodeId){0};
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        return ARGAND_RESULT_OK;
    }
    reply->next = (ArgandDeadline){.scheduled=true,.at=due};
    return ARGAND_RESULT_OK;
}

static void release_tips(Tooltips *s)
{
    for (size_t i = 0; i < s->count; ++i) argand_text_destroy(s->tips[i].text);
    if (s->tips) argand_release(&s->allocator, s->tips, s->capacity * sizeof(Tip), ARGAND_ALIGNMENT(Tip));
    s->tips = NULL;
    s->count = s->capacity = 0;
}

static void dispose_tooltips(void *value)
{
    Tooltips *s = value;
    release_tips(s);
    const ArgandAllocator allocator = s->allocator;
    argand_release(&allocator, s, sizeof(*s), ARGAND_ALIGNMENT(Tooltips));
}

/* The host draws nothing of its own: its children and the tip's node do. */
static ArgandResult paint_nothing(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)value;
    (void)paint;
    (void)size;
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps tooltips_ops = {.measure=measure_tooltips,.layout=layout_tooltips,.update=update_tooltips,
                                                .paint=paint_nothing,.event=event_tooltips,.dispose=dispose_tooltips};

/* ---- the node that draws the tip ---- */

static ArgandResult measure_tip(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    (void)context;
    *out = argand_control_fit((ArgandCellSize){0,0}, bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_tip(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Tooltips *s = ((const TipNode *)value)->host;
    const Tip *tip = tip_of(s, s->showing);
    ArgandCellRect at;
    if (!tip || !argand_node_live(s->node.tree, tip->anchor) || !tip_rect(s, tip, paint, &at) || !size.columns) return ARGAND_RESULT_OK;
    const ArgandCellStyle colors = s->style.focused;
    ArgandResult result = ARGAND_RESULT_OK;
    const ArgandByteView blank = {.data=" ",.count=1};
    for (uint32_t y = 0; y < at.size.rows && result == ARGAND_RESULT_OK; ++y)
        for (uint32_t x = 0; x < at.size.columns && result == ARGAND_RESULT_OK; ++x)
            result = argand_paint_glyph(paint, (ArgandCellPoint){at.origin.x + (int32_t)x, at.origin.y + (int32_t)y}, blank, 1, colors);
    if (result != ARGAND_RESULT_OK || at.size.columns <= 2) return result;
    return argand_control_draw_wrapped(&s->allocator, tip->text, s->style.width, ARGAND_WRAP_WORD, paint,
                                       (uint32_t)at.origin.x + 1, (uint32_t)at.origin.y,
                                       (ArgandCellSize){at.size.columns - 2, at.size.rows}, colors);
}

static void dispose_tip(void *value)
{
    TipNode *tip = value;
    const ArgandAllocator allocator = tip->allocator;
    argand_release(&allocator, tip, sizeof(*tip), ARGAND_ALIGNMENT(TipNode));
}

/* The tip's node has no children to place. */
static ArgandResult layout_nothing(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps tip_ops = {.measure=measure_tip,.layout=layout_nothing,.update=NULL,.paint=paint_tip,.event=NULL,
                                           .dispose=dispose_tip};

static ArgandResult describe_tip(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const Tooltips *s = ((const TipNode *)value)->host;
    const ArgandTree *tree = s->node.tree;
    const Tip *tip = tip_of(s, s->showing);
    ArgandCellRect at;
    if (!tip || !argand_node_live(tree, tip->anchor) ||
        !tip_between(s, tip, argand_tree_placement(tree, s->node), argand_tree_placement(tree, tip->anchor), &at)) return ARGAND_RESULT_OK;
    return argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_TOOLTIP, .name = argand_reading_of(tip->text), .bounds = at});
}

/* ---- the calls ---- */

static ArgandResult read_options(const ArgandTooltipOptions *o, Tooltips *out)
{
    if (!o) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle style = o->style ? *o->style : argand_control_style_default();
    if (!argand_control_style_valid(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    out->delay = o->delay_us ? o->delay_us : DELAY_US;
    out->width = o->width ? o->width : WIDTH;
    out->below = o->below;
    out->style = style;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tooltips_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                   const ArgandTooltipOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK) return result;
    Tooltips settings = {0};
    if ((result = read_options(options, &settings)) != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    Tooltips *s = argand_allocate(&tree->allocator, sizeof(*s), ARGAND_ALIGNMENT(Tooltips));
    TipNode *back = s ? argand_allocate(&tree->allocator, sizeof(*back), ARGAND_ALIGNMENT(TipNode)) : NULL;
    if (!back && s) argand_release(&tree->allocator, s, sizeof(*s), ARGAND_ALIGNMENT(Tooltips));
    tree->busy = false;
    if (!back) return ARGAND_RESULT_ALLOCATION_FAILED;
    settings.allocator = tree->allocator;
    *s = settings;
    *back = (TipNode){.host=s,.allocator=tree->allocator};
    ArgandNodeId node;
    if ((result = argand_tree_mount(tree, parent, &tooltips_ops, s, mount, &node)) != ARGAND_RESULT_OK) {
        tree->busy = true;
        argand_release(&tree->allocator, back, sizeof(*back), ARGAND_ALIGNMENT(TipNode));
        dispose_tooltips(s);
        tree->busy = false;
        return result;
    }
    s->node = node;
    if ((result = argand_tree_mount(tree, node, &tip_ops, back, (ArgandMountOptions){.enabled=true}, &s->tip)) != ARGAND_RESULT_OK) {
        tree->busy = true;
        argand_release(&tree->allocator, back, sizeof(*back), ARGAND_ALIGNMENT(TipNode));
        tree->busy = false;
        (void)argand_tree_remove(tree, node);
        return result;
    }
    argand_tree_describes(tree, node, argand_reading_holder);
    argand_tree_describes(tree, s->tip, describe_tip);
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_tooltips(const ArgandTree *tree, ArgandNodeId node, Tooltips **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree, node, &tooltips_ops, &state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

/* Forget the tips of anchors that are gone. */
static void prune(Tooltips *s)
{
    size_t kept = 0;
    for (size_t i = 0; i < s->count; ++i) {
        if (argand_node_live(s->node.tree, s->tips[i].anchor)) s->tips[kept++] = s->tips[i];
        else argand_text_destroy(s->tips[i].text);
    }
    s->count = kept;
}

ArgandResult argand_tooltips_configure(ArgandTree *tree, ArgandNodeId host, const ArgandTooltipOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Tooltips *s;
    ArgandResult result = get_tooltips(tree, host, &s);
    if (result != ARGAND_RESULT_OK) return result;
    Tooltips settings = *s;
    if ((result = read_options(options, &settings)) != ARGAND_RESULT_OK) return result;
    /* Every tip is measured again at the new width before anything changes. */
    ArgandCellSize sizes[16], *measured = sizes;
    tree->busy = true;
    if (s->count > 16 && !(measured = argand_allocate(&tree->allocator, s->count * sizeof *measured, ARGAND_ALIGNMENT(Tip))))
        result = ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; result == ARGAND_RESULT_OK && i < s->count; ++i)
        result = measure_text(&settings, s->tips[i].text, &measured[i]);
    if (result == ARGAND_RESULT_OK) {
        for (size_t i = 0; i < s->count; ++i) s->tips[i].size = measured[i];
        *s = settings;
    }
    if (measured != sizes && measured) argand_release(&tree->allocator, measured, s->count * sizeof *measured, ARGAND_ALIGNMENT(Tip));
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    return argand_tree_invalidate(tree, host, ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_tooltip_set(ArgandTree *tree, ArgandNodeId host, ArgandNodeId anchor, ArgandByteView text)
{
    if (!tree || (text.count && !text.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Tooltips *s;
    ArgandResult result = get_tooltips(tree, host, &s);
    if (result != ARGAND_RESULT_OK) return result;
    if ((result = argand_node_validate(tree, anchor)) != ARGAND_RESULT_OK) return result;
    if (same(anchor, s->node) || same(anchor, s->tip)) return ARGAND_RESULT_INVALID_ARGUMENT;
    prune(s);
    Tip *tip = NULL;
    for (size_t i = 0; i < s->count; ++i)
        if (same(s->tips[i].anchor, anchor)) tip = &s->tips[i];
    if (!text.count) {
        if (!tip) return ARGAND_RESULT_OK;
        {
            argand_text_destroy(tip->text);
            *tip = s->tips[--s->count];
            if (same(anchor, s->showing) || same(anchor, s->waiting)) s->showing = s->waiting = (ArgandNodeId){0};
        }
        return argand_tree_invalidate(tree, host, ARGAND_INVALIDATE_LAYOUT);
    }
    tree->busy = true;
    ArgandText *made = NULL;
    ArgandCellSize size = {0,0};
    result = argand_text_create(argand_control_allocator(&s->allocator), text, &made);
    if (result == ARGAND_RESULT_OK) result = measure_text(s, made, &size);
    if (result == ARGAND_RESULT_OK && !tip && s->count == s->capacity) {
        const size_t capacity = s->capacity ? s->capacity * 2 : 4;
        Tip *grown = capacity <= SIZE_MAX / sizeof(Tip) ? argand_allocate(&s->allocator, capacity * sizeof(Tip), ARGAND_ALIGNMENT(Tip)) : NULL;
        if (!grown) result = ARGAND_RESULT_ALLOCATION_FAILED;
        else {
            if (s->count) memcpy(grown, s->tips, s->count * sizeof(Tip));
            if (s->tips) argand_release(&s->allocator, s->tips, s->capacity * sizeof(Tip), ARGAND_ALIGNMENT(Tip));
            s->tips = grown;
            s->capacity = capacity;
        }
    }
    if (result != ARGAND_RESULT_OK) {
        argand_text_destroy(made);
        tree->busy = false;
        return result;
    }
    if (tip) argand_text_destroy(tip->text);
    else tip = &s->tips[s->count++];
    *tip = (Tip){.anchor=anchor,.text=made,.size=size};
    tree->busy = false;
    return argand_tree_invalidate(tree, host, ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_tooltips_get(const ArgandTree *tree, ArgandNodeId host, ArgandTooltipState *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Tooltips *s;
    const ArgandResult result = get_tooltips(tree, host, &s);
    if (result != ARGAND_RESULT_OK) return result;
    size_t live = 0;
    for (size_t i = 0; i < s->count; ++i) live += argand_node_live(tree, s->tips[i].anchor) ? 1 : 0;
    const bool showing = tip_of(s, s->showing) && argand_node_live(tree, s->showing);
    const bool waiting = tip_of(s, s->waiting) && argand_node_live(tree, s->waiting);
    *out = (ArgandTooltipState){.showing=showing ? s->showing : (ArgandNodeId){0},
                                .waiting=waiting ? s->waiting : (ArgandNodeId){0},.tips=live};
    return ARGAND_RESULT_OK;
}
