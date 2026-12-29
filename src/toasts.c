#include <argand/toasts.h>

#include "allocator.h"
#include "controls_internal.h"
#include "reading_internal.h"

typedef struct Toasts {
    ArgandAllocator allocator;
    ArgandNodeId node;
    ArgandToastsOptions options;
} Toasts;

ARGAND_DECLARE_ALIGNMENT(Toasts);

static const ArgandComponentOps toasts_ops;

static ArgandResult copy_options(const ArgandToastsOptions *options, ArgandToastsOptions *out)
{
    const ArgandToastsOptions given = options ? *options : (ArgandToastsOptions){0};
    if ((unsigned)given.corner > (unsigned)ARGAND_TOASTS_TOP_CENTER) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = given;
    return ARGAND_RESULT_OK;
}

/* A card is a notification child; it is in play while it is active. */
static bool is_card(const ArgandTree *tree, ArgandNodeId child, bool *active)
{
    ArgandNotificationState state;
    if (argand_notification_get(tree, child, &state) != ARGAND_RESULT_OK) return false;
    *active = state.status == ARGAND_NOTIFICATION_ACTIVE;
    return true;
}

static size_t most_shown(const Toasts *t)
{
    return t->options.shown ? t->options.shown : ARGAND_TOASTS_SHOWN;
}

/* ---- layout ---- */

static ArgandResult measure_toasts(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    uint32_t columns = 0, rows = 0;
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_measure_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        ArgandCellSize size;
        result = argand_measure_child(context,child,(ArgandConstraints){0},&size);
        if (result != ARGAND_RESULT_OK) return result;
        bool active;
        if (is_card(child.tree,child,&active)) continue;
        if (size.columns > columns) columns = size.columns;
        if (size.rows > rows) rows = size.rows;
    }
    /* The cards lie over the content: the node takes the room it is given. */
    if (bounds.columns.bounded) columns = bounds.columns.max;
    if (bounds.rows.bounded) rows = bounds.rows.max;
    *out = argand_control_fit((ArgandCellSize){columns,rows},bounds);
    return ARGAND_RESULT_OK;
}

typedef struct Stack {
    size_t active, skip;  /* cards in play, and the oldest of them that wait */
    uint64_t rows;        /* the rows of the cards in the stack, with the gaps */
} Stack;

static ArgandResult stack_of(const Toasts *t, ArgandLayoutContext *context, Stack *out)
{
    Stack s = {0};
    ArgandNodeId child = {0};
    for (;;) {
        const ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        bool active;
        if (is_card(child.tree,child,&active) && active) ++s.active;
    }
    const size_t most = most_shown(t);
    s.skip = s.active > most ? s.active - most : 0;
    size_t seen = 0;
    child = (ArgandNodeId){0};
    for (;;) {
        ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        bool active;
        if (!is_card(child.tree,child,&active) || !active || seen++ < s.skip) continue;
        ArgandCellSize size;
        if ((result = argand_layout_child_size(context,child,&size)) != ARGAND_RESULT_OK) return result;
        s.rows += (seen > s.skip + 1 ? t->options.gap : 0) + (uint64_t)size.rows;
    }
    *out = s;
    return ARGAND_RESULT_OK;
}

static bool at_top(ArgandToastsCorner corner)
{
    return corner >= ARGAND_TOASTS_TOP_END;
}

static int64_t card_x(ArgandToastsCorner corner, uint32_t columns, uint32_t margin, uint32_t width)
{
    switch (corner) {
    case ARGAND_TOASTS_BOTTOM_START: case ARGAND_TOASTS_TOP_START: return margin;
    case ARGAND_TOASTS_BOTTOM_CENTER: case ARGAND_TOASTS_TOP_CENTER: return ((int64_t)columns - width) / 2;
    default: return (int64_t)columns - margin - width;
    }
}

