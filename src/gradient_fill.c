/* Gradients over a rectangle of cells: on grounds, on characters, and inside the cell through the fit. */
#include "gradient_internal.h"
#include "argand_math.h"
#include "blend_internal.h"
#include "cell_blend_internal.h"
#include "color_internal.h"
#include "frame_internal.h"
#include "surface_internal.h"

#include <string.h>

enum { ACROSS = 4, DOWN = 8, POINTS = ACROSS * DOWN };
static const double full_turn = 6.2831853071795864769;

/* A fill with everything that zero leaves open decided. */
typedef struct Sweep {
    ArgandGradient ink, ground;
    ArgandGradientShape shape;
    ArgandCompositeOptions composite;
    double from_x, from_y, dx, dy, length, start, aspect, offset;
    FitChoice fit;              /* How CELL looks at a cell, and what it draws there. */
    bool dry;                   /* Only find out whether every color can be had. */
} Sweep;

static bool named(ArgandColorInterpolation i) { return i.space || i.gamut || i.hue || i.alpha; }

static ArgandColorInterpolation interpolation_for(const ArgandGradientFill *fill, const ArgandGradient *gradient)
{
    if (fill->set & ARGAND_GRADIENT_SET_INTERPOLATION) return fill->interpolation;
    ArgandColorInterpolation out = named(fill->interpolation) ? fill->interpolation : gradient->interpolation;
    if (!out.space) out.space = ARGAND_COLOR_DEFAULT;
    if (!out.gamut) out.gamut = ARGAND_GAMUT_DEFAULT;
    return out;
}

static ArgandCompositeOptions composite_for(const ArgandGradientFill *fill)
{
    ArgandCompositeOptions out = fill->composite;
    /* A gradient inside the cells is mixed at their points as it is. */
    if (fill->target == ARGAND_GRADIENT_CELL && out.method == ARGAND_COMPOSITE_METHOD_SUBCELL) {
        out.method = ARGAND_COMPOSITE_METHOD_CHANNELS;
        out.glyphs = 0;
    }
    if (fill->set & ARGAND_GRADIENT_SET_COMPOSITE) return out;
    if (!out.space) out.space = ARGAND_COLOR_DEFAULT;
    if (!out.gamut) out.gamut = ARGAND_GAMUT_DEFAULT;
    return out;
}

static ArgandResult gradient_check(const ArgandGradientFill *fill, const ArgandGradient *gradient)
{
    if (!gradient->stops || !gradient->count) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (gradient->count > ARGAND_GRADIENT_STOPS) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandGradient whole = *gradient;
    whole.interpolation = interpolation_for(fill, gradient);
    ArgandColor color;
    return argand_gradient_sample(&whole, 0, &color);       /* It looks at every stop. */
}

static bool no_line(const ArgandGradientFill *f) { return f->from.x == 0 && f->from.y == 0 && f->to.x == 0 && f->to.y == 0; }

