#include <argand/layout.h>

#include "component_internal.h"
#include "reading_internal.h"

#include <string.h>

typedef struct BoxState {
    ArgandAllocator allocator;
    ArgandBoxLayout layout;
} BoxState;

typedef struct BoxChild {
    ArgandNodeId node;
    ArgandCellSize preferred;
    uint32_t main_size, capacity;
    size_t index;      /* Its number among all children: the size said for a place stays with that place. */
} BoxChild;

ARGAND_DECLARE_ALIGNMENT(BoxState);
ARGAND_DECLARE_ALIGNMENT(BoxChild);

static uint32_t min_extent(uint32_t a, uint32_t b)
{
    return a < b ? a : b;
}

static uint32_t add_extent(uint32_t a, uint32_t b)
{
    return a > UINT32_MAX - b ? UINT32_MAX : a + b;
}

static uint32_t subtract_extent(uint32_t value, uint32_t inset)
{
    return value > inset ? value - inset : 0;
}

static uint32_t bound_extent(uint32_t value, ArgandExtentRange range)
{
    if (value < range.min) return range.min;
    return range.bounded ? min_extent(value, range.max) : value;
}

static bool valid_item(ArgandBoxItem item)
{
    return (!item.columns.bounded || item.columns.min <= item.columns.max) &&
           (!item.rows.bounded || item.rows.min <= item.rows.max);
}

static ArgandResult copy_layout(const ArgandAllocator *allocator, const ArgandBoxLayout *layout,
                                BoxState **out)
{
    if (!layout || layout->kind < ARGAND_BOX_LAYOUT_ROW || layout->kind > ARGAND_BOX_LAYOUT_STACK ||
        layout->horizontal < ARGAND_ALIGN_START || layout->horizontal > ARGAND_ALIGN_END ||
        layout->vertical < ARGAND_ALIGN_START || layout->vertical > ARGAND_ALIGN_END ||
        !valid_item(layout->fallback) || (layout->item_count && !layout->items))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (layout->item_count > (SIZE_MAX - sizeof(BoxState)) / sizeof(ArgandBoxItem))
        return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < layout->item_count; ++i)
        if (!valid_item(layout->items[i])) return ARGAND_RESULT_INVALID_ARGUMENT;

    const size_t bytes = layout->item_count * sizeof(ArgandBoxItem);
    BoxState *state = argand_allocate(allocator, sizeof(*state) + bytes, ARGAND_ALIGNMENT(BoxState));
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    state->allocator = *allocator;
    state->layout = *layout;
    state->layout.items = bytes ? memcpy(state + 1, layout->items, bytes) : NULL;
    *out = state;
    return ARGAND_RESULT_OK;
}

static void dispose_box(void *value)
{
    BoxState *state = value;
    const ArgandAllocator allocator = state->allocator;
    const size_t bytes = sizeof(*state) + state->layout.item_count * sizeof(ArgandBoxItem);
    argand_release(&allocator, state, bytes, ARGAND_ALIGNMENT(BoxState));
}

static ArgandBoxItem item_at(const ArgandBoxLayout *layout, size_t index)
{
    return index < layout->item_count ? layout->items[index] : layout->fallback;
}

static ArgandExtentRange child_range(ArgandExtentRange item, ArgandExtentRange parent, uint32_t padding)
{
    if (!parent.bounded) return item;
    const uint32_t limit = bound_extent(subtract_extent(parent.max, padding), item);
    return (ArgandExtentRange){.min = item.min, .max = limit, .bounded = true};
}

static uint64_t share_at(const BoxChild *children, size_t count, uint32_t share)
{
    uint64_t total = 0;
    for (size_t i = 0; i < count; ++i) total += min_extent(children[i].capacity, share);
    return total;
}

static void distribute(BoxChild *children, size_t count, uint64_t amount, bool growing)
{
    if (!amount) return;
    uint32_t low = 0, high = 0;
    for (size_t i = 0; i < count; ++i)
        if (children[i].capacity > high) high = children[i].capacity;
    /* Complete shares have the same size until individual capacities bind. */
    while (low != high) {
        const uint32_t middle = low + (uint32_t)(((uint64_t)high - low + 1) / 2);
        if (share_at(children, count, middle) <= amount) low = middle;
        else high = middle - 1;
    }
    uint64_t remainder = amount - share_at(children, count, low);
    for (size_t i = 0; i < count; ++i) {
        const uint32_t capacity = children[i].capacity;
        uint32_t delta = min_extent(capacity, low);
        if (remainder && delta < capacity) {
            ++delta;
            --remainder;
        }
        if (growing) children[i].main_size += delta;
        else children[i].main_size -= delta;
    }
}

