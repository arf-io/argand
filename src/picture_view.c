/* Pictures on the screen: painted as characters, and the component that plays a moving one. */
#include <argand/picture_view.h>

#include "canvas_internal.h"
#include "controls_internal.h"
#include "frame_internal.h"
#include "heap_internal.h"
#include "picture_internal.h"
#include "surface_internal.h"
#include "reading_internal.h"

#include <math.h>

/* ---- paint ---- */

/* The part of from .. from + size that lies in 0 .. most. */
static void overlap(int64_t from, uint32_t size, uint32_t most, int32_t *first, uint32_t *count)
{
    const int64_t begin = from > 0 ? from : 0, end = from + size < most ? from + size : most;
    *first = (int32_t)(begin < end ? begin : 0);
    *count = begin < end ? (uint32_t)(end - begin) : 0;
}

ArgandResult argand_surface_picture(const ArgandSurfaceView *view, ArgandCellRect bounds, ArgandPicture *picture, const ArgandPicturePaint *options,
                                    ArgandOwnerToken owner)
{
    const ArgandPicturePaint stock = {0}, *o = options ? options : &stock;
    if (!view || !view->frame || !picture || !argand_sampling_valid(o->sampling)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = argand_picture_look_validate(&o->look);
    if (result != ARGAND_RESULT_OK) return result;
    if (o->frame >= picture->frames) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!bounds.size.columns || !bounds.size.rows) return ARGAND_RESULT_OK;
    ArgandCellRect clip;
    result = argand_surface_clip(view, &clip);
    if (result != ARGAND_RESULT_OK) return result;
    if (bounds.size.columns > INT32_MAX || bounds.size.rows > INT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    /* What can be seen of the box, in the box's own cells. */
    ArgandCellRect seen;
    overlap((int64_t)clip.origin.x - view->bounds.origin.x - bounds.origin.x, clip.size.columns, bounds.size.columns, &seen.origin.x, &seen.size.columns);
    overlap((int64_t)clip.origin.y - view->bounds.origin.y - bounds.origin.y, clip.size.rows, bounds.size.rows, &seen.origin.y, &seen.size.rows);
    if (!seen.size.columns || !seen.size.rows) return ARGAND_RESULT_OK;
    const ArgandGlyphStyle style = argand_glyph_style_or(argand_glyph_style_or(view->frame->glyphs, o->sampling), ARGAND_GLYPHS_QUADRANT);
    const PictureFit *fit;
    result = argand_picture_fit(picture, o->frame, &o->look, bounds.size, argand_picture_cell(view->frame->cell_pixels), style, seen, &fit);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandFrame *frame = view->frame;
    uint16_t number = 0;
    if (!o->characters && bounds.size.columns <= UINT16_MAX && bounds.size.rows <= UINT16_MAX) {
        /* A tree does this for its frames when it has published. */
        if (frame->pictures == &frame->own_pictures && frame->pictures->used >= frame->pictures->sweep_at) {
            argand_frame_keep_pictures(frame);
            argand_pictures_sweep(frame->pictures);
        }
        const FramePicture shown = {.picture = picture, .look = o->look, .box = bounds.size, .cell = fit->shape, .frame = o->frame};
        result = argand_pictures_number(frame->pictures, &shown, &number);
        if (result != ARGAND_RESULT_OK) return result;
    }
    for (uint32_t row = 0; row < seen.size.rows; ++row) {
        const int64_t y = (int64_t)seen.origin.y + row;
        const PictureCell *cells = &fit->cells[(size_t)(y - fit->window.origin.y) * fit->window.size.columns];
        for (uint32_t column = 0; column < seen.size.columns; ++column) {
            const int64_t x = (int64_t)seen.origin.x + column;
            const PictureCell *cell = &cells[x - fit->window.origin.x];
            if (!cell->bytes && !cell->touches) continue;
            const ArgandCellPoint at = {(int32_t)(bounds.origin.x + x), (int32_t)(bounds.origin.y + y)};
            const PicturePart part = {.picture = number, .column = (uint16_t)x, .row = (uint16_t)y, .seen_through = !cell->covers, .faint = !cell->bytes};
            result = part.faint ? argand_surface_picture_trace(view, at, owner, &part)
                                : argand_surface_picture_cell(view, at, (ArgandByteView){cell->glyph, cell->bytes},
                                                              (ArgandCellStyle){.foreground = cell->ink, .background = cell->paper}, owner, &part);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_paint_picture(ArgandPaintContext *paint, ArgandCellRect bounds, ArgandPicture *picture, const ArgandPicturePaint *options)
{
    return paint ? argand_surface_picture(paint->surface, bounds, picture, options, paint->owner) : ARGAND_RESULT_INVALID_ARGUMENT;
}

bool argand_frame_picture(const ArgandFrame *frame, ArgandCellPoint at, ArgandPicturePlace *out)
{
    if (!frame || !out || at.x < 0 || at.y < 0 || (uint32_t)at.x >= frame->size.columns || (uint32_t)at.y >= frame->size.rows) return false;
    argand_frame_watch_read(frame);
    const FrameCell *cell = &frame->cells[argand_frame_index(frame, at)];
    const FramePicture *shown = argand_frame_picture_of(frame, cell);
    if (!shown) return false;
    *out = (ArgandPicturePlace){.picture = shown->picture, .frame = shown->frame, .look = shown->look, .box = shown->box, .cell = shown->cell,
                                .tile = {cell->tile_column, cell->tile_row}, .ground = cell->ground};
    return true;
}

/* ---- play ---- */

ArgandResult argand_picture_play(const ArgandPicture *picture, ArgandPicturePlay play, double speed, ArgandTimeUs elapsed, uint32_t *frame, ArgandTimeUs *remaining)
{
    if (!picture || play < ARGAND_PICTURE_PLAY_AS_FILE || play > ARGAND_PICTURE_PLAY_STILL || !(speed >= 0.0 && speed <= 1e6)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (speed == 0.0) speed = 1.0;
    uint32_t shown = 0;
    ArgandTimeUs left = 0;
    if (picture->frames > 1 && play != ARGAND_PICTURE_PLAY_STILL) {
        const double scaled = (double)elapsed * speed;
        ArgandTimeUs at = speed == 1.0 ? elapsed : scaled < 9e18 ? (ArgandTimeUs)scaled : (ArgandTimeUs)9e18;
        if (play == ARGAND_PICTURE_PLAY_FOREVER) at %= picture->duration;
        const ArgandResult result = argand_picture_frame_at(picture, at, &shown, &left);
        if (result != ARGAND_RESULT_OK) return result;
        if (play == ARGAND_PICTURE_PLAY_ONCE && at >= picture->duration) {
            shown = picture->frames - 1;
            left = 0;
        } else if (shown + 1 == picture->frames) {
            /* Whether the first frame follows is for `play` to say, not the file. */
            if (play == ARGAND_PICTURE_PLAY_ONCE) left = 0;
            else if (play == ARGAND_PICTURE_PLAY_FOREVER) left = picture->duration - at;
        }
        if (left && speed != 1.0) {
            const double real = ceil((double)left / speed);
            left = real < 1.0 ? 1 : real < 9e18 ? (ArgandTimeUs)real : 0;
        }
    }
    if (frame) *frame = shown;
    if (remaining) *remaining = left;
    return ARGAND_RESULT_OK;
}

/* ---- the component ---- */

typedef struct PictureView {
    ArgandAllocator allocator;
    ArgandPictureViewOptions options;
    uint32_t shown;                /* The frame the last update chose. */
} PictureView;

static void dispose_view(void *value)
{
    PictureView *v = value;
    const ArgandAllocator a = v->allocator;
    argand_picture_release(v->options.picture);
    argand_heap_free(&a, v);
}

static uint32_t frame_now(const PictureView *v, ArgandTimeUs now, ArgandMotionPolicy motion, ArgandTimeUs *remaining)
{
    const ArgandPictureViewOptions *o = &v->options;
    uint32_t frame = 0;
    *remaining = 0;
    if (o->play == ARGAND_PICTURE_PLAY_STILL) return o->paint.frame;
    if (!o->picture || motion != ARGAND_MOTION_FULL) return 0;
    (void)argand_picture_play(o->picture, o->play, o->speed, now > o->start_us ? now - o->start_us : 0, &frame, remaining);
    if (now < o->start_us && *remaining) *remaining = o->start_us - now <= UINT64_MAX - *remaining ? *remaining + (o->start_us - now) : 0;
    return frame;
}

static uint32_t cells_of(double size)
{
    enum { MOST = 1 << 20 };
    return size < 1.5 ? 1 : size >= MOST ? MOST : (uint32_t)(size + 0.5);
}

static ArgandResult measure_view(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    const PictureView *v = value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandCellSize size = v->options.preferred;
    if (v->options.picture && (!size.columns || !size.rows)) {
        const ArgandPictureCrop crop = v->options.paint.look.crop;
        const ArgandCellSize cell = argand_picture_cell(argand_measure_tree(context)->cell_pixels);
        const double across = v->options.picture->width * (crop.width > 0.0 ? crop.width : 1.0 - crop.x);
        const double down = v->options.picture->height * (crop.height > 0.0 ? crop.height : 1.0 - crop.y);
        const double rows_per_column = down / across * cell.columns / cell.rows, own = across / ARGAND_PICTURE_CELL_WIDTH;
        if (size.columns) size.rows = cells_of(size.columns * rows_per_column);
        else if (size.rows) size.columns = cells_of(size.rows / rows_per_column);
        else {
            size = (ArgandCellSize){cells_of(own), cells_of(own * rows_per_column)};
            if (bounds.columns.bounded && bounds.columns.max && size.columns > bounds.columns.max)
                size = (ArgandCellSize){bounds.columns.max, cells_of(bounds.columns.max * rows_per_column)};
            if (bounds.rows.bounded && bounds.rows.max && size.rows > bounds.rows.max) {
                const uint32_t columns = cells_of(bounds.rows.max / rows_per_column);
                size = (ArgandCellSize){columns < size.columns ? columns : size.columns, bounds.rows.max};
            }
        }
    }
    *out = argand_control_fit(size, bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult update_view(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    PictureView *v = value;
    ArgandTimeUs remaining;
    const uint32_t frame = frame_now(v, info.now, info.motion, &remaining);
    if (frame != v->shown) {
        v->shown = frame;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    if (remaining && remaining <= UINT64_MAX - info.now) reply->next = (ArgandDeadline){.scheduled = true, .at = info.now + remaining};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_view(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const PictureView *v = value;
    const ArgandPictureViewOptions *o = &v->options;
    const ArgandCellRect all = {{0, 0}, assigned};
    const ArgandResult result = o->background.alpha ? argand_paint_fill(paint, all, o->background) : ARGAND_RESULT_OK;
    if (result != ARGAND_RESULT_OK || !o->picture) return result;
    ArgandPicturePaint options = o->paint;
    /* A picture that stands still does not read the time, so that a later time alone does not paint it again. */
    if (o->play != ARGAND_PICTURE_PLAY_STILL) {
        ArgandTimeUs remaining;
        options.frame = o->picture->frames > 1 ? frame_now(v, argand_paint_time(paint), argand_paint_motion(paint), &remaining) : 0;
    }
    return argand_paint_picture(paint, all, o->picture, &options);
}

static const ArgandComponentOps view_ops = {.measure = measure_view, .layout = argand_control_leaf, .update = update_view, .paint = paint_view, .event = NULL, .dispose = dispose_view};

static ArgandResult view_valid(const ArgandPictureViewOptions *o)
{
    if (!o || !argand_sampling_valid(o->paint.sampling) || o->play < ARGAND_PICTURE_PLAY_AS_FILE || o->play > ARGAND_PICTURE_PLAY_STILL ||
        !(o->speed >= 0.0 && o->speed <= 1e6)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (o->picture && o->paint.frame >= o->picture->frames) return ARGAND_RESULT_OUT_OF_RANGE;
    return argand_picture_look_validate(&o->paint.look);
}

ArgandResult argand_picture_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandPictureViewOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    if (result == ARGAND_RESULT_OK) result = view_valid(options);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    PictureView *v = argand_heap_alloc(&tree->allocator, sizeof *v);
    tree->busy = false;
    if (!v) return ARGAND_RESULT_ALLOCATION_FAILED;
    *v = (PictureView){.allocator = tree->allocator, .options = *options, .shown = UINT32_MAX};
    argand_picture_retain(v->options.picture);
    result = argand_tree_mount(tree, parent, &view_ops, v, mount, out);
    if (result != ARGAND_RESULT_OK) dispose_view(v);
    else argand_tree_describes(tree, *out, argand_reading_drawing);
    return result;
}

ArgandResult argand_picture_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandPictureViewOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    ArgandResult result = argand_control_lookup(tree, node, &view_ops, &state);
    if (result == ARGAND_RESULT_OK) result = view_valid(options);
    if (result != ARGAND_RESULT_OK) return result;
    PictureView *v = state;
    argand_picture_retain(options->picture);
    argand_picture_release(v->options.picture);
    v->options = *options;
    v->shown = UINT32_MAX;
    tree->nodes[node.slot].updated = false; /* What stood still may play now: ask it again at the next tick. */
    argand_tree_dirty(tree, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}
