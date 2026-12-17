/* A custom component: a vertical level gauge.
 *
 * It measures, paints a half-block fill coloured by height from its state,
 * takes keys and a press, emits a typed intent for a user action, eases a
 * change on caller time with explicit deadlines, settles under reduced
 * motion, exposes its state as typed properties and frees what it owns in
 * dispose. Every SDK call it makes is public. */
#include "level.h"

#include <argand/canvas.h>
#include <argand/color.h>
#include <argand/text_layout.h>
#include <argand/animation.h>

#include <stdlib.h>
#include <string.h>

enum { LEVEL_FRAME_US = 16000, LEVEL_IDLE_US = 100000, LEVEL_EASE_US = 300000 };
static const ArgandRgba stock_ink = {0x69, 0xa9, 0xa5, 255}, stock_empty = {0x19, 0x1a, 0x2a, 255};

typedef struct Caption { char *bytes; size_t size; ArgandTextLayout *layout; } Caption;

typedef struct Level {
    double shown, to, aim, from;   /* drawn value, target, target of the running ease, its start value */
    ArgandTimeUs start, ease_us;
    bool running, focused;
    ArgandMotionPolicy motion;     /* as of the last update */
    ArgandRgba ink, empty;
    Caption caption;
    ArgandTree *tree;
    ArgandNodeId node;
} Level;

/* ---- the caption: laid out once, outside paint, by the SDK's text layout ---- */

static void caption_free(Caption *caption)
{
    if (caption->layout) argand_text_layout_destroy(caption->layout);
    free(caption->bytes);
    *caption = (Caption){NULL, 0, NULL};
}

static ArgandResult caption_make(ArgandByteView text, Caption *out)
{
    Caption caption = {NULL, 0, NULL};
    if (text.count) {
        const ArgandTextLayoutOptions options = {.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .tab_stop = 4};
        if (!text.data) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (!(caption.bytes = malloc(text.count))) return ARGAND_RESULT_ALLOCATION_FAILED;
        memcpy(caption.bytes, text.data, text.count);
        caption.size = text.count;
        const ArgandResult result = argand_text_layout_create_borrowed(NULL, (ArgandByteView){caption.bytes, caption.size},
                                                                       &options, &caption.layout);
        if (result != ARGAND_RESULT_OK) { caption_free(&caption); return result; }
    }
    *out = caption;
    return ARGAND_RESULT_OK;
}

static uint32_t caption_rows(const Level *level, uint32_t rows) { return level->caption.layout && rows > 1 ? 1 : 0; }

/* ---- the five callbacks and update ---- */

static uint32_t fit(uint32_t want, ArgandExtentRange range)
{
    if (range.bounded && want > range.max) want = range.max;
    return want < range.min ? range.min : want;
}

static ArgandResult level_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    const Level *level = state;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;  /* a leaf */
    const ArgandCellSize text = level->caption.layout ? argand_text_layout_size(level->caption.layout) : (ArgandCellSize){0, 0};
    *out = (ArgandCellSize){fit(text.columns > 4 ? text.columns : 4, limits.columns), fit(text.rows ? 9 : 8, limits.rows)};
    return ARGAND_RESULT_OK;
}

static ArgandResult level_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)assigned;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

/* Time comes from the caller. The drawn value is a function of the time an
 * ease started and the time now, so it is the same however often the host
 * ticks. A user action starts its ease at the event's time; a programmatic
 * write starts at the first update that sees it. While easing the gauge asks
 * for a tick every frame. */
