/* Paint views: leaves that run one paint capability over their cells. */
#include <argand/paint_view.h>
#include <argand/text_transition.h>
#include <argand/text_layout.h>

#include "controls_internal.h"
#include "heap_internal.h"
#include "links_internal.h"
#include "text_effect_internal.h"
#include "reading_internal.h"

#include <math.h>
#include <string.h>

/* ---- shared leaf plumbing ---- */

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

static ArgandResult mount_leaf(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandComponentOps *ops, void *state,
                               void (*dispose)(void *), ReadingDescribe describe, ArgandNodeId *out)
{
    const ArgandResult result = argand_tree_mount(tree, parent, ops, state, mount, out);
    if (result != ARGAND_RESULT_OK) dispose(state);
    else argand_tree_describes(tree, *out, describe);
    return result;
}

/* ---- text effect ---- */

typedef struct TextView {
    ArgandAllocator allocator;
    ArgandTextEffectViewOptions options;
    char *text;
    ArgandTextPaintSpan *spans;
    char *links;                /* The addresses of the text and its spans. */
    ArgandByteView *alphabet;
    char *alphabet_bytes;
    void *way;                  /* What the effect's path, lights, sparks and extras borrow. */
    bool over_known;            /* When nothing in it moves any more is known: over after its start. */
    ArgandTimeUs over;
} TextView;

static void text_release(TextView *v)
{
    argand_heap_free(&v->allocator, v->text);
    argand_heap_free(&v->allocator, v->spans);
    argand_heap_free(&v->allocator, v->links);
    argand_heap_free(&v->allocator, v->alphabet);
    argand_heap_free(&v->allocator, v->alphabet_bytes);
    argand_heap_free(&v->allocator, v->way);
}

static void dispose_text(void *value)
{
    TextView *v = value;
    const ArgandAllocator a = v->allocator;
    text_release(v);
    argand_heap_free(&a, v);
}

/* How long after its start nothing in it moves any more. */
static ArgandResult text_over(const TextView *v, ArgandTimeUs *out)
{
    const ArgandAllocator *allocator = argand_allocator_arg(&v->allocator);
    ArgandTextLayout *layout;
    ArgandResult r = argand_text_layout_create_borrowed(allocator, v->options.text, &v->options.layout, &layout);
    if (r) return r;
    r = argand_text_effect_measure(allocator, layout, &v->options.effect, out);
    argand_text_layout_destroy(layout);
    return r;
}