ArgandResult argand_gradient_fill_check(const ArgandGradientFill *fill)
{
    if (!fill || fill->shape < ARGAND_GRADIENT_LINEAR || fill->shape > ARGAND_GRADIENT_DIAMOND ||
        fill->target < ARGAND_GRADIENT_BACKGROUND || fill->target > ARGAND_GRADIENT_CELL ||
        fill->set & ~(uint32_t)(ARGAND_GRADIENT_SET_INTERPOLATION | ARGAND_GRADIENT_SET_COMPOSITE) ||
        !isfinite(fill->from.x) || !isfinite(fill->from.y) || !isfinite(fill->to.x) || !isfinite(fill->to.y) ||
        !isfinite(fill->offset) || !isfinite(fill->aspect) || fill->aspect < 0 || !argand_fit_sets_valid(fill->glyphs) ||
        ((fill->glyphs || fill->terminal) && fill->target != ARGAND_GRADIENT_CELL) ||
        (fill->target != ARGAND_GRADIENT_BOTH && (fill->background || fill->offset != 0)) ||
        !argand_color_interpolation_valid(fill->interpolation) || !argand_color_interpolation_valid(fill->gradient.interpolation))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!no_line(fill) && fill->from.x == fill->to.x && fill->from.y == fill->to.y) return ARGAND_RESULT_INVALID_ARGUMENT;
    /* So far out that a square is not a number any more, or nothing. */
    const double wide = argand_hypot(fill->to.x - fill->from.x, fill->to.y - fill->from.y);
    if (fabs(fill->from.x) > 1e30 || fabs(fill->from.y) > 1e30 || wide > 1e30 || (!no_line(fill) && wide < 1e-30) || fill->aspect > 1e30 ||
        (fill->aspect > 0 && fill->aspect < 1e-30)) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandCompositeOptions composite = composite_for(fill);
    const uint32_t mixed = fill->composite.method == ARGAND_COMPOSITE_METHOD_SUBCELL ? fill->composite.glyphs : 0;
    if (!argand_fit_sets_valid(mixed) || (mixed && fill->glyphs && mixed != fill->glyphs) || !argand_composite_options_valid(&composite)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = gradient_check(fill, &fill->gradient);
    if (result == ARGAND_RESULT_OK && fill->terminal) {
        ArgandFitTerminal terminal;
        result = argand_fit_terminal(fill->terminal, ARGAND_FIT_OKLAB, &terminal);
    }
    return result == ARGAND_RESULT_OK && fill->background ? gradient_check(fill, fill->background) : result;
}

static ArgandResult sweep_of(const ArgandFrame *frame, ArgandCellSize size, const ArgandGradientFill *fill, const ArgandFitTerminal *terminal, Sweep *out)
{
    const ArgandCellSize pixels = frame->cell_pixels;
    ArgandPoint from = fill->from, to = fill->to;
    if (no_line(fill)) {
        if (fill->shape != ARGAND_GRADIENT_LINEAR) from = (ArgandPoint){size.columns / 2.0, size.rows / 2.0};
        to = (ArgandPoint){size.columns, from.y};
    }
    Sweep s = {.ink = fill->gradient, .ground = fill->background ? *fill->background : fill->gradient, .shape = fill->shape,
               .composite = composite_for(fill), .offset = fill->offset,
               .fit = argand_fit_choice(fill->glyphs ? fill->glyphs : fill->composite.glyphs, frame->glyphs, terminal),
               .aspect = fill->aspect > 0 ? fill->aspect : pixels.columns && pixels.rows ? (double)pixels.rows / pixels.columns : 2};
    s.ink.interpolation = interpolation_for(fill, &s.ink);
    s.ground.interpolation = interpolation_for(fill, &s.ground);
    s.from_x = from.x;
    s.from_y = from.y * s.aspect;
    s.dx = to.x - s.from_x;
    s.dy = to.y * s.aspect - s.from_y;
    s.length = argand_hypot(s.dx, s.dy);
    if (!isfinite(s.length) || !(s.length > 0) || !isfinite(s.length * s.length) || !(s.length * s.length > 0)) return ARGAND_RESULT_OUT_OF_RANGE;
    s.start = argand_atan2(s.dy, s.dx);
    *out = s;
    return ARGAND_RESULT_OK;
}

static double coordinate(const Sweep *s, double x, double y)
{
    const double qx = x - s->from_x, qy = y * s->aspect - s->from_y;
    switch (s->shape) {
    case ARGAND_GRADIENT_LINEAR: return (qx * s->dx + qy * s->dy) / (s->length * s->length);
    case ARGAND_GRADIENT_RADIAL: return argand_hypot(qx, qy) / s->length;
    case ARGAND_GRADIENT_CONIC: return qx == 0 && qy == 0 ? 0 : argand_wrap_positive((argand_atan2(qy, qx) - s->start) / full_turn, 1.0);
    case ARGAND_GRADIENT_DIAMOND: return (fabs(qx) + fabs(qy)) / s->length;
    }
    return NAN;
}

