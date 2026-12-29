/* Colour reductions: a frame's colours to the nearest of a palette, as a
 * post-process or as a node that reduces its tree while mounted. */
#include <argand/color_reduction.h>
#include <argand/palette.h>

#include "controls_internal.h"
#include "reading_internal.h"

#include <string.h>

static const struct { const char *name, *description; size_t colors; } stock[] = {
    {"ansi16", "The 16 VGA colours of a 16-colour terminal.", 16},
    {"xterm256", "The 256 colours of an xterm: the colour cube and the greys before the 16 VGA colours.", 256},
};

size_t argand_color_reduction_count(void) { return sizeof stock / sizeof *stock; }

ArgandResult argand_color_reduction_info(size_t index, ArgandColorReductionInfo *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= argand_color_reduction_count()) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = (ArgandColorReductionInfo){stock[index].name, stock[index].description, stock[index].colors};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_color_reduction_find(const char *name, size_t *index)
{
    if (!name || !index) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < argand_color_reduction_count(); ++i)
        if (!strcmp(name, stock[i].name)) { *index = i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_color_reduction(const char *name, ArgandColorReduction *out)
{
    size_t index;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult r = argand_color_reduction_find(name, &index);
    if (r) return r;
    ArgandColorReduction reduction;
    memset(&reduction, 0, sizeof reduction);
    /* The cube and greys first for 256 colours, then the VGA colours. */
    if (index == 1)
        for (uint32_t entry = 16; entry < 256; ++entry) argand_palette_xterm(entry, &reduction.colors[reduction.count++]);
    for (uint32_t entry = 0; entry < 16; ++entry) argand_palette_xterm(entry, &reduction.colors[reduction.count++]);
    *out = reduction;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_color_reduction_palette(ArgandPaletteView palette, ArgandColorReduction *out)
{
    if (!out || !palette.colors || !palette.count || palette.count > ARGAND_COLOR_REDUCTION_COLORS)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandColorReduction reduction;
    memset(&reduction, 0, sizeof reduction);
    for (size_t i = 0; i < palette.count; ++i)
        reduction.colors[i] = (ArgandRgba){palette.colors[i].red, palette.colors[i].green, palette.colors[i].blue, 255};
    reduction.count = palette.count;
    *out = reduction;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_color_reduction_color(void *user, const ArgandFrameColor *color, ArgandRgba *out)
{
    const ArgandColorReduction *reduction = user;
    if (!reduction || !color || !out || !reduction->count || reduction->count > ARGAND_COLOR_REDUCTION_COLORS)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t index;
    const ArgandResult result =
        argand_palette_nearest_encoded((ArgandPaletteView){.colors = reduction->colors, .count = reduction->count}, color->color, &index);
    if (result == ARGAND_RESULT_OK) *out = reduction->colors[index];
    return result;
}

ArgandResult argand_color_reduction_frame(void *user, ArgandFrame *frame, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    (void)now;
    (void)motion;
    const ArgandColorReduction *reduction = user;
    if (!reduction || !frame) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (reduction->map) return argand_frame_map_colors(frame, reduction->map, reduction->map_user);
    return argand_frame_map_colors(frame, argand_color_reduction_color, user);
}

/* ---- the node ---- */

typedef struct Reduction {
    ArgandAllocator allocator;
    ArgandTree *tree;
    ArgandColorReduction reduction;
} Reduction;

ARGAND_DECLARE_ALIGNMENT(Reduction);

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *out)
{
    (void)value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = argand_control_fit((ArgandCellSize){0, 0}, constraints);
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value;
    (void)assigned;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *value, ArgandPaintContext *context, ArgandCellSize assigned)
{
    (void)value;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

/* Runs while the tree is busy removing the node: clear the post-process
 * directly when it is this node's. */
static void dispose(void *value)
{
    Reduction *state = value;
    if (state->tree && state->tree->post_process == argand_color_reduction_frame && state->tree->post_user == &state->reduction) {
        state->tree->post_process = NULL;
        state->tree->post_user = NULL;
        argand_tree_dirty(state->tree, ARGAND_INVALIDATE_PAINT);
    }
    const ArgandAllocator allocator = state->allocator;
    argand_release(&allocator, state, sizeof *state, ARGAND_ALIGNMENT(Reduction));
}

static const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint, .dispose = dispose};

static bool valid(const ArgandColorReduction *reduction)
{
    return reduction && reduction->count >= 1 && reduction->count <= ARGAND_COLOR_REDUCTION_COLORS;
}

ArgandResult argand_color_reduction_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                          const ArgandColorReduction *reduction, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK) return result;
    if (!valid(reduction)) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    Reduction *state = argand_allocate(&tree->allocator, sizeof *state, ARGAND_ALIGNMENT(Reduction));
    tree->busy = false;
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    *state = (Reduction){.allocator = tree->allocator, .tree = NULL, .reduction = *reduction};
    ArgandNodeId node;
    result = argand_tree_mount(tree, parent, &ops, state, options, &node);
    if (result != ARGAND_RESULT_OK) {
        argand_release(&state->allocator, state, sizeof *state, ARGAND_ALIGNMENT(Reduction));
        return result;
    }
    state->tree = tree;
    argand_tree_describes(tree, node, argand_reading_holder);
    result = argand_tree_set_post_process(tree, argand_color_reduction_frame, &state->reduction);
    if (result != ARGAND_RESULT_OK) {
        argand_tree_remove(tree, node);
        return result;
    }
    *out = node;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_color_reduction_set(ArgandTree *tree, ArgandNodeId node, const ArgandColorReduction *reduction)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *value;
    ArgandResult result = argand_control_lookup(tree, node, &ops, &value);
    if (result != ARGAND_RESULT_OK) return result;
    if (!valid(reduction)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Reduction *state = value;
    state->reduction = *reduction;
    return argand_tree_set_post_process(tree, argand_color_reduction_frame, &state->reduction);
}
