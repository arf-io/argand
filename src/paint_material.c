/* Channel tracks and material hooks. The track and channel arithmetic is
 * written operation for operation, so equal inputs give equal values on
 * every platform. */
#include <argand/material.h>

#include "animation_internal.h"
#include "cell_blend_internal.h"
#include "color_internal.h"
#include "paint_internal.h"
#include "paint_material_internal.h"
#include "component_internal.h"
#include "frame_internal.h"
#include "surface_internal.h"

static ArgandResult animation_status(ArgandStatus status)
{
    return status == ARGAND_OK ? ARGAND_RESULT_OK : status == ARGAND_OUT_OF_RANGE ?
           ARGAND_RESULT_OUT_OF_RANGE : ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandPaintTrack argand_paint_track_constant(double value)
{
    return (ArgandPaintTrack){.initial = value, .minimum = value, .maximum = value};
}

static bool track_valid(const ArgandPaintTrack *t)
{
    return t && isfinite(t->initial) && isfinite(t->step) && isfinite(t->rate) &&
           isfinite(t->minimum) && isfinite(t->maximum) &&
           t->boundary >= ARGAND_PAINT_CLAMP && t->boundary <= ARGAND_PAINT_SMOOTH_RANDOM &&
           argand_easing_valid(t->easing) && argand_math_valid(t->math);
}

static uint32_t mix32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

/* A seeded level in [0, 1) for one integer step of travel. */
static double random_level(uint32_t seed, uint32_t step)
{
    return (mix32(seed ^ (step * 0x9e3779b9u) ^ 0x85ebca6bu) >> 8) / 16777216.0;
}

ArgandResult argand_paint_track_sample(const ArgandPaintTrack *t, ArgandTimeUs elapsed_us, double index, double *out)
{
    if (!out || !track_valid(t) || !isfinite(index)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double base = t->initial + t->step * index, range = t->maximum - t->minimum;
    if (!isfinite(base) || !isfinite(range)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (range <= 0) {
        *out = t->minimum;
        return ARGAND_RESULT_OK;
    }
    const double travel = t->rate * (double)elapsed_us / (double)(t->period_us ? t->period_us : 1000000);
    double v = (base + travel - t->minimum) / range;
    if (!isfinite(v) || fabs(v) >= 0x1p62) return ARGAND_RESULT_OUT_OF_RANGE;
    if (t->boundary == ARGAND_PAINT_LOOP) {
        v -= floor(v);
    } else if (t->boundary == ARGAND_PAINT_BOUNCE) {
        v -= 2 * floor(v / 2);
        if (v > 1) v = 2 - v;
    } else if (t->boundary == ARGAND_PAINT_RANDOM || t->boundary == ARGAND_PAINT_SMOOTH_RANDOM) {
        const double whole = floor(v), part = v - whole;
        const uint32_t step = (uint32_t)(int64_t)whole;
        v = random_level(t->seed, step);
        if (t->boundary == ARGAND_PAINT_SMOOTH_RANDOM) {
            const double p = part < 0 ? 0 : part > 1 ? 1 : part;
            v += (random_level(t->seed, step + 1) - v) * (p * p * (3 - 2 * p));
        }
    } else {
        v = v < 0 ? 0 : v > 1 ? 1 : v;
    }
    double eased;
    const double p = v < 0 ? 0 : v > 1 ? 1 : v;
    if (t->easing == ARGAND_SINE && t->math) {
        eased = .5 - .5 * argand_math_cos(t->math, p * 180);
        if (!isfinite(eased)) return ARGAND_RESULT_CALLBACK_FAILED;
    } else {
        const ArgandStatus status = argand_ease_share(t->easing, p, &eased);
        if (status != ARGAND_OK) return animation_status(status);
    }
    *out = t->minimum + range * eased;
    return ARGAND_RESULT_OK;
}

static double clamp_unit(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

/* Bring channel values into the space's domain, clamped as a byte
 * conversion clamps them. */
static ArgandColor in_domain(ArgandColorSpace space, const double v[4], double alpha)
{
    ArgandColor c = {.space = space, .channel = {v[0], v[1], v[2], v[3]}, .alpha = clamp_unit(alpha)};
    switch (space) {
    case ARGAND_COLOR_SRGB:
    case ARGAND_COLOR_LINEAR_SRGB:
        for (int k = 0; k < 3; ++k) c.channel[k] = clamp_unit(v[k]);
        c.channel[3] = 0;
        break;
    case ARGAND_COLOR_HSL:
    case ARGAND_COLOR_HSV:
        c.channel[1] = clamp_unit(v[1]);
        c.channel[2] = clamp_unit(v[2]);
        c.channel[3] = 0;
        break;
    case ARGAND_COLOR_OKLAB:
        c.channel[0] = clamp_unit(v[0]);
        c.channel[3] = 0;
        break;
    case ARGAND_COLOR_OKLCH:
        c.channel[0] = clamp_unit(v[0]);
        c.channel[1] = v[1] < 0 ? 0 : v[1];
        c.channel[3] = 0;
        break;
    case ARGAND_COLOR_CMYK:
        for (int k = 0; k < 4; ++k) c.channel[k] = clamp_unit(v[k]);
        break;
    case ARGAND_COLOR_DEFAULT: break;       /* The caller has resolved it. */
    }
    return c;
}

ArgandResult argand_paint_channels_sample(const ArgandPaintChannels *p, ArgandPaintSample sample, double index,
                                          ArgandColor *out)
{
    if (!p || !out || (p->space != ARGAND_COLOR_DEFAULT && !argand_color_space_valid(p->space)) || !isfinite(index) || !isfinite(p->hue_step) ||
        !isfinite(p->stop_spacing) || (p->stop_count && !p->stops) || (p->palette.count && !p->palette.colors) ||
        (sample.motion != ARGAND_MOTION_FULL && sample.motion != ARGAND_MOTION_REDUCED))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    /* A step of hue from index to index is a hue operation. */
    const ArgandColorSpace space = argand_space_chosen(p->space, p->hue_step != 0 ? ARGAND_HUE_INCREASING : ARGAND_HUE_SHORTER);
    const ArgandTimeUs time = sample.motion == ARGAND_MOTION_REDUCED ? 0 : sample.elapsed_us;
    const double n = p->per_index ? index : 0;
    double v[4], alpha = 1;
    for (int k = 0; k < 4; ++k) {
        const ArgandResult result = argand_paint_track_sample(&p->channel[k], time, n, &v[k]);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (p->alpha) {
        const ArgandResult result = argand_paint_track_sample(p->alpha, time, n, &alpha);
        if (result != ARGAND_RESULT_OK) return result;
        alpha = clamp_unit(alpha);
    }
    if (p->stop_count) {
        if (p->stop_count > INT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
        double phase;
        ArgandResult result = argand_paint_track_sample(&p->stop_position, time, n, &phase);
        if (result != ARGAND_RESULT_OK) return result;
        phase += n * p->stop_spacing;
        if (!isfinite(phase) || fabs(phase) >= 0x1p62) return ARGAND_RESULT_OUT_OF_RANGE;
        phase -= floor(phase);
        phase *= (double)p->stop_count;
        size_t a = (size_t)phase;
        if (a >= p->stop_count) a = p->stop_count - 1;
        const size_t b = (a + 1) % p->stop_count;
        const double t = phase - (double)a;
        ArgandColor from, to;
        result = argand_color_convert(p->stops[a], space, ARGAND_GAMUT_CLIP, &from);
        if (result == ARGAND_RESULT_OK) result = argand_color_convert(p->stops[b], space, ARGAND_GAMUT_CLIP, &to);
        if (result != ARGAND_RESULT_OK) return result;
        for (int k = 0; k < 4; ++k) {
            double d = to.channel[k] - from.channel[k];
            if (k == 2 && space == ARGAND_COLOR_OKLCH) {
                while (d > 180) d -= 360;
                while (d < -180) d += 360;
            }
            v[k] = from.channel[k] + d * t;
        }
    }
    if (p->palette.count) {
        if (p->palette.count > INT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
        const double count = (double)p->palette.count;
        double f = v[0];
        if (!isfinite(f) || fabs(f) >= 0x1p62) return ARGAND_RESULT_OUT_OF_RANGE;
        f -= count * floor(f / count);
        size_t i = (size_t)f;
        if (i >= p->palette.count) i = p->palette.count - 1;
        ArgandColor c = argand_color_from_rgba(p->palette.colors[i]);
        c.alpha *= alpha;
        *out = c;
        return ARGAND_RESULT_OK;
    }
    if (space == ARGAND_COLOR_OKLCH) v[2] += p->hue_step * n;
    else if (space == ARGAND_COLOR_HSL || space == ARGAND_COLOR_HSV) v[0] += p->hue_step * n;
    for (int k = 0; k < 4; ++k) if (!isfinite(v[k])) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = in_domain(space, v, alpha);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_paint_sampler_sample(const ArgandPaintSampler *s, ArgandPaintSample sample, double index, ArgandColor *out)
{
    if (!s->sample || !isfinite(index)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (sample.motion == ARGAND_MOTION_REDUCED) sample.elapsed_us = 0;
    ArgandColor color;
    const ArgandResult result = s->sample(s->user, sample, index, &color);
    if (result != ARGAND_RESULT_OK) return ARGAND_RESULT_CALLBACK_FAILED;
    ArgandColor checked;
    if (argand_color_convert(color, color.space, ARGAND_GAMUT_CLIP, &checked) != ARGAND_RESULT_OK)
        return ARGAND_RESULT_CALLBACK_FAILED;
    *out = checked;
    return ARGAND_RESULT_OK;
}

static ArgandResult sample_at(const ArgandMaterialHook *m, const ArgandPaint *paint, ArgandCellPoint local, ArgandTimeUs now,
                              ArgandMotionPolicy motion, double index, ArgandRgba *out)
{
    const double bias = m->centers ? .5 : 0;
    const ArgandPaintSample sample = {.x = (double)m->origin.x + local.x + bias, .y = (double)m->origin.y + local.y + bias,
                                      .elapsed_us = now, .motion = motion};
    return argand_paint_sample_index_rgba(paint, sample, index, m->conversion, out);
}

ArgandResult argand_material_sample(const ArgandMaterialHook *m, const ArgandPaint *paint, ArgandCellPoint local,
                                    ArgandTimeUs now, ArgandMotionPolicy motion, ArgandRgba *out)
{
    if (!m || !paint || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    return sample_at(m, paint, local, now, motion, m->index, out);
}

static ArgandRgba fade(ArgandRgba color, double opacity)
{
    if (opacity > 0 && opacity < 1) color.alpha = (uint8_t)(color.alpha * opacity + .5);
    return color;
}

/* A copy of the painting context whose surface no longer offers writes to
 * this hook, so a mixed write is not offered back to it. */
typedef struct Untapped { ArgandSurfaceView view; ArgandPaintContext context; } Untapped;

static bool untapped(const ArgandMaterialHook *m, Untapped *out)
{
    if (!m->painting) return false;
    out->context = *m->painting;
    out->view = *out->context.surface;
    out->view.tap = NULL;
    out->context.surface = &out->view;
    return true;
}

static double coverage_of(double rule, ArgandRgba color)
{
    return rule > 0 ? rule : color.alpha / 255.0;
}

static ArgandRgba opaque(ArgandRgba color)
{
    color.alpha = 255;
    return color;
}

static bool composed(const ArgandMaterialHook *m) { return m->ink_composite || m->fill_composite; }

/* Whether a cell's writes are mixed as pictures of points: then both steps go through the mix of cells. */
static bool fitted(const ArgandMaterialHook *m)
{
    return (m->ink_composite && m->ink_composite->method == ARGAND_COMPOSITE_METHOD_SUBCELL) ||
           (m->fill_composite && m->fill_composite->method == ARGAND_COMPOSITE_METHOD_SUBCELL);
}

static bool record_valid(const ArgandMaterialHook *m)
{
    return argand_color_effects_valid(m->ink_effects, m->ink_effect_count) &&
           argand_color_effects_valid(m->fill_effects, m->fill_effect_count) && isfinite(m->index_step) &&
           isfinite(m->fill_index_step) && !(m->mix && composed(m));
}

/* One composite with the cell as the dissolve sample. */
static ArgandResult compose(const ArgandCompositeOptions *options, ArgandRgba backdrop, ArgandRgba source, ArgandCellPoint cell, uint32_t columns,
                            ArgandRgba *out)
{
    if (!options) return argand_rgba_composite(backdrop, source, NULL, out);
    ArgandCompositeOptions here = *options;
    if (cell.x >= 0 && cell.y >= 0) here.sample_index += (uint64_t)cell.y * columns + (uint64_t)cell.x;
    return argand_rgba_composite(backdrop, source, &here, out);
}

static ArgandResult material_glyph(void *user, ArgandPaintCell *cell, bool *keep)
{
    const ArgandMaterialHook *m = user;
    if (!record_valid(m)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (m->ink) {
        ArgandRgba ink;
        const ArgandResult result = sample_at(m, m->ink, cell->lead, cell->now, cell->motion,
                                              m->index + m->index_step * (double)cell->sequence, &ink);
        if (result != ARGAND_RESULT_OK) return result;
        cell->style.foreground = fade(ink, m->ink_opacity);
    }
    cell->style.foreground = argand_rgba_apply_effects(cell->style.foreground, m->ink_effects, m->ink_effect_count);
    /* A glyph written with a background of its own carries a fill. */
    if (cell->style.background.alpha)
        cell->style.background = argand_rgba_apply_effects(cell->style.background, m->fill_effects, m->fill_effect_count);
    Untapped plain;
    if (!m->mix || cell->columns != 1 || !untapped(m, &plain)) return ARGAND_RESULT_OK;
    *keep = false;
    const ArgandRgba ink = cell->style.foreground;
    return argand_paint_mix_glyph(&plain.context, cell->lead, cell->glyph, opaque(ink),
                                  coverage_of(m->mix->ink_alpha, ink), &m->mix->glyph);
}

static ArgandResult material_fill(void *user, ArgandPaintFill *fill, bool *keep)
{
    const ArgandMaterialHook *m = user;
    if (!record_valid(m)) return ARGAND_RESULT_INVALID_ARGUMENT;
    fill->color = argand_rgba_apply_effects(fill->color, m->fill_effects, m->fill_effect_count);
    Untapped plain;
    if (!m->mix || !untapped(m, &plain)) return ARGAND_RESULT_OK;
    *keep = false;
    if (!fill->color.alpha && !(m->mix->fill_alpha > 0)) return ARGAND_RESULT_OK;
    return argand_paint_mix_fill(&plain.context, fill->bounds, opaque(fill->color),
                                 coverage_of(m->mix->fill_alpha, fill->color), &m->mix->fill);
}

/* One composite of whole cells, with the cell as the dissolve sample and its place on the screen for a dither. */
static ArgandResult lay(const ArgandMaterialHook *m, const ArgandCompositeOptions *options, const ArgandPaintBlend *cell, const ArgandShadeCell *above,
                        ArgandShadeCell *held)
{
    static const double whole[2] = {1, 1};
    if (!argand_cell_composite_valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandSurfaceView *view = m->painting->surface;
    const CellBlend how = argand_cell_blend_ready(options, view->frame->glyphs, view->frame->terminal);
    const ArgandCellPoint at = cell->lead, screen = {(int32_t)((int64_t)view->bounds.origin.x + at.x), (int32_t)((int64_t)view->bounds.origin.y + at.y)};
    const uint64_t index = at.x >= 0 && at.y >= 0 ? (uint64_t)at.y * cell->assigned.columns + (uint64_t)at.x : 0;
    return argand_cell_blend_at(&how, held, above, whole, index, screen, held);
}

/* material_blend with SUBCELL: the fill is a pane over the whole cell, and the ink is a character on clear ground over that. */
static ArgandResult material_fitted(const ArgandMaterialHook *m, ArgandPaintBlend *cell)
{
    ArgandShadeCell held = {.glyph = cell->beneath_glyph, .columns = 1, .style = cell->beneath};
    ArgandResult result = ARGAND_RESULT_OK;
    if (cell->style.background.alpha) result = lay(m, m->fill_composite, cell, &(ArgandShadeCell){.style = {.background = cell->style.background}}, &held);
    if (result == ARGAND_RESULT_OK && !cell->fill)
        result = lay(m, m->ink_composite, cell, &(ArgandShadeCell){.glyph = cell->glyph, .columns = 1, .style = {.foreground = cell->style.foreground}}, &held);
    if (result != ARGAND_RESULT_OK) return result;
    cell->glyph = held.glyph;
    cell->style = held.style;
    return ARGAND_RESULT_OK;
}

/* Every cell the node writes, under a composite: the fill over the cell's
 * background, then the ink over the result. */
static ArgandResult material_blend(void *user, ArgandPaintBlend *cell)
{
    const ArgandMaterialHook *m = user;
    if (fitted(m)) return m->painting ? material_fitted(m, cell) : ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandRgba background = cell->beneath.background;
    ArgandResult result = ARGAND_RESULT_OK;
    if (cell->style.background.alpha)
        result = compose(m->fill_composite, background, cell->style.background, cell->lead, cell->assigned.columns, &background);
    if (result != ARGAND_RESULT_OK) return result;
    if (cell->fill) {
        /* The glyph a fill covers takes the same composite, so text and
         * marks beneath show through as the background does. */
        if (cell->glyph.count && cell->style.background.alpha)
            result = compose(m->fill_composite, cell->style.foreground, cell->style.background, cell->lead,
                             cell->assigned.columns, &cell->style.foreground);
    } else
        result = compose(m->ink_composite, background, cell->style.foreground, cell->lead, cell->assigned.columns,
                         &cell->style.foreground);
    if (result != ARGAND_RESULT_OK) return result;
    cell->style.background = background;
    return ARGAND_RESULT_OK;
}

/* The color of the fill paint at a cell of the node. */
static ArgandResult fill_at(const ArgandMaterialHook *m, const ArgandPaintContext *paint, uint32_t columns, ArgandCellPoint at, ArgandRgba *out)
{
    ArgandRgba color;
    const ArgandResult result = sample_at(m, m->fill, at, argand_paint_time(paint), argand_paint_motion(paint),
                                          m->index + m->fill_index_step * ((double)at.y * columns + at.x), &color);
    if (result == ARGAND_RESULT_OK) *out = argand_rgba_apply_effects(fade(color, m->fill_opacity), m->fill_effects, m->fill_effect_count);
    return result;
}

typedef struct FillCells { const ArgandMaterialHook *m; const ArgandPaintContext *paint; uint32_t columns; } FillCells;

static ArgandResult fill_cell(void *user, ArgandCellPoint at, ArgandShadeCell *out)
{
    const FillCells *cells = user;
    return fill_at(cells->m, cells->paint, cells->columns, at, &out->style.background);
}

static ArgandResult material_before(void *user, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    ArgandMaterialHook *m = user;
    if (!record_valid(m)) return ARGAND_RESULT_INVALID_ARGUMENT;
    m->painting = paint;
    if (!m->fill) return ARGAND_RESULT_OK;
    if (fitted(m)) {
        FillCells cells = {m, paint, assigned.columns};
        return argand_surface_blend_each(paint->surface, (ArgandCellRect){{0, 0}, assigned}, fill_cell, &cells, m->fill_composite, paint->owner);
    }
    for (uint32_t y = 0; y < assigned.rows && y <= INT32_MAX; ++y)
        for (uint32_t x = 0; x < assigned.columns && x <= INT32_MAX; ++x) {
            const ArgandCellPoint at = {(int32_t)x, (int32_t)y};
            ArgandRgba color;
            ArgandResult result = fill_at(m, paint, assigned.columns, at, &color);
            if (result != ARGAND_RESULT_OK) return result;
            if (composed(m)) {
                /* What lies beneath shows through the composite; the result
                 * replaces the cell's background. */
                ArgandCellView beneath = {0};
                ArgandRgba backdrop = {0}, ink = {0};
                const bool seen = argand_paint_peek(paint, at, &beneath);
                if (seen) backdrop = beneath.style.background;
                const bool glyph = seen && beneath.glyph.count && beneath.glyph_columns == 1;
                if (glyph) result = compose(m->fill_composite, beneath.style.foreground, color, at, assigned.columns, &ink);
                if (result == ARGAND_RESULT_OK) result = compose(m->fill_composite, backdrop, color, at, assigned.columns, &color);
                if (result == ARGAND_RESULT_OK && color.alpha) result = argand_surface_ground(paint->surface, (ArgandCellRect){at, {1, 1}}, color, paint->owner);
                /* The glyph beneath shows through the same composite. */
                if (result == ARGAND_RESULT_OK && glyph && ink.alpha == 255)
                    result = argand_paint_glyph_again(paint, at, &beneath, beneath.glyph, (ArgandCellStyle){.foreground = ink, .background = {0}}, paint->owner);
            } else
                result = m->mix ? argand_paint_mix_fill(paint, (ArgandCellRect){at, {1, 1}}, opaque(color),
                                                        coverage_of(m->mix->fill_alpha, color), &m->mix->fill) :
                                  argand_paint_fill(paint, (ArgandCellRect){at, {1, 1}}, color);
            if (result != ARGAND_RESULT_OK) return result;
        }
    return ARGAND_RESULT_OK;
}

static ArgandResult material_after(void *user, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)paint; (void)assigned;
    ((ArgandMaterialHook *)user)->painting = NULL;
    return ARGAND_RESULT_OK;
}

ArgandPaintHook argand_material_hook(ArgandMaterialHook *material)
{
    ArgandPaintHook hook = {0};
    if (!material) return hook;
    const bool mixed = material->mix != NULL;
    hook.glyph = material->ink || mixed || material->ink_effect_count || material->fill_effect_count ? material_glyph : NULL;
    hook.fill = mixed || material->fill_effect_count ? material_fill : NULL;
    hook.before = material->fill || mixed || composed(material) ? material_before : NULL;
    hook.after = mixed || composed(material) ? material_after : NULL;
    hook.blend = composed(material) && !mixed ? material_blend : NULL;
    hook.repaint_us = material->repaint_us ? material->repaint_us : ARGAND_FRAME_US;
    hook.user = material;
    return hook;
}
