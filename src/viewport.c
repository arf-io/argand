#include <argand/viewport.h>

#include "component_internal.h"
#include "focus_internal.h"
#include "reading_internal.h"

typedef struct ViewportState {
    ArgandAllocator allocator;
    ArgandViewportOptions options;
} ViewportState;

ARGAND_DECLARE_ALIGNMENT(ViewportState);

static uint32_t scroll_axis(bool enabled, uint32_t view, uint32_t content, uint32_t requested)
{
    if (!enabled || content <= view) return 0;
    const uint32_t limit = content - view;
    return requested < limit ? requested : limit;
}

ArgandCellSize argand_scroll_resolve(ArgandViewportOptions options, ArgandCellSize viewport, ArgandCellSize content)
{
    return (ArgandCellSize){
        scroll_axis(options.scroll_columns, viewport.columns, content.columns, options.requested.columns),
        scroll_axis(options.scroll_rows, viewport.rows, content.rows, options.requested.rows)
    };
}

static int64_t anchored_axis(uint32_t parent, uint32_t child, ArgandAlign align)
{
    const int64_t spare = (int64_t)parent - child;
    if (align == ARGAND_ALIGN_END) return spare;
    if (align == ARGAND_ALIGN_CENTER) return spare / 2 - (spare % 2 < 0);
    return 0;
}

ArgandResult argand_anchor_rect(ArgandCellSize parent, ArgandCellSize child,
                                ArgandAlign horizontal, ArgandAlign vertical,
                                ArgandCellPoint offset, ArgandCellRect *out)
{
    if (!out || horizontal < ARGAND_ALIGN_START || horizontal > ARGAND_ALIGN_END ||
        vertical < ARGAND_ALIGN_START || vertical > ARGAND_ALIGN_END) return ARGAND_RESULT_INVALID_ARGUMENT;
    const int64_t x = anchored_axis(parent.columns, child.columns, horizontal) + offset.x;
    const int64_t y = anchored_axis(parent.rows, child.rows, vertical) + offset.y;
    if (x < INT32_MIN || x > INT32_MAX || y < INT32_MIN || y > INT32_MAX)
        return ARGAND_RESULT_OUT_OF_RANGE;
    *out = (ArgandCellRect){{(int32_t)x, (int32_t)y}, child};
    return ARGAND_RESULT_OK;
}

static uint32_t clamp_extent(uint32_t size, ArgandExtentRange range)
{
    if (size < range.min) return range.min;
    return range.bounded && size > range.max ? range.max : size;
}

