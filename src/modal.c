#include <argand/modal.h>
#include <argand/popover.h>

#include "allocator.h"
#include "controls_internal.h"
#include "reading_internal.h"

typedef struct ModalStack {
    ArgandAllocator allocator;
    ArgandNodeId *layers, *restore;  /* count of capacity each, from the allocator. */
    size_t count, capacity;
    uint32_t max_layers;             /* Zero: ARGAND_MODAL_MAX_LAYERS. */
} ModalStack;

typedef struct ModalLayer {
    ArgandAllocator allocator;
    ArgandModalLayerOptions options;
    ArgandNodeId stack, mount;
    bool popover;                    /* It stands beside pop's anchor instead of at its bounds. */
    ArgandPopoverOptions pop;
} ModalLayer;

ARGAND_DECLARE_ALIGNMENT(ModalStack);
ARGAND_DECLARE_ALIGNMENT(ModalLayer);
ARGAND_DECLARE_ALIGNMENT(ArgandNodeId);

static const ArgandComponentOps stack_ops, layer_ops;

static bool is_layer(const ArgandTree *tree, ArgandNodeId node)
{
    return tree->nodes[node.slot].ops.measure == layer_ops.measure;
}

static ArgandCellSize fit(ArgandConstraints bounds)
{
    return (ArgandCellSize){bounds.columns.bounded ? bounds.columns.max : bounds.columns.min,
                            bounds.rows.bounded ? bounds.rows.max : bounds.rows.min};
}