static ArgandResult level_update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Level *level = state;
    level->motion = info.motion;
    if (info.motion == ARGAND_MOTION_REDUCED) {       /* settle and stop asking for ticks */
        if (level->shown != level->to) reply->invalidate = ARGAND_INVALIDATE_PAINT;
        level->shown = level->aim = level->to;
        level->running = false;
        return ARGAND_RESULT_OK;
    }
    if (level->to != level->aim) {
        level->from = level->shown;
        level->aim = level->to;
        level->start = info.now;
        level->running = true;
    }
    if (level->running) {
        const ArgandTimeUs elapsed = info.now > level->start ? info.now - level->start : 0;
        const double progress = (double)elapsed / (double)level->ease_us;
        double eased = 1.0;
        if (progress < 1.0 && argand_ease(ARGAND_EASE_OUT, progress, &eased) != ARGAND_OK) return ARGAND_RESULT_OUT_OF_RANGE;
        level->shown = progress < 1.0 ? level->from + (level->to - level->from) * eased : level->to;
        level->running = progress < 1.0;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    /* At this commit nothing outside update can re-arm a deadline once it is
     * cleared, so at rest the gauge keeps a slow one to notice a new target. */
    const ArgandTimeUs wait = level->running ? LEVEL_FRAME_US : LEVEL_IDLE_US;
    if (wait <= UINT64_MAX - info.now) reply->next = (ArgandDeadline){true, info.now + wait};
    return ARGAND_RESULT_OK;
}

static ArgandRgba fill_colour(ArgandRgba empty, ArgandRgba ink, double height)
{
    const ArgandColorInterpolation oklab = {ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, ARGAND_HUE_SHORTER, ARGAND_ALPHA_STRAIGHT};
    ArgandColor mixed;
    ArgandRgba out = ink;
    if (argand_color_mix(argand_color_from_rgba(empty), argand_color_from_rgba(ink), 0.45 + 0.55 * height, oklab, &mixed) == ARGAND_RESULT_OK)
        (void)argand_color_to_rgba(mixed, ARGAND_GAMUT_CLIP, &out);
    return out;
}

/* Paint reads state and draws; it changes nothing. Each cell is a 2 x 4
 * tile of samples reduced to a half block by the SDK. */
