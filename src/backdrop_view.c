#include <argand/backdrop.h>

#include "allocator.h"
#include "backdrop_internal.h"
#include "component_internal.h"
#include "reading_internal.h"

typedef struct BackdropView {
    ArgandAllocator allocator;
    ArgandBackdropOptions options;
    ArgandTimeUs held;              /* Time at which reduced motion froze the view. */
    ArgandMotionPolicy motion;
} BackdropView;

ARGAND_DECLARE_ALIGNMENT(BackdropView);

static bool valid(const ArgandBackdropOptions *options)
{
    return options && (options->layers || !options->count);
}

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    const BackdropView *state = value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellSize want = state->options.view.size;
    uint32_t columns = want.columns < bounds.columns.min ? bounds.columns.min : want.columns;
    uint32_t rows = want.rows < bounds.rows.min ? bounds.rows.min : want.rows;
    if (bounds.columns.bounded && columns > bounds.columns.max) columns = bounds.columns.max;
    if (bounds.rows.bounded && rows > bounds.rows.max) rows = bounds.rows.max;
    *out = (ArgandCellSize){columns, rows};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value;
    (void)assigned;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

/* Reduced motion holds the time at which it began, and a picture may be asked for before the next update. */
static void hold(BackdropView *state, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    if (motion == ARGAND_MOTION_REDUCED && state->motion == ARGAND_MOTION_FULL) state->held = now;
    state->motion = motion;
}

static ArgandTimeUs step_of(const BackdropView *state)
{
    if (state->options.repaint_us) return state->options.repaint_us;
    return argand_backdrop_animates(state->options.layers, state->options.count, &state->options.view) ? ARGAND_FRAME_US : 0;
}

static ArgandResult update(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    BackdropView *state = value;
    hold(state, info.now, info.motion);
    const ArgandTimeUs step = step_of(state);
    if (!step || info.motion != ARGAND_MOTION_FULL) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (step <= UINT64_MAX - info.now) reply->next = (ArgandDeadline){.scheduled = true, .at = info.now + step};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *value, ArgandPaintContext *context, ArgandCellSize assigned)
{
    BackdropView *state = (BackdropView *)(uintptr_t)value;
    hold(state, argand_paint_time(context), argand_paint_motion(context));
    if (!assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    ArgandBackdropView view = state->options.view;
    view.size = assigned;
    if (!view.raster.glyphs) view.raster.glyphs = argand_paint_glyph_style(context);
    view.time = argand_paint_motion(context) == ARGAND_MOTION_FULL ? argand_paint_time(context) : state->held;
    ArgandFrame *frame;
    const ArgandAllocator *allocator = state->allocator.allocate ? &state->allocator : NULL;
    ArgandResult result = argand_frame_create(allocator, assigned, &frame);
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_backdrop_render(state->options.layers, state->options.count, &view, frame);
    const ArgandCellRect clip = argand_paint_clip(context);
    for (uint32_t y = 0; result == ARGAND_RESULT_OK && y < clip.size.rows; ++y)
        for (uint32_t x = 0; result == ARGAND_RESULT_OK && x < clip.size.columns; ++x) {
            const ArgandCellPoint at = {clip.origin.x + (int32_t)x, clip.origin.y + (int32_t)y};
            ArgandCellView cell;
            result = argand_frame_cell(frame, at, &cell);
            if (result != ARGAND_RESULT_OK || cell.lead.x != at.x) continue;
            result = argand_paint_fill(context, (ArgandCellRect){at, {cell.glyph_columns ? cell.glyph_columns : 1, 1}},
                                       cell.style.background);
            if (result == ARGAND_RESULT_OK) result = argand_paint_link(context, cell.link);
            if (result == ARGAND_RESULT_OK) result = argand_paint_letters(context, cell.letters);
            if (result == ARGAND_RESULT_OK && cell.glyph.count)
                result = argand_paint_glyph(context, at, cell.glyph, cell.glyph_columns,
                                            (ArgandCellStyle){.foreground = cell.style.foreground, .background = {0}});
        }
    argand_frame_destroy(frame);
    return result;
}

/* The stars as this view shows them at the same time (seen_lights_internal.h). */
static ArgandResult lights(const void *value, SeenLights *seen)
{
    BackdropView *state = (BackdropView *)(uintptr_t)value;
    hold(state, seen->now, seen->motion);
    ArgandBackdropView view = state->options.view;
    view.size = seen->size;
    view.time = seen->motion == ARGAND_MOTION_FULL ? seen->now : state->held;
    return argand_backdrop_lights(state->options.layers, state->options.count, &view, seen);
}

static void dispose(void *value)
{
    BackdropView *state = value;
    const ArgandAllocator allocator = state->allocator;
    argand_release(&allocator, state, sizeof(*state), ARGAND_ALIGNMENT(BackdropView));
}

static const ArgandComponentOps backdrop_ops = {.measure = measure, .layout = layout, .update = update, .paint = paint, .event = NULL, .dispose = dispose};

ArgandResult argand_backdrop_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandBackdropOptions *options,
                                   ArgandNodeId *out)
{
    if (!tree || !out || !valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (!argand_node_null(parent)) {
        const ArgandResult result = argand_node_validate(tree, parent);
        if (result != ARGAND_RESULT_OK) return result;
    }
    tree->busy = true;
    BackdropView *state = argand_allocate(&tree->allocator, sizeof(*state), ARGAND_ALIGNMENT(BackdropView));
    tree->busy = false;
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    *state = (BackdropView){.allocator = tree->allocator, .options = *options, .motion = ARGAND_MOTION_FULL};
    const ArgandResult result = argand_tree_mount(tree, parent, &backdrop_ops, state, mount, out);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose(state);
        tree->busy = false;
    } else {
        argand_tree_describes(tree, *out, argand_reading_holder);
        tree->nodes[out->slot].lights = lights;
    }
    return result;
}

ArgandResult argand_backdrop_set(ArgandTree *tree, ArgandNodeId node, const ArgandBackdropOptions *options)
{
    if (!tree || !valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_node_validate(tree, node);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *mount = &tree->nodes[node.slot];
    if (mount->ops.paint != paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    BackdropView *state = mount->state;
    state->options = *options;
    mount->updated = false;
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}