static ArgandResult measure_all(ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_measure_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        ArgandCellSize ignored;
        result = argand_measure_child(context,child,(ArgandConstraints){0},&ignored);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *out = fit(bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult measure_stack(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    return measure_all(context,bounds,out);
}

static int32_t layer_index(const ModalStack *stack, ArgandNodeId node)
{
    for (size_t i = 0; i < stack->count; ++i)
        if (argand_node_same(stack->layers[i],node)) return (int32_t)i;
    return -1;
}

static ArgandResult arrange_stack(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    const ModalStack *stack = value;
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        const int32_t index = is_layer(child.tree,child) ? layer_index(stack,child) : -1;
        result = argand_layout_place(context,child,(ArgandCellRect){{0,0},size},index+1,NULL);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_nothing(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)value; (void)paint; (void)assigned;
    return ARGAND_RESULT_OK;
}

static void dispose_stack(void *value)
{
    ModalStack *stack = value;
    const ArgandAllocator allocator = stack->allocator;
    if (stack->layers) argand_release(&allocator,stack->layers,stack->capacity*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    if (stack->restore) argand_release(&allocator,stack->restore,stack->capacity*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    argand_release(&allocator,stack,sizeof(*stack),ARGAND_ALIGNMENT(ModalStack));
}

static const ArgandComponentOps stack_ops = {.measure=measure_stack,.layout=arrange_stack,.update=NULL,.paint=paint_nothing,.event=NULL,.dispose=dispose_stack};

static ArgandResult measure_layer(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    return measure_all(context,bounds,out);
}

/* Where a popover's content goes in a layer of `area`, the layer's placement `self` and the anchor's `anchor`
 * (NULL with none) both from one arrangement, for content of `content` cells. */
static bool popover_rect(const ModalLayer *layer, const ArgandPlacement *self, const ArgandPlacement *anchor,
                         ArgandCellSize content, ArgandPlaced *out)
{
    const ArgandPopoverOptions *pop = &layer->pop;
    ArgandCellRect beside = pop->at;
    if (pop->anchor.tree) {
        if (!anchor) return false;
        beside = (ArgandCellRect){{anchor->surface.bounds.origin.x - self->surface.bounds.origin.x,
                                   anchor->surface.bounds.origin.y - self->surface.bounds.origin.y}, anchor->surface.bounds.size};
    }
    const ArgandCellSize want = {pop->size.columns ? pop->size.columns : content.columns,
                                 pop->size.rows ? pop->size.rows : content.rows};
    const ArgandCellRect area = {{0,0},self->surface.bounds.size};
    return argand_place(beside,want,area,pop->side,pop->align,out) == ARGAND_RESULT_OK;
}

/* The content's own size: the largest any child of the layer measured. */
static ArgandResult content_size(ArgandLayoutContext *context, ArgandCellSize *out)
{
    *out = (ArgandCellSize){0,0};
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) return ARGAND_RESULT_OK;
        ArgandCellSize preferred;
        if ((result = argand_layout_child_size(context,child,&preferred)) != ARGAND_RESULT_OK) return result;
        if (preferred.columns > out->columns) out->columns = preferred.columns;
        if (preferred.rows > out->rows) out->rows = preferred.rows;
    }
}

static ArgandResult arrange_popover(const ModalLayer *layer, ArgandLayoutContext *context)
{
    ArgandCellSize content;
    ArgandResult result = content_size(context,&content);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandPlacement *self = argand_layout_placement(context,layer->mount);
    if (!self) return ARGAND_RESULT_OK;
    /* The anchor is laid out before the popover (valid_popover sees to it), so this arrangement has placed it. */
    const ArgandPlacement *anchor = layer->pop.anchor.tree ? argand_layout_placement(context,layer->pop.anchor) : NULL;
    ArgandPlaced placed;
    if (!popover_rect(layer,self,anchor,content,&placed)) return ARGAND_RESULT_OK;
    ArgandNodeId child = {0};
    for (;;) {
        if ((result = argand_layout_child_after(context,child,&child)) != ARGAND_RESULT_OK) return result;
        if (!child.tree) return ARGAND_RESULT_OK;
        if ((result = argand_layout_place(context,child,placed.rect,0,NULL)) != ARGAND_RESULT_OK) return result;
    }
}

static ArgandResult arrange_layer(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    const ModalLayer *layer = value;
    if (layer->popover) return arrange_popover(layer,context);
    const ArgandCellRect bounds = layer->options.bounds.size.columns && layer->options.bounds.size.rows ?
        layer->options.bounds : (ArgandCellRect){{0,0},size};
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        result = argand_layout_place(context,child,bounds,0,NULL);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_layer(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const ModalLayer *layer = value;
    if (!layer->options.backdrop) return ARGAND_RESULT_OK;
    return argand_paint_shade(paint,(ArgandCellRect){{0,0},assigned},layer->options.backdrop,layer->options.backdrop_context);
}

static bool top_layer(const ModalLayer *layer)
{
    const ArgandTree *tree = layer->mount.tree;
    if (!argand_node_live(tree,layer->stack)) return false;
    const ModalStack *stack = tree->nodes[layer->stack.slot].state;
    return stack->count && argand_node_same(stack->layers[stack->count-1],layer->mount);
}

static ArgandResult event_layer(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const ModalLayer *layer = value;
    switch (event->kind) {
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP: case ARGAND_EVENT_WHEEL:
        /* Reached only outside the content: the layer covers everything beneath. */
        if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
        reply->consume = true;
        /* A press outside a popover asks for it to close. */
        if (event->kind == ARGAND_EVENT_POINTER_DOWN && layer->popover && !layer->pop.stay &&
            layer->options.dismissible && top_layer(layer))
            return argand_event_emit(context,ARGAND_INTENT_MODAL_DISMISS,(ArgandByteView){0});
        return ARGAND_RESULT_OK;
    case ARGAND_EVENT_KEY:
        if (event->data.key.state == ARGAND_KEY_RELEASE || !top_layer(layer)) return ARGAND_RESULT_OK;
        if (event->data.key.key == ARGAND_KEY_ESCAPE && event->data.key.state == ARGAND_KEY_PRESS &&
            layer->options.dismissible && argand_event_phase(context) != ARGAND_EVENT_PREVIEW) {
            reply->consume = true;
            return argand_event_emit(context,ARGAND_INTENT_MODAL_DISMISS,(ArgandByteView){0});
        }
        return ARGAND_RESULT_OK;
    default:
        return ARGAND_RESULT_OK;
    }
}

static void dispose_layer(void *value)
{
    ModalLayer *layer = value;
    const ArgandAllocator allocator = layer->allocator;
    argand_release(&allocator,layer,sizeof(*layer),ARGAND_ALIGNMENT(ModalLayer));
}

static const ArgandComponentOps layer_ops = {.measure=measure_layer,.layout=arrange_layer,.update=NULL,.paint=paint_layer,.event=event_layer,.dispose=dispose_layer};

ArgandResult argand_modal_stack_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    ModalStack *stack = argand_allocate(&tree->allocator,sizeof(*stack),ARGAND_ALIGNMENT(ModalStack));
    tree->busy = false;
    if (!stack) return ARGAND_RESULT_ALLOCATION_FAILED;
    *stack = (ModalStack){.allocator=tree->allocator};
    result = argand_tree_mount(tree,parent,&stack_ops,stack,mount,out);
    if (result == ARGAND_RESULT_OK) argand_tree_describes(tree, *out, argand_reading_holder);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_stack(stack);
        tree->busy = false;
    }
    return result;
}

/* It has no title of its own: the name is what argand_tree_set_name gave it. */
static ArgandResult describe_layer(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)value, (void)assigned;
    const ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_DIALOG});
    argand_reading_in(context);
    return result;
}