static ArgandResult level_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Level *level = state;
    const ArgandRgba ink = level->ink.alpha ? level->ink : stock_ink, empty = level->empty.alpha ? level->empty : stock_empty;
    const uint32_t rows = size.rows - caption_rows(level, size.rows);
    const double samples = (double)rows * 4.0;
    const uint32_t filled = (uint32_t)(level->shown * samples + 0.5);
    const ArgandSampleOptions sampling = {ARGAND_GLYPHS_HALF_BLOCK, ARGAND_AVERAGE_LINEAR};
    for (uint32_t y = 0; y < rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            ArgandCellSamples tile;
            for (unsigned i = 0; i < 8; ++i) {
                const uint32_t height = (rows - 1 - y) * 4 + (3 - i / 2);   /* sample rows from the bottom */
                const bool lit = height < filled;
                tile.pixels[i] = (ArgandCanvasPixel){lit ? fill_colour(empty, ink, (height + 0.5) / samples) : empty, 0, lit, 0};
                tile.background[i] = empty;
            }
            ArgandSampledCell cell;
            const ArgandCellPoint at = {(int32_t)x, (int32_t)y};
            ArgandResult result = argand_cell_sample_with(&tile, sampling, &cell);
            if (result == ARGAND_RESULT_OK)
                result = cell.glyph_size ? argand_paint_glyph(paint, at, (ArgandByteView){cell.glyph, cell.glyph_size}, 1, cell.style)
                                         : argand_paint_fill(paint, (ArgandCellRect){at, {1, 1}}, cell.style.background);
            if (result != ARGAND_RESULT_OK) return result;
        }
    if (!caption_rows(level, size.rows)) return ARGAND_RESULT_OK;
    /* Clusters and their column counts come from the layout: wide glyphs and
     * combining marks are the SDK's business, not this loop's. */
    const ArgandTextLayout *layout = level->caption.layout;
    const ArgandCellSize text = argand_text_layout_size(layout);
    const int32_t left = text.columns < size.columns ? (int32_t)((size.columns - text.columns) / 2) : 0;
    const ArgandCellStyle style = {level->focused ? ink : fill_colour(empty, ink, 0.1), {0, 0, 0, 0}};
    for (size_t i = 0; i < argand_text_layout_cluster_count(layout); ++i) {
        ArgandClusterView cluster;
        ArgandResult result = argand_text_layout_cluster(layout, i, &cluster);
        if (result == ARGAND_RESULT_OK && cluster.position.y == 0)
            result = argand_paint_glyph(paint, (ArgandCellPoint){left + cluster.position.x, (int32_t)rows}, cluster.glyph,
                                        (uint8_t)cluster.columns, style);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult level_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Level *level = state;
    double next = level->to;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_FOCUS_GAIN || event->kind == ARGAND_EVENT_FOCUS_LOSS) {
        level->focused = event->kind == ARGAND_EVENT_FOCUS_GAIN;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return ARGAND_RESULT_OK;
    }
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE) {
        switch (event->data.key.key) {
        case ARGAND_KEY_UP: case ARGAND_KEY_RIGHT: next += 0.1; break;
        case ARGAND_KEY_DOWN: case ARGAND_KEY_LEFT: next -= 0.1; break;
        case ARGAND_KEY_HOME: next = 0.0; break;
        case ARGAND_KEY_END: next = 1.0; break;
        default: return ARGAND_RESULT_OK;             /* not ours: it bubbles on */
        }
    } else if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        ArgandCellPoint at;
        ArgandNodeGeometry geometry;                   /* the committed size, from the tree */
        if (!argand_event_local_position(context, &at) || argand_tree_geometry(level->tree, level->node, &geometry) != ARGAND_RESULT_OK)
            return ARGAND_RESULT_OK;
        const uint32_t rows = geometry.bounds.size.rows - caption_rows(level, geometry.bounds.size.rows);
        if (at.y < 0 || (uint32_t)at.y >= rows) return ARGAND_RESULT_OK;
        next = (double)(rows - (uint32_t)at.y) / (double)rows;
        reply->focus = true;
    } else {
        return ARGAND_RESULT_OK;
    }
    next = next < 0.0 ? 0.0 : next > 1.0 ? 1.0 : (double)(long)(next * 1000.0 + 0.5) / 1000.0;
    reply->consume = true;
    if (next == level->to) return ARGAND_RESULT_OK;
    /* Stage the intent before changing anything: if it cannot be reserved
     * the callback fails and the gauge is as it was. */
    const ArgandIntentField field = {LEVEL_FIELD_VALUE, {.kind = ARGAND_VALUE_REAL, .as.real = next}};
    const ArgandResult result = argand_event_emit_fields(context, LEVEL_INTENT, &field, 1);
    if (result != ARGAND_RESULT_OK) return result;
    level->to = level->aim = next;
    if (level->motion == ARGAND_MOTION_REDUCED) {
        level->shown = next;
    } else {                                           /* the ease starts when the user acted */
        level->from = level->shown;
        level->start = event->at;
        level->running = true;
    }
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static void level_dispose(void *state)
{
    Level *level = state;
    caption_free(&level->caption);
    free(level);
}

/* ---- typed properties: how bindings, styles, scenes and snapshots reach the state ---- */

static ArgandResult read_value(const void *state, ArgandValue *out)
{
    *out = (ArgandValue){.kind = ARGAND_VALUE_REAL, .as.real = ((const Level *)state)->to};
    return ARGAND_RESULT_OK;
}