/* A child in a row that is too narrow for all of them gets less than it asked for, and what wraps in it then needs more
 * rows. So those that get less are measured again, for the width that arrange_line will give them. */
static ArgandResult measure_narrower(const BoxState *state, ArgandMeasureContext *context, ArgandConstraints constraints, uint32_t horizontal,
                                     uint32_t vertical, size_t count, ArgandCellSize *preferred)
{
    const ArgandBoxLayout *layout = &state->layout;
    const uint32_t available = subtract_extent(constraints.columns.max, horizontal);
    if (count > SIZE_MAX / sizeof(BoxChild)) return ARGAND_RESULT_OUT_OF_RANGE;
    BoxChild *children = argand_allocate(&state->allocator, count * sizeof(BoxChild), ARGAND_ALIGNMENT(BoxChild));
    if (!children) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandNodeId child = {0};
    ArgandResult result = ARGAND_RESULT_OK;
    uint64_t natural = 0;
    size_t shown = 0;
    for (size_t i = 0; i < count && result == ARGAND_RESULT_OK; ++i) {
        result = argand_measure_child_after(context, child, &child);
        if (result != ARGAND_RESULT_OK) break;
        if (argand_tree_skipped(child.tree, child.slot)) continue;
        const ArgandCellSize size = argand_measure_child_answer(context, child);
        children[shown++] = (BoxChild){child, size, size.columns, size.columns - item_at(layout, i).columns.min, i};
        natural += size.columns;
    }
    const uint64_t gaps = (uint64_t)(shown ? shown - 1 : 0) * layout->gap, budget = gaps >= available ? 0 : available - gaps;
    if (result == ARGAND_RESULT_OK && natural > budget) distribute(children, shown, natural - budget, false);
    for (size_t i = 0; i < shown && result == ARGAND_RESULT_OK; ++i) {
        const uint32_t columns = children[i].main_size;
        if (columns >= children[i].preferred.columns) continue;
        const ArgandConstraints bounds = {.columns = {.min = columns, .max = columns, .bounded = true},
                                          .rows = child_range(item_at(layout, children[i].index).rows, constraints.rows, vertical)};
        ArgandCellSize size;
        result = argand_measure_child(context, children[i].node, bounds, &size);
        if (result == ARGAND_RESULT_OK && size.rows > preferred->rows) preferred->rows = size.rows;
    }
    argand_release(&state->allocator, children, count * sizeof(BoxChild), ARGAND_ALIGNMENT(BoxChild));
    return result;
}