static ArgandResult measure_viewport(const void *value, ArgandMeasureContext *context,
                                     ArgandConstraints constraints, ArgandCellSize *out)
{
    const ViewportState *state = value;
    const size_t count = argand_measure_child_count(context);
    if (count > 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCellSize content = {0};
    if (count) {
        ArgandNodeId child;
        ArgandResult result = argand_measure_child_at(context, 0, &child);
        if (result != ARGAND_RESULT_OK) return result;
        ArgandConstraints bounds = constraints;
        bounds.columns.min = bounds.rows.min = 0;
        if (state->options.scroll_columns) bounds.columns.bounded = false;
        if (state->options.scroll_rows) bounds.rows.bounded = false;
        result = argand_measure_child(context, child, bounds, &content);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *out = (ArgandCellSize){clamp_extent(content.columns, constraints.columns),
                            clamp_extent(content.rows, constraints.rows)};
    return ARGAND_RESULT_OK;
}

static ArgandResult arrange_viewport(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    if (!argand_layout_child_count(context) || !assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    const ViewportState *state = value;
    ArgandNodeId child;
    ArgandResult result = argand_layout_child_at(context, 0, &child);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandCellSize preferred;
    result = argand_layout_child_size(context, child, &preferred);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandCellSize content = assigned;
    if (state->options.scroll_columns && preferred.columns > assigned.columns)
        content.columns = preferred.columns;
    if (state->options.scroll_rows && preferred.rows > assigned.rows)
        content.rows = preferred.rows;
    const ArgandCellSize scroll = argand_scroll_resolve(state->options, assigned, content);
    const int64_t x = -(int64_t)scroll.columns, y = -(int64_t)scroll.rows;
    if (x < INT32_MIN || y < INT32_MIN) return ARGAND_RESULT_OUT_OF_RANGE;
    return argand_layout_place(context, child, (ArgandCellRect){{(int32_t)x, (int32_t)y}, content}, 0, NULL);
}

static ArgandResult paint_viewport(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)state;
    (void)paint;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static void dispose_viewport(void *value)
{
    ViewportState *state = value;
    const ArgandAllocator allocator = state->allocator;
    argand_release(&allocator, state, sizeof(*state), ARGAND_ALIGNMENT(ViewportState));
}

static const ArgandComponentOps viewport_ops = {
    .measure = measure_viewport, .layout = arrange_viewport, .update = NULL, .paint = paint_viewport, .event = NULL, .dispose = dispose_viewport
};

ArgandResult argand_viewport_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                   ArgandViewportOptions viewport, ArgandNodeId *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (argand_node_null(parent)) {
        if (tree->root != ARGAND_NO_SLOT) return ARGAND_RESULT_INVALID_ARGUMENT;
    } else {
        const ArgandResult result = argand_node_validate(tree, parent);
        if (result != ARGAND_RESULT_OK) return result;
    }
    tree->busy = true;
    ViewportState *state = argand_allocate(&tree->allocator, sizeof(*state), ARGAND_ALIGNMENT(ViewportState));
    tree->busy = false;
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    *state = (ViewportState){tree->allocator, viewport};
    const ArgandResult result = argand_tree_mount(tree, parent, &viewport_ops, state, options, out);
    if (result != ARGAND_RESULT_OK) dispose_viewport(state);
    else argand_tree_describes(tree, *out, argand_reading_holder);
    return result;
}

static ArgandResult validate_viewport(const ArgandTree *tree, ArgandNodeId node)
{
    const ArgandResult result = argand_node_validate(tree, node);
    if (result != ARGAND_RESULT_OK) return result;
    return tree->nodes[node.slot].ops.measure == measure_viewport ?
           ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_viewport_set(ArgandTree *tree, ArgandNodeId node, ArgandViewportOptions viewport)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = validate_viewport(tree, node);
    if (result != ARGAND_RESULT_OK) return result;
    ViewportState *state = tree->nodes[node.slot].state;
    state->options = viewport;
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_viewport_view(const ArgandTree *tree, ArgandNodeId node, ArgandViewportView *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = validate_viewport(tree, node);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandViewportView view = {0};
    const ArgandPlacement *placement = argand_tree_placement(tree, node);
    if (placement) {
        view.placed = true;
        view.viewport = placement->surface.bounds.size;
        if (placement->paint_first != ARGAND_NO_SLOT) {
            const ArgandPlacement *first = &tree->committed.placements[placement->paint_first];
            if (argand_node_live(tree, first->id)) {
                view.child = first->id;
                view.content = first->surface.bounds.size;
                const ArgandCellPoint origin = placement->surface.bounds.origin;
                const ArgandCellPoint child_origin = first->surface.bounds.origin;
                view.effective = (ArgandCellSize){(uint32_t)((int64_t)origin.x - child_origin.x),
                                             (uint32_t)((int64_t)origin.y - child_origin.y)};
            }
        }
    }
    *out = view;
    return ARGAND_RESULT_OK;
}

/* How far one axis has to scroll for [from, from + length) to be in [0, view): as little as does it, and to its beginning
 * where it is longer than the view. */
static int64_t scroll_for(int64_t from, int64_t length, int64_t view)
{
    if (from < 0 || length >= view) return from;
    return from + length > view ? from + length - view : 0;
}

bool argand_viewport_bring(ArgandTree *tree, uint32_t slot, ArgandCellRect rect, bool move, ArgandCellPoint *by)
{
    *by = (ArgandCellPoint){0};
    const ArgandNodeId node = argand_node_ref(tree, slot);
    ArgandViewportView view;
    if (tree->nodes[slot].ops.measure != measure_viewport || argand_viewport_view(tree, node, &view) != ARGAND_RESULT_OK || !view.placed || argand_node_null(view.child)) return false;
    ViewportState *state = tree->nodes[slot].state;
    const ArgandCellPoint origin = argand_tree_placement(tree, node)->surface.bounds.origin;
    ArgandViewportOptions wish = state->options;
    const int64_t x = view.effective.columns + scroll_for((int64_t)rect.origin.x - origin.x, rect.size.columns, view.viewport.columns);
    const int64_t y = view.effective.rows + scroll_for((int64_t)rect.origin.y - origin.y, rect.size.rows, view.viewport.rows);
    wish.requested = (ArgandCellSize){x > 0 ? (uint32_t)x : 0, y > 0 ? (uint32_t)y : 0};
    const ArgandCellSize then = argand_scroll_resolve(wish, view.viewport, view.content);
    *by = (ArgandCellPoint){(int32_t)((int64_t)view.effective.columns - then.columns), (int32_t)((int64_t)view.effective.rows - then.rows)};
    if (move && (by->x || by->y)) {
        state->options.requested = then;
        argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    }
    return true;
}