/* Copy everything the options borrow except callbacks and contexts. */
static ArgandResult text_copy(const ArgandAllocator *allocator, const ArgandTextEffectViewOptions *o, TextView *v)
{
    if ((!o->text.data && o->text.count) || (o->paint.count && !o->paint.spans) ||
        (o->effect.glyphs.count && !o->effect.glyphs.alphabet)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *v = (TextView){.allocator = *allocator, .options = *o};
    const ArgandResult way = argand_text_path_copy_(allocator, &v->options.effect, &v->way);
    if (way) return way;
    size_t bytes = 0;
    for (size_t i = 0; i < o->effect.glyphs.count; i++) {
        if (!o->effect.glyphs.alphabet[i].data && o->effect.glyphs.alphabet[i].count) { text_release(v); return ARGAND_RESULT_INVALID_ARGUMENT; }
        bytes += o->effect.glyphs.alphabet[i].count;
    }
    size_t link_bytes = o->paint.base.link.count;
    for (size_t i = 0; i <= o->paint.count; i++) {
        const ArgandByteView link = i ? o->paint.spans[i - 1].style.link : o->paint.base.link;
        if (link.count && !argand_link_valid(link)) { text_release(v); return ARGAND_RESULT_INVALID_ARGUMENT; }
        if (i) link_bytes += link.count;
    }
    v->text = argand_heap_alloc(allocator, o->text.count + 1);
    if (link_bytes) v->links = argand_heap_alloc(allocator, link_bytes);
    if (o->paint.count) v->spans = argand_heap_alloc(allocator, o->paint.count * sizeof *v->spans);
    if (o->effect.glyphs.count) {
        v->alphabet = argand_heap_alloc(allocator, o->effect.glyphs.count * sizeof *v->alphabet);
        v->alphabet_bytes = argand_heap_alloc(allocator, bytes + 1);
    }
    if (!v->text || (link_bytes && !v->links) || (o->paint.count && !v->spans) || (o->effect.glyphs.count && (!v->alphabet || !v->alphabet_bytes))) {
        text_release(v);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (o->text.count) memcpy(v->text, o->text.data, o->text.count);
    v->options.text = (ArgandByteView){v->text, o->text.count};
    if (o->paint.count) memcpy(v->spans, o->paint.spans, o->paint.count * sizeof *v->spans);
    v->options.paint.spans = v->spans;
    char *to = v->links;
    for (size_t i = 0; link_bytes && i <= o->paint.count; i++) {
        ArgandByteView *link = i ? &v->spans[i - 1].style.link : &v->options.paint.base.link;
        if (!link->count) continue;
        memcpy(to, link->data, link->count);
        link->data = to;
        to += link->count;
    }
    size_t at = 0;
    for (size_t i = 0; i < o->effect.glyphs.count; i++) {
        const ArgandByteView g = o->effect.glyphs.alphabet[i];
        if (g.count) memcpy(v->alphabet_bytes + at, g.data, g.count);
        v->alphabet[i] = (ArgandByteView){v->alphabet_bytes + at, g.count};
        at += g.count;
    }
    v->options.effect.glyphs.alphabet = v->alphabet;
    if (!v->options.layout.tab_stop) v->options.layout.tab_stop = 4;
    if (v->options.done_us) return ARGAND_RESULT_OK;
    /* Text that is given no end is drawn until its last cluster has settled, which for text without an effect is at once.
     * A transform of settled clusters can go on for ever; the stock transitions' leaves them as they are. What cannot be
     * prepared is refused when it is drawn. */
    const ArgandTextEffect *e = &v->options.effect;
    const bool endless = e->transform && e->transform_all &&
                         !(e->transform == argand_text_transition_transform &&
                           (!e->schedule_hook || e->schedule_hook == argand_text_transition_schedule));
    const ArgandResult r = text_over(v, &v->over);
    if (r == ARGAND_RESULT_ALLOCATION_FAILED) text_release(v);
    v->over_known = r == ARGAND_RESULT_OK && !endless;
    return r == ARGAND_RESULT_ALLOCATION_FAILED ? r : ARGAND_RESULT_OK;
}

static ArgandResult measure_text(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    return measure_leaf(((const TextView *)value)->options.preferred, context, bounds, out);
}

static ArgandResult update_text(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    const TextView *v = value;
    const ArgandTimeUs done = v->options.done_us, start = v->options.start_us;
    const ArgandTimeUs since = info.now > start ? info.now - start : 0;
    if (v->over_known && info.now < start) {
        /* It stands as it begins until then. */
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        if (v->over && info.motion == ARGAND_MOTION_FULL) reply->next = (ArgandDeadline){.scheduled = true, .at = start};
        return ARGAND_RESULT_OK;
    }
    const bool moves = v->over_known ? since < v->over : !done || since <= done;
    if (moves) cadence(info, v->options.frame_us ? v->options.frame_us : 16000, reply);
    else reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_text(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)assigned;
    const TextView *v = value;
    ArgandTextLayout *layout;
    ArgandResult r = argand_text_layout_create_borrowed(argand_allocator_arg(&v->allocator), v->options.text, &v->options.layout, &layout);
    if (r) return r;
    const ArgandTimeUs now = argand_paint_time(paint);
    ArgandTextPaintOptions options = v->options.paint;
    options.elapsed_us = now > v->options.start_us ? now - v->options.start_us : 0;
    options.motion = argand_paint_motion(paint);
    r = argand_paint_text_effect(paint, v->options.position, layout, &options, &v->options.effect);
    argand_text_layout_destroy(layout);
    return r;
}

static const ArgandComponentOps text_ops = {.measure = measure_text, .layout = argand_control_leaf, .update = update_text, .paint = paint_text, .event = NULL, .dispose = dispose_text};

/* What it says when nothing moves in it any more. */
static ArgandResult describe_text(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const TextView *v = value;
    const ArgandByteView link = v->options.paint.base.link;
    return argand_reading_say(context, &(ReadingPart){.role = link.count ? ARGAND_ROLE_LINK : ARGAND_ROLE_TEXT, .name = v->options.text, .value = link});
}

ArgandResult argand_text_effect_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                           const ArgandTextEffectViewOptions *options, ArgandNodeId *out)
{
    ArgandResult r = argand_control_validate_mount(tree, parent, out);
    if (r != ARGAND_RESULT_OK) return r;
    if (!options) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    TextView *v = argand_heap_alloc(&tree->allocator, sizeof *v);
    r = v ? text_copy(&tree->allocator, options, v) : ARGAND_RESULT_ALLOCATION_FAILED;
    tree->busy = false;
    if (r) { argand_heap_free(&tree->allocator, v); return r; }
    return mount_leaf(tree, parent, mount, &text_ops, v, dispose_text, describe_text, out);
}

ArgandResult argand_text_effect_view_ends_(const ArgandTree *tree, ArgandNodeId node, ArgandTimeUs *out)
{
    void *state;
    ArgandResult r = argand_control_lookup(tree, node, &text_ops, &state);
    if (r) return r;
    const TextView *v = state;
    ArgandTimeUs last;
    if ((r = text_over(v, &last))) return r;
    if (last > UINT64_MAX - v->options.start_us) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = v->options.start_us + last;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_effect_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandTextEffectViewOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    ArgandResult r = argand_control_lookup(tree, node, &text_ops, &state);
    if (r) return r;
    TextView *v = state, next;
    tree->busy = true;
    r = text_copy(&v->allocator, options, &next);
    tree->busy = false;
    if (r) return r;
    text_release(v);
    *v = next;
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

/* ---- shade ---- */

typedef struct ShadeView { ArgandAllocator allocator; ArgandShadeViewOptions options; } ShadeView;

static void dispose_shade(void *value)
{
    ShadeView *v = value;
    const ArgandAllocator a = v->allocator;
    argand_heap_free(&a, v);
}

static ArgandResult measure_shade(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    return measure_leaf(((const ShadeView *)value)->options.preferred, context, bounds, out);
}

static ArgandResult update_shade(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    cadence(info, ((const ShadeView *)value)->options.repaint_us, reply);
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_shade(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const ShadeView *v = value;
    const ArgandCellRect region = v->options.region.size.columns && v->options.region.size.rows ? v->options.region :
                              (ArgandCellRect){{0, 0}, assigned};
    if (v->options.shade) return argand_paint_shade(paint, region, v->options.shade, v->options.context);
    return argand_paint_shade(paint, region, argand_shade_subcells, (void *)&v->options.subcells);
}

static const ArgandComponentOps shade_ops = {.measure = measure_shade, .layout = argand_control_leaf, .update = update_shade, .paint = paint_shade, .event = NULL, .dispose = dispose_shade};

static bool shade_valid(const ArgandShadeViewOptions *o) { return o && (o->shade || o->subcells.sample); }

ArgandResult argand_shade_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandShadeViewOptions *options,
                                     ArgandNodeId *out)
{
    ArgandResult r = argand_control_validate_mount(tree, parent, out);
    if (r != ARGAND_RESULT_OK) return r;
    if (!shade_valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    ShadeView *v = argand_heap_alloc(&tree->allocator, sizeof *v);
    tree->busy = false;
    if (!v) return ARGAND_RESULT_ALLOCATION_FAILED;
    *v = (ShadeView){tree->allocator, *options};
    return mount_leaf(tree, parent, mount, &shade_ops, v, dispose_shade, argand_reading_drawing, out);
}

ArgandResult argand_shade_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandShadeViewOptions *options)
{
    if (!tree || !shade_valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    const ArgandResult r = argand_control_lookup(tree, node, &shade_ops, &state);
    if (r) return r;
    ArgandShadeViewOptions *now = &((ShadeView *)state)->options;
    const bool in_place = now->repaint_us == options->repaint_us && now->preferred.columns == options->preferred.columns &&
                          now->preferred.rows == options->preferred.rows;
    *now = *options;
    if (in_place) return argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_PAINT);
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

/* ---- panel meshes ---- */

typedef struct MeshView { ArgandAllocator allocator; ArgandMeshViewOptions options; ArgandPanelMesh *meshes; } MeshView;

static void dispose_mesh(void *value)
{
    MeshView *v = value;
    const ArgandAllocator a = v->allocator;
    argand_heap_free(&a, v->meshes);
    argand_heap_free(&a, v);
}

static ArgandResult measure_mesh(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    return measure_leaf(((const MeshView *)value)->options.preferred, context, bounds, out);
}

static ArgandResult update_mesh(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    cadence(info, ((const MeshView *)value)->options.repaint_us, reply);
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_mesh(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const MeshView *v = value;
    if (!v->options.count) return ARGAND_RESULT_OK;
    if (!v->options.depth) return argand_paint_project_meshes(paint, v->meshes, v->options.count, NULL);
    const size_t cells = (size_t)assigned.columns * assigned.rows;
    double *values = cells ? argand_heap_alloc(&v->allocator, cells * sizeof *values) : NULL;
    if (cells && !values) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < cells; i++) values[i] = INFINITY;
    ArgandMeshDepth depth = {.values = values, .count = cells, .tolerance = v->options.depth_tolerance};
    const ArgandResult r = argand_paint_project_meshes(paint, v->meshes, v->options.count, &depth);
    argand_heap_free(&v->allocator, values);
    return r;
}

static const ArgandComponentOps mesh_ops = {.measure = measure_mesh, .layout = argand_control_leaf, .update = update_mesh, .paint = paint_mesh, .event = NULL, .dispose = dispose_mesh};

static ArgandResult mesh_copy(const ArgandAllocator *allocator, const ArgandMeshViewOptions *o, MeshView *v)
{
    if (!o || (o->count && !o->meshes)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *v = (MeshView){*allocator, *o, NULL};
    if (o->count && !(v->meshes = argand_heap_alloc(allocator, o->count * sizeof *v->meshes))) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (o->count) memcpy(v->meshes, o->meshes, o->count * sizeof *v->meshes);
    v->options.meshes = v->meshes;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_mesh_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandMeshViewOptions *options,
                                    ArgandNodeId *out)
{
    ArgandResult r = argand_control_validate_mount(tree, parent, out);
    if (r != ARGAND_RESULT_OK) return r;
    tree->busy = true;
    MeshView *v = argand_heap_alloc(&tree->allocator, sizeof *v);
    r = v ? mesh_copy(&tree->allocator, options, v) : ARGAND_RESULT_ALLOCATION_FAILED;
    tree->busy = false;
    if (r) { argand_heap_free(&tree->allocator, v); return r; }
    return mount_leaf(tree, parent, mount, &mesh_ops, v, dispose_mesh, argand_reading_drawing, out);
}

ArgandResult argand_mesh_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandMeshViewOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    ArgandResult r = argand_control_lookup(tree, node, &mesh_ops, &state);
    if (r) return r;
    MeshView *v = state, next;
    tree->busy = true;
    r = mesh_copy(&v->allocator, options, &next);
    tree->busy = false;
    if (r) return r;
    argand_heap_free(&v->allocator, v->meshes);
    *v = next;
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}
