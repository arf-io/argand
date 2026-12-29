/* gradient-fill and gradient-text: a rectangle and a label that take a gradient. */
#include "component_internal.h"
#include "gradient_internal.h"
#include "heap_internal.h"
#include "links_internal.h"
#include "property_internal.h"
#include "reading_internal.h"
#include "text_layout_internal.h"

#include <string.h>

/* A fill with stops and terminal colors of its own. */
typedef struct Held {
    ArgandGradientFill fill;
    ArgandGradient background;
    ArgandGradientStop *stops, *background_stops;
    ArgandTerminalColors *terminal;     /* With its palette behind it. */
} Held;

typedef struct FillView {
    ArgandAllocator allocator;
    Held held;
} FillView;

typedef struct TextView {
    ArgandAllocator allocator;
    ArgandLabelStyle style;
    uint32_t letters;
    ArgandText *text;
    char *link;
    size_t link_size;
    Held ink, under;
    bool grounded;
} TextView;

static ArgandGradientStop *copy_stops(const ArgandAllocator *allocator, const ArgandGradient *gradient)
{
    ArgandGradientStop *copy = argand_heap_alloc(allocator, gradient->count * sizeof *copy);
    if (copy) memcpy(copy, gradient->stops, gradient->count * sizeof *copy);
    return copy;
}

static ArgandTerminalColors *copy_terminal(const ArgandAllocator *allocator, const ArgandTerminalColors *colors)
{
    const size_t count = colors->depth == ARGAND_DEPTH_PALETTE ? colors->palette.count : 0;
    ArgandTerminalColors *copy = argand_heap_alloc(allocator, sizeof *copy + count * sizeof(ArgandRgba));
    if (!copy) return NULL;
    *copy = *colors;
    copy->palette = (ArgandPaletteView){count ? (ArgandRgba *)(copy + 1) : NULL, count};
    if (count) memcpy(copy + 1, colors->palette.colors, count * sizeof(ArgandRgba));
    return copy;
}

static void release(const ArgandAllocator *allocator, Held *held)
{
    argand_heap_free(allocator, held->stops);
    argand_heap_free(allocator, held->background_stops);
    argand_heap_free(allocator, held->terminal);
    *held = (Held){0};
}

