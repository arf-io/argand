#include "cell_fit_internal.h"
#include "frame_internal.h"
#include "canvas_internal.h"
#include "camera_rig_internal.h"
#include "allocator.h"

#include "backdrop_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "argand_math.h"

#define STOCK_CELL 10.0
#define STOCK_RADIUS 100.0

/* ---- Projection and stock stars -------------------------------------------- */

ArgandResult argand_backdrop_project(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera, ArgandVec3 world,
                                     bool *visible, double *x, double *y, double *depth)
{
    (void)user;
    if (!view || !camera || !visible || !x || !y || !depth) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandVec3 r, u, f;
    argand_camera_basis(camera, view->math, &r, &u, &f);
    const ArgandVec3 d = v_sub(world, camera->position);
    const double z = v_dot(d, f);
    *visible = false;
    if (!(z >= view->near_depth && z <= view->far_depth)) return ARGAND_RESULT_OK;
    const double half = view->fov_degrees / 2;
    const double tangent = view->math ? argand_camera_sin(view->math, half) / argand_camera_cos(view->math, half) :
                                        argand_tan(view->fov_degrees * ARGAND_CAMERA_PI / 360);
    const double focal = view->size.columns / (2 * tangent);
    *x = view->size.columns / 2.0 + v_dot(d, r) * focal / z;
    *y = view->size.rows / 2.0 - v_dot(d, u) * (focal / 2) / z;
    *depth = z;
    *visible = isfinite(*x) && isfinite(*y);
    return ARGAND_RESULT_OK;
}