static ArgandResult get_stack(const ArgandTree *tree, ArgandNodeId node, ModalStack **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&stack_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_modal_stack_set_max_layers(ArgandTree *tree, ArgandNodeId node, uint32_t max_layers)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ModalStack *stack;
    const ArgandResult result = get_stack(tree,node,&stack);
    if (result == ARGAND_RESULT_OK) stack->max_layers = max_layers;
    return result;
}

/* Room for one more layer within the limit: the two arrays grow together. */
static ArgandResult room(ArgandTree *tree, ModalStack *stack)
{
    const size_t most = stack->max_layers ? stack->max_layers : ARGAND_MODAL_MAX_LAYERS;
    if (stack->count >= most) return ARGAND_RESULT_OUT_OF_RANGE;
    if (stack->count < stack->capacity) return ARGAND_RESULT_OK;
    size_t next = stack->capacity ? stack->capacity * 2 : 4;
    if (next > most) next = most;
    if (next > SIZE_MAX / sizeof(ArgandNodeId)) return ARGAND_RESULT_OUT_OF_RANGE;
    tree->busy = true;
    ArgandNodeId *layers = argand_allocate(&stack->allocator,next*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    ArgandNodeId *restore = argand_allocate(&stack->allocator,next*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    if (!layers || !restore) {
        if (layers) argand_release(&stack->allocator,layers,next*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
        if (restore) argand_release(&stack->allocator,restore,next*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
        tree->busy = false;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    for (size_t i = 0; i < next; ++i) {
        layers[i] = i < stack->count ? stack->layers[i] : (ArgandNodeId){0};
        restore[i] = i < stack->count ? stack->restore[i] : (ArgandNodeId){0};
    }
    if (stack->layers) argand_release(&stack->allocator,stack->layers,stack->capacity*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    if (stack->restore) argand_release(&stack->allocator,stack->restore,stack->capacity*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    tree->busy = false;
    stack->layers = layers;
    stack->restore = restore;
    stack->capacity = next;
    return ARGAND_RESULT_OK;
}

/* Drop layers removed by the caller from the record. */
static void prune(const ArgandTree *tree, ModalStack *stack)
{
    size_t kept = 0;
    for (size_t i = 0; i < stack->count; ++i) {
        if (!argand_node_live(tree,stack->layers[i])) continue;
        stack->layers[kept] = stack->layers[i];
        stack->restore[kept++] = stack->restore[i];
    }
    for (size_t i = kept; i < stack->count; ++i) stack->layers[i] = stack->restore[i] = (ArgandNodeId){0};
    stack->count = kept;
}

static bool valid_layer(const ArgandModalLayerOptions *layer)
{
    const ArgandCellSize size = layer->bounds.size;
    return (!size.columns) == (!size.rows);
}

ArgandResult argand_modal_push(ArgandTree *tree, ArgandNodeId node, const ArgandModalLayerOptions *options, ArgandNodeId *out)
{
    if (!tree || !options || !out || !valid_layer(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ModalStack *stack;
    ArgandResult result = get_stack(tree,node,&stack);
    if (result != ARGAND_RESULT_OK) return result;
    prune(tree,stack);
    if ((result = room(tree,stack)) != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    ModalLayer *layer = argand_allocate(&tree->allocator,sizeof(*layer),ARGAND_ALIGNMENT(ModalLayer));
    tree->busy = false;
    if (!layer) return ARGAND_RESULT_ALLOCATION_FAILED;
    *layer = (ModalLayer){.allocator=tree->allocator,.options=*options,.stack=node};
    result = argand_tree_mount(tree,node,&layer_ops,layer,(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},out);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_layer(layer);
        tree->busy = false;
        return result;
    }
    layer->mount = *out;
    argand_tree_describes(tree,*out,describe_layer);
    stack->layers[stack->count] = *out;
    stack->restore[stack->count++] = tree->focus;
    argand_tree_set_focus_scope(tree,*out,tree->focus);
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_modal_layer_set(ArgandTree *tree, ArgandNodeId layer, const ArgandModalLayerOptions *options)
{
    if (!tree || !options || !valid_layer(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    const ArgandResult result = argand_control_lookup(tree,layer,&layer_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    ((ModalLayer *)state)->options = *options;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

static bool inside(const ArgandTree *tree, ArgandNodeId node, ArgandNodeId root)
{
    if (!argand_node_live(tree,node)) return false;
    for (uint32_t slot = node.slot; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].parent)
        if (slot == root.slot) return true;
    return false;
}

ArgandResult argand_modal_dismiss(ArgandTree *tree, ArgandNodeId node, bool force, bool *removed)
{
    if (!tree || !removed) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ModalStack *stack;
    ArgandResult result = get_stack(tree,node,&stack);
    if (result != ARGAND_RESULT_OK) return result;
    prune(tree,stack);
    *removed = false;
    if (!stack->count) return ARGAND_RESULT_OK;
    const ArgandNodeId top = stack->layers[stack->count-1];
    const ModalLayer *layer = tree->nodes[top.slot].state;
    if (!force && !layer->options.dismissible) return ARGAND_RESULT_OK;
    const ArgandNodeId restore = stack->restore[stack->count-1];
    result = argand_tree_remove(tree,top);
    if (result != ARGAND_RESULT_OK) return result;
    stack->layers[stack->count-1] = stack->restore[stack->count-1] = (ArgandNodeId){0};
    --stack->count;
    *removed = true;
    /* A restore target that is no longer eligible leaves focus to the host. */
    if (argand_node_live(tree,restore)) (void)argand_tree_set_focus(tree,restore);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_modal_clear(ArgandTree *tree, ArgandNodeId node)
{
    bool removed = true;
    ArgandResult result = ARGAND_RESULT_OK;
    while (result == ARGAND_RESULT_OK && removed) result = argand_modal_dismiss(tree,node,true,&removed);
    return result;
}

ArgandResult argand_modal_depth(const ArgandTree *tree, ArgandNodeId node, size_t *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ModalStack *stack;
    const ArgandResult result = get_stack(tree,node,&stack);
    if (result != ARGAND_RESULT_OK) return result;
    size_t live = 0;
    for (size_t i = 0; i < stack->count; ++i) live += argand_node_live(tree,stack->layers[i]);
    *out = live;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_modal_top(const ArgandTree *tree, ArgandNodeId node, ArgandNodeId *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ModalStack *stack;
    const ArgandResult result = get_stack(tree,node,&stack);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNodeId top = {0};
    for (size_t i = stack->count; i-- > 0;)
        if (argand_node_live(tree,stack->layers[i])) { top = stack->layers[i]; break; }
    *out = top;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_modal_settle(ArgandTree *tree, ArgandNodeId node)
{
    ArgandNodeId top;
    ArgandResult result = argand_modal_top(tree,node,&top);
    if (result != ARGAND_RESULT_OK || argand_node_null(top) || inside(tree,tree->focus,top)) return result;
    return argand_tree_set_focus(tree,top);
}

/* An anchor the popover can stand beside: in the stack, not in the layer at `from` or any above it, and laid out
 * before the popover `layer` (zero for one about to be pushed, the stack's last child): the stack places its
 * children before any of them lays out, and then the layout goes through each child's part in turn. */
static bool valid_popover(const ArgandTree *tree, const ModalStack *stack, ArgandNodeId node, size_t from,
                          ArgandNodeId layer, const ArgandPopoverOptions *pop)
{
    if ((unsigned)pop->side > (unsigned)ARGAND_PLACE_LEFT || (unsigned)pop->align > (unsigned)ARGAND_ALIGN_END) return false;
    if (!pop->anchor.tree) return true;
    if (argand_node_validate(tree,pop->anchor) != ARGAND_RESULT_OK || !inside(tree,pop->anchor,node)) return false;
    for (size_t i = from; i < stack->count; ++i)
        if (inside(tree,pop->anchor,stack->layers[i])) return false;
    uint32_t part = pop->anchor.slot;
    while (part != node.slot && tree->nodes[part].parent != node.slot) part = tree->nodes[part].parent;
    if (part == node.slot || part == pop->anchor.slot || !layer.tree) return true;
    for (uint32_t slot = tree->nodes[node.slot].first; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].next) {
        if (slot == part) return true;
        if (slot == layer.slot) return false;
    }
    return false;
}

ArgandResult argand_popover_push(ArgandTree *tree, ArgandNodeId node, const ArgandPopoverOptions *options, ArgandNodeId *out)
{
    if (!tree || !options || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ModalStack *stack;
    ArgandResult result = get_stack(tree,node,&stack);
    if (result != ARGAND_RESULT_OK) return result;
    prune(tree,stack);
    if (!valid_popover(tree,stack,node,stack->count,(ArgandNodeId){0},options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandModalLayerOptions layer = {.dismissible=true};
    if ((result = argand_modal_push(tree,node,&layer,out)) != ARGAND_RESULT_OK) return result;
    ModalLayer *state = tree->nodes[out->slot].state;
    state->popover = true;
    state->pop = *options;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_popover(const ArgandTree *tree, ArgandNodeId node, ModalLayer **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&layer_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    if (!((ModalLayer *)state)->popover) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = state;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_popover_set(ArgandTree *tree, ArgandNodeId node, const ArgandPopoverOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ModalLayer *layer;
    ArgandResult result = get_popover(tree,node,&layer);
    if (result != ARGAND_RESULT_OK) return result;
    ModalStack *stack;
    if ((result = get_stack(tree,layer->stack,&stack)) != ARGAND_RESULT_OK) return result;
    prune(tree,stack);
    const int32_t index = layer_index(stack,node);
    if (index < 0 || !valid_popover(tree,stack,layer->stack,(size_t)index,node,options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    layer->pop = *options;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_popover_placed(const ArgandTree *tree, ArgandNodeId node, ArgandPlaced *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ModalLayer *layer;
    const ArgandResult result = get_popover(tree,node,&layer);
    if (result != ARGAND_RESULT_OK) return result;
    /* The last publication's answer, worked out again from what it placed. */
    const ArgandPlacement *self = argand_tree_placement(tree,node);
    ArgandCellSize content = {0,0};
    bool shown = false;
    for (uint32_t slot = tree->nodes[node.slot].first; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].next) {
        const ArgandPlacement *child = argand_tree_placement(tree,argand_node_ref(tree,slot));
        if (!child) continue;
        shown = true;
        if (child->preferred.columns > content.columns) content.columns = child->preferred.columns;
        if (child->preferred.rows > content.rows) content.rows = child->preferred.rows;
    }
    const ArgandPlacement *anchor = layer->pop.anchor.tree ? argand_tree_placement(tree,layer->pop.anchor) : NULL;
    ArgandPlaced placed;
    if (!self || !shown || !popover_rect(layer,self,anchor,content,&placed)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = placed;
    return ARGAND_RESULT_OK;
}