/* The color at a point, thinned by the masks, laid over what is there. */
static ArgandResult lay(const Sweep *s, const ArgandGradient *gradient, double x, double y, double offset, double share, uint64_t index,
                        ArgandRgba beneath, ArgandRgba *out)
{
    ArgandColor color, over;
    ArgandResult result = argand_gradient_sample(gradient, coordinate(s, x, y) + offset, &color);
    if (result != ARGAND_RESULT_OK) return result;
    color.alpha *= share;
    ArgandCompositeOptions options = s->composite;
    options.sample_index += index;
    result = argand_color_composite(argand_color_from_rgba(beneath), color, &options, &over);
    return result == ARGAND_RESULT_OK ? argand_color_to_rgba(over, options.gamut, out) : result;
}

typedef struct Place {
    const ArgandSurfaceView *view;
    ArgandCellPoint local;      /* In the view. */
    size_t index;               /* In the frame. */
    double x, y, share;         /* In the rectangle, and what the masks leave. */
    ArgandOwnerToken owner;
} Place;

/* What a cell shall hold is the mix already, thinned by the masks: a tap hears of it, and it is stored as it is. */
static ArgandResult put_ground(const Place *p, ArgandRgba color)
{
    return argand_surface_store_ground(p->view, p->local, color, p->owner ? p->owner : p->view->frame->cells[p->index].background.owner);
}

static ArgandResult put_ink(const Place *p, ArgandRgba color)
{
    const FrameCell *cell = &p->view->frame->cells[p->index];
    return argand_surface_store_glyph(p->view, p->local, argand_frame_glyph_view(cell), cell->columns, color, cell->glyph_owner);
}

static ArgandResult put_cell(const Place *p, ArgandByteView glyph, ArgandCellStyle style)
{
    const FrameCell *cell = &p->view->frame->cells[p->index];
    const ArgandOwnerToken owner = p->owner ? p->owner : cell->bytes ? cell->glyph_owner : cell->background.owner;
    const bool blank = glyph.count == 1 && *glyph.data == ' ' && !cell->bytes;
    char kept[4];               /* The glyph may be the cell's own, which goes away here. */
    if (!glyph.count || glyph.count > sizeof kept) return ARGAND_RESULT_INVALID_ARGUMENT;
    memcpy(kept, glyph.data, glyph.count);
    glyph.data = kept;
    const ArgandResult result = put_ground(p, style.background);
    return result != ARGAND_RESULT_OK || blank ? result : argand_surface_store_glyph(p->view, p->local, glyph, 1, style.foreground, owner);
}

static ArgandResult ground_at(const Sweep *s, const Place *p)
{
    ArgandRgba color;
    const ArgandResult result = lay(s, &s->ground, p->x + .5, p->y + .5, s->offset, p->share, p->index, p->view->frame->cells[p->index].background.color, &color);
    return result != ARGAND_RESULT_OK || s->dry ? result : put_ground(p, color);
}

