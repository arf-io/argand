/* Layer and backdrop views: spatial pictures as tree leaves. */
#include <argand/layer_view.h>

#include "cell_fit_internal.h"
#include "controls_internal.h"
#include "heap_internal.h"
#include "reading_internal.h"

#include <string.h>

static ArgandResult measure_leaf(ArgandCellSize preferred, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = argand_control_fit(preferred, bounds);
    if (bounds.columns.bounded) out->columns = bounds.columns.max;
    if (bounds.rows.bounded) out->rows = bounds.rows.max;
    return ARGAND_RESULT_OK;
}

static void cadence(ArgandUpdateInfo info, ArgandTimeUs every, ArgandUpdateReply *reply)
{
    if (!every || info.motion != ARGAND_MOTION_FULL) return;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    const ArgandTimeUs wait = every - info.now % every;
    if (wait <= UINT64_MAX - info.now) reply->next = (ArgandDeadline){.scheduled = true, .at = info.now + wait};
}

static size_t utf8(uint32_t s, char out[4])
{
    if (s < 0x80) { out[0] = (char)s; return 1; }
    if (s < 0x800) { out[0] = (char)(0xc0 | s >> 6); out[1] = (char)(0x80 | (s & 63)); return 2; }
    if (s < 0x10000) {
        out[0] = (char)(0xe0 | s >> 12); out[1] = (char)(0x80 | ((s >> 6) & 63)); out[2] = (char)(0x80 | (s & 63));
        return 3;
    }
    out[0] = (char)(0xf0 | s >> 18); out[1] = (char)(0x80 | ((s >> 12) & 63));
    out[2] = (char)(0x80 | ((s >> 6) & 63)); out[3] = (char)(0x80 | (s & 63));
    return 4;
}

static void *copy_array(const ArgandAllocator *allocator, const void *from, size_t count, size_t size, ArgandResult *r)
{
    if (!count || *r) return NULL;
    void *to = argand_heap_alloc(allocator, count * size);
    if (!to) { *r = ARGAND_RESULT_ALLOCATION_FAILED; return NULL; }
    memcpy(to, from, count * size);
    return to;
}

/* ---- layer view ---- */

typedef struct LayerView {
    ArgandAllocator allocator;
    ArgandLayerViewOptions options;
    ArgandBackdropLayer *backdrop;
    ArgandLayerViewDraw *draws;
    ArgandLayerViewPaint *paints;
} LayerView;

static void layer_release(LayerView *v)
{
    argand_heap_free(&v->allocator, v->backdrop);
    argand_heap_free(&v->allocator, v->draws);
    argand_heap_free(&v->allocator, v->paints);
}

static void dispose_layer(void *value)
{
    LayerView *v = value;
    const ArgandAllocator a = v->allocator;
    layer_release(v);
    argand_heap_free(&a, v);
}

static ArgandResult layer_copy(const ArgandAllocator *allocator, const ArgandLayerViewOptions *o, LayerView *v)
{
    if (!o || (o->backdrop_count && !o->backdrop) || (o->draw_count && !o->draws) || (o->paint_count && !o->paints))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < o->draw_count; i++) if (!o->draws[i].draw) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < o->paint_count; i++) if (!o->paints[i].paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult r = ARGAND_RESULT_OK;
    *v = (LayerView){*allocator, *o, NULL, NULL, NULL};
    v->backdrop = copy_array(allocator, o->backdrop, o->backdrop_count, sizeof *o->backdrop, &r);
    v->draws = copy_array(allocator, o->draws, o->draw_count, sizeof *o->draws, &r);
    v->paints = copy_array(allocator, o->paints, o->paint_count, sizeof *o->paints, &r);
    if (r) { layer_release(v); return r; }
    v->options.backdrop = v->backdrop;
    v->options.draws = v->draws;
    v->options.paints = v->paints;
    return ARGAND_RESULT_OK;
}

static ArgandResult measure_layer(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    return measure_leaf(((const LayerView *)value)->options.preferred, context, bounds, out);
}

static ArgandResult update_layer(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    const ArgandLayerViewOptions *o = &((const LayerView *)value)->options;
    cadence(info, o->frame_us ? o->frame_us : argand_backdrop_animates(o->backdrop, o->backdrop_count, &o->backdrop_view) ? ARGAND_FRAME_US : 0, reply);
    return ARGAND_RESULT_OK;
}

