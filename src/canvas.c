#include "canvas_internal.h"
#include "allocator.h"
#include "blend_internal.h"
#include "line_raster.h"

#include <math.h>

struct ArgandCanvas {
    ArgandAllocator allocator;
    ArgandCellSize size;
    ArgandCanvasPixel *pixels;
    double *depth;                 /* One per sample once the plane exists. */
    bool has_depth;                /* Set by argand_canvas_depth_clear, also on an empty canvas. */
    ArgandRgba background;
    uint64_t writes;
};

ARGAND_DECLARE_ALIGNMENT(ArgandCanvas);
ARGAND_DECLARE_ALIGNMENT(ArgandCanvasPixel);
ARGAND_DECLARE_ALIGNMENT(double);

static size_t canvas_count(const ArgandCanvas *canvas)
{
    return (size_t)canvas->size.columns * canvas->size.rows;
}

ArgandResult argand_canvas_create(const ArgandAllocator *allocator, ArgandCellSize samples, ArgandCanvas **out)
{
    ArgandAllocator resolved;
    if (!out || !argand_allocator_get(allocator, &resolved)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t limit = (uint32_t)INT32_MAX + 1;
    if (samples.columns > limit || samples.rows > limit ||
        (samples.columns && samples.rows > (SIZE_MAX / sizeof(ArgandCanvasPixel)) / samples.columns))
        return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandCanvas *canvas = argand_allocate(&resolved, sizeof(*canvas), ARGAND_ALIGNMENT(ArgandCanvas));
    if (!canvas) return ARGAND_RESULT_ALLOCATION_FAILED;
    *canvas = (ArgandCanvas){.allocator = resolved, .size = samples};
    const size_t count = canvas_count(canvas);
    if (count) {
        canvas->pixels = argand_allocate(&resolved, count * sizeof(*canvas->pixels),
                                         ARGAND_ALIGNMENT(ArgandCanvasPixel));
        if (!canvas->pixels) {
            argand_canvas_destroy(canvas);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        for (size_t i = 0; i < count; ++i) canvas->pixels[i] = (ArgandCanvasPixel){0};
    }
    *out = canvas;
    return ARGAND_RESULT_OK;
}

void argand_canvas_destroy(ArgandCanvas *canvas)
{
    if (!canvas) return;
    const ArgandAllocator allocator = canvas->allocator;
    argand_release(&allocator, canvas->depth, canvas_count(canvas) * sizeof(*canvas->depth),
                   ARGAND_ALIGNMENT(double));
    argand_release(&allocator, canvas->pixels, canvas_count(canvas) * sizeof(*canvas->pixels),
                   ARGAND_ALIGNMENT(ArgandCanvasPixel));
    argand_release(&allocator, canvas, sizeof(*canvas), ARGAND_ALIGNMENT(ArgandCanvas));
}

ArgandCellSize argand_canvas_size(const ArgandCanvas *canvas)
{
    return canvas ? canvas->size : (ArgandCellSize){0};
}

ArgandResult argand_canvas_clear(ArgandCanvas *canvas, ArgandRgba background)
{
    if (!canvas) return ARGAND_RESULT_INVALID_ARGUMENT;
    canvas->background = background;
    const size_t count = canvas_count(canvas);
    for (size_t i = 0; i < count; ++i) canvas->pixels[i] = (ArgandCanvasPixel){.color = background};
    canvas->writes = 0;
    return ARGAND_RESULT_OK;
}

static bool on_canvas(const ArgandCanvas *canvas, int64_t x, int64_t y)
{
    return x >= 0 && x < canvas->size.columns && y >= 0 && y < canvas->size.rows;
}

static size_t pixel_index(const ArgandCanvas *canvas, int64_t x, int64_t y)
{
    return (size_t)y * canvas->size.columns + (size_t)x;
}

ArgandResult argand_canvas_pixel(const ArgandCanvas *canvas, ArgandCellPoint position, ArgandCanvasPixel *out)
{
    if (!canvas || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!on_canvas(canvas, position.x, position.y)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = canvas->pixels[pixel_index(canvas, position.x, position.y)];
    return ARGAND_RESULT_OK;
}

typedef struct CanvasDraw {
    ArgandCanvas *canvas;
    ArgandCanvasInk ink;
    bool check_only;
    ArgandLineRule line;
} CanvasDraw;

static ArgandResult draw_pixel(const CanvasDraw *draw, int64_t x, int64_t y)
{
    if (!on_canvas(draw->canvas, x, y)) return ARGAND_RESULT_OK;
    const size_t index = pixel_index(draw->canvas, x, y);
    ArgandCanvasPixel *pixel = &draw->canvas->pixels[index];
    ArgandCompositeOptions options;
    const ArgandCompositeOptions *spec = draw->ink.composite;
    if (spec && spec->blend == ARGAND_BLEND_DISSOLVE) {
        options = *spec;
        options.sample_index += (uint64_t)index;
        spec = &options;
    }
    ArgandRgba color;
    double source_weight, backdrop_weight;
    const ArgandResult result = argand_composite_pixel(pixel->color, draw->ink.color, spec, &color,
                                                       &source_weight, &backdrop_weight);
    if (result != ARGAND_RESULT_OK || draw->check_only) return result;
    const bool source = color.alpha && source_weight > 0.0;
    const bool backdrop = color.alpha && backdrop_weight > 0.0 && pixel->covered;
    const ArgandOwnerToken owner = source ? draw->ink.owner : backdrop ? pixel->owner : 0;
    *pixel = (ArgandCanvasPixel){.color = color, .owner = owner, .covered = source || backdrop, .stamp = ++draw->canvas->writes};
    return ARGAND_RESULT_OK;
}

static int64_t min_i64(int64_t a, int64_t b)
{
    return a < b ? a : b;
}

static int64_t max_i64(int64_t a, int64_t b)
{
    return a > b ? a : b;
}

static ArgandResult line_pixel(const void *context, int64_t x, int64_t y)
{
    return draw_pixel(context, x, y);
}

/* Error stepping from a, visiting only samples on the canvas. */
static ArgandResult bresenham(const CanvasDraw *draw, ArgandCellPoint a, ArgandCellPoint b)
{
    int64_t x = a.x, y = a.y;
    const int64_t dx = (int64_t)argand_line_magnitude((int64_t)b.x - a.x), sx = a.x < b.x ? 1 : -1;
    const int64_t dy = -(int64_t)argand_line_magnitude((int64_t)b.y - a.y), sy = a.y < b.y ? 1 : -1;
    int64_t error = dx + dy;
    for (;;) {
        const ArgandResult result = draw_pixel(draw, x, y);
        if (result != ARGAND_RESULT_OK || (x == b.x && y == b.y)) return result;
        const int64_t twice = 2 * error;
        if (twice >= dy) { error += dy; x += sx; }
        if (twice <= dx) { error += dx; y += sy; }
    }
}

static int outcode(int64_t x, int64_t y, int64_t right, int64_t bottom)
{
    return (x < 0 ? 1 : x > right ? 2 : 0) | (y < 0 ? 4 : y > bottom ? 8 : 0);
}

/* Cohen-Sutherland against the canvas, with truncated integer crossings. */
static ArgandResult cut_bresenham(const CanvasDraw *draw, ArgandCellPoint a, ArgandCellPoint b)
{
    const int64_t right = (int64_t)draw->canvas->size.columns - 1, bottom = (int64_t)draw->canvas->size.rows - 1;
    int64_t x0 = a.x, y0 = a.y, x1 = b.x, y1 = b.y;
    for (int pass = 0; pass < 8; ++pass) {
        const int first = outcode(x0, y0, right, bottom), second = outcode(x1, y1, right, bottom);
        if (!(first | second)) break;
        if (first & second) return ARGAND_RESULT_OK;
        const int out = first ? first : second;
        int64_t x, y;
        if (out & 8) { y = bottom; x = x0 + (x1 - x0) * (bottom - y0) / (y1 - y0); }
        else if (out & 4) { y = 0; x = x0 + (x1 - x0) * (0 - y0) / (y1 - y0); }
        else if (out & 2) { x = right; y = y0 + (y1 - y0) * (right - x0) / (x1 - x0); }
        else { x = 0; y = y0 + (y1 - y0) * (0 - x0) / (x1 - x0); }
        if (out == first) { x0 = x; y0 = y; } else { x1 = x; y1 = y; }
    }
    return bresenham(draw, (ArgandCellPoint){(int32_t)x0, (int32_t)y0}, (ArgandCellPoint){(int32_t)x1, (int32_t)y1});
}

static ArgandResult draw_line(const CanvasDraw *draw, ArgandCellPoint a, ArgandCellPoint b)
{
    if (draw->line == ARGAND_LINE_BRESENHAM) return bresenham(draw, a, b);
    if (draw->line == ARGAND_LINE_CUT_BRESENHAM) return cut_bresenham(draw, a, b);
    return argand_line_raster(a, b, (ArgandCellRect){{0,0}, draw->canvas->size}, line_pixel, draw);
}

static int edge(ArgandCellPoint a, ArgandCellPoint b, ArgandCellPoint p)
{
    const int64_t ax = (int64_t)b.x - a.x, ay = (int64_t)b.y - a.y;
    const int64_t bx = (int64_t)p.x - a.x, by = (int64_t)p.y - a.y;
    /* Each product fits in uint64_t. Compare signs and magnitudes without
     * subtracting products whose exact difference could exceed 64 bits. */
    const uint64_t first = argand_line_magnitude(ax) * argand_line_magnitude(by);
    const uint64_t second = argand_line_magnitude(ay) * argand_line_magnitude(bx);
    const bool first_negative = first && ((ax < 0) != (by < 0));
    const bool second_negative = second && ((ay < 0) != (bx < 0));
    if (first_negative != second_negative) return first_negative ? -1 : 1;
    if (first == second) return 0;
    return (first > second) != first_negative ? 1 : -1;
}

static bool point_before(ArgandCellPoint a, ArgandCellPoint b)
{
    return a.x < b.x || (a.x == b.x && a.y < b.y);
}

static ArgandResult draw_triangle(const CanvasDraw *draw, ArgandCellPoint a, ArgandCellPoint b, ArgandCellPoint c)
{
    const int winding = edge(a, b, c);
    if (!winding) {
        ArgandCellPoint start = point_before(a, b) ? a : b;
        ArgandCellPoint end = point_before(a, b) ? b : a;
        if (point_before(c, start)) start = c;
        if (point_before(end, c)) end = c;
        return draw_line(draw, start, end);
    }
    const int64_t x0 = max_i64(0, min_i64(a.x, min_i64(b.x, c.x)));
    const int64_t y0 = max_i64(0, min_i64(a.y, min_i64(b.y, c.y)));
    const int64_t x1 = min_i64((int64_t)draw->canvas->size.columns - 1, max_i64(a.x, max_i64(b.x, c.x)));
    const int64_t y1 = min_i64((int64_t)draw->canvas->size.rows - 1, max_i64(a.y, max_i64(b.y, c.y)));
    for (int64_t y = y0; y <= y1; ++y) {
        for (int64_t x = x0; x <= x1; ++x) {
            const ArgandCellPoint p = {(int32_t)x, (int32_t)y};
            if (winding * edge(a, b, p) < 0 || winding * edge(b, c, p) < 0 ||
                winding * edge(c, a, p) < 0) continue;
            const ArgandResult result = draw_pixel(draw, x, y);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_rectangle(const CanvasDraw *draw, ArgandCellRect rect, bool border)
{
    if (!rect.size.columns || !rect.size.rows) return ARGAND_RESULT_OK;
    const int64_t left = rect.origin.x, top = rect.origin.y;
    const int64_t right = left + rect.size.columns - 1, bottom = top + rect.size.rows - 1;
    const int64_t x0 = max_i64(0, left), x1 = min_i64((int64_t)draw->canvas->size.columns - 1, right);
    const int64_t y0 = max_i64(0, top), y1 = min_i64((int64_t)draw->canvas->size.rows - 1, bottom);
    if (x0 > x1) return ARGAND_RESULT_OK;
    for (int64_t y = y0; y <= y1; ++y) {
        if (border && y != top && y != bottom) {
            ArgandResult result = draw_pixel(draw, left, y);
            if (result != ARGAND_RESULT_OK) return result;
            if (right != left) {
                result = draw_pixel(draw, right, y);
                if (result != ARGAND_RESULT_OK) return result;
            }
        } else {
            for (int64_t x = x0; x <= x1; ++x) {
                const ArgandResult result = draw_pixel(draw, x, y);
                if (result != ARGAND_RESULT_OK) return result;
            }
        }
    }
    return ARGAND_RESULT_OK;
}

typedef enum ShapeKind { POINT, LINE, TRIANGLE, FILL, BORDER } ShapeKind;
typedef struct CanvasShape {
    ShapeKind kind;
    ArgandCellPoint a, b, c;
    ArgandCellRect rect;
    ArgandLineRule line;
} CanvasShape;

static ArgandResult render_shape(const CanvasDraw *draw, CanvasShape shape)
{
    switch (shape.kind) {
    case POINT: return draw_pixel(draw, shape.a.x, shape.a.y);
    case LINE: return draw_line(draw, shape.a, shape.b);
    case TRIANGLE: return draw_triangle(draw, shape.a, shape.b, shape.c);
    default: return draw_rectangle(draw, shape.rect, shape.kind == BORDER);
    }
}

static ArgandResult draw_shape(ArgandCanvas *canvas, CanvasShape shape, ArgandCanvasInk ink)
{
    if (!canvas || !argand_composite_options_valid(ink.composite) ||
        shape.line < ARGAND_LINE_ROUNDED || shape.line > ARGAND_LINE_CUT_BRESENHAM) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!canvas_count(canvas)) return ARGAND_RESULT_OK;
    CanvasDraw draw = {canvas, ink, false, shape.line};
    if (ink.composite && ink.composite->gamut == ARGAND_GAMUT_REJECT) {
        /* Rasterizers visit each sample at most once. Check fallible
         * conversion against the original state before mutating it. */
        draw.check_only = true;
        const ArgandResult result = render_shape(&draw, shape);
        if (result != ARGAND_RESULT_OK) return result;
        draw.check_only = false;
    }
    return render_shape(&draw, shape);
}

ArgandResult argand_canvas_point(ArgandCanvas *canvas, ArgandCellPoint point, ArgandCanvasInk ink)
{
    return draw_shape(canvas, (CanvasShape){.kind = POINT, .a = point}, ink);
}

ArgandResult argand_canvas_line(ArgandCanvas *canvas, ArgandCellPoint a, ArgandCellPoint b, ArgandCanvasInk ink)
{
    return draw_shape(canvas, (CanvasShape){.kind = LINE, .a = a, .b = b}, ink);
}

ArgandResult argand_canvas_line_with(ArgandCanvas *canvas, ArgandCellPoint a, ArgandCellPoint b, ArgandCanvasInk ink, ArgandLineRule rule)
{
    return draw_shape(canvas, (CanvasShape){.kind = LINE, .a = a, .b = b, .line = rule}, ink);
}

ArgandResult argand_canvas_triangle(ArgandCanvas *canvas, ArgandCellPoint a, ArgandCellPoint b, ArgandCellPoint c,
                             ArgandCanvasInk ink)
{
    return draw_shape(canvas, (CanvasShape){.kind = TRIANGLE, .a = a, .b = b, .c = c}, ink);
}

ArgandResult argand_canvas_fill(ArgandCanvas *canvas, ArgandCellRect rect, ArgandCanvasInk ink)
{
    return draw_shape(canvas, (CanvasShape){.kind = FILL, .rect = rect}, ink);
}

ArgandResult argand_canvas_border(ArgandCanvas *canvas, ArgandCellRect rect, ArgandCanvasInk ink)
{
    return draw_shape(canvas, (CanvasShape){.kind = BORDER, .rect = rect}, ink);
}

ArgandResult argand_canvas_depth_clear(ArgandCanvas *canvas, double depth)
{
    if (!canvas || !isfinite(depth)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t count = canvas_count(canvas);
    if (!canvas->depth && count) {
        canvas->depth = argand_allocate(&canvas->allocator, count * sizeof(*canvas->depth),
                                        ARGAND_ALIGNMENT(double));
        if (!canvas->depth) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    for (size_t i = 0; i < count; ++i) canvas->depth[i] = depth;
    canvas->has_depth = true;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_canvas_depth(const ArgandCanvas *canvas, ArgandCellPoint sample, double *out)
{
    if (!canvas || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!canvas->has_depth) return ARGAND_RESULT_WRONG_PHASE;
    if (!on_canvas(canvas, sample.x, sample.y)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = canvas->depth[pixel_index(canvas, sample.x, sample.y)];
    return ARGAND_RESULT_OK;
}

static bool depth_passes(ArgandDepthCompare compare, double depth, double stored)
{
    switch (compare) {
    case ARGAND_DEPTH_LESS: return depth < stored;
    case ARGAND_DEPTH_LESS_EQUAL: return depth <= stored;
    case ARGAND_DEPTH_GREATER: return depth > stored;
    case ARGAND_DEPTH_GREATER_EQUAL: return depth >= stored;
    case ARGAND_DEPTH_ALWAYS: return true;
    }
    return false;
}

ArgandResult argand_canvas_fragment(ArgandCanvas *canvas, const ArgandDepthRule *rule, ArgandCanvasFragment fragment,
                                    bool *drawn)
{
    static const ArgandDepthRule stock = {0};
    if (!rule) rule = &stock;
    if (!canvas || !isfinite(fragment.depth) || rule->compare < ARGAND_DEPTH_LESS ||
        rule->compare > ARGAND_DEPTH_ALWAYS ||
        !argand_mix_rules_valid(&(ArgandMixRules){.rounding = rule->mix}) ||
        (rule->opacity_scale && fragment.opacity > rule->opacity_scale))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!canvas->has_depth) return ARGAND_RESULT_WRONG_PHASE;
    if (drawn) *drawn = false;
    const uint32_t scale = rule->opacity_scale;
    if (!on_canvas(canvas, fragment.sample.x, fragment.sample.y) || (scale && !fragment.opacity))
        return ARGAND_RESULT_OK;
    const size_t index = pixel_index(canvas, fragment.sample.x, fragment.sample.y);
    ArgandCanvasPixel *pixel = &canvas->pixels[index];
    if (!depth_passes(rule->compare, fragment.depth, canvas->depth[index])) return ARGAND_RESULT_OK;
    ArgandRgba color;
    if (rule->blend) {
        const ArgandFragmentBlend blend = {.sample = fragment.sample, .backdrop = pixel->color, .source = fragment.ink.color,
            .depth = fragment.depth, .stored_depth = canvas->depth[index], .opacity = fragment.opacity, .opacity_scale = scale};
        const ArgandResult result = rule->blend(rule->user, &blend, &color);
        if (result != ARGAND_RESULT_OK) return result;
    } else if (rule->mix == ARGAND_MIX_ROUND_STOCK) {
        ArgandRgba source = fragment.ink.color;
        if (scale) source.alpha = (uint8_t)(((uint64_t)source.alpha * fragment.opacity + scale / 2) / scale);
        ArgandCompositeOptions options;
        const ArgandCompositeOptions *spec = fragment.ink.composite;
        if (spec && spec->blend == ARGAND_BLEND_DISSOLVE) {
            options = *spec;
            options.sample_index += (uint64_t)index;
            spec = &options;
        }
        double source_weight, backdrop_weight;
        const ArgandResult result = argand_composite_pixel(pixel->color, source, spec, &color,
                                                           &source_weight, &backdrop_weight);
        if (result != ARGAND_RESULT_OK) return result;
    } else {
        const ArgandMixRules mix = {.rounding = rule->mix, .scale = scale ? scale : 1};
        color = argand_rgba_mix(pixel->color, fragment.ink.color, scale ? fragment.opacity : 1, &mix);
    }
    *pixel = (ArgandCanvasPixel){.color = color, .owner = fragment.ink.owner, .covered = true, .stamp = ++canvas->writes};
    if (!scale || fragment.opacity >= rule->write_threshold) canvas->depth[index] = fragment.depth;
    if (drawn) *drawn = true;
    return ARGAND_RESULT_OK;
}

static bool render_valid(ArgandCanvasRender options)
{
    return argand_sampling_valid(options.sample.mode) && options.sample.average >= ARGAND_AVERAGE_LINEAR &&
           options.sample.average <= ARGAND_AVERAGE_NEWEST && options.coverage >= ARGAND_COVERAGE_GEOMETRIC &&
           options.coverage <= ARGAND_COVERAGE_CONTRAST;
}

static bool same_color(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

static ArgandResult tile_cell(const ArgandCanvas *canvas, int64_t x, int64_t y, ArgandCanvasRender options,
                              ArgandSampledCell *out)
{
    ArgandCellSamples samples;
    for (unsigned i = 0; i < 8; ++i) {
        const int64_t px = 2 * x + i % 2, py = 4 * y + i / 2;
        samples.background[i] = canvas->background;
        samples.pixels[i] = on_canvas(canvas, px, py) ?
            canvas->pixels[pixel_index(canvas, px, py)] : (ArgandCanvasPixel){.color = canvas->background};
        if (options.coverage == ARGAND_COVERAGE_CONTRAST && samples.pixels[i].covered &&
            same_color(samples.pixels[i].color, canvas->background)) samples.pixels[i].covered = false;
    }
    return argand_cell_sample_with(&samples, options.sample, out);
}

ArgandResult argand_canvas_cell(const ArgandCanvas *canvas, ArgandCellPoint cell, ArgandCanvasRender options,
                                ArgandSampledCell *out)
{
    if (!canvas || !out || !render_valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (cell.x < 0 || cell.y < 0 || (uint32_t)cell.x >= (canvas->size.columns + 1) / 2 ||
        (uint32_t)cell.y >= (canvas->size.rows + 3) / 4) return ARGAND_RESULT_OUT_OF_RANGE;
    return tile_cell(canvas, cell.x, cell.y, options, out);
}

ArgandResult argand_canvas_render_with(const ArgandCanvas *canvas, ArgandCanvasRender options,
                                const ArgandAllocator *allocator, ArgandFrame **out)
{
    if (!canvas || !out || !render_valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellSize size = {(canvas->size.columns + 1) / 2, (canvas->size.rows + 3) / 4};
    ArgandFrame *frame;
    ArgandResult result = argand_frame_create(allocator, size, &frame);
    if (result != ARGAND_RESULT_OK) return result;
    for (uint32_t y = 0; size.columns && y < size.rows; ++y) {
        for (uint32_t x = 0; x < size.columns; ++x) {
            ArgandSampledCell cell;
            result = tile_cell(canvas, x, y, options, &cell);
            if (result == ARGAND_RESULT_OK)
                result = argand_frame_write_sampled_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &cell);
            if (result != ARGAND_RESULT_OK) {
                argand_frame_destroy(frame);
                return result;
            }
        }
    }
    *out = frame;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_canvas_render(const ArgandCanvas *canvas, ArgandSamplingMode mode,
                           const ArgandAllocator *allocator, ArgandFrame **out)
{
    return argand_canvas_render_with(canvas, (ArgandCanvasRender){.sample = {.mode = mode, .average = ARGAND_AVERAGE_LINEAR}, .coverage = ARGAND_COVERAGE_GEOMETRIC},
                                     allocator, out);
}