/* The fill was checked, so its stops are there and few. The pointer to the second gradient is set where it is read, for a Held moves. */
static ArgandResult hold(const ArgandAllocator *allocator, const ArgandGradientFill *fill, Held *out)
{
    Held held = {.fill = *fill};
    held.stops = copy_stops(allocator, &fill->gradient);
    if (fill->background) held.background_stops = copy_stops(allocator, fill->background);
    if (fill->terminal) held.terminal = copy_terminal(allocator, fill->terminal);
    if (!held.stops || (fill->background && !held.background_stops) || (fill->terminal && !held.terminal)) {
        release(allocator, &held);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    held.fill.gradient.stops = held.stops;
    held.fill.terminal = held.terminal;
    if (fill->background) {
        held.background = *fill->background;
        held.background.stops = held.background_stops;
    }
    *out = held;
    return ARGAND_RESULT_OK;
}

static ArgandResult pour(const Held *held, ArgandPaintContext *paint, ArgandCellRect rect, ArgandOwnerToken inks)
{
    ArgandGradientFill fill = held->fill;
    if (held->background_stops) fill.background = &held->background;
    fill.owner = paint->owner;
    return argand_gradient_fill_owned(paint->surface, rect, &fill, inks);
}

static uint32_t within(uint32_t value, ArgandExtentRange range)
{
    if (value < range.min) return range.min;
    return range.bounded && value > range.max ? range.max : value;
}

static ArgandResult arrange(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value;
    (void)assigned;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

/* Either component on a tree that is ready for it: the state is made, mounted, and let go where that fails. */
static ArgandResult may_mount(ArgandTree *tree, ArgandNodeId parent, const ArgandNodeId *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    return argand_node_null(parent) ? ARGAND_RESULT_OK : argand_node_validate(tree, parent);
}

static ArgandResult mount_state(ArgandTree *tree, ArgandNodeId parent, const ArgandComponentOps *ops, void *state, ArgandMountOptions options, ArgandNodeId *out)
{
    ArgandNodeId node;
    const ArgandResult result = argand_tree_mount(tree, parent, ops, state, options, &node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        ops->dispose(state);
        tree->busy = false;
        return result;
    }
    tree->nodes[node.slot].closed = true;
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult may_set(ArgandTree *tree, ArgandNodeId node, const ArgandComponentOps *ops)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_node_validate(tree, node);
    return result == ARGAND_RESULT_OK && tree->nodes[node.slot].ops.paint != ops->paint ? ARGAND_RESULT_INVALID_ARGUMENT : result;
}

/* ---- gradient-fill ---- */

static ArgandResult measure_fill(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandCellSize){bounds.columns.min, bounds.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_fill(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    if (!assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    return pour(&((const FillView *)value)->held, paint, (ArgandCellRect){{0}, assigned}, 0);
}

static void dispose_fill(void *value)
{
    FillView *state = value;
    const ArgandAllocator allocator = state->allocator;
    release(&allocator, &state->held);
    argand_heap_free(&allocator, state);
}

static const ArgandComponentOps fill_ops = {.measure = measure_fill, .layout = arrange, .update = NULL, .paint = paint_fill, .event = NULL, .dispose = dispose_fill};

ArgandResult argand_gradient_fill_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options, const ArgandGradientFill *fill, ArgandNodeId *out)
{
    ArgandResult result = may_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK || (result = argand_gradient_fill_check(fill)) != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    FillView *state = argand_heap_zalloc(&tree->allocator, sizeof *state);
    result = state ? hold(&tree->allocator, fill, &state->held) : ARGAND_RESULT_ALLOCATION_FAILED;
    if (state) state->allocator = tree->allocator;
    if (result != ARGAND_RESULT_OK) argand_heap_free(&tree->allocator, state);
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) result = mount_state(tree, parent, &fill_ops, state, options, out);
    if (result == ARGAND_RESULT_OK) argand_tree_describes(tree, *out, argand_reading_holder);
    return result;
}

ArgandResult argand_gradient_fill_set(ArgandTree *tree, ArgandNodeId node, const ArgandGradientFill *fill)
{
    ArgandResult result = may_set(tree, node, &fill_ops);
    if (result != ARGAND_RESULT_OK || (result = argand_gradient_fill_check(fill)) != ARGAND_RESULT_OK) return result;
    FillView *state = tree->nodes[node.slot].state;
    Held next;
    tree->busy = true;
    result = hold(&state->allocator, fill, &next);
    if (result == ARGAND_RESULT_OK) {
        release(&state->allocator, &state->held);
        state->held = next;
        argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_PAINT);
    }
    tree->busy = false;
    return result;
}

/* ---- gradient-text ---- */

static ArgandTextLayoutOptions layout_options(const ArgandLabelStyle *style, ArgandConstraints bounds)
{
    if (bounds.columns.min > INT32_MAX) bounds.columns.min = INT32_MAX;
    if (bounds.columns.max > INT32_MAX) bounds.columns.max = INT32_MAX;
    if (bounds.rows.min > INT32_MAX) bounds.rows.min = INT32_MAX;
    if (bounds.rows.max > INT32_MAX) bounds.rows.max = INT32_MAX;
    return (ArgandTextLayoutOptions){.width = style->width, .bounds = bounds, .wrap = style->wrap, .align = style->align,
                                     .base_direction = style->direction, .tab_stop = style->tab_stop, .ellipsis = style->ellipsis};
}

static ArgandResult lay_out(const TextView *state, ArgandConstraints bounds, ArgandTextLayout **out)
{
    const ArgandTextLayoutOptions options = layout_options(&state->style, bounds);
    return argand_text_layout_create_borrowed(argand_allocator_arg(&state->allocator), argand_text_bytes(state->text), &options, out);
}

static ArgandResult measure_text(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandTextLayout *layout;
    const ArgandResult result = lay_out(value, bounds, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellSize size = argand_text_layout_size(layout);
    argand_text_layout_destroy(layout);
    *out = (ArgandCellSize){within(size.columns, bounds.columns), within(size.rows, bounds.rows)};
    return ARGAND_RESULT_OK;
}

/* The rectangle around the characters. False where there is none. */
static bool text_bounds(const ArgandTextLayout *layout, ArgandCellRect *out)
{
    int64_t left = INT64_MAX, top = INT64_MAX, right = INT64_MIN, bottom = INT64_MIN;
    for (size_t i = 0; i < argand_text_layout_cluster_count(layout); ++i) {
        ArgandClusterView cluster;
        if (argand_text_layout_cluster(layout, i, &cluster) != ARGAND_RESULT_OK || !cluster.columns) continue;
        const int64_t x = cluster.position.x, y = cluster.position.y;
        if (x < left) left = x;
        if (y < top) top = y;
        if (x + cluster.columns > right) right = x + cluster.columns;
        if (y + 1 > bottom) bottom = y + 1;
    }
    if (right <= left || bottom <= top || right - left > UINT32_MAX) return false;
    *out = (ArgandCellRect){{(int32_t)left, (int32_t)top}, {(uint32_t)(right - left), (uint32_t)(bottom - top)}};
    return true;
}

static ArgandResult paint_text(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const TextView *state = value;
    if (!assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    ArgandResult result = state->grounded ? pour(&state->under, paint, (ArgandCellRect){{0}, assigned}, 0) : ARGAND_RESULT_OK;
    const ArgandCellRect clip = argand_paint_clip(paint);
    if (result != ARGAND_RESULT_OK || !clip.size.columns || !clip.size.rows) return result;
    ArgandTextLayout *layout;
    result = lay_out(state, (ArgandConstraints){.columns = {.min = assigned.columns, .max = assigned.columns, .bounded = true},
                                                .rows = {.min = 0, .max = assigned.rows, .bounded = true}}, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandCellStyle color = state->style.color;
    if (!color.foreground.alpha) color.foreground = (ArgandRgba){255, 255, 255, 255};
    const ArgandTextPaintOptions options = {.base = {.color = color, .link = {state->link, state->link_size}, .letters = state->letters}};
    result = argand_component_paint_text(paint, (ArgandCellPoint){0}, layout, &options);
    ArgandCellRect around;
    if (result == ARGAND_RESULT_OK && text_bounds(layout, &around) && around.origin.x < (int64_t)assigned.columns && around.origin.y < (int64_t)assigned.rows)
        result = pour(&state->ink, paint, around, paint->owner);
    argand_text_layout_destroy(layout);
    return result;
}

static void let_go(TextView *state)
{
    const ArgandAllocator allocator = state->allocator;
    argand_text_destroy(state->text);
    argand_heap_free(&allocator, state->link);
    release(&allocator, &state->ink);
    release(&allocator, &state->under);
}

static void dispose_text(void *value)
{
    TextView *state = value;
    const ArgandAllocator allocator = state->allocator;
    let_go(state);
    argand_heap_free(&allocator, state);
}

static const ArgandComponentOps text_ops = {.measure = measure_text, .layout = arrange, .update = NULL, .paint = paint_text, .event = NULL, .dispose = dispose_text};

/* As a label: the words, and where they lead. */
static ArgandResult describe_text(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const TextView *state = value;
    if (state->link_size)
        return argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_LINK, .name = argand_reading_of(state->text), .value = {state->link, state->link_size}});
    return argand_reading_words(context, ARGAND_ROLE_TEXT, 0, state->text);
}

static ArgandResult read_text(const void *value, ArgandValue *out)
{
    *out = (ArgandValue){.kind = ARGAND_VALUE_TEXT, .as.text = argand_text_bytes(((const TextView *)value)->text)};
    return ARGAND_RESULT_OK;
}

static ArgandResult prepare_text(const void *value, ArgandValue text, void **prepared)
{
    ArgandText *copy;
    const ArgandResult result = argand_text_create(argand_allocator_arg(&((const TextView *)value)->allocator), text.as.text, &copy);
    if (result == ARGAND_RESULT_OK) *prepared = copy;
    return result;
}

static void finish_text(void *value, ArgandValue text, void *prepared, bool commit)
{
    (void)text;
    TextView *state = value;
    argand_text_destroy(commit ? state->text : prepared);
    if (commit) state->text = prepared;
}

static const ArgandPropertyDescriptor text_properties[] = {
    {.id = ARGAND_PROPERTY_TEXT, .kind = ARGAND_VALUE_TEXT, .invalidation = ARGAND_INVALIDATE_LAYOUT, .read = read_text, .prepare = prepare_text, .finish = finish_text}
};

static ArgandResult check_text(const ArgandGradientTextOptions *o)
{
    if (!o || o->label.keys || (o->label.text.count && !o->label.text.data) || (o->label.link.count && !argand_link_valid(o->label.link)) ||
        (o->label.letters & ~(uint32_t)ARGAND_LETTERS_ALL) || (o->ink.target && o->ink.target != ARGAND_GRADIENT_FOREGROUND) ||
        (o->under && o->under->target != ARGAND_GRADIENT_BACKGROUND && o->under->target != ARGAND_GRADIENT_CELL)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandTextLayoutOptions layout = layout_options(&o->label.style, (ArgandConstraints){0});
    if (!argand_text_layout_options_valid(&layout)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_gradient_fill_check(&o->ink);
    return result == ARGAND_RESULT_OK && o->under ? argand_gradient_fill_check(o->under) : result;
}

static ArgandResult copy_text(const ArgandAllocator *allocator, const ArgandGradientTextOptions *o, TextView *out)
{
    TextView next = {.allocator = *allocator, .style = o->label.style, .letters = o->label.letters, .grounded = o->under != NULL};
    ArgandResult result = argand_text_create(argand_allocator_arg(allocator), o->label.text, &next.text);
    if (result == ARGAND_RESULT_OK && o->label.link.count) {
        next.link = argand_heap_alloc(allocator, o->label.link.count);
        next.link_size = o->label.link.count;
        if (next.link) memcpy(next.link, o->label.link.data, next.link_size);
        else result = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (result == ARGAND_RESULT_OK) result = hold(allocator, &o->ink, &next.ink);
    if (result == ARGAND_RESULT_OK && o->under) result = hold(allocator, o->under, &next.under);
    if (result != ARGAND_RESULT_OK) { let_go(&next); return result; }
    next.ink.fill.target = ARGAND_GRADIENT_FOREGROUND;
    *out = next;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_gradient_text_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options, const ArgandGradientTextOptions *text, ArgandNodeId *out)
{
    ArgandResult result = may_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK || (result = check_text(text)) != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    TextView *state = argand_heap_alloc(&tree->allocator, sizeof *state);
    result = state ? copy_text(&tree->allocator, text, state) : ARGAND_RESULT_ALLOCATION_FAILED;
    if (result != ARGAND_RESULT_OK) argand_heap_free(&tree->allocator, state);
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) result = mount_state(tree, parent, &text_ops, state, options, out);
    if (result == ARGAND_RESULT_OK) argand_property_stock_table(tree, *out, text_properties, sizeof text_properties / sizeof *text_properties);
    if (result == ARGAND_RESULT_OK) argand_tree_describes(tree, *out, describe_text);
    return result;
}

ArgandResult argand_gradient_text_set(ArgandTree *tree, ArgandNodeId node, const ArgandGradientTextOptions *text)
{
    ArgandResult result = may_set(tree, node, &text_ops);
    if (result != ARGAND_RESULT_OK || (result = check_text(text)) != ARGAND_RESULT_OK) return result;
    TextView *state = tree->nodes[node.slot].state, next;
    tree->busy = true;
    result = copy_text(&state->allocator, text, &next);
    if (result == ARGAND_RESULT_OK) {
        let_go(state);
        *state = next;
        argand_tree_dirty_stock(tree, node.slot, ARGAND_INVALIDATE_LAYOUT);
    }
    tree->busy = false;
    return result;
}