static ArgandResult write_cells(ArgandPaintContext *paint, const ArgandCellLayer *cells, bool skip_spaces)
{
    const ArgandCellSize size = argand_cell_layer_size(cells);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandDrawnCell cell;
            ArgandResult r = argand_cell_layer_get(cells, (ArgandCellPoint){x, y}, &cell);
            if (!r) r = argand_paint_fill(paint, (ArgandCellRect){{x, y}, {1, 1}}, cell.background);
            if (!r && !(skip_spaces && cell.scalar == 32)) {
                char bytes[4];
                r = argand_paint_glyph(paint, (ArgandCellPoint){x, y}, (ArgandByteView){bytes, utf8(cell.scalar, bytes)}, 1,
                                       (ArgandCellStyle){.foreground = cell.foreground, .background = cell.background});
            }
            if (r) return r;
        }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_layer(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const LayerView *v = value;
    const ArgandLayerRasterOptions *o = &v->options.raster;
    if (!assigned.columns || !assigned.rows) return ARGAND_RESULT_OK;
    const ArgandLayerViewFrame frame = {.cells = assigned, .now = argand_paint_time(paint), .motion = argand_paint_motion(paint)};
    const ArgandLayerRasterOptions ro = {.cells = assigned, .layers = o->layers, .kept_layers = o->kept_layers, .depth_scale = o->depth_scale, .merge_depth = o->merge_depth, .sampling = o->sampling,
                                         .glyphs = o->glyphs ? o->glyphs : argand_paint_glyph_style(paint)};
    const ArgandAllocator *allocator = argand_allocator_arg(&v->allocator);
    ArgandLayerRaster *raster = NULL;
    ArgandCellLayer *cells = NULL;
    ArgandResult r = argand_layer_raster_create(allocator, &ro, &raster);
    if (!r) r = argand_layer_raster_clear(raster, v->options.background);
    if (!r && v->options.backdrop_count) {
        ArgandBackdropView view = v->options.backdrop_view;
        view.size = assigned;
        view.time = frame.now;
        view.target = raster;
        r = argand_backdrop_render(v->options.backdrop, v->options.backdrop_count, &view, NULL);
    }
    for (size_t i = 0; !r && i < v->options.draw_count; i++) r = v->options.draws[i].draw(v->options.draws[i].user, raster, &frame);
    if (!r) r = argand_cell_layer_create(allocator, assigned, &cells);
    if (!r) argand_cell_layer_follow(cells, ro.glyphs);
    for (int32_t y = 0; !r && y < (int32_t)assigned.rows; ++y)
        for (int32_t x = 0; !r && x < (int32_t)assigned.columns; ++x) {
            ArgandSampledCell cell;
            r = argand_layer_raster_cell_with(raster, (ArgandCellPoint){x, y}, v->options.resolve, v->options.resolve_user, &cell);
            if (!r) r = argand_cell_layer_set(cells, (ArgandCellPoint){x, y}, argand_cell_layer_sampled(&cell));
        }
    for (size_t i = 0; !r && i < v->options.paint_count; i++) r = v->options.paints[i].paint(v->options.paints[i].user, cells, &frame);
    if (!r) r = write_cells(paint, cells, v->options.skip_spaces);
    argand_cell_layer_destroy(cells);
    argand_layer_raster_destroy(raster);
    return r;
}

static const ArgandComponentOps layer_ops = {.measure = measure_layer, .layout = argand_control_leaf, .update = update_layer, .paint = paint_layer, .event = NULL, .dispose = dispose_layer};

ArgandResult argand_layer_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandLayerViewOptions *options,
                                     ArgandNodeId *out)
{
    ArgandResult r = argand_control_validate_mount(tree, parent, out);
    if (r != ARGAND_RESULT_OK) return r;
    tree->busy = true;
    LayerView *v = argand_heap_alloc(&tree->allocator, sizeof *v);
    r = v ? layer_copy(&tree->allocator, options, v) : ARGAND_RESULT_ALLOCATION_FAILED;
    tree->busy = false;
    if (r) { argand_heap_free(&tree->allocator, v); return r; }
    r = argand_tree_mount(tree, parent, &layer_ops, v, mount, out);
    if (r) dispose_layer(v);
    else argand_tree_describes(tree, *out, argand_reading_drawing);
    return r;
}

ArgandResult argand_layer_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandLayerViewOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    ArgandResult r = argand_control_lookup(tree, node, &layer_ops, &state);
    if (r) return r;
    LayerView *v = state, next;
    tree->busy = true;
    r = layer_copy(&v->allocator, options, &next);
    tree->busy = false;
    if (r) return r;
    layer_release(v);
    *v = next;
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}