static ArgandResult ink_at(const Sweep *s, const Place *p, ArgandOwnerToken inks)
{
    const FrameCell *cell = &p->view->frame->cells[p->index];
    if (!cell->bytes || cell->continuation || (inks && cell->glyph_owner != inks)) return ARGAND_RESULT_OK;
    ArgandRgba color;
    const ArgandResult result = lay(s, &s->ink, p->x + cell->columns / 2.0, p->y + .5, 0, p->share, p->index, cell->foreground, &color);
    return result != ARGAND_RESULT_OK || s->dry ? result : put_ink(p, color);
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

/* The last cell that was made. Along a line that is level or upright the cells of a column or a row are all the same picture, but
 * where another thing lies beneath, so that one is made and the others are copies (CELL-FIT 6.3). A dither of few colors is
 * another in every second cell, so there are two. */
typedef struct Last {
    bool made;
    double at, share;
    ArgandRgba paper, ink;
    char beneath[4], glyph[4];
    size_t beneath_size, glyph_size;
    ArgandCellStyle style;
} Last;

static bool repeats(const Sweep *s) { return s->shape == ARGAND_GRADIENT_LINEAR && (s->dx == 0 || s->dy == 0) && s->composite.blend != ARGAND_BLEND_DISSOLVE; }

static ArgandResult inside(const Sweep *s, const Place *p, Last lasts[2])
{
    const FrameCell *cell = &p->view->frame->cells[p->index];
    double cover[POINTS] = {0};
    const ArgandByteView glyph = argand_frame_glyph_view(cell);
    if (cell->continuation || cell->picture || cell->columns == 2 || (glyph.count && !argand_cell_glyph_cover(glyph, cover))) return ground_at(s, p);
    const ArgandRgba paper = cell->background.color, ink = cell->foreground;
    const double at = s->dy == 0 ? p->x : p->y;
    const ArgandCellPoint cell_place = {(int32_t)(p->index % p->view->frame->size.columns), (int32_t)(p->index / p->view->frame->size.columns)};
    Last *last = &lasts[s->fit.terminal ? (s->dy == 0 ? cell_place.y : cell_place.x) & 1 : 0];
    if (last->made && last->at == at && last->share == p->share && same(last->paper, paper) && last->beneath_size == glyph.count &&
        (!glyph.count || (same(last->ink, ink) && !memcmp(last->beneath, glyph.data, glyph.count))))
        return put_cell(p, (ArgandByteView){last->glyph, last->glyph_size}, last->style);
    Last now = {.made = repeats(s) && glyph.count <= sizeof now.beneath, .at = at, .share = p->share, .paper = paper, .ink = ink, .beneath_size = glyph.count};
    if (now.made && glyph.count) memcpy(now.beneath, glyph.data, glyph.count);
    ArgandRgba points[POINTS], on = {0}, off = {0};
    bool inked = false, bare = false, whole = true, halves = true;
    for (unsigned i = 0; i < POINTS; ++i) {
        const double x = (i % ACROSS * s->fit.columns / ACROSS + .5) / s->fit.columns, y = (i / ACROSS * s->fit.rows / DOWN + .5) / s->fit.rows;
        const ArgandResult result = lay(s, &s->ground, p->x + x, p->y + y, 0, p->share, p->index * POINTS + i, argand_ink_mixed(ink, paper, cover[i]), &points[i]);
        if (result != ARGAND_RESULT_OK) return result;
        whole = whole && (cover[i] <= 0 || cover[i] >= 1);
        if (cover[i] > 0) { if (inked && !same(on, points[i])) halves = false; on = points[i]; inked = true; }
        else { if (bare && !same(off, points[i])) halves = false; off = points[i]; bare = true; }
    }
    if (s->dry) return ARGAND_RESULT_OK;
    /* A shape that holds one color, on one color, is the closest there is: it stays. */
    ArgandByteView fitted = glyph;
    now.style = (ArgandCellStyle){.foreground = on, .background = off};
    if (s->fit.terminal || !inked || !bare || !whole || !halves) {
        const ArgandResult result = argand_fit_points(&s->fit, points, cell_place, &fitted, &now.style);
        if (result != ARGAND_RESULT_OK) return result;
    }
    memcpy(now.glyph, fitted.data, fitted.count);
    now.glyph_size = fitted.count;
    *last = now;
    return put_cell(p, (ArgandByteView){now.glyph, now.glyph_size}, now.style);
}

/* One cell of the rectangle, by its place in the frame. */
static ArgandResult cell_at(const Sweep *s, const ArgandSurfaceView *view, ArgandCellRect rect, int64_t x, int64_t y, const ArgandGradientFill *fill,
                            ArgandOwnerToken inks, Last lasts[2])
{
    const ArgandCellPoint base = view->bounds.origin, local = {(int32_t)(x - base.x), (int32_t)(y - base.y)};
    Place p = {.view = view, .local = local, .index = argand_frame_index(view->frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}),
               .x = (double)local.x - rect.origin.x, .y = (double)local.y - rect.origin.y, .share = 0, .owner = fill->owner};
    if (p.x < 0 || p.y < 0 || p.x >= rect.size.columns || p.y >= rect.size.rows) return ARGAND_RESULT_OK;
    ArgandResult result = argand_surface_coverage(view, local, &p.share);
    if (result != ARGAND_RESULT_OK || !(p.share > 0)) return result;
    if (fill->target == ARGAND_GRADIENT_CELL) return inside(s, &p, lasts);
    if (fill->target != ARGAND_GRADIENT_BACKGROUND) result = ink_at(s, &p, inks);
    return result == ARGAND_RESULT_OK && fill->target != ARGAND_GRADIENT_FOREGROUND ? ground_at(s, &p) : result;
}