static uint32_t mix32(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
static double unit(uint32_t seed, uint32_t index) { return mix32(seed ^ ((index + 1u) * 0x9e3779b1u)) / 4294967296.0; }

ArgandResult argand_star_hash(void *user, const ArgandBackdropView *view, int32_t cx, int32_t cy, int32_t cz, uint32_t index,
                              ArgandStar *out)
{
    (void)view;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t seed = mix32((user ? ((const ArgandStarHash *)user)->seed : 0) ^ (uint32_t)cx * 73856093u ^
                                (uint32_t)cy * 19349663u ^ (uint32_t)cz * 83492791u);
    *out = (ArgandStar){.position = {unit(seed, index * 6), unit(seed, index * 6 + 1), unit(seed, index * 6 + 2)}, .previous = {0, 0, 0}, .has_previous = false,
                        .luminance = unit(seed, index * 6 + 3), .hue = unit(seed, index * 6 + 4), .phase = unit(seed, index * 6 + 5), .seed = seed};
    return ARGAND_RESULT_OK;
}

static bool share(double v) { return v >= 0 && v <= 1; }

static double wrap_unit(double v)
{
    if (!isfinite(v)) return 0;
    v -= floor(v);
    return v < 1 ? v : 0;
}

static bool twinkles(const ArgandTwinkle *t)
{
    return t->shape != ARGAND_TWINKLE_NONE && (t->period_us || t->period_range_us);
}

static const ArgandRgba PALE = {235, 235, 245, 255};

static ArgandRgba pick(const ArgandRgba *palette, size_t count, double at, ArgandRgba fallback)
{
    if (!count) return fallback;
    size_t i = (size_t)(wrap_unit(at) * (double)count);
    return palette[i < count ? i : count - 1];
}

static bool style_valid(const ArgandStarStyle *s)
{
    return (s->palette || !s->palette_count) && share(s->alpha) && share(s->trail_alpha) && argand_twinkle_valid(&s->twinkle) &&
           (!s->glyph || (s->glyph >= 32 && s->glyph <= 0x10ffff)) &&
           (!s->glyphs[0] || (s->glyphs[0] >= 32 && s->glyphs[0] <= 0x10ffff)) &&
           (!s->glyphs[1] || (s->glyphs[1] >= 32 && s->glyphs[1] <= 0x10ffff)) &&
           (!s->glyphs[2] || (s->glyphs[2] >= 32 && s->glyphs[2] <= 0x10ffff));
}

static ArgandResult stock_look(const ArgandStarfield *layer, const ArgandStar *star, double distance, ArgandStarLook *out, ArgandStarMark *marks)
{
    const ArgandStarStyle *style = &layer->style;
    const double reach = layer->radius > 0 ? layer->radius : STOCK_RADIUS;
    const double light = (1 - distance / reach) * (.35 + .65 * star->luminance);
    double alpha = light;
    if (style->alpha) alpha *= style->alpha;
    *out = (ArgandStarLook){.color = pick(style->palette, style->palette_count, star->hue, style->color.alpha ? style->color : PALE),
                            .mark_count = alpha > 0, .trail_alpha = style->trail_alpha * (style->trail_by_light ? (light > 0 ? light : 0) : 1)};
    uint32_t glyph = style->glyph ? style->glyph : 0xb7;
    static const double steps[3] = {.45, .62, .8};
    for (int i = 0; i < 3; ++i)
        if (light >= steps[i] && style->glyphs[i]) glyph = style->glyphs[i];
    marks[0] = (ArgandStarMark){.alpha = alpha, .scalar = layer->output == ARGAND_STARS_DOTS ? 0 : glyph};
    return ARGAND_RESULT_OK;
}

/* The style's twinkle on a look, stock or custom. */
static void twinkle_look(const ArgandStarfield *layer, const ArgandBackdropView *view, const ArgandStar *star, ArgandStarLook *look,
                         ArgandStarMark *marks)
{
    const ArgandStarStyle *style = &layer->style;
    if (!twinkles(&style->twinkle)) return;
    const double variation = mix32((uint32_t)(wrap_unit(star->phase) * 4294967295.0) ^ star->seed * 0x9e3779b1u) / 4294967296.0;
    double rise;
    const double level = argand_twinkle_level(&style->twinkle, view->time, star->phase, variation, &rise);
    for (size_t i = 0; i < look->mark_count; ++i) marks[i].alpha *= level;
    look->trail_alpha *= level;
    if (style->peak.alpha) look->color = argand_rgba_mix(look->color, style->peak, rise, NULL);
}

/* ---- Sample stage: field samples, then star fragments in a layer raster ------- */

typedef struct Stage {
    uint32_t width, height;
    ArgandRgba *base;              /* Field or scene samples beneath any fragment. */
    ArgandLayerRaster *raster;     /* Dot starfields; NULL when there are none. */
    ArgandGlyphStyle sampling;
    ArgandSampleAverage average;
    const ArgandBackdropField *field;
    const ArgandCanvas *scene;
    ArgandCanvasRender encode;
    bool fields;                   /* A SAMPLES field replaced the scene's samples. */
    ArgandGlyphStyle glyphs;
} Stage;

ARGAND_DECLARE_ALIGNMENT(ArgandRgba);
ARGAND_DECLARE_ALIGNMENT(ArgandByteView);
ARGAND_DECLARE_ALIGNMENT(ArgandCellStyle);
ARGAND_DECLARE_ALIGNMENT(ArgandStarMark);

/* The sampler's average of the selected samples, through argand_cell_sample_with. */
static ArgandResult mean(const ArgandCanvasPixel pixels[8], unsigned selected, ArgandSampleAverage average, ArgandRgba *out)
{
    ArgandCellSamples part = {0};
    for (unsigned k = 0; k < 8; ++k) {
        part.pixels[k] = pixels[k];
        if (!(selected & (1u << k))) part.pixels[k].color.alpha = 0;
        part.pixels[k].covered = false;
    }
    ArgandSampledCell cell;
    const ArgandResult result = argand_cell_sample_with(&part, (ArgandSampleOptions){.mode = ARGAND_GLYPHS_CELL, .average = average}, &cell);
    if (result != ARGAND_RESULT_OK) return result;
    *out = cell.style.background;
    out->alpha = 255;
    return ARGAND_RESULT_OK;
}

static ArgandResult contrast_cell(const Stage *s, ArgandGlyphStyle sampling, const ArgandCellSamples *samples, bool *done, ArgandSampledCell *cell)
{
    *done = false;
    const ArgandBackdropField *f = s->field;
    if (!f || !f->contrast || (sampling != ARGAND_GLYPHS_BRAILLE && sampling != ARGAND_GLYPHS_HYBRID)) return ARGAND_RESULT_OK;
    ArgandRgba pixels[8];
    for (unsigned k = 0; k < 8; ++k) pixels[k] = samples->pixels[k].color;
    unsigned dots = 0;
    if (f->contrast(f->user, pixels, &dots) != ARGAND_RESULT_OK || dots > 255) return ARGAND_RESULT_CALLBACK_FAILED;
    if (!dots) {
        if (sampling == ARGAND_GLYPHS_HYBRID) return ARGAND_RESULT_OK;
        *cell = (ArgandSampledCell){.glyph = " ", .glyph_size = 1, .style = {.foreground = {0}, .background = {0}}, .owner = 0};
        *done = true;
        return mean(samples->pixels, 255, s->average, &cell->style.background);
    }
    static const unsigned bits[8] = {1, 8, 2, 16, 4, 32, 64, 128};
    unsigned braille = 0;
    for (unsigned k = 0; k < 8; ++k) if (dots & (1u << k)) braille |= bits[k];
    const uint32_t scalar = 0x2800 + braille;
    *cell = (ArgandSampledCell){.glyph = {(char)(0xe0 | (scalar >> 12)), (char)(0x80 | ((scalar >> 6) & 63)), (char)(0x80 | (scalar & 63)), 0},
                                .glyph_size = 3, .style = {.foreground = {0}, .background = {0}}, .owner = 0};
    *done = true;
    ArgandResult r = mean(samples->pixels, dots, s->average, &cell->style.foreground);
    if (r == ARGAND_RESULT_OK && dots != 255) r = mean(samples->pixels, 255 ^ dots, s->average, &cell->style.background);
    return r;
}

/* A cell a star owns resolves through the layer raster; any other cell
 * through the scene's own encoding, the field's contrast rule or the sampler. */
static ArgandResult encode_cells(const Stage *s, ArgandFrame *frame)
{
    const uint32_t columns = s->width / 2, rows = s->height / 4;
    const bool contrast = s->field && s->field->contrast;
    const ArgandGlyphStyle sampling = argand_glyph_style_or(s->glyphs, s->sampling);
    ArgandCanvasRender encode = s->encode;
    encode.sample = argand_styled_sample(s->glyphs, encode.sample);
    bool remembered = false;
    ArgandRgba remembered_color = {0};
    ArgandSampledCell remembered_cell = {0};
    for (uint32_t y = 0; y < rows; ++y) for (uint32_t x = 0; x < columns; ++x) {
        const ArgandCellPoint at = {(int32_t)x, (int32_t)y};
        ArgandSampledCell cell = {0};
        ArgandResult result = ARGAND_RESULT_OK;
        if (s->raster) result = argand_layer_raster_cell(s->raster, at, &cell);
        if (result == ARGAND_RESULT_OK && !cell.owner) {
            if (s->scene && !s->fields) result = argand_canvas_cell(s->scene, at, encode, &cell);
            else {
                ArgandCellSamples samples;
                bool uniform = true;
                for (unsigned k = 0; k < 8; ++k) {
                    const size_t index = (size_t)(y * 4 + k / 2) * s->width + x * 2 + k % 2;
                    samples.pixels[k] = (ArgandCanvasPixel){.color = s->base[index]};
                    samples.background[k] = s->base[index];
                    uniform = uniform && !memcmp(&s->base[index], &samples.background[0], sizeof(ArgandRgba));
                }
                /* A cell of one color (a sky's whole background, most of a field)
                 * reduces as the previous such cell did: the reduction reads the
                 * samples alone. A contrast callback sees every cell itself. */
                const bool reuse = uniform && remembered && !contrast &&
                                   !memcmp(&remembered_color, &samples.background[0], sizeof(ArgandRgba));
                if (reuse) cell = remembered_cell;
                else {
                    bool done = false;
                    result = contrast_cell(s, sampling, &samples, &done, &cell);
                    if (result == ARGAND_RESULT_OK && !done)
                        result = argand_cell_sample_with(&samples, (ArgandSampleOptions){.mode = sampling, .average = s->average}, &cell);
                    if (result == ARGAND_RESULT_OK && uniform && !contrast) {
                        remembered = true;
                        remembered_color = samples.background[0];
                        remembered_cell = cell;
                    }
                }
            }
        }
        if (result == ARGAND_RESULT_OK)
            result = argand_frame_set_glyph(frame, at, (ArgandByteView){cell.glyph, cell.glyph_size}, 1, cell.style, 0);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

/* ---- Layers ----------------------------------------------------------------- */

/* A field's grid: zero (AS_DRAWN) is SAMPLES. */
static ArgandGlyphStyle grid_of(const ArgandBackdropField *f) { return argand_glyph_style_or(f->grid, ARGAND_GLYPHS_SAMPLES); }

static bool field_valid(const ArgandBackdropField *f)
{
    const ArgandGlyphStyle grid = grid_of(f);
    return (grid == ARGAND_GLYPHS_SAMPLES || grid == ARGAND_GLYPHS_HALF_BLOCK || grid == ARGAND_GLYPHS_HALF_COLUMNS || grid == ARGAND_GLYPHS_CELL ||
            grid == ARGAND_GLYPHS_DITHER) &&
           (grid != ARGAND_GLYPHS_DITHER || f->threshold) && argand_sampling_valid(f->sampling) && argand_average_valid(f->average);
}

static bool paint_valid(ArgandMixRules r)
{
    return argand_mix_rules_valid(&r);
}

static bool stars_valid(const ArgandStarfield *s)
{
    if (s->source < ARGAND_STARS_LATTICE || s->source > ARGAND_STARS_LIST || s->output < ARGAND_STARS_GLYPHS ||
        s->output > ARGAND_STARS_DOTS || !isfinite(s->trail_limit) || s->trail_limit < 0 || !paint_valid(s->paint) ||
        !style_valid(&s->style) || !isfinite(s->drift.velocity.x) || !isfinite(s->drift.velocity.y) ||
        !isfinite(s->drift.velocity.z) || !isfinite(s->drift.wrap) || s->drift.wrap < 0 ||
        s->tag.role < ARGAND_LAYER_FILL || s->tag.role > ARGAND_LAYER_BLADE || !argand_sampling_valid(s->tag.sampling)) return false;
    if (s->source == ARGAND_STARS_LIST) return s->count <= 1000000;
    return isfinite(s->cell_size) && s->cell_size >= 0 && isfinite(s->radius) && s->radius >= 0 &&
           s->per_cell <= 4096 && (s->cull == ARGAND_STARS_SPHERE || s->cull == ARGAND_STARS_CUBE) &&
           s->radius / (s->cell_size ? s->cell_size : STOCK_CELL) < 4096;
}

static bool sample_stage(const ArgandBackdropLayer *l)
{
    return (l->kind == ARGAND_BACKDROP_LAYER_FIELD && grid_of(&l->field) == ARGAND_GLYPHS_SAMPLES) ||
           (l->kind == ARGAND_BACKDROP_LAYER_STARS && l->stars.output == ARGAND_STARS_DOTS);
}

static ArgandResult field_scalar(const ArgandBackdropField *f, const ArgandBackdropView *view, ArgandBackdropSample at, double *out)
{
    if (!f->scalar) { *out = 0; return ARGAND_RESULT_OK; }
    return f->scalar(f->user, view, at, out);
}
static ArgandResult field_rgba(const ArgandBackdropField *f, const ArgandBackdropView *view, double value, ArgandRgba *out)
{
    if (!f->color) { *out = view->background; return ARGAND_RESULT_OK; }
    return f->color(f->user, view, value, out);
}

static ArgandResult run_field_samples(const ArgandBackdropField *f, const ArgandBackdropView *view, Stage *s)
{
    for (uint32_t y = 0; y < s->height; ++y) for (uint32_t x = 0; x < s->width; ++x) {
        double value;
        ArgandRgba color;
        const ArgandBackdropSample at = {.x = x * .5, .y = y * .25, .width = .5, .height = .25};
        if (field_scalar(f, view, at, &value) != ARGAND_RESULT_OK || !isfinite(value) ||
            field_rgba(f, view, value, &color) != ARGAND_RESULT_OK) return ARGAND_RESULT_CALLBACK_FAILED;
        s->base[(size_t)y * s->width + x] = color;
        if (s->raster && argand_layer_raster_background(s->raster, (ArgandCellPoint){(int32_t)x, (int32_t)y}, color) != ARGAND_RESULT_OK)
            return ARGAND_RESULT_CALLBACK_FAILED;
    }
    s->sampling = f->sampling;
    s->average = f->average;
    s->field = f;
    s->fields = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult field_color(const ArgandBackdropField *f, const ArgandBackdropView *view, ArgandBackdropSample at, ArgandRgba *out,
                                double *scalar)
{
    double value;
    if (field_scalar(f, view, at, &value) != ARGAND_RESULT_OK || !isfinite(value)) return ARGAND_RESULT_CALLBACK_FAILED;
    if (scalar) *scalar = value;
    if (out && field_rgba(f, view, value, out) != ARGAND_RESULT_OK) return ARGAND_RESULT_CALLBACK_FAILED;
    return ARGAND_RESULT_OK;
}

static ArgandResult run_field_cells(const ArgandBackdropField *f, const ArgandBackdropView *view, ArgandCellLayer *cells)
{
    static const unsigned bits[8] = {1, 8, 2, 16, 4, 32, 64, 128};
    for (uint32_t y = 0; y < view->size.rows; ++y) for (uint32_t x = 0; x < view->size.columns; ++x) {
        ArgandDrawnCell c = {.scalar = ' ', .foreground = {0}, .background = {0}};
        ArgandResult r = ARGAND_RESULT_OK;
        if (view->raster.glyphs != ARGAND_GLYPHS_AS_DRAWN && !(view->raster.glyphs == ARGAND_GLYPHS_BRAILLE && grid_of(f) == ARGAND_GLYPHS_DITHER)) {
            ArgandCellSamples samples = {0};
            for (unsigned k = 0; k < 8 && r == ARGAND_RESULT_OK; ++k)
                r = field_color(f, view, (ArgandBackdropSample){.x = x + (k % 2) * .5, .y = y + (k / 2) * .25, .width = .5, .height = .25}, &samples.pixels[k].color, NULL);
            ArgandSampledCell cell;
            if (r == ARGAND_RESULT_OK)
                r = argand_cell_sample_with(&samples, (ArgandSampleOptions){.mode = argand_glyph_style_or(view->raster.glyphs, ARGAND_GLYPHS_CELL), .average = ARGAND_AVERAGE_LINEAR}, &cell);
            if (r == ARGAND_RESULT_OK) c = argand_cell_layer_sampled(&cell);
        } else if (grid_of(f) == ARGAND_GLYPHS_HALF_BLOCK || grid_of(f) == ARGAND_GLYPHS_HALF_COLUMNS) {
            const bool vertical = grid_of(f) == ARGAND_GLYPHS_HALF_COLUMNS;
            c.scalar = vertical ? 0x258c : 0x2580;
            const ArgandBackdropSample a = {.x = x, .y = y, .width = vertical ? .5 : 1, .height = vertical ? 1 : .5};
            const ArgandBackdropSample b = {.x = vertical ? x + .5 : x, .y = vertical ? y : y + .5, .width = a.width, .height = a.height};
            r = field_color(f, view, a, &c.foreground, NULL);
            if (r == ARGAND_RESULT_OK) r = field_color(f, view, b, &c.background, NULL);
        } else if (grid_of(f) == ARGAND_GLYPHS_CELL) {
            r = field_color(f, view, (ArgandBackdropSample){.x = x, .y = y, .width = 1, .height = 1}, &c.background, NULL);
            c.foreground = c.background;
        } else {
            unsigned mask = 0;
            for (unsigned k = 0; k < 8 && r == ARGAND_RESULT_OK; ++k) {
                double value, threshold;
                r = field_color(f, view, (ArgandBackdropSample){.x = x + (k % 2) * .5, .y = y + (k / 2) * .25, .width = .5, .height = .25}, NULL, &value);
                if (r == ARGAND_RESULT_OK && f->threshold(f->user, (int32_t)x, (int32_t)y, k, &threshold) != ARGAND_RESULT_OK)
                    r = ARGAND_RESULT_CALLBACK_FAILED;
                if (r == ARGAND_RESULT_OK && value - floor(value) > threshold) mask |= bits[k];
            }
            c.scalar = 0x2800 + mask;
            if (r == ARGAND_RESULT_OK) r = field_color(f, view, (ArgandBackdropSample){.x = x, .y = y, .width = 1, .height = 1}, &c.foreground, NULL);
            c.background = f->background;
        }
        if (r == ARGAND_RESULT_OK) r = argand_cell_layer_set(cells, (ArgandCellPoint){(int32_t)x, (int32_t)y}, c);
        if (r != ARGAND_RESULT_OK) return r;
    }
    return ARGAND_RESULT_OK;
}

/* ---- A sky as one picture, for ARGAND_GLYPHS_SHAPES ------------------------------ */

enum { ACROSS = 4, DOWN = 8, SQUARES = 2,       /* Points a cell each way, and squares of a field, one above the other. */
       GENTLE = 40 };                           /* Squares no further apart than this have no edge between them. */

/* Fields are worked out once for each square half of a cell and run smoothly from one middle to the next. Only the cells
 * a star is in are kept as points. */
typedef struct Picture {
    uint32_t columns, rows;        /* Cells. */
    ArgandRgba *field;             /* Two squares a cell: columns across, rows * 2 down. */
    uint32_t *starred;             /* For each cell, where its points are, plus one; 0 has no star. */
    ArgandRgba *points;
    size_t count, capacity;        /* Cells with points, and room for. */
    const ArgandAllocator *heap;
} Picture;
ARGAND_DECLARE_ALIGNMENT(uint32_t);

static ArgandRgba field_square(const Picture *p, int64_t x, int64_t y)
{
    x = x < 0 ? 0 : x >= p->columns ? p->columns - 1 : x;
    y = y < 0 ? 0 : y >= (int64_t)p->rows * SQUARES ? (int64_t)p->rows * SQUARES - 1 : y;
    return p->field[(size_t)y * p->columns + (size_t)x];
}

typedef struct Around { ArgandRgba at[4][3]; } Around;  /* The squares of a cell, and those round it. */

/* The most that they differ in any channel. */
static int around(const Picture *p, uint32_t x, uint32_t y, Around *out)
{
    uint8_t low[4] = {255, 255, 255, 255}, high[4] = {0};
    for (int i = 0; i < 4; ++i) for (int k = 0; k < 3; ++k) {
        const ArgandRgba c = out->at[i][k] = field_square(p, (int64_t)x + k - 1, (int64_t)y * SQUARES + i - 1);
        const uint8_t v[4] = {c.red, c.green, c.blue, c.alpha};
        for (int n = 0; n < 4; ++n) { if (v[n] < low[n]) low[n] = v[n]; if (v[n] > high[n]) high[n] = v[n]; }
    }
    int most = 0;
    for (int n = 0; n < 4; ++n) if (high[n] - low[n] > most) most = high[n] - low[n];
    return most;
}

static ArgandRgba share_of(ArgandRgba a, ArgandRgba b, int eighths)
{
#define SHARE(channel) (uint8_t)((a.channel * (8 - eighths) + b.channel * eighths + 4) / 8)
    return (ArgandRgba){SHARE(red), SHARE(green), SHARE(blue), SHARE(alpha)};
#undef SHARE
}
static int apart(ArgandRgba a, ArgandRgba b) { return abs(a.red - b.red) + abs(a.green - b.green) + abs(a.blue - b.blue) + abs(a.alpha - b.alpha); }
/* One step of a channel is nothing an eye can see. */
static bool alike(ArgandRgba a, ArgandRgba b) { return abs(a.red - b.red) < 2 && abs(a.green - b.green) < 2 && abs(a.blue - b.blue) < 2 && abs(a.alpha - b.alpha) < 2; }

/* A cell of a gentle slope: the halves that differ more, one above the other or side by side. */
static ArgandByteView slope(const Around *f, ArgandCellStyle *style)
{
    const ArgandRgba top = f->at[1][1], bottom = f->at[2][1], middle = share_of(top, bottom, 4);
    const ArgandRgba left = share_of(middle, share_of(f->at[1][0], f->at[2][0], 4), 2), right = share_of(middle, share_of(f->at[1][2], f->at[2][2], 4), 2);
    const int down = apart(top, bottom), across = apart(left, right);
    if (alike(top, bottom) && alike(left, right)) {
        *style = (ArgandCellStyle){.foreground = middle, .background = middle};
        return (ArgandByteView){" ", 1};
    }
    *style = down >= across ? (ArgandCellStyle){.foreground = top, .background = bottom} : (ArgandCellStyle){.foreground = left, .background = right};
    return down >= across ? (ArgandByteView){"\xe2\x96\x80", 3} : (ArgandByteView){"\xe2\x96\x8c", 3};
}

/* The points of a cell from the field. */
static void field_points(const Picture *p, uint32_t x, uint32_t y, ArgandRgba out[ACROSS * DOWN])
{
    Around f;
    if (!around(p, x, y, &f)) {
        for (unsigned k = 0; k < ACROSS * DOWN; ++k) out[k] = f.at[0][0];
        return;
    }
    /* Eighths of a square, from the middle of one to the middle of the next. */
    for (unsigned row = 0; row < DOWN; ++row) {
        const unsigned v = 2 * row + 5, i = v / 8, b = v % 8;       /* (row + .5) / 4 + .5 squares from the middle of the one above */
        for (unsigned column = 0; column < ACROSS; ++column) {
            const unsigned u = 2 * column + 5, k = u / 8, a = u % 8;
            const ArgandRgba *n = &f.at[i][k], *m = &f.at[i + 1][k];
            const unsigned w0 = (8 - a) * (8 - b), w1 = a * (8 - b), w2 = (8 - a) * b, w3 = a * b;
#define RUN(channel) (uint8_t)((n[0].channel * w0 + n[1].channel * w1 + m[0].channel * w2 + m[1].channel * w3 + 32) / 64)
            out[row * ACROSS + column] = (ArgandRgba){RUN(red), RUN(green), RUN(blue), RUN(alpha)};
#undef RUN
        }
    }
}

/* One point of a star's light, over what is there. */
static ArgandResult light_point(Picture *p, int64_t x, int64_t y, ArgandRgba color, double alpha)
{
    if (x < 0 || y < 0 || x >= (int64_t)p->columns * ACROSS || y >= (int64_t)p->rows * DOWN || !(alpha > 0)) return ARGAND_RESULT_OK;
    uint32_t *const starred = &p->starred[(size_t)(y / DOWN) * p->columns + (size_t)(x / ACROSS)];
    if (!*starred) {
        if (p->count == p->capacity) {
            const size_t each = ACROSS * DOWN * sizeof(ArgandRgba), capacity = p->capacity ? p->capacity * 2 : 256;
            ArgandRgba *const room = argand_allocate(p->heap, capacity * each, ARGAND_ALIGNMENT(ArgandRgba));
            if (!room) return ARGAND_RESULT_ALLOCATION_FAILED;
            if (p->count) memcpy(room, p->points, p->count * each);
            argand_release(p->heap, p->points, p->capacity * each, ARGAND_ALIGNMENT(ArgandRgba));
            p->points = room;
            p->capacity = capacity;
        }
        ArgandRgba *const points = p->points + p->count * ACROSS * DOWN;
        field_points(p, (uint32_t)(x / ACROSS), (uint32_t)(y / DOWN), points);
        *starred = (uint32_t)++p->count;
    }
    ArgandRgba *const at = p->points + (size_t)(*starred - 1) * ACROSS * DOWN + (size_t)(y % DOWN) * ACROSS + (size_t)(x % ACROSS);
    const int share = (int)((alpha < 1 ? alpha : 1) * color.alpha + .5);
#define OVER(channel) (uint8_t)(at->channel + (share * (color.channel - at->channel) + (color.channel > at->channel ? 127 : -127)) / 255)
    *at = (ArgandRgba){OVER(red), OVER(green), OVER(blue), at->alpha > share ? at->alpha : (uint8_t)share};
#undef OVER
    return ARGAND_RESULT_OK;
}

/* From the star's head back to where it was, weaker as it goes. */
static ArgandResult light_streak(Picture *p, double x, double y, double px, double py, ArgandRgba color, double alpha)
{
    const double dx = px - x, dy = py - y, length = fmax(fabs(dx), fabs(dy));
    const double most = 4.0 * (p->columns * ACROSS + p->rows * DOWN);
    if (!(length < most)) return ARGAND_RESULT_OK;
    const int steps = (int)ceil(length);
    for (int i = steps; i > 0; --i) {
        const double t = (double)i / steps;
        const ArgandResult r = light_point(p, (int64_t)floor(x + dx * t), (int64_t)floor(y + dy * t), color, alpha * (1 - .75 * t));
        if (r != ARGAND_RESULT_OK) return r;
    }
    return ARGAND_RESULT_OK;
}

/* A star is two points by two: one dot of braille, if it lies on the dots. */
static ArgandResult light_star(Picture *p, double x, double y, ArgandRgba color, double alpha)
{
    const int64_t left = (int64_t)floor(x / 2) * 2, top = (int64_t)floor(y / 2) * 2;
    for (int k = 0; k < 4; ++k) {
        const ArgandResult r = light_point(p, left + k % 2, top + k / 2, color, alpha);
        if (r != ARGAND_RESULT_OK) return r;
    }
    return ARGAND_RESULT_OK;
}

/* A cell has two colors. What is much weaker than the brightest light in it would only make its ground paler, as a box
 * round the star: the field is put back there, and the rest is one light. */
static void one_light(const Picture *p, uint32_t x, uint32_t y, ArgandRgba points[ACROSS * DOWN])
{
    ArgandRgba field[ACROSS * DOWN];
    int gain[ACROSS * DOWN], most = 0;
    unsigned sum[3] = {0}, lit = 0;
    field_points(p, x, y, field);
    for (unsigned k = 0; k < ACROSS * DOWN; ++k) {
        gain[k] = abs(points[k].red - field[k].red) + abs(points[k].green - field[k].green) + abs(points[k].blue - field[k].blue);
        if (gain[k] > most) most = gain[k];
    }
    /* No more points than argand_cell_shapes draws as dots: two lights that meet would be a block. */
    int share = 2;
    for (; share < 5; ++share) {
        unsigned over = 0;
        for (unsigned k = 0; k < ACROSS * DOWN; ++k) over += gain[k] * 5 >= most * share;
        if (over <= 8) break;
    }
    for (unsigned k = 0; k < ACROSS * DOWN; ++k) {
        if (gain[k] * 5 < most * share || most < 12) { points[k] = field[k]; gain[k] = 0; continue; }
        sum[0] += points[k].red;
        sum[1] += points[k].green;
        sum[2] += points[k].blue;
        ++lit;
    }
    for (unsigned k = 0; k < ACROSS * DOWN; ++k)
        if (gain[k]) points[k] = (ArgandRgba){(uint8_t)(sum[0] / lit), (uint8_t)(sum[1] / lit), (uint8_t)(sum[2] / lit), points[k].alpha};
}

typedef struct StarRun {
    const ArgandStarfield *layer;
    const ArgandBackdropView *view;
    ArgandCellLayer *cells;
    ArgandLayerRaster *raster;
    ArgandLayerTag tag;
    Picture *picture;              /* In place of both. */
    const SeenLights *mirror;      /* In place of all three: every star about the camera, by its direction. */
    ArgandStarMark *marks;         /* The looks' storage, capacity marks. */
    size_t capacity;
} StarRun;

static ArgandResult project(const StarRun *run, const ArgandCameraPose *camera, ArgandVec3 world, bool *visible, double *x,
                            double *y, double *depth)
{
    const ArgandStarfield *l = run->layer;
    const ArgandResult r = l->project ? l->project(l->user, run->view, camera, world, visible, x, y, depth) :
                                    argand_backdrop_project(NULL, run->view, camera, world, visible, x, y, depth);
    if (r != ARGAND_RESULT_OK) return ARGAND_RESULT_CALLBACK_FAILED;
    if (!l->project && l->output == ARGAND_STARS_DOTS && *visible) {
        *x *= 2;
        *y *= 4;
    }
    if (*visible && !(isfinite(*x) && isfinite(*y) && isfinite(*depth) && fabs(*x) < 1e9 && fabs(*y) < 1e9))
        *visible = false;
    return ARGAND_RESULT_OK;
}

static double unit_alpha(double a) { return a < 0 ? 0 : a > 1 ? 1 : a; }

static ArgandResult add_dot(const StarRun *run, int64_t x, int64_t y, double depth, ArgandRgba color, double alpha)
{
    const ArgandCellSize grid = argand_layer_raster_samples(run->raster);
    if (x < 0 || y < 0 || x >= grid.columns || y >= grid.rows || !(alpha > 0)) return ARGAND_RESULT_OK;
    const ArgandCellPoint sample = {(int32_t)x, (int32_t)y};
    const ArgandStarfield *l = run->layer;
    if (l->visible) {
        bool visible = false;
        if (l->visible(l->user, run->view, sample, depth, &visible) != ARGAND_RESULT_OK) return ARGAND_RESULT_CALLBACK_FAILED;
        if (!visible) return ARGAND_RESULT_OK;
    }
    const ArgandLayerFragment fragment = {.sample = sample, .depth = depth, .color = color, .alpha = unit_alpha(alpha), .tag = run->tag};
    return argand_layer_raster_fragment(run->raster, &fragment);
}

/* What a mirror sees of a star: one light, as bright as the brightest of its marks, whether or not it is in the view. */
static ArgandResult mirror_star(const StarRun *run, const ArgandStar *star, ArgandVec3 d, double distance)
{
    const ArgandStarfield *l = run->layer;
    if (!(distance > 0) || !isfinite(distance)) return ARGAND_RESULT_OK;
    ArgandStarLook look;
    const ArgandResult r = l->look ? l->look(l->user, run->view, star, distance, distance, &look, run->marks, run->capacity) :
                                     stock_look(l, star, distance, &look, run->marks);
    if (r != ARGAND_RESULT_OK || look.mark_count > run->capacity) return ARGAND_RESULT_CALLBACK_FAILED;
    twinkle_look(l, run->view, star, &look, run->marks);
    double alpha = 0;
    for (size_t i = 0; i < look.mark_count; ++i) if (run->marks[i].when != ARGAND_STAR_MARK_WITH_TRAIL) alpha = fmax(alpha, unit_alpha(run->marks[i].alpha));
    alpha *= look.color.alpha / 255.0;
    return alpha > 0 ? run->mirror->light(run->mirror->user, v_scale(d, 1 / distance), look.color, alpha) : ARGAND_RESULT_OK;
}

static ArgandResult draw_star(const StarRun *run, const ArgandStar *star)
{
    const ArgandStarfield *l = run->layer;
    const ArgandBackdropView *v = run->view;
    const ArgandVec3 d = v_sub(star->position, v->camera.position);
    const double distance = sqrt(v_dot(d, d));
    if (run->mirror) return mirror_star(run, star, d, distance);
    bool visible;
    double x, y, depth;
    ArgandResult r = project(run, &v->camera, star->position, &visible, &x, &y, &depth);
    if (r != ARGAND_RESULT_OK || !visible) return r;
    const bool dots = l->output == ARGAND_STARS_DOTS;
    if (!dots && (x < 0 || y < 0 || x >= v->size.columns || y >= v->size.rows)) return ARGAND_RESULT_OK;
    ArgandStarLook look;
    ArgandStarMark *const marks = run->marks;
    r = l->look ? l->look(l->user, v, star, distance, depth, &look, marks, run->capacity) : stock_look(l, star, distance, &look, marks);
    if (r != ARGAND_RESULT_OK || look.mark_count > run->capacity) return ARGAND_RESULT_CALLBACK_FAILED;
    if (!look.mark_count) return ARGAND_RESULT_OK;
    twinkle_look(l, v, star, &look, marks);
    bool trail = false;
    if (run->picture) {
        /* A custom look may place marks about the star: each is a cell's step away, or a dot's. */
        const double wide = dots ? 2 : ACROSS, high = dots ? 2 : DOWN, hx = x * wide, hy = y * high;
        if (look.trail_alpha > 0 && (star->has_previous || v->has_previous)) {
            double px, py, pz;
            r = star->has_previous ? project(run, &v->camera, star->previous, &visible, &px, &py, &pz) :
                                     project(run, &v->previous, star->position, &visible, &px, &py, &pz);
            if (r != ARGAND_RESULT_OK) return r;
            if (visible && (!l->trail_limit || dots || argand_hypot(x - px, (y - py) * 2) < l->trail_limit)) {
                r = light_streak(run->picture, hx, hy, px * wide, py * high, look.color, unit_alpha(look.trail_alpha));
                if (r != ARGAND_RESULT_OK) return r;
                trail = true;
            }
        }
        for (size_t i = 0; i < look.mark_count; ++i) {
            const ArgandStarMark *m = &marks[i];
            if (isnan(m->alpha) || m->when < ARGAND_STAR_MARK_ALWAYS || m->when > ARGAND_STAR_MARK_WITH_TRAIL) return ARGAND_RESULT_CALLBACK_FAILED;
            if ((m->when == ARGAND_STAR_MARK_WITHOUT_TRAIL && trail) || (m->when == ARGAND_STAR_MARK_WITH_TRAIL && !trail)) continue;
            const double sx = hx + m->dx * wide, sy = hy + m->dy * high;
            if (l->visible) {
                bool shown = false;
                const ArgandCellPoint sample = {(int32_t)floor(sx / 2), (int32_t)floor(sy / 2)};
                if (l->visible(l->user, v, sample, depth, &shown) != ARGAND_RESULT_OK) return ARGAND_RESULT_CALLBACK_FAILED;
                if (!shown) continue;
            }
            r = light_star(run->picture, sx, sy, look.color, unit_alpha(m->alpha));
            if (r != ARGAND_RESULT_OK) return r;
        }
        return ARGAND_RESULT_OK;
    }
    if (!dots && look.trail_alpha > 0 && (star->has_previous || v->has_previous)) {
        double px, py, pz;
        r = star->has_previous ? project(run, &v->camera, star->previous, &visible, &px, &py, &pz) :
                                 project(run, &v->previous, star->position, &visible, &px, &py, &pz);
        if (r != ARGAND_RESULT_OK) return r;
        if (visible && (!l->trail_limit || argand_hypot(x - px, (y - py) * 2) < l->trail_limit)) {
            r = argand_cell_layer_line(run->cells, x, y, px, py, look.color, unit_alpha(look.trail_alpha), l->paint);
            if (r != ARGAND_RESULT_OK) return r;
            trail = true;
        }
    }
    for (size_t i = 0; i < look.mark_count; ++i) {
        const ArgandStarMark *m = &marks[i];
        if (isnan(m->alpha)) return ARGAND_RESULT_CALLBACK_FAILED;
        if (dots) {
            r = add_dot(run, (int64_t)floor(x) + m->dx, (int64_t)floor(y) + m->dy, depth, look.color, m->alpha);
            if (r != ARGAND_RESULT_OK) return r;
            continue;
        }
        if (m->when < ARGAND_STAR_MARK_ALWAYS || m->when > ARGAND_STAR_MARK_WITH_TRAIL) return ARGAND_RESULT_CALLBACK_FAILED;
        if ((m->when == ARGAND_STAR_MARK_WITHOUT_TRAIL && trail) || (m->when == ARGAND_STAR_MARK_WITH_TRAIL && !trail)) continue;
        if (m->dot) {
            const double sx = floor((x + m->dx) * 2 + .5), sy = floor((y + m->dy) * 4 + .5);
            if (sx < 0 || sy < 0 || sx >= v->size.columns * 2.0 || sy >= v->size.rows * 4.0) continue;
            r = argand_cell_layer_dot(run->cells, (ArgandCellPoint){(int32_t)sx, (int32_t)sy}, look.color, unit_alpha(m->alpha),
                                      l->paint);
        } else {
            if (m->scalar < 32 || m->scalar > 0x10ffff) return ARGAND_RESULT_CALLBACK_FAILED;
            const double cx = floor(x + m->dx), cy = floor(y + m->dy);
            if (cx < 0 || cy < 0 || cx >= v->size.columns || cy >= v->size.rows) continue;
            r = argand_cell_layer_glyph(run->cells, (ArgandCellPoint){(int32_t)cx, (int32_t)cy}, m->scalar, look.color,
                                        unit_alpha(m->alpha), l->paint);
        }
        if (r != ARGAND_RESULT_OK) return r;
    }
    return ARGAND_RESULT_OK;
}

static bool drifts(const ArgandStarDrift *d) { return d->velocity.x != 0 || d->velocity.y != 0 || d->velocity.z != 0; }

static double wrap_axis(double value, double center, double half)
{
    const double span = 2 * half, local = value - center + half;
    return center - half + (local - span * floor(local / span));
}

static ArgandVec3 drifted(const ArgandStarfield *l, const ArgandBackdropView *v, ArgandVec3 at, double seconds)
{
    const double half = l->drift.wrap > 0 ? l->drift.wrap : l->radius > 0 ? l->radius : STOCK_RADIUS;
    const ArgandVec3 c = v->camera.position, moved = v_add(at, v_scale(l->drift.velocity, seconds));
    return (ArgandVec3){wrap_axis(moved.x, c.x, half), wrap_axis(moved.y, c.y, half), wrap_axis(moved.z, c.z, half)};
}

static double cell_size_of(const ArgandStarfield *l) { return l->cell_size ? l->cell_size : STOCK_CELL; }

/* How far a lattice has been carried by the view's time. After 2^30 cells along an axis it starts over, so a cell's number
 * stays one at any velocity and time. */
static ArgandVec3 carried(const ArgandStarfield *l, const ArgandBackdropView *v)
{
    const double seconds = (double)v->time / 1e6, most = cell_size_of(l) * 1073741824.0;
    const double way[3] = {l->drift.velocity.x * seconds, l->drift.velocity.y * seconds, l->drift.velocity.z * seconds};
    double out[3];
    for (int k = 0; k < 3; ++k) out[k] = isfinite(way[k]) && isfinite(most) ? fmod(way[k], most) : 0;
    return (ArgandVec3){out[0], out[1], out[2]};
}

static ArgandResult generate_still(const ArgandStarfield *l, const ArgandBackdropView *v, int32_t x, int32_t y, int32_t z, uint32_t i,
                                   ArgandStar *out);

/* A star where its layer's drift has carried it by the view's time. */
static ArgandResult generate(const ArgandStarfield *l, const ArgandBackdropView *v, int32_t x, int32_t y, int32_t z, uint32_t i,
                             ArgandStar *out)
{
    const ArgandResult r = generate_still(l, v, x, y, z, i, out);
    if (r != ARGAND_RESULT_OK || !drifts(&l->drift)) return r;
    const ArgandVec3 home = out->position;
    if (l->source == ARGAND_STARS_LATTICE) {
        /* The whole lattice moves as one: run_stars visits the cells the camera is among now. */
        out->position = v_add(home, carried(l, v));
        if (l->drift.trail_us) {
            const ArgandTimeUs shown = v->time > l->drift.trail_us ? l->drift.trail_us : v->time;
            out->previous = v_sub(out->position, v_scale(l->drift.velocity, (double)shown / 1e6));
            out->has_previous = true;
        }
        return ARGAND_RESULT_OK;
    }
    const double now = (double)v->time / 1e6, half = l->drift.wrap > 0 ? l->drift.wrap : l->radius > 0 ? l->radius : STOCK_RADIUS;
    out->position = drifted(l, v, home, now);
    if (l->drift.trail_us) {
        const double before = v->time > l->drift.trail_us ? (double)(v->time - l->drift.trail_us) / 1e6 : 0;
        const ArgandVec3 was = drifted(l, v, home, before), d = v_sub(out->position, was);
        /* A star that wrapped during the exposure has no streak across the box. */
        if (fabs(d.x) < half && fabs(d.y) < half && fabs(d.z) < half) {
            out->previous = was;
            out->has_previous = true;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult generate_still(const ArgandStarfield *l, const ArgandBackdropView *v, int32_t x, int32_t y, int32_t z, uint32_t i,
                                   ArgandStar *out)
{
    if (!l->star) {
        const ArgandResult r = argand_star_hash(NULL, v, x, y, z, i, out);
        const double size = cell_size_of(l);
        out->position = l->source == ARGAND_STARS_LIST ?
            v_add(v->camera.position, v_scale(v_sub(out->position, (ArgandVec3){.5, .5, .5}), 2 * (l->radius ? l->radius : STOCK_RADIUS))) :
            (ArgandVec3){(x + out->position.x) * size, (y + out->position.y) * size, (l->mirror_z ? -1 : 1) * (z + out->position.z) * size};
        return r;
    }
    return l->star(l->user, v, x, y, z, i, out);
}

static bool beyond(ArgandVec3 d, double half) { return fabs(d.x) > half || fabs(d.y) > half || fabs(d.z) > half; }

static ArgandResult run_lattice(const StarRun *run);

/* The marks the looks write into: four on the stack, more from the view's allocator. */
enum { STOCK_MARKS = 4 };
static ArgandResult run_stars(const StarRun *given)
{
    ArgandStarMark stock[STOCK_MARKS];
    StarRun run = *given;
    run.capacity = given->layer->mark_capacity ? given->layer->mark_capacity : STOCK_MARKS;
    run.marks = stock;
    ArgandAllocator heap = {0};     /* Read only when the marks came from it; zeroed for gcc's optimiser. */
    if (run.capacity > STOCK_MARKS) {
        if (!argand_allocator_get(given->view->allocator, &heap)) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (run.capacity > SIZE_MAX / sizeof *run.marks) return ARGAND_RESULT_ALLOCATION_FAILED;
        run.marks = argand_allocate(&heap, run.capacity * sizeof *run.marks, ARGAND_ALIGNMENT(ArgandStarMark));
        if (!run.marks) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    const ArgandResult r = run_lattice(&run);
    if (run.marks != stock) argand_release(&heap, run.marks, run.capacity * sizeof *run.marks, ARGAND_ALIGNMENT(ArgandStarMark));
    return r;
}

static ArgandResult run_lattice(const StarRun *run)
{
    const ArgandStarfield *l = run->layer;
    const ArgandBackdropView *v = run->view;
    ArgandStar star;
    if (l->source == ARGAND_STARS_LIST) {
        for (size_t i = 0; i < l->count; ++i) {
            if (generate(l, v, 0, 0, 0, (uint32_t)i, &star) != ARGAND_RESULT_OK) return ARGAND_RESULT_CALLBACK_FAILED;
            const ArgandResult r = draw_star(run, &star);
            if (r != ARGAND_RESULT_OK) return r;
        }
        return ARGAND_RESULT_OK;
    }
    /* Where the camera is among the lattice's cells: a drift carries them past it. */
    const ArgandVec3 among = drifts(&l->drift) ? v_sub(v->camera.position, carried(l, v)) : v->camera.position;
    const double s = cell_size_of(l), cx = among.x, cy = among.y, cz = l->mirror_z ? -among.z : among.z,
                 rr = l->radius ? l->radius : STOCK_RADIUS;
    const unsigned per_cell = l->per_cell ? l->per_cell : 1;
    int64_t lo[3], hi[3];
    if (l->cull == ARGAND_STARS_SPHERE) {
        const double c[3] = {cx, cy, cz};
        for (int k = 0; k < 3; ++k) { lo[k] = (int64_t)floor((c[k] - rr) / s); hi[k] = (int64_t)floor((c[k] + rr) / s); }
    } else {
        int64_t n = (int64_t)(rr / s) + 1;
        if (l->max_extent && n > (int64_t)l->max_extent) n = l->max_extent;
        const double c[3] = {cx, cy, cz};
        for (int k = 0; k < 3; ++k) { const int64_t m = (int64_t)floor(c[k] / s); lo[k] = m - n; hi[k] = m + n; }
    }
    for (int64_t z = lo[2]; z <= hi[2]; ++z) for (int64_t y = lo[1]; y <= hi[1]; ++y) for (int64_t x = lo[0]; x <= hi[0]; ++x) {
        if (l->cull == ARGAND_STARS_SPHERE) {
            double dx = fmax(x * s - cx, 0), dy = fmax(y * s - cy, 0), dz = fmax(z * s - cz, 0);
            if (cx - (x + 1) * s > dx) dx = cx - (x + 1) * s;
            if (cy - (y + 1) * s > dy) dy = cy - (y + 1) * s;
            if (cz - (z + 1) * s > dz) dz = cz - (z + 1) * s;
            if (dx * dx + dy * dy + dz * dz > rr * rr) continue;
        }
        for (uint32_t i = 0; i < per_cell; ++i) {
            if (generate(l, v, (int32_t)x, (int32_t)y, (int32_t)z, i, &star) != ARGAND_RESULT_OK)
                return ARGAND_RESULT_CALLBACK_FAILED;
            if (l->drift.wrap > 0 && drifts(&l->drift) && beyond(v_sub(star.position, v->camera.position), l->drift.wrap)) continue;
            const ArgandResult r = draw_star(run, &star);
            if (r != ARGAND_RESULT_OK) return r;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult run_cells(const ArgandBackdropCells *c, const ArgandBackdropView *view, ArgandCellLayer *cells)
{
    for (uint32_t y = 0; y < view->size.rows; ++y) for (uint32_t x = 0; x < view->size.columns; ++x) {
        bool visible = false;
        uint32_t scalar = ' ';
        ArgandRgba color = {0};
        double alpha = 0;
        const ArgandResult got = c->cell ? c->cell(c->user, view, (int32_t)x, (int32_t)y, &visible, &scalar, &color, &alpha) :
                                       argand_cell_stars_sample(&c->stars, view->time, (int32_t)x, (int32_t)y, &visible, &scalar, &color, &alpha);
        if (got != ARGAND_RESULT_OK || (visible && (scalar < 32 || scalar > 0x10ffff || isnan(alpha)))) return ARGAND_RESULT_CALLBACK_FAILED;
        if (!visible) continue;
        const ArgandResult r = argand_cell_layer_glyph(cells, (ArgandCellPoint){(int32_t)x, (int32_t)y}, scalar, color,
                                                       unit_alpha(alpha), c->paint);
        if (r != ARGAND_RESULT_OK) return r;
    }
    return ARGAND_RESULT_OK;
}

static bool view_valid(const ArgandBackdropView *v)
{
    return v->size.columns && v->size.rows && v->size.columns <= 65536 && v->size.rows <= 65536 &&
           argand_camera_pose_valid(&v->camera) && (!v->has_previous || argand_camera_pose_valid(&v->previous)) &&
           v->fov_degrees > 0 && v->fov_degrees < 180 && isfinite(v->near_depth) && isfinite(v->far_depth) &&
           v->near_depth <= v->far_depth;
}

/* Smooth fields, which are content with half a cell, and the stars over them. Anything else is drawn by its own rules in
 * the style. The style of the view asks for it, or every layer does. */
static bool one_picture(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view, ArgandGlyphStyle *mode)
{
    const ArgandGlyphStyle style = view->raster.glyphs;
    *mode = argand_glyph_style_or(style, ARGAND_GLYPHS_CELL);
    if ((!argand_sampling_shaped(*mode) && style != ARGAND_GLYPHS_AS_DRAWN) || view->target) return false;
    bool stars = false;
    for (size_t i = 0; i < count; ++i) {
        const ArgandBackdropLayer *l = &layers[i];
        const ArgandGlyphStyle asked = l->kind == ARGAND_BACKDROP_LAYER_STARS ? l->stars.tag.sampling : l->field.sampling;
        /* As drawn, every layer asks for one of ShadyTerm's ways, and the same one. */
        if (style == ARGAND_GLYPHS_AS_DRAWN && (!argand_sampling_shaped(asked) || (i && asked != *mode))) return false;
        if (style == ARGAND_GLYPHS_AS_DRAWN) *mode = asked;
        if (l->kind == ARGAND_BACKDROP_LAYER_STARS) stars = true;
        else if (l->kind != ARGAND_BACKDROP_LAYER_FIELD || stars || (grid_of(&l->field) != ARGAND_GLYPHS_HALF_BLOCK && grid_of(&l->field) != ARGAND_GLYPHS_CELL)) return false;
    }
    return count > 0;
}

static ArgandResult paint_picture(Picture *p, const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view, ArgandGlyphStyle mode, ArgandFrame *frame)
{
    const size_t squares = (size_t)p->columns * p->rows * SQUARES;
    for (size_t i = 0; i < squares; ++i) p->field[i] = view->background;
    memset(p->starred, 0, (size_t)p->columns * p->rows * sizeof *p->starred);
    for (size_t i = 0; i < count; ++i) {
        const ArgandBackdropLayer *l = &layers[i];
        ArgandResult r = ARGAND_RESULT_OK;
        if (l->kind == ARGAND_BACKDROP_LAYER_STARS) {
            const StarRun run = {.layer = &l->stars, .view = view, .cells = NULL, .raster = NULL, .tag = {0}, .picture = p, .mirror = NULL};
            r = run_stars(&run);
        } else for (uint32_t y = 0; y < p->rows * SQUARES && r == ARGAND_RESULT_OK; ++y)
            for (uint32_t x = 0; x < p->columns && r == ARGAND_RESULT_OK; ++x)
                r = field_color(&l->field, view, (ArgandBackdropSample){.x = x, .y = y * .5, .width = 1, .height = .5}, &p->field[(size_t)y * p->columns + x], NULL);
        if (r != ARGAND_RESULT_OK) return r;
    }
    ArgandRgba points[ACROSS * DOWN];
    Around f;
    if (mode == ARGAND_GLYPHS_GLOW) {
        /* The glow looks at the cells around each: the whole picture first, then all of it at once. */
        const size_t cells = (size_t)p->columns * p->rows, across = (size_t)p->columns * ACROSS;
        ArgandRgba *whole = argand_allocate(p->heap, cells * ACROSS * DOWN * sizeof *whole, ARGAND_ALIGNMENT(ArgandRgba));
        ArgandByteView *glyphs = argand_allocate(p->heap, cells * sizeof *glyphs, ARGAND_ALIGNMENT(ArgandByteView));
        ArgandCellStyle *styles = argand_allocate(p->heap, cells * sizeof *styles, ARGAND_ALIGNMENT(ArgandCellStyle));
        ArgandResult r = whole && glyphs && styles ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
        for (uint32_t y = 0; r == ARGAND_RESULT_OK && y < p->rows; ++y) for (uint32_t x = 0; x < p->columns; ++x) {
            const uint32_t starred = p->starred[(size_t)y * p->columns + x];
            const ArgandRgba *at = points;
            if (starred) {
                ArgandRgba *const lit = p->points + (size_t)(starred - 1) * ACROSS * DOWN;
                one_light(p, x, y, lit);
                at = lit;
            } else field_points(p, x, y, points);
            for (size_t k = 0; k < DOWN; ++k) memcpy(whole + ((size_t)y * DOWN + k) * across + (size_t)x * ACROSS, at + k * ACROSS, ACROSS * sizeof *at);
        }
        if (r == ARGAND_RESULT_OK) r = argand_cells_glow(p->heap, whole, p->columns, p->rows, glyphs, styles);
        for (size_t i = 0; r == ARGAND_RESULT_OK && i < cells; ++i)
            r = argand_frame_set_glyph(frame, (ArgandCellPoint){(int32_t)(i % p->columns), (int32_t)(i / p->columns)}, glyphs[i], 1, styles[i], 0);
        if (whole) argand_release(p->heap, whole, cells * ACROSS * DOWN * sizeof *whole, ARGAND_ALIGNMENT(ArgandRgba));
        if (glyphs) argand_release(p->heap, glyphs, cells * sizeof *glyphs, ARGAND_ALIGNMENT(ArgandByteView));
        if (styles) argand_release(p->heap, styles, cells * sizeof *styles, ARGAND_ALIGNMENT(ArgandCellStyle));
        return r;
    }
    const ArgandShapeSet set = mode == ARGAND_GLYPHS_SHADES ? ARGAND_SHAPE_SET_SHADES : mode == ARGAND_GLYPHS_SHAPES_SEXTANTS ? ARGAND_SHAPE_SET_SEXTANTS : ARGAND_SHAPE_SET_SHAPES;
    for (uint32_t y = 0; y < p->rows; ++y) for (uint32_t x = 0; x < p->columns; ++x) {
        const uint32_t starred = p->starred[(size_t)y * p->columns + x];
        ArgandByteView glyph = {" ", 1};
        ArgandCellStyle style;
        ArgandResult r = ARGAND_RESULT_OK;
        if (starred) {
            ArgandRgba *const at = p->points + (size_t)(starred - 1) * ACROSS * DOWN;
            one_light(p, x, y, at);
            r = argand_cell_shapes_in(at, set, &glyph, &style);
        }
        else if (around(p, x, y, &f) <= GENTLE) glyph = slope(&f, &style);
        else {
            field_points(p, x, y, points);
            r = argand_cell_shapes_in(points, set, &glyph, &style);
        }
        if (r == ARGAND_RESULT_OK) r = argand_frame_set_glyph(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, glyph, 1, style, 0);
        if (r != ARGAND_RESULT_OK) return r;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult render_picture(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view, ArgandGlyphStyle mode, const ArgandAllocator *heap, ArgandFrame *frame)
{
    Picture p = {.columns = view->size.columns, .rows = view->size.rows, .heap = heap};
    const size_t cells = (size_t)p.columns * p.rows;
    p.field = argand_allocate(heap, cells * SQUARES * sizeof *p.field, ARGAND_ALIGNMENT(ArgandRgba));
    p.starred = argand_allocate(heap, cells * sizeof *p.starred, ARGAND_ALIGNMENT(uint32_t));
    const ArgandResult result = p.field && p.starred ? paint_picture(&p, layers, count, view, mode, frame) : ARGAND_RESULT_ALLOCATION_FAILED;
    argand_release(heap, p.field, cells * SQUARES * sizeof *p.field, ARGAND_ALIGNMENT(ArgandRgba));
    argand_release(heap, p.starred, cells * sizeof *p.starred, ARGAND_ALIGNMENT(uint32_t));
    argand_release(heap, p.points, p.capacity * ACROSS * DOWN * sizeof *p.points, ARGAND_ALIGNMENT(ArgandRgba));
    return result;
}

/* What a view leaves open, and where its flight has brought it. */
static ArgandResult resolve(ArgandBackdropView *view, ArgandCellSize size)
{
    if (!view->size.columns && !view->size.rows) view->size = size;
    if (!view->fov_degrees) view->fov_degrees = 60;
    if (!view->near_depth && !view->far_depth) {
        view->near_depth = .1;
        view->far_depth = 1000;
    }
    if (view->flight) {
        const ArgandTimeUs elapsed = view->time > view->flight_start_us ? view->time - view->flight_start_us : 0;
        const ArgandTimeUs before = elapsed > view->exposure_us ? elapsed - view->exposure_us : 0;
        if (argand_flight_pose(view->flight, elapsed, view->math, &view->camera) != ARGAND_RESULT_OK ||
            argand_flight_pose(view->flight, before, view->math, &view->previous) != ARGAND_RESULT_OK)
            return ARGAND_RESULT_INVALID_ARGUMENT;
        view->has_previous = view->exposure_us > 0;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_backdrop_lights(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *given, SeenLights *lights)
{
    ArgandBackdropView view = *given;
    if (resolve(&view, lights->size) != ARGAND_RESULT_OK || !view_valid(&view)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandVec3 forward;
    argand_camera_basis(&view.camera, view.math, &lights->right, &lights->up, &forward);
    lights->backward = v_scale(forward, -1);
    lights->ground = view.background;
    for (size_t i = 0; i < count; ++i) {
        if (layers[i].kind != ARGAND_BACKDROP_LAYER_STARS) continue;
        if (!stars_valid(&layers[i].stars)) return ARGAND_RESULT_INVALID_ARGUMENT;
        const StarRun run = {.layer = &layers[i].stars, .view = &view, .cells = NULL, .raster = NULL, .tag = {0}, .picture = NULL, .mirror = lights};
        const ArgandResult r = run_stars(&run);
        if (r != ARGAND_RESULT_OK) return r;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult render(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *given,
                           const ArgandCanvas *scene, ArgandCanvasRender encode, ArgandFrame *frame)
{
    if ((!layers && count) || !given || (!frame && !given->target)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellSize size = frame ? argand_frame_size(frame) : given->size;
    ArgandBackdropView resolved = *given;
    if (resolve(&resolved, size) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandBackdropView *view = &resolved;
    if (!view_valid(view) || size.columns != view->size.columns || size.rows != view->size.rows)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (scene) {
        const ArgandCellSize samples = argand_canvas_size(scene);
        if (samples.columns != size.columns * 2 || samples.rows != size.rows * 4) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    ArgandLayerRaster *const target = view->target;
    if (target) {
        const ArgandCellSize samples = argand_layer_raster_samples(target);
        if (scene || samples.columns != size.columns * 2 || samples.rows != size.rows * 4)
            return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    bool cell_stage = false, any_dots = false;
    for (size_t i = 0; i < count; ++i) {
        const ArgandBackdropLayer *l = &layers[i];
        if (l->kind < ARGAND_BACKDROP_LAYER_FIELD || l->kind > ARGAND_BACKDROP_LAYER_PAINT ||
            (l->kind == ARGAND_BACKDROP_LAYER_FIELD && !field_valid(&l->field)) ||
            (l->kind == ARGAND_BACKDROP_LAYER_STARS && !stars_valid(&l->stars)) ||
            (l->kind == ARGAND_BACKDROP_LAYER_CELLS && (!paint_valid(l->cells.paint) ||
                                                        (!l->cells.cell && !argand_cell_stars_valid(&l->cells.stars)))) ||
            (l->kind == ARGAND_BACKDROP_LAYER_PAINT && !l->paint.paint)) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (sample_stage(l)) {
            if (cell_stage) return ARGAND_RESULT_INVALID_ARGUMENT;
            any_dots |= l->kind == ARGAND_BACKDROP_LAYER_STARS;
        } else cell_stage = true;
    }
    if (target && cell_stage) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandAllocator heap;
    if (!argand_allocator_get(view->allocator, &heap)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Stage s = {size.columns * 2, size.rows * 4, NULL, NULL, ARGAND_GLYPHS_HYBRID, ARGAND_AVERAGE_LINEAR, NULL, scene, encode,
               false, view->raster.glyphs};
    if (frame) frame->glyphs = s.glyphs;
    ArgandGlyphStyle shaped;
    if (!scene && one_picture(layers, count, view, &shaped)) return render_picture(layers, count, view, shaped, &heap, frame);
    const size_t n = (size_t)s.width * s.height;
    s.base = argand_allocate(&heap, n * sizeof(*s.base), ARGAND_ALIGNMENT(ArgandRgba));
    if (!s.base) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t i = 0; i < n; ++i) {
        ArgandCanvasPixel pixel = {.color = view->background};
        if (scene) result = argand_canvas_pixel(scene, (ArgandCellPoint){(int32_t)(i % s.width), (int32_t)(i / s.width)}, &pixel);
        if (result != ARGAND_RESULT_OK) break;
        s.base[i] = pixel.color;
    }
    if (target) s.raster = target;
    else if (result == ARGAND_RESULT_OK && any_dots) {
        ArgandLayerRasterOptions options = view->raster;
        options.cells = size;
        options.sampling = ARGAND_GLYPHS_BRAILLE;
        result = argand_layer_raster_create(view->allocator, &options, &s.raster);
        for (size_t i = 0; result == ARGAND_RESULT_OK && i < n; ++i)
            result = argand_layer_raster_background(s.raster, (ArgandCellPoint){(int32_t)(i % s.width), (int32_t)(i / s.width)},
                                                    s.base[i]);
    }
    ArgandCellLayer *cells = NULL;
    for (size_t i = 0; i < count && result == ARGAND_RESULT_OK; ++i) {
        const ArgandBackdropLayer *l = &layers[i];
        if (!sample_stage(l) && !cells) {
            result = encode_cells(&s, frame);
            if (result == ARGAND_RESULT_OK) result = argand_cell_layer_create(view->allocator, size, &cells);
            if (result == ARGAND_RESULT_OK) result = argand_cell_layer_read_frame(cells, frame);
            if (result != ARGAND_RESULT_OK) break;
        }
        switch (l->kind) {
        case ARGAND_BACKDROP_LAYER_FIELD:
            result = grid_of(&l->field) == ARGAND_GLYPHS_SAMPLES ? run_field_samples(&l->field, view, &s) :
                                                            run_field_cells(&l->field, view, cells);
            break;
        case ARGAND_BACKDROP_LAYER_STARS: {
            ArgandLayerTag tag = l->stars.tag;
            if (!tag.owner && target && view->star_tag.owner) tag = view->star_tag;
            if (!tag.owner) tag = (ArgandLayerTag){.owner = (uint32_t)i + 1, .role = ARGAND_LAYER_DETAIL, .priority = 2, .sampling = ARGAND_GLYPHS_BRAILLE};
            const StarRun run = {.layer = &l->stars, .view = view, .cells = cells, .raster = s.raster, .tag = tag, .picture = NULL, .mirror = NULL};
            result = run_stars(&run);
            break;
        }
        case ARGAND_BACKDROP_LAYER_CELLS: result = run_cells(&l->cells, view, cells); break;
        case ARGAND_BACKDROP_LAYER_PAINT:
            result = l->paint.paint(l->paint.user, view, cells) == ARGAND_RESULT_OK ? ARGAND_RESULT_OK : ARGAND_RESULT_CALLBACK_FAILED;
            break;
        }
    }
    if (result == ARGAND_RESULT_OK && !target)
        result = cells ? argand_cell_layer_write_frame(cells, frame) : encode_cells(&s, frame);
    argand_cell_layer_destroy(cells);
    if (!target) argand_layer_raster_destroy(s.raster);
    argand_release(&heap, s.base, n * sizeof(*s.base), ARGAND_ALIGNMENT(ArgandRgba));
    return result;
}

bool argand_backdrop_animates(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view)
{
    if (view && view->flight) return true;
    for (size_t i = 0; layers && i < count; ++i) {
        const ArgandBackdropLayer *l = &layers[i];
        if (l->kind == ARGAND_BACKDROP_LAYER_STARS && (twinkles(&l->stars.style.twinkle) || drifts(&l->stars.drift))) return true;
        if (l->kind == ARGAND_BACKDROP_LAYER_CELLS && !l->cells.cell && twinkles(&l->cells.stars.twinkle)) return true;
    }
    return false;
}

ArgandResult argand_backdrop_render(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view, ArgandFrame *frame)
{
    return render(layers, count, view, NULL, (ArgandCanvasRender){.sample = {.mode = ARGAND_GLYPHS_HYBRID, .average = ARGAND_AVERAGE_LINEAR}, .coverage = ARGAND_COVERAGE_GEOMETRIC},
                  frame);
}

ArgandResult argand_backdrop_render_over(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view,
                                         const ArgandCanvas *scene, ArgandCanvasRender encode, ArgandFrame *frame)
{
    if (!scene) return ARGAND_RESULT_INVALID_ARGUMENT;
    return render(layers, count, view, scene, encode, frame);
}