static ArgandResult arrange_toasts(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    const Toasts *t = value;
    Stack stack;
    ArgandResult result = stack_of(t, context, &stack);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandToastsOptions *o = &t->options;
    const uint64_t room = (uint64_t)o->margin * 2 < size.columns ? size.columns - (uint64_t)o->margin * 2 : 0;
    /* Rows from the far end of the stack: the oldest card in the stack is farthest from the corner. */
    uint64_t offset = 0;
    size_t seen = 0;
    ArgandNodeId child = {0};
    for (;;) {
        if ((result = argand_layout_child_after(context,child,&child)) != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        bool active;
        if (!is_card(child.tree,child,&active)) {
            if ((result = argand_layout_place(context,child,(ArgandCellRect){{0,0},size},0,NULL)) != ARGAND_RESULT_OK) return result;
            continue;
        }
        if (!active || seen++ < stack.skip) continue;
        ArgandCellSize card;
        if ((result = argand_layout_child_size(context,child,&card)) != ARGAND_RESULT_OK) return result;
        const uint32_t width = (uint32_t)(card.columns < room ? card.columns : room);
        const int64_t far = at_top(o->corner) ? (int64_t)o->margin + (int64_t)stack.rows - (int64_t)offset - card.rows
                                              : (int64_t)size.rows - o->margin - (int64_t)stack.rows + (int64_t)offset;
        offset += card.rows + (uint64_t)o->gap;
        if (!width || !card.rows || far < 0 || far + card.rows > (int64_t)size.rows) continue;
        const ArgandCellRect rect = {{(int32_t)card_x(o->corner,size.columns,o->margin,width),(int32_t)far},{width,card.rows}};
        if ((result = argand_layout_place(context,child,rect,1,NULL)) != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_toasts(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)value; (void)paint; (void)size;
    return ARGAND_RESULT_OK;
}

/* ---- lifetime ---- */

static void dispose_toasts(void *value)
{
    Toasts *t = value;
    const ArgandAllocator allocator = t->allocator;
    argand_release(&allocator,t,sizeof(*t),ARGAND_ALIGNMENT(Toasts));
}

static const ArgandComponentOps toasts_ops = {.measure=measure_toasts,.layout=arrange_toasts,.update=NULL,.paint=paint_toasts,
                                              .event=NULL,.dispose=dispose_toasts};

ArgandResult argand_toasts_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandToastsOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandToastsOptions given;
    if ((result = copy_options(options,&given)) != ARGAND_RESULT_OK) return result;
    /* Allocations made outside callbacks are marked busy, as the other stock parts do. */
    tree->busy = true;
    Toasts *t = argand_allocate(&tree->allocator,sizeof(*t),ARGAND_ALIGNMENT(Toasts));
    tree->busy = false;
    if (!t) return ARGAND_RESULT_ALLOCATION_FAILED;
    *t = (Toasts){.allocator=tree->allocator,.options=given};
    ArgandNodeId node;
    result = argand_tree_mount(tree,parent,&toasts_ops,t,mount,&node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_toasts(t);
        tree->busy = false;
        return result;
    }
    t->node = node;
    argand_tree_describes(tree,node,argand_reading_holder);
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_toasts(const ArgandTree *tree, ArgandNodeId node, Toasts **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&toasts_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_toasts_configure(ArgandTree *tree, ArgandNodeId node, const ArgandToastsOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Toasts *t;
    ArgandResult result = get_toasts(tree,node,&t);
    if (result != ARGAND_RESULT_OK) return result;
    if ((result = copy_options(options,&t->options)) != ARGAND_RESULT_OK) return result;
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_toasts_post(ArgandTree *tree, ArgandNodeId node, const ArgandNotificationOptions *card,
                                ArgandTimeUs lasts, ArgandNodeId *out)
{
    if (!tree || !card || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Toasts *t;
    ArgandResult result = get_toasts(tree,node,&t);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNotificationOptions given = *card;
    if (lasts) given.expires_at = lasts > UINT64_MAX - tree->watermark ? UINT64_MAX : tree->watermark + lasts;
    ArgandNodeId posted;
    result = argand_notification_mount(tree,node,(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},&given,&posted);
    if (result != ARGAND_RESULT_OK) return result;
    /* The cards that have gone are removed now, while nothing holds them. */
    for (uint32_t slot = tree->nodes[node.slot].first, next; slot != ARGAND_NO_SLOT; slot = next) {
        next = tree->nodes[slot].next;
        const ArgandNodeId child = argand_node_ref(tree, slot);
        bool active;
        if (is_card(tree,child,&active) && !active) (void)argand_tree_remove(tree,child);
    }
    *out = posted;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_toasts_get(const ArgandTree *tree, ArgandNodeId node, ArgandToastsState *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Toasts *t;
    const ArgandResult result = get_toasts(tree,node,&t);
    if (result != ARGAND_RESULT_OK) return result;
    size_t active = 0;
    for (uint32_t slot = tree->nodes[node.slot].first; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].next) {
        bool live;
        if (is_card(tree,argand_node_ref(tree, slot),&live) && live) ++active;
    }
    const size_t most = most_shown(t);
    *out = (ArgandToastsState){.shown=active < most ? active : most,.waiting=active > most ? active - most : 0};
    return ARGAND_RESULT_OK;
}