static ArgandResult run(const Sweep *s, const ArgandSurfaceView *view, ArgandCellRect rect, ArgandCellRect clip, const ArgandGradientFill *fill, ArgandOwnerToken inks)
{
    /* A level line goes down the columns, so that equal cells follow each other. */
    const bool down = repeats(s) && s->dy == 0;
    const uint32_t outer = down ? clip.size.columns : clip.size.rows, inner = down ? clip.size.rows : clip.size.columns;
    Last lasts[2] = {{0}};
    for (uint32_t i = 0; i < outer; ++i)
        for (uint32_t k = 0; k < inner; ++k) {
            const ArgandResult result = cell_at(s, view, rect, clip.origin.x + (int64_t)(down ? i : k), clip.origin.y + (int64_t)(down ? k : i), fill, inks, lasts);
            if (result != ARGAND_RESULT_OK) return result;
        }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_gradient_fill_owned(const ArgandSurfaceView *view, ArgandCellRect rect, const ArgandGradientFill *fill, ArgandOwnerToken inks)
{
    if (!view || !view->frame || !rect.size.columns || !rect.size.rows) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = argand_gradient_fill_check(fill);
    if (result != ARGAND_RESULT_OK) return result;
    if (rect.origin.x >= (int64_t)view->bounds.size.columns || rect.origin.y >= (int64_t)view->bounds.size.rows ||
        rect.origin.x + (int64_t)rect.size.columns <= 0 || rect.origin.y + (int64_t)rect.size.rows <= 0) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandCellRect clip;
    if ((result = argand_surface_clip(view, &clip)) != ARGAND_RESULT_OK) return result;
    Sweep sweep;
    ArgandFitTerminal own;
    const ArgandFitTerminal *terminal = fill->target == ARGAND_GRADIENT_CELL ? view->frame->terminal : NULL;
    if (fill->terminal) {
        if ((result = argand_fit_terminal(fill->terminal, ARGAND_FIT_OKLAB, &own)) != ARGAND_RESULT_OK) return result;
        terminal = &own;
    }
    if ((result = sweep_of(view->frame, rect.size, fill, terminal, &sweep)) != ARGAND_RESULT_OK) return result;
    /* A color outside sRGB may be refused halfway: look first, so that nothing is left half done. */
    if (sweep.composite.gamut == ARGAND_GAMUT_REJECT || sweep.ink.interpolation.gamut == ARGAND_GAMUT_REJECT || sweep.ground.interpolation.gamut == ARGAND_GAMUT_REJECT) {
        sweep.dry = true;
        if ((result = run(&sweep, view, rect, clip, fill, inks)) != ARGAND_RESULT_OK) return result;
        sweep.dry = false;
    }
    if (view->frame->watch) view->frame->watch->marks |= ARGAND_PAINT_READ_FRAME | ARGAND_PAINT_ENTANGLED;
    return run(&sweep, view, rect, clip, fill, inks);
}

ArgandResult argand_surface_fill_gradient(const ArgandSurfaceView *view, ArgandCellRect rect, const ArgandGradientFill *fill)
{
    return argand_gradient_fill_owned(view, rect, fill, 0);
}
