#include "component_internal.h"

#include <argand/cell_blend.h>

#include "focus_internal.h"
#include "frame_internal.h"
#include "panel_transform_internal.h"
#include "surface_internal.h"
#include "text_paint_internal.h"

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandPlacement);
ARGAND_DECLARE_ALIGNMENT(ArgandPaintOrder);

/* Child measurement calls consumer code synchronously. Bound the number of
 * nested SDK callbacks before consuming another native stack frame. */
enum { MAX_MEASURE_DEPTH = 1 + 128 }; /* Root plus child measures. */

struct ArgandMeasureContext {
    ArgandTree *tree;
    ArgandSnapshot *snapshot;
    uint32_t slot;
    unsigned depth;
    size_t invocation, *sequence;
    ArgandResult failure;
};

struct ArgandLayoutContext {
    ArgandTree *tree;
    ArgandSnapshot *snapshot;
    uint32_t slot;
};

static bool inside(ArgandExtentRange limits, uint32_t value)
{
    return value >= limits.min && (!limits.bounded || value <= limits.max);
}

static bool same_range(ArgandExtentRange a, ArgandExtentRange b)
{
    return a.min == b.min && a.max == b.max && a.bounded == b.bounded;
}

/* The size a closed leaf last answered for these limits. Measuring one lays its text out, which on a screen of
 * controls was most of what a changed frame cost. */
static bool recall(const ArgandNode *node, ArgandConstraints limits, ArgandCellSize *out)
{
    if (!node->closed || node->children) return false;
    for (unsigned i = 0; i < node->measures; ++i)
        if (same_range(node->measured[i].limits.columns, limits.columns) &&
            same_range(node->measured[i].limits.rows, limits.rows)) {
            *out = node->measured[i].size;
            return true;
        }
    return false;
}

static void remember(ArgandNode *node, ArgandConstraints limits, ArgandCellSize size)
{
    if (!node->closed || node->children) return;
    node->measured[1] = node->measured[0];
    node->measured[0] = (ArgandMeasured){limits, size};
    if (node->measures < 2) ++node->measures;
}

static ArgandResult measure(ArgandMeasureContext *caller, uint32_t slot, ArgandConstraints constraints,
                         ArgandCellSize *out)
{
    if (*caller->sequence == SIZE_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandMeasureContext context = *caller;
    context.slot = slot;
    context.depth = caller->depth + 1;
    context.invocation = ++*caller->sequence;
    context.failure = ARGAND_RESULT_OK;
    ArgandNode *node = &context.tree->nodes[slot];
    ArgandCellSize preferred = {0};
    if (!recall(node, constraints, &preferred)) {
        if (!node->children) ++context.tree->render.leaves_measured;
        ArgandResult result = node->ops.measure(node->state, &context, constraints, &preferred);
        if (result == ARGAND_RESULT_OK) result = context.failure;
        if (result != ARGAND_RESULT_OK) return result;
        if (!inside(constraints.columns, preferred.columns) || !inside(constraints.rows, preferred.rows))
            return ARGAND_RESULT_OUT_OF_RANGE;
        remember(node, constraints, preferred);
    }
    ArgandPlacement *place = &context.snapshot->placements[slot];
    place->measurement = context.invocation;
    place->measured_by = caller->invocation;
    place->preferred = *out = preferred;
    return ARGAND_RESULT_OK;
}

static ArgandResult child_at(const ArgandTree *tree, uint32_t slot, size_t index, ArgandNodeId *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= tree->nodes[slot].children) return ARGAND_RESULT_OUT_OF_RANGE;
    uint32_t child = tree->nodes[slot].first;
    while (index--) child = tree->nodes[child].next;
    *out = argand_node_ref(tree, child);
    return ARGAND_RESULT_OK;
}