static ArgandResult check_value(const void *state, ArgandValue value, void **prepared)
{
    (void)state;
    *prepared = NULL;
    return value.as.real >= 0.0 && value.as.real <= 1.0 ? ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

static void write_value(void *state, ArgandValue value, void *prepared, bool commit)
{
    Level *level = state;
    (void)prepared;
    if (!commit) return;
    level->to = value.as.real;                        /* programmatic: no intent */
    if (level->motion == ARGAND_MOTION_REDUCED) level->shown = level->to;
}

static ArgandResult read_ink(const void *state, ArgandValue *out)
{
    *out = (ArgandValue){.kind = ARGAND_VALUE_RGBA, .as.rgba = ((const Level *)state)->ink};
    return ARGAND_RESULT_OK;
}

static void write_ink(void *state, ArgandValue value, void *prepared, bool commit)
{
    (void)prepared;
    if (commit) ((Level *)state)->ink = value.as.rgba;
}

static ArgandResult read_empty(const void *state, ArgandValue *out)
{
    *out = (ArgandValue){.kind = ARGAND_VALUE_RGBA, .as.rgba = ((const Level *)state)->empty};
    return ARGAND_RESULT_OK;
}

static void write_empty(void *state, ArgandValue value, void *prepared, bool commit)
{
    (void)prepared;
    if (commit) ((Level *)state)->empty = value.as.rgba;
}

static ArgandResult read_caption(const void *state, ArgandValue *out)
{
    const Level *level = state;
    *out = (ArgandValue){.kind = ARGAND_VALUE_TEXT, .as.text = {level->caption.bytes, level->caption.size}};
    return ARGAND_RESULT_OK;
}

/* Fallible work (copying, laying out) happens in prepare and leaves the
 * gauge untouched; finish only swaps or discards. */
static ArgandResult prepare_caption(const void *state, ArgandValue value, void **prepared)
{
    (void)state;
    Caption *caption = malloc(sizeof *caption);
    if (!caption) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandResult result = caption_make(value.as.text, caption);
    if (result != ARGAND_RESULT_OK) { free(caption); return result; }
    *prepared = caption;
    return ARGAND_RESULT_OK;
}

static void finish_caption(void *state, ArgandValue value, void *prepared, bool commit)
{
    Level *level = state;
    Caption *caption = prepared;
    (void)value;
    if (commit) {
        caption_free(&level->caption);
        level->caption = *caption;
    } else {
        caption_free(caption);
    }
    free(caption);
}

static const ArgandPropertyDescriptor level_properties[] = {
    {ARGAND_PROPERTY_TEXT, ARGAND_VALUE_TEXT, ARGAND_INVALIDATE_LAYOUT, read_caption, prepare_caption, finish_caption},
    {ARGAND_PROPERTY_VALUE, ARGAND_VALUE_REAL, ARGAND_INVALIDATE_PAINT, read_value, check_value, write_value},
    {ARGAND_PROPERTY_FOREGROUND, ARGAND_VALUE_RGBA, ARGAND_INVALIDATE_PAINT, read_ink, NULL, write_ink},
    {ARGAND_PROPERTY_BACKGROUND, ARGAND_VALUE_RGBA, ARGAND_INVALIDATE_PAINT, read_empty, NULL, write_empty},
};

ArgandResult level_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const LevelOptions *options, ArgandNodeId *out)
{
    static const ArgandComponentOps ops = {.measure = level_measure, .layout = level_layout, .update = level_update,
                                           .paint = level_paint, .event = level_event, .dispose = level_dispose};
    const LevelOptions stock = {0};
    if (!options) options = &stock;
    if (!tree || !out || !(options->value >= 0.0 && options->value <= 1.0)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Level *level = calloc(1, sizeof *level);
    if (!level) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandResult result = caption_make(options->caption, &level->caption);
    if (result != ARGAND_RESULT_OK) { free(level); return result; }
    level->shown = level->to = level->aim = options->value;
    level->ink = options->ink;
    level->empty = options->empty;
    level->ease_us = options->ease_us ? options->ease_us : LEVEL_EASE_US;
    level->motion = ARGAND_MOTION_FULL;
    level->tree = tree;
    ArgandNodeId node;
    result = argand_tree_mount(tree, parent, &ops, level, mount, &node);
    if (result != ARGAND_RESULT_OK) {                 /* a failed mount leaves the state with us */
        level_dispose(level);
        return result;
    }
    level->node = node;
    /* The tree owns the state now; undoing the mount means removing the node, which disposes it. */
    result = argand_tree_define_properties(tree, node, level_properties, sizeof level_properties / sizeof *level_properties);
    if (result != ARGAND_RESULT_OK) {
        (void)argand_tree_remove(tree, node);
        return result;
    }
    *out = node;
    return ARGAND_RESULT_OK;
}