static ArgandResult measure_box(const void *value, ArgandMeasureContext *context,
                                ArgandConstraints constraints, ArgandCellSize *out)
{
    const ArgandBoxLayout *layout = &((const BoxState *)value)->layout;
    const ArgandBoxInsets padding = layout->padding;
    const uint32_t horizontal = add_extent(padding.left, padding.right);
    const uint32_t vertical = add_extent(padding.top, padding.bottom);
    const bool row = layout->kind == ARGAND_BOX_LAYOUT_ROW;
    const bool column = layout->kind == ARGAND_BOX_LAYOUT_COLUMN;
    const size_t count = argand_measure_child_count(context);
    ArgandNodeId child = {0};
    ArgandCellSize preferred = {0};
    size_t shown = 0;
    for (size_t i = 0; i < count; ++i) {
        ArgandResult result = argand_measure_child_after(context, child, &child);
        if (result != ARGAND_RESULT_OK) return result;
        if (argand_tree_skipped(child.tree, child.slot)) continue;
        const ArgandBoxItem item = item_at(layout, i);
        const ArgandConstraints bounds = {
            .columns = child_range(item.columns, constraints.columns, horizontal),
            .rows = child_range(item.rows, constraints.rows, vertical)
        };
        ArgandCellSize size;
        result = argand_measure_child(context, child, bounds, &size);
        if (result != ARGAND_RESULT_OK) return result;
        preferred.columns = row ? add_extent(preferred.columns, size.columns) :
            (preferred.columns > size.columns ? preferred.columns : size.columns);
        preferred.rows = column ? add_extent(preferred.rows, size.rows) :
            (preferred.rows > size.rows ? preferred.rows : size.rows);
        if (shown++) {
            if (row) preferred.columns = add_extent(preferred.columns, layout->gap);
            if (column) preferred.rows = add_extent(preferred.rows, layout->gap);
        }
    }
    if (row && shown > 1 && constraints.columns.bounded && add_extent(preferred.columns, horizontal) > constraints.columns.max &&
        argand_measure_again(context)) {
        const ArgandResult result = measure_narrower(value, context, constraints, horizontal, vertical, count, &preferred);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *out = (ArgandCellSize){bound_extent(add_extent(preferred.columns, horizontal), constraints.columns),
                            bound_extent(add_extent(preferred.rows, vertical), constraints.rows)};
    return ARGAND_RESULT_OK;
}

static uint32_t align_offset(ArgandAlign align, uint32_t available, uint32_t size)
{
    const uint32_t slack = subtract_extent(available, size);
    switch (align) {
        case ARGAND_ALIGN_END: return slack;
        case ARGAND_ALIGN_CENTER: return slack / 2;
        default: return 0;
    }
}

static uint32_t cross_extent(ArgandExtentRange range, uint32_t preferred, uint32_t available,
                             bool grow)
{
    const uint32_t requested = grow ? available : min_extent(preferred, available);
    return bound_extent(requested, range);
}

static ArgandResult place_box_child(ArgandLayoutContext *context, ArgandNodeId child, ArgandCellRect clip,
                                    uint64_t x, uint64_t y, ArgandCellSize size, ArgandCellPoint offset)
{
    const int64_t right = (int64_t)clip.origin.x + (int64_t)clip.size.columns;
    const int64_t bottom = (int64_t)clip.origin.y + (int64_t)clip.size.rows;
    if (x > INT32_MAX || y > INT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    const int64_t left = (int64_t)x + offset.x, top = (int64_t)y + offset.y;
    if (left >= right || top >= bottom) return ARGAND_RESULT_OK;
    if ((offset.x || offset.y) && (left + (int64_t)size.columns <= clip.origin.x ||
                                   top + (int64_t)size.rows <= clip.origin.y)) return ARGAND_RESULT_OK;
    if (left < INT32_MIN || left > INT32_MAX || top < INT32_MIN || top > INT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandCellRect bounds = {{(int32_t)left, (int32_t)top}, size};
    return argand_layout_place_clipped(context, child, bounds, 0, clip);
}

static ArgandResult arrange_stack(const ArgandBoxLayout *layout, ArgandLayoutContext *context,
                                  ArgandCellRect content)
{
    ArgandNodeId child = {0};
    const size_t count = argand_layout_child_count(context);
    for (size_t i = 0; i < count; ++i) {
        ArgandResult result = argand_layout_child_after(context, child, &child);
        if (result != ARGAND_RESULT_OK) return result;
        if (argand_tree_skipped(child.tree, child.slot)) continue;
        ArgandCellSize preferred;
        result = argand_layout_child_size(context, child, &preferred);
        if (result != ARGAND_RESULT_OK) return result;
        const ArgandBoxItem item = item_at(layout, i);
        const ArgandCellSize size = {
            cross_extent(item.columns, preferred.columns, content.size.columns, item.grow_columns),
            cross_extent(item.rows, preferred.rows, content.size.rows, item.grow_rows)
        };
        const uint64_t x = (uint32_t)content.origin.x +
            (uint64_t)align_offset(layout->horizontal, content.size.columns, size.columns);
        const uint64_t y = (uint32_t)content.origin.y +
            (uint64_t)align_offset(layout->vertical, content.size.rows, size.rows);
        result = place_box_child(context, child, content, x, y, size, layout->offset);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult arrange_line(const ArgandBoxLayout *layout, ArgandLayoutContext *context,
                                 ArgandCellRect content, BoxChild *children, size_t count)
{
    const bool row = layout->kind == ARGAND_BOX_LAYOUT_ROW;
    const uint32_t available = row ? content.size.columns : content.size.rows;
    ArgandNodeId child = {0};
    uint64_t natural = 0;
    size_t shown = 0;
    for (size_t i = 0; i < count; ++i) {
        ArgandResult result = argand_layout_child_after(context, child, &child);
        if (result != ARGAND_RESULT_OK) return result;
        if (argand_tree_skipped(child.tree, child.slot)) continue;
        ArgandCellSize preferred;
        result = argand_layout_child_size(context, child, &preferred);
        if (result != ARGAND_RESULT_OK) return result;
        const uint32_t size = row ? preferred.columns : preferred.rows;
        children[shown++] = (BoxChild){child, preferred, size, 0, i};
        natural += size;
    }
    if (!shown) return ARGAND_RESULT_OK;
    count = shown;
    const uint64_t gaps = (uint64_t)(count - 1) * layout->gap;
    const uint64_t budget = gaps >= available ? 0 : available - gaps;
    const bool growing = natural < budget;
    for (size_t i = 0; i < count; ++i) {
        const ArgandBoxItem item = item_at(layout, children[i].index);
        const ArgandExtentRange range = row ? item.columns : item.rows;
        const uint32_t size = children[i].main_size;
        if (growing) {
            const bool grow = row ? item.grow_columns : item.grow_rows;
            if (grow) children[i].capacity = (range.bounded ? range.max : UINT32_MAX) - size;
        } else children[i].capacity = size - range.min;
    }
    distribute(children, count, growing ? budget - natural : natural - budget, growing);

    uint64_t used = gaps;
    for (size_t i = 0; i < count && used < available; ++i) used += children[i].main_size;
    const ArgandAlign align = row ? layout->horizontal : layout->vertical;
    uint64_t cursor = align_offset(align, available, (uint32_t)(used < available ? used : available));
    for (size_t i = 0; i < count && cursor < available; ++i) {
        const ArgandBoxItem item = item_at(layout, children[i].index);
        const BoxChild *entry = &children[i];
        const ArgandCellSize size = row ?
            (ArgandCellSize){entry->main_size, cross_extent(item.rows, entry->preferred.rows,
                                                      content.size.rows, item.grow_rows)} :
            (ArgandCellSize){cross_extent(item.columns, entry->preferred.columns, content.size.columns,
                                     item.grow_columns), entry->main_size};
        const uint64_t x = (uint32_t)content.origin.x + (row ? cursor :
            align_offset(layout->horizontal, content.size.columns, size.columns));
        const uint64_t y = (uint32_t)content.origin.y + (row ?
            align_offset(layout->vertical, content.size.rows, size.rows) : cursor);
        const ArgandResult result = place_box_child(context, entry->node, content, x, y, size, layout->offset);
        if (result != ARGAND_RESULT_OK) return result;
        cursor += (uint64_t)entry->main_size + layout->gap;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult arrange_box(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    const BoxState *state = value;
    const ArgandBoxLayout *layout = &state->layout;
    const ArgandBoxInsets padding = layout->padding;
    const ArgandCellSize inner = {
        subtract_extent(assigned.columns, add_extent(padding.left, padding.right)),
        subtract_extent(assigned.rows, add_extent(padding.top, padding.bottom))
    };
    const size_t count = argand_layout_child_count(context);
    if (!count || !inner.columns || !inner.rows) return ARGAND_RESULT_OK;
    if (padding.left > INT32_MAX || padding.top > INT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandCellRect content = {{(int32_t)padding.left, (int32_t)padding.top}, inner};
    if (layout->kind == ARGAND_BOX_LAYOUT_STACK) return arrange_stack(layout, context, content);

    if (count > SIZE_MAX / sizeof(BoxChild)) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t bytes = count * sizeof(BoxChild);
    BoxChild *children = argand_allocate(&state->allocator, bytes, ARGAND_ALIGNMENT(BoxChild));
    if (!children) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandResult result = arrange_line(layout, context, content, children, count);
    argand_release(&state->allocator, children, bytes, ARGAND_ALIGNMENT(BoxChild));
    return result;
}

static ArgandResult paint_box(const void *state, ArgandPaintContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps box_ops = {
    .measure = measure_box, .layout = arrange_box, .update = NULL, .paint = paint_box, .event = NULL, .dispose = dispose_box
};

ArgandResult argand_box_layout_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                     const ArgandBoxLayout *layout, ArgandNodeId *out)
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
    BoxState *state;
    ArgandResult result = copy_layout(&tree->allocator, layout, &state);
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_tree_mount(tree, parent, &box_ops, state, options, out);
    if (result != ARGAND_RESULT_OK) dispose_box(state);
    else {
        tree->nodes[out->slot].closed = tree->nodes[out->slot].skips = true;
        argand_tree_describes(tree, *out, argand_reading_holder);
    }
    return result;
}

ArgandResult argand_box_layout_set(ArgandTree *tree, ArgandNodeId node, const ArgandBoxLayout *layout)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandResult result = argand_node_validate(tree, node);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *mount = &tree->nodes[node.slot];
    if (mount->ops.measure != measure_box) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    BoxState *state;
    result = copy_layout(&tree->allocator, layout, &state);
    if (result == ARGAND_RESULT_OK) {
        BoxState *previous = mount->state;
        mount->state = state;
        argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_LAYOUT);
        dispose_box(previous);
    }
    tree->busy = false;
    return result;
}