static ArgandResult validate_child(const ArgandTree *tree, uint32_t slot, ArgandNodeId child)
{
    const ArgandResult result = argand_node_validate(tree, child);
    if (result != ARGAND_RESULT_OK) return result;
    return tree->nodes[child.slot].parent == slot ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

static ArgandResult child_after(const ArgandTree *tree, uint32_t slot, ArgandNodeId previous, ArgandNodeId *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (argand_node_null(previous)) {
        *out = argand_node_ref(tree, tree->nodes[slot].first);
        return ARGAND_RESULT_OK;
    }
    const ArgandResult result = validate_child(tree, slot, previous);
    if (result == ARGAND_RESULT_OK) *out = argand_node_ref(tree, tree->nodes[previous.slot].next);
    return result;
}

const ArgandTree *argand_measure_tree(const ArgandMeasureContext *context) { return context->tree; }

size_t argand_measure_child_count(const ArgandMeasureContext *context)
{
    return context ? context->tree->nodes[context->slot].children : 0;
}

ArgandResult argand_measure_child_at(const ArgandMeasureContext *context, size_t index, ArgandNodeId *out)
{
    return context ? child_at(context->tree, context->slot, index, out) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_measure_child_after(const ArgandMeasureContext *context, ArgandNodeId previous, ArgandNodeId *out)
{
    return context ? child_after(context->tree, context->slot, previous, out) :
           ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_measure_child(ArgandMeasureContext *context, ArgandNodeId child,
                                  ArgandConstraints constraints, ArgandCellSize *out)
{
    if (!context || !out || !inside(constraints.columns, constraints.columns.min) ||
        !inside(constraints.rows, constraints.rows.min)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (context->failure != ARGAND_RESULT_OK) return context->failure;
    ArgandResult result = validate_child(context->tree, context->slot, child);
    if (result != ARGAND_RESULT_OK) return result;
    if (context->depth == MAX_MEASURE_DEPTH)
        return context->failure = ARGAND_RESULT_OUT_OF_RANGE;
    result = measure(context, child.slot, constraints, out);
    if (result != ARGAND_RESULT_OK) context->failure = result;
    return result;
}

ArgandCellSize argand_measure_child_answer(const ArgandMeasureContext *context, ArgandNodeId child)
{
    return context->snapshot->placements[child.slot].preferred;
}

bool argand_measure_again(const ArgandMeasureContext *context) { return *context->sequence < 1024 + 8 * context->tree->slots; }

size_t argand_layout_child_count(const ArgandLayoutContext *context)
{
    return context ? context->tree->nodes[context->slot].children : 0;
}

ArgandResult argand_layout_child_at(const ArgandLayoutContext *context, size_t index, ArgandNodeId *out)
{
    return context ? child_at(context->tree, context->slot, index, out) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_layout_child_after(const ArgandLayoutContext *context, ArgandNodeId previous, ArgandNodeId *out)
{
    return context ? child_after(context->tree, context->slot, previous, out) :
           ARGAND_RESULT_INVALID_ARGUMENT;
}

static ArgandResult measured_child(const ArgandLayoutContext *context, ArgandNodeId child)
{
    const ArgandResult result = validate_child(context->tree, context->slot, child);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandPlacement *placements = context->snapshot->placements;
    if (placements[child.slot].measured_by != placements[context->slot].measurement)
        return ARGAND_RESULT_WRONG_PHASE;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_layout_child_size(const ArgandLayoutContext *context, ArgandNodeId child, ArgandCellSize *out)
{
    if (!context || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = measured_child(context, child);
    if (result == ARGAND_RESULT_OK) *out = context->snapshot->placements[child.slot].preferred;
    return result;
}

static ArgandCellRect visible_span(ArgandRowSpan span, const ArgandSurfaceView *view)
{
    const ArgandCellRect clip = view->clip;
    const int64_t col = (int64_t)view->bounds.origin.x + span.first.x;
    const int64_t row = (int64_t)view->bounds.origin.y + span.first.y;
    if (row < clip.origin.y || row >= (int64_t)clip.origin.y + clip.size.rows)
        return (ArgandCellRect){0};
    const int64_t right = (int64_t)clip.origin.x + clip.size.columns;
    const int64_t first = col > clip.origin.x ? col : clip.origin.x;
    const int64_t after = col + span.columns < right ? col + span.columns : right;
    if (first >= after) return (ArgandCellRect){0};
    return (ArgandCellRect){{(int32_t)first,(int32_t)row},{(uint32_t)(after-first),1}};
}

static ArgandResult apply_spans(const ArgandTree *tree, ArgandSurfaceView *view, const ArgandClipMask *mask)
{
    if (mask->count && !mask->spans) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (mask->count > SIZE_MAX / sizeof(*mask->spans)) return ARGAND_RESULT_OUT_OF_RANGE;
    int64_t left = INT64_MAX, top = INT64_MAX, right = 0, bottom = 0;
    for (size_t i = 0; i < mask->count; ++i) {
        const ArgandCellRect span = visible_span(mask->spans[i], view);
        if (!span.size.columns) continue;
        const int64_t x = span.origin.x, y = span.origin.y;
        if (x < left) left = x;
        if (y < top) top = y;
        if (x + span.size.columns > right) right = x + span.size.columns;
        if (y + 1 > bottom) bottom = y + 1;
    }
    if (left == INT64_MAX)
        return argand_surface_attach_mask(view, &(ArgandSurfaceMask){.kind = ARGAND_SHAPE_RECTANGLE});
    const size_t columns = (size_t)(right-left), rows = (size_t)(bottom-top);
    if (rows > SIZE_MAX / columns) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t bytes = rows * columns;
    uint8_t *pixels = argand_allocate(&tree->allocator, bytes, 1);
    if (!pixels) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(pixels, 0, bytes);
    for (size_t i = 0; i < mask->count; ++i) {
        const ArgandCellRect span = visible_span(mask->spans[i], view);
        if (!span.size.columns) continue;
        const size_t index = (size_t)(span.origin.y-top) * columns + (size_t)(span.origin.x-left);
        memset(pixels + index, 255, span.size.columns);
    }
    const ArgandSurfaceMask shape = {
        .kind = ARGAND_SHAPE_ALPHA,
        .bounds = {{(int32_t)left, (int32_t)top}, {(uint32_t)columns, (uint32_t)rows}},
        .alpha = pixels, .stride = columns, .count = bytes
    };
    const ArgandResult result = argand_surface_attach_mask(view, &shape);
    if (result != ARGAND_RESULT_OK) argand_release(&tree->allocator, pixels, bytes, 1);
    return result;
}

static ArgandResult place_child(ArgandLayoutContext *context, ArgandNodeId child, ArgandCellRect bounds,
                                int32_t z_index, const ArgandClipMask *mask, const ArgandCellRect *clip)
{
    if (!context) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = measured_child(context, child);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandPlacement *placements = context->snapshot->placements;
    ArgandPlacement *place = &placements[child.slot];
    if (place->placed) return ARGAND_RESULT_WRONG_PHASE;
    if (context->tree->nodes[child.slot].hidden) return ARGAND_RESULT_OK;
    const ArgandPlacement *parent = &placements[context->slot];
    ArgandSurfaceView surface;
    result = argand_surface_child(&parent->surface, bounds, NULL, &surface);
    if (result != ARGAND_RESULT_OK) return result;
    if (clip) {
        result = argand_surface_limit(&surface, parent->surface.bounds.origin, *clip);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (mask) {
        result = apply_spans(context->tree, &surface, mask);
        if (result != ARGAND_RESULT_OK) return result;
    }
    place->surface = surface;
    place->id = child;
    place->parent = parent->id;
    place->z = z_index;
    place->placed = true;
    place->enabled = parent->enabled && context->tree->nodes[child.slot].options.enabled;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_layout_place(ArgandLayoutContext *context, ArgandNodeId child, ArgandCellRect bounds,
                                 int32_t z_index, const ArgandClipMask *mask)
{
    return place_child(context, child, bounds, z_index, mask, NULL);
}

ArgandResult argand_layout_place_clipped(ArgandLayoutContext *context, ArgandNodeId child, ArgandCellRect bounds,
                                         int32_t z_index, ArgandCellRect clip)
{
    return place_child(context, child, bounds, z_index, NULL, &clip);
}

ArgandCellRect argand_paint_clip(const ArgandPaintContext *paint)
{
    if (!paint) return (ArgandCellRect){0};
    const ArgandSurfaceView *surface = paint->surface;
    ArgandCellRect clip = surface->clip;
    const int64_t x = (int64_t)clip.origin.x - surface->bounds.origin.x;
    const int64_t y = (int64_t)clip.origin.y - surface->bounds.origin.y;
    if (!clip.size.columns || !clip.size.rows || x > INT32_MAX || y > INT32_MAX)
        return (ArgandCellRect){0};
    clip.origin = (ArgandCellPoint){(int32_t)x,(int32_t)y};
    return clip;
}

ArgandResult argand_paint_glyph(ArgandPaintContext *paint, ArgandCellPoint lead, ArgandByteView glyph,
                       uint8_t columns, ArgandCellStyle style)
{
    if (!paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    return argand_surface_glyph(paint->surface, lead, glyph, columns, style, paint->owner);
}

ArgandResult argand_paint_glyph_again(ArgandPaintContext *paint, ArgandCellPoint at, const ArgandCellView *cell, ArgandByteView glyph,
                                      ArgandCellStyle style, ArgandOwnerToken owner)
{
    ArgandFrame *frame = paint->surface->frame;
    const FrameCarry current = argand_frame_pen(frame), carried = argand_frame_carried(&frame->cells[argand_frame_index(frame, cell->lead)]);
    frame->link = carried.link;
    frame->letters = carried.letters;
    const ArgandResult result = argand_surface_glyph(paint->surface, at, glyph, cell->glyph_columns, style, owner);
    frame->link = current.link;
    frame->letters = current.letters;
    return result;
}

ArgandResult argand_paint_link(ArgandPaintContext *paint, ArgandByteView address)
{
    return paint ? argand_surface_link(paint->surface, address) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_paint_letters(ArgandPaintContext *paint, uint32_t letters)
{
    return paint ? argand_surface_letters(paint->surface, letters) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandTimeUs argand_paint_time(const ArgandPaintContext *paint)
{
    if (paint && paint->read_time) *paint->read_time = true;
    return paint ? paint->now : 0;
}

ArgandMotionPolicy argand_paint_motion(const ArgandPaintContext *paint)
{
    return paint ? paint->motion : ARGAND_MOTION_FULL;
}

ArgandGlyphStyle argand_paint_glyph_style(const ArgandPaintContext *paint)
{
    return paint ? paint->surface->frame->glyphs : ARGAND_GLYPHS_AS_DRAWN;
}

ArgandResult argand_paint_fill(ArgandPaintContext *paint, ArgandCellRect bounds, ArgandRgba color)
{
    return paint ? argand_surface_fill(paint->surface, bounds, color, paint->owner) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_paint_blend_cells(ArgandPaintContext *paint, ArgandCellRect local, const ArgandShadeCell *cells, const ArgandCompositeOptions *options)
{
    return paint ? argand_surface_blend_cells(paint->surface, local, cells, options, paint->owner) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_paint_blend_fill(ArgandPaintContext *paint, ArgandCellRect local, ArgandRgba color, const ArgandCompositeOptions *options)
{
    return paint ? argand_surface_blend_fill(paint->surface, local, color, options, paint->owner) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_paint_erase_glyph(ArgandPaintContext *paint, ArgandCellPoint lead)
{
    return paint ? argand_surface_erase_glyph(paint->surface, lead) : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_paint_project_panels(ArgandPaintContext *paint, const ArgandPanelLayer *layers, size_t count)
{
    return paint ? argand_panel_project_owned(paint->surface,layers,count,paint->owner) :
           ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_component_paint_text(ArgandPaintContext *paint, ArgandCellPoint position,
                                  const ArgandTextLayout *layout, const ArgandTextPaintOptions *options)
{
    return argand_text_paint_candidate(paint->surface, position, layout, options, paint->owner);
}

ArgandResult argand_paint_text_effect(ArgandPaintContext *paint, ArgandCellPoint position,
                                      const ArgandTextLayout *layout, const ArgandTextPaintOptions *options,
                                      const ArgandTextEffect *effect)
{
    return paint ? argand_text_effect_paint_owner(paint->surface,position,layout,options,effect,paint->owner)
                 : ARGAND_RESULT_INVALID_ARGUMENT;
}

void argand_component_attach_paint_data(ArgandPaintContext *paint, void *data, void (*dispose)(void *))
{
    paint->placement->paint_data = data;
    paint->placement->dispose_paint_data = dispose;
}

/* What a snapshot's placements own: paint data and clip masks. */
static void release_placements(const ArgandTree *tree, ArgandSnapshot *snapshot)
{
    if (snapshot->placements) for (size_t i = 0; i < snapshot->slots; ++i) {
        ArgandPlacement *place = &snapshot->placements[i];
        if (place->dispose_paint_data) place->dispose_paint_data(place->paint_data);
        argand_focus_release_stops(&tree->allocator, place);
        const ArgandSurfaceMask *mask = &place->surface.mask;
        argand_release(&tree->allocator, (void *)mask->alpha, mask->count, 1);
    }
}

void argand_snapshot_destroy(const ArgandTree *tree, ArgandSnapshot *snapshot)
{
    release_placements(tree, snapshot);
    argand_release(&tree->allocator, snapshot->placements,
                   snapshot->slots * sizeof(*snapshot->placements), ARGAND_ALIGNMENT(ArgandPlacement));
    argand_release(&tree->allocator, snapshot->order,
                   snapshot->slots * sizeof(*snapshot->order), ARGAND_ALIGNMENT(ArgandPaintOrder));
    argand_release(&tree->allocator, snapshot->list.bytes, snapshot->list.capacity, 8);
    argand_frame_destroy(snapshot->frame);
    *snapshot = (ArgandSnapshot){0};
}

/* The spare snapshot, with its placements emptied, when it fits this publish: the same size and the same node slots.
 * Publishing at a steady size then allocates no frame and no placements. Its frame still holds the cells of the
 * generation before the shown one: a publish that paints every node empties it first, and one that paints some
 * nodes in the shown frame never writes it. */
static bool reuse_spare(ArgandTree *tree, ArgandCellSize size, ArgandSnapshot *snapshot)
{
    ArgandSnapshot *spare = &tree->spare;
    const bool fits = spare->frame && tree->root != ARGAND_NO_SLOT && spare->placements && spare->order &&
                      spare->slots == tree->slots && spare->frame->size.columns == size.columns &&
                      spare->frame->size.rows == size.rows;
    /* A spare that does not fit is kept until a publish succeeds, so a failed one frees nothing it did not allocate. */
    if (!fits) return false;
    *snapshot = *spare;
    *spare = (ArgandSnapshot){0};
    release_placements(tree, snapshot);
    memset(snapshot->placements, 0, snapshot->slots * sizeof(*snapshot->placements));
    snapshot->count = 0;
    return true;
}

static ArgandResult begin_snapshot(ArgandTree *tree, ArgandCellSize size, ArgandSnapshot *snapshot)
{
    const ArgandAllocator *allocator = tree->allocator.allocate ? &tree->allocator : NULL;
    ArgandResult result = argand_frame_create(allocator, size, &snapshot->frame);
    if (result != ARGAND_RESULT_OK) return result;
    snapshot->frame->render = &tree->render;
    snapshot->frame->links = &tree->links;
    snapshot->frame->pictures = &tree->pictures;
    if (tree->root == ARGAND_NO_SLOT) return ARGAND_RESULT_OK;
    const size_t slots = tree->slots;
    if (slots > SIZE_MAX / sizeof(ArgandPlacement) || slots > SIZE_MAX / sizeof(ArgandPaintOrder))
        return ARGAND_RESULT_OUT_OF_RANGE;
    snapshot->slots = slots;
    const size_t placements_size = slots * sizeof(ArgandPlacement);
    snapshot->placements = argand_allocate(&tree->allocator, placements_size, ARGAND_ALIGNMENT(ArgandPlacement));
    if (!snapshot->placements) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(snapshot->placements, 0, placements_size);
    snapshot->order = argand_allocate(&tree->allocator, slots * sizeof(ArgandPaintOrder), ARGAND_ALIGNMENT(ArgandPaintOrder));
    return snapshot->order ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static int compare_order(const void *a, const void *b)
{
    const ArgandPaintOrder *left = a, *right = b;
    if (left->parent != right->parent) return left->parent < right->parent ? -1 : 1;
    if (left->z != right->z) return left->z < right->z ? -1 : 1;
    return (left->insertion > right->insertion) - (left->insertion < right->insertion);
}

static ArgandResult arrange(ArgandTree *tree, ArgandSnapshot *snapshot, ArgandCellSize size)
{
    const uint32_t root = tree->root;
    ArgandPlacement *placements = snapshot->placements;
    ArgandPlacement *root_place = &placements[root];
    if (tree->nodes[root].hidden) return ARGAND_RESULT_OK;
    root_place->id = argand_node_ref(tree, root);
    root_place->placed = true;
    root_place->enabled = tree->nodes[root].options.enabled;
    ArgandResult result = argand_surface_root(snapshot->frame, &root_place->surface);
    if (result != ARGAND_RESULT_OK) return result;
    size_t sequence = 0;
    ArgandMeasureContext measurement = {.tree = tree, .snapshot = snapshot, .sequence = &sequence};
    const ArgandConstraints constraints = {.columns = {.min = 0, .max = size.columns, .bounded = true}, .rows = {.min = 0, .max = size.rows, .bounded = true}};
    ArgandCellSize preferred;
    result = measure(&measurement, root, constraints, &preferred);
    if (result != ARGAND_RESULT_OK) return result;

    size_t count = 0;
    uint32_t previous = ARGAND_NO_SLOT;
    for (uint32_t slot = root; slot != ARGAND_NO_SLOT;
         slot = argand_tree_preorder(tree, root, slot, placements[slot].placed)) {
        ArgandPlacement *place = &placements[slot];
        if (!place->placed) continue;
        ArgandLayoutContext context = {tree, snapshot, slot};
        const ArgandNode *node = &tree->nodes[slot];
        result = node->ops.layout(node->state, &context, place->surface.bounds.size);
        if (result != ARGAND_RESULT_OK) return result;
        place->paint_first = place->paint_next = place->traversal_next = ARGAND_NO_SLOT;
        if (previous != ARGAND_NO_SLOT) placements[previous].traversal_next = slot;
        previous = slot;
        if (slot == root) continue;
        snapshot->order[count] = (ArgandPaintOrder){slot, place->parent.slot, place->z, count};
        ++count;
    }
    if (count > 1) qsort(snapshot->order, count, sizeof(*snapshot->order), compare_order);
    while (count) {
        const ArgandPaintOrder entry = snapshot->order[--count];
        placements[entry.slot].paint_next = placements[entry.parent].paint_first;
        placements[entry.parent].paint_first = entry.slot;
    }
    return ARGAND_RESULT_OK;
}

/* A node's paint hook listens on its surface, so every write the
 * component makes is offered, whichever paint call made it. */
typedef struct HookTap {
    const ArgandPaintHook *hook;
    ArgandCellSize assigned;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
    uint32_t sequence;
} HookTap;

static ArgandResult hook_glyph(void *user, ArgandPlacedGlyph *glyph, bool *keep)
{
    HookTap *tap = user;
    ArgandPaintCell cell = {.lead = glyph->position, .glyph = glyph->glyph, .columns = glyph->columns, .style = glyph->style,
                            .assigned = tap->assigned, .now = tap->now, .motion = tap->motion, .sequence = tap->sequence};
    if (tap->sequence < UINT32_MAX) ++tap->sequence;
    const ArgandResult result = tap->hook->glyph(tap->hook->user, &cell, keep);
    glyph->position = cell.lead;
    glyph->glyph = cell.glyph;
    glyph->columns = cell.columns;
    glyph->style = cell.style;
    return result;
}

static ArgandResult hook_fill(void *user, ArgandSurfaceFill *fill, bool *keep)
{
    const HookTap *tap = user;
    ArgandPaintFill area = {.bounds = fill->bounds, .color = fill->color, .assigned = tap->assigned, .now = tap->now, .motion = tap->motion};
    const ArgandResult result = tap->hook->fill(tap->hook->user, &area, keep);
    fill->bounds = area.bounds;
    fill->color = area.color;
    return result;
}

static ArgandResult hook_blend(void *user, ArgandSurfaceBlend *cell)
{
    const HookTap *tap = user;
    ArgandPaintBlend blend = {.lead = cell->position, .fill = cell->fill, .beneath_glyph = cell->beneath_glyph, .beneath = cell->beneath, .glyph = cell->glyph,
                              .style = cell->style, .assigned = tap->assigned, .now = tap->now, .motion = tap->motion};
    const ArgandResult result = tap->hook->blend(tap->hook->user, &blend);
    cell->glyph = blend.glyph;
    cell->style = blend.style;
    return result;
}

static const ArgandPlacement *snapshot_placement(const ArgandSnapshot *snapshot, ArgandNodeId node)
{
    if (!snapshot || !node.tree || !argand_node_live(node.tree, node)) return NULL;
    const ArgandPlacement *place = NULL;
    /* Placed in this arrangement, and every ancestor with it: a reused snapshot can hold an older one's marks. */
    for (ArgandNodeId at = node; at.tree;) {
        if (at.slot >= snapshot->slots) return NULL;
        const ArgandPlacement *here = &snapshot->placements[at.slot];
        if (!here->placed || !argand_node_same(here->id, at)) return NULL;
        if (!place) place = here;
        at = here->parent;
    }
    return place;
}

const ArgandPlacement *argand_paint_placement(const ArgandPaintContext *paint, ArgandNodeId node)
{
    return paint ? snapshot_placement(paint->snapshot, node) : NULL;
}

const ArgandPlacement *argand_layout_placement(const ArgandLayoutContext *context, ArgandNodeId node)
{
    return context ? snapshot_placement(context->snapshot, node) : NULL;
}

ArgandTimeUs argand_layout_time(const ArgandLayoutContext *context)
{
    return context->tree->watermark;
}

ArgandMotionPolicy argand_layout_motion(const ArgandLayoutContext *context)
{
    return context->tree->motion;
}

static ArgandResult paint_node(ArgandTree *tree, const ArgandSnapshot *snapshot, ArgandPlacement *place)
{
    const ArgandNode *node = &tree->nodes[place->id.slot];
    const ArgandCellSize assigned = place->surface.bounds.size;
    ArgandPaintContext context = {&place->surface, argand_node_owner(place->id), place,
                                  assigned, tree->watermark, tree->motion, &tree->painting_read_time, snapshot};
    const ArgandPaintHook *hook = node->hooked ? &node->hook : NULL;
    if (hook) tree->painting_read_time = true;   /* Its records carry the time. */
    ArgandResult result = ARGAND_RESULT_OK;
    ArgandFrame *frame = place->surface.frame;
    frame->link = 0;                            /* A link ends with the callback that began it, and so do letters. */
    frame->letters = 0;
    if (hook && hook->before) result = hook->before(hook->user, &context, assigned);
    frame->link = 0;
    frame->letters = 0;
    if (result == ARGAND_RESULT_OK && !(hook && hook->replace)) {
        HookTap listener = {hook, assigned, tree->watermark, tree->motion, 0};
        const ArgandSurfaceTap tap = {.glyph = hook && hook->glyph ? hook_glyph : NULL,
                                      .fill = hook && hook->fill ? hook_fill : NULL,
                                      .user = &listener, .origin = place->surface.bounds.origin,
                                      .blend = hook && hook->blend ? hook_blend : NULL};
        ArgandSurfaceView tapped = place->surface;
        if (tap.glyph || tap.fill || tap.blend) {
            tapped.tap = &tap;
            context.surface = &tapped;
        }
        result = node->ops.paint(node->state, &context, assigned);
        context.surface = &place->surface;
        frame->link = 0;
        frame->letters = 0;
    }
    if (result == ARGAND_RESULT_OK && hook && hook->after) result = hook->after(hook->user, &context, assigned);
    frame->link = 0;
    frame->letters = 0;
    return result;
}

ArgandResult argand_render_paint_node(ArgandTree *tree, const ArgandSnapshot *snapshot, ArgandPlacement *place)
{
    tree->painting = true;
    const ArgandResult result = paint_node(tree, snapshot, place);
    tree->painting = false;
    return result;
}

static bool same_rect(ArgandCellRect a, ArgandCellRect b)
{
    return a.origin.x == b.origin.x && a.origin.y == b.origin.y && a.size.columns == b.size.columns &&
           a.size.rows == b.size.rows;
}

static bool same_node(ArgandNodeId a, ArgandNodeId b)
{
    return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation;
}

/* Whether two snapshots place every node alike: the same nodes, each with the same bounds, clip, mask, depth and
 * place in the paint order. A paint invalidation does not promise it: nothing checked a component's word that
 * only its paint changed, so every publish arranges the tree and this decides whether the shown frame's cells
 * are still where the nodes are. */
static bool same_arrangement(const ArgandSnapshot *shown, const ArgandSnapshot *arranged)
{
    if (shown->slots != arranged->slots) return false;
    for (size_t i = 0; i < shown->slots; ++i) {
        const ArgandPlacement *a = &shown->placements[i], *b = &arranged->placements[i];
        if (a->placed != b->placed) return false;
        if (!a->placed) continue;
        const ArgandSurfaceMask *m = &a->surface.mask, *n = &b->surface.mask;
        if (!same_node(a->id, b->id) || !same_node(a->parent, b->parent) || a->enabled != b->enabled || a->z != b->z ||
            a->paint_first != b->paint_first || a->paint_next != b->paint_next ||
            a->traversal_next != b->traversal_next || a->preferred.columns != b->preferred.columns ||
            a->preferred.rows != b->preferred.rows || !same_rect(a->surface.bounds, b->surface.bounds) ||
            !same_rect(a->surface.clip, b->surface.clip) || a->surface.masked != b->surface.masked)
            return false;
        if (a->surface.masked && (m->kind != n->kind || !same_rect(m->bounds, n->bounds) || m->radius != n->radius ||
                                  m->stride != n->stride || m->count != n->count ||
                                  (m->count && memcmp(m->alpha, n->alpha, m->count))))
            return false;
    }
    return true;
}

ArgandResult argand_tree_publish(ArgandTree *tree, ArgandCellSize size)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (tree->render.publishes == UINT64_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    tree->busy = true;
    tree->painting_read_time = false;
    /* The invalidated nodes are painted alone, in the frame the tree shows, when every invalidation named its node
     * and nothing lies over those nodes; any other publish paints every node into a new snapshot, and counts why. */
    uint32_t named[ARGAND_DAMAGE_RECTS];
    size_t count = 0;
    ArgandDamageReason reason = argand_render_plan(tree, size, named, &count);
    ArgandSnapshot candidate = {0};
    const bool reused = reuse_spare(tree, size, &candidate);
    ArgandResult result = reused ? ARGAND_RESULT_OK : begin_snapshot(tree, size, &candidate);
    if (result == ARGAND_RESULT_OK && tree->root != ARGAND_NO_SLOT) result = arrange(tree, &candidate, size);
    if (result == ARGAND_RESULT_OK && reason == ARGAND_DAMAGE_PARTIAL && !same_arrangement(&tree->committed, &candidate))
        reason = ARGAND_DAMAGE_LAYOUT;
    if (result == ARGAND_RESULT_OK && reason == ARGAND_DAMAGE_PARTIAL) {
        ArgandSnapshot *shown = &tree->committed;
        bool replan = false;
        result = argand_render_record_cpu(tree, shown, size, named, count);
        if (result == ARGAND_RESULT_OK)
            result = argand_render_execute_cpu(tree, shown, shown->list.bytes, shown->list.length, &replan);
        if (replan) {
            reason = ARGAND_DAMAGE_REPLAN;
            tree->painting_read_time = false;
        }
    }
    if (result == ARGAND_RESULT_OK && reason != ARGAND_DAMAGE_PARTIAL) {
        if (reused) argand_frame_empty(candidate.frame);
        candidate.frame->glyphs = tree->glyphs;
        candidate.frame->cell_pixels = tree->cell_pixels;
        candidate.frame->terminal = &tree->terminal;
        candidate.frame->terminal_turn = tree->terminal_turn;
        /* A tree without a root has no node to paint, so no list is made for it. */
        if (tree->root != ARGAND_NO_SLOT) result = argand_render_record_cpu(tree, &candidate, size, NULL, 0);
        if (result == ARGAND_RESULT_OK && tree->root != ARGAND_NO_SLOT)
            result = argand_render_execute_cpu(tree, &candidate, candidate.list.bytes, candidate.list.length, NULL);
        if (result == ARGAND_RESULT_OK && tree->post_process && candidate.frame)
            result = tree->post_process(tree->post_user, candidate.frame, tree->watermark, tree->motion);
    }
    ArgandFrame *view = NULL;
    if (result == ARGAND_RESULT_OK && reason != ARGAND_DAMAGE_PARTIAL) result = argand_tree_view_ready(tree, size, &view);
    if (result == ARGAND_RESULT_OK) {
        tree->damage = (ArgandTreeDamage){.generation = ++tree->render.publishes, .reason = reason};
        if (reason == ARGAND_DAMAGE_PARTIAL) {
            /* The shown snapshot stays, with those nodes painted again. What reads the time is every node of it. */
            const ArgandSnapshot *shown = &tree->committed;
            ++tree->render.partial;
            ArgandRepaintPart parts[ARGAND_DAMAGE_RECTS];
            const size_t made = argand_render_parts(tree, named, count, parts);
            for (size_t i = 0; i < made; ++i)
                if (parts[i].clip.size.columns && parts[i].clip.size.rows) tree->damage.rects[tree->damage.count++] = parts[i].clip;
            tree->painting_read_time = false;
            for (size_t i = 0; i < shown->count && !tree->painting_read_time; ++i)
                tree->painting_read_time = shown->placements[shown->order[i].slot].marks & ARGAND_PAINT_READ_TIME;
        } else {
            const ArgandSnapshot previous = tree->committed;
            ++tree->render.full[reason];
            tree->committed = candidate;
            candidate = previous;
            argand_tree_view_commit(tree, view);
        }
        if (tree->dirty_nodes) for (size_t i = 0; i < tree->slots; ++i) tree->nodes[i].dirty = false;
        tree->dirty_nodes = 0;
        tree->dirty_whole = false;
        tree->dirty_stock = false;
        tree->dirty = ARGAND_INVALIDATE_NONE;
        tree->published_motion = tree->motion;
        tree->published_at = tree->watermark;
        tree->published_read_time = tree->painting_read_time;
        argand_tree_prune_input(tree);
        argand_focus_settle(tree);
    }
    const bool sweep = result == ARGAND_RESULT_OK && argand_links_due(&tree->links);
    /* What is left is the snapshot that is not shown: the one before (after a publish that painted every node), the
     * one this publish arranged and did not paint (after one that painted some), or the failed one. A snapshot
     * this publish allocated and could not use is freed, so a failure leaves the allocations as they were; any
     * other is kept to reuse, in place of a spare that did not fit. */
    if (result == ARGAND_RESULT_OK && !reused) argand_snapshot_destroy(tree, &tree->spare);
    if (candidate.frame && (result == ARGAND_RESULT_OK || reused)) {
        release_placements(tree, &candidate);
        if (candidate.placements) memset(candidate.placements, 0, candidate.slots * sizeof(*candidate.placements));
        tree->spare = candidate;
    } else {
        argand_snapshot_destroy(tree, &candidate);
    }
    if (sweep) {
        /* The view shows the committed frame's cells, and the spare still holds its own. */
        argand_frame_keep_links(tree->committed.frame);
        argand_frame_keep_links(tree->spare.frame);
        argand_links_sweep(&tree->links);
    }
    if (result == ARGAND_RESULT_OK && tree->pictures.count) {
        /* At once, for a picture is large. The spare is emptied before it is looked at again. */
        argand_frame_keep_pictures(tree->committed.frame);
        argand_pictures_sweep(&tree->pictures);
    }
    tree->busy = false;
    return result;
}

const ArgandTreeDamage *argand_tree_damage_record(const ArgandTree *tree)
{
    return tree ? &tree->damage : NULL;
}

ArgandResult argand_tree_damage(const ArgandTree *tree, ArgandDamageView *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandTreeDamage *d = &tree->damage;
    if (!d->generation) {
        *out = (ArgandDamageView){.reason = ARGAND_DAMAGE_FIRST};
        return ARGAND_RESULT_OK;
    }
    *out = (ArgandDamageView){.generation = d->generation, .reason = d->reason,
                              .rects = d->reason == ARGAND_DAMAGE_PARTIAL && d->count ? d->rects : NULL,
                              .count = d->reason == ARGAND_DAMAGE_PARTIAL ? d->count : 0};
    return ARGAND_RESULT_OK;
}

static const char *const damage_names[] = {"partial", "first", "resize", "layout", "unnamed", "explicit", "post-process",
                                           "motion", "glyphs", "colors", "hook", "overlap", "beneath", "many", "replan", "gap"};
typedef char every_damage_reason_has_a_name[sizeof damage_names / sizeof *damage_names == ARGAND_DAMAGE_GAP + 1 ? 1 : -1];

const char *argand_damage_reason_name(ArgandDamageReason reason)
{
    return (unsigned)reason <= ARGAND_DAMAGE_GAP ? damage_names[reason] : NULL;
}

bool argand_tree_current(const ArgandTree *tree, ArgandCellSize size)
{
    const ArgandFrame *frame = tree->committed.frame;
    return frame && frame->size.columns == size.columns && frame->size.rows == size.rows &&
           tree->dirty == ARGAND_INVALIDATE_NONE && !tree->post_process && tree->motion == tree->published_motion &&
           tree->map_identity == tree->published_map && (tree->watermark == tree->published_at || !tree->published_read_time);
}

const ArgandFrame *argand_tree_frame(const ArgandTree *tree)
{
    if (!tree) return NULL;
    /* A node that draws from the frame before its own finds it as it was painted: what it writes is mapped in its turn. */
    return tree->view && !tree->busy ? tree->view : tree->committed.frame;
}
