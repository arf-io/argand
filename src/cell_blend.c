/* One cell laid over another: each color by itself, or the picture both make, drawn again (cell_blend.h). */
#include "cell_blend_internal.h"
#include "blend_internal.h"
#include "color_internal.h"
#include "glyphs_internal.h"
#include "shade_internal.h"
#include "surface_internal.h"

#include <string.h>

enum { ACROSS = 4, DOWN = 8, POINTS = ACROSS * DOWN };

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

static bool shows_all(const ArgandFitTerminal *t) { return t->depth == ARGAND_DEPTH_TRUECOLOR && !t->ascii && !t->wide && !t->lacks; }

FitChoice argand_fit_choice(uint32_t glyphs, ArgandGlyphStyle style, const ArgandFitTerminal *terminal)
{
    FitChoice out = {.glyphs = glyphs, .columns = ACROSS, .rows = DOWN, .terminal = terminal && !shows_all(terminal) ? terminal : NULL};
    if (glyphs) return out;
    /* With fewer colors a mix needs its dots and shades, and no style is the set that has them. */
    const bool few = out.terminal && out.terminal->depth != ARGAND_DEPTH_TRUECOLOR;
    const uint32_t halves = few ? ARGAND_GLYPH_SET_HALF_BLOCKS : ARGAND_GLYPH_SET_QUADRANTS;
    out.glyphs = few && style == ARGAND_GLYPHS_AS_DRAWN ? 0 : argand_glyphs_fit_set(style);
    /* Styles that no fit draws: whole cells, two halves, and dots, which the glow makes. */
    if (style == ARGAND_GLYPHS_CELL) { out.columns = out.rows = 1; out.glyphs = halves; }
    if (style == ARGAND_GLYPHS_HALF_BLOCK) { out.columns = 1; out.rows = 2; out.glyphs = halves; }
    if (style == ARGAND_GLYPHS_BRAILLE) out.glyphs = ARGAND_GLYPH_SET_GLOW;
    return out;
}

ArgandResult argand_fit_points(const FitChoice *choice, const ArgandRgba points[32], ArgandCellPoint cell, ArgandByteView *glyph, ArgandCellStyle *style)
{
    static const ArgandFitTerminal every = {.depth = ARGAND_DEPTH_TRUECOLOR};
    return argand_cell_fit_shown(points, (ArgandCellSize){ACROSS, DOWN}, choice->glyphs, choice->terminal ? choice->terminal : &every, ARGAND_GAMUT_CLIP, cell, glyph, style);
}

ArgandRgba argand_ink_mixed(ArgandRgba ink, ArgandRgba paper, double share)
{
    if (share >= 1 || same(ink, paper)) return ink;
    if (share <= 0) return paper;
    ArgandColor out;
    ArgandRgba rgba = paper;
    if (argand_color_mix(argand_color_from_rgba(paper), argand_color_from_rgba(ink), share,
                         (ArgandColorInterpolation){.space = ARGAND_COLOR_LINEAR_SRGB}, &out) == ARGAND_RESULT_OK)
        (void)argand_color_to_rgba(out, ARGAND_GAMUT_CLIP, &rgba);
    return rgba;
}

bool argand_cell_composite_valid(const ArgandCompositeOptions *options)
{
    if (!options || options->method != ARGAND_COMPOSITE_METHOD_SUBCELL) return argand_composite_options_valid(options);
    ArgandCompositeOptions colors = *options;
    colors.method = ARGAND_COMPOSITE_METHOD_CHANNELS;
    colors.glyphs = 0;
    return argand_composite_options_valid(&colors) && argand_fit_sets_valid(options->glyphs);
}

CellBlend argand_cell_blend_ready(const ArgandCompositeOptions *options, ArgandGlyphStyle style, const ArgandFitTerminal *terminal)
{
    CellBlend out = {.composite = options ? *options : (ArgandCompositeOptions){.space = ARGAND_COLOR_LINEAR_SRGB}};
    out.fit = argand_fit_choice(out.composite.glyphs, style, terminal);
    return out;
}

/* A mix under way. The two colors of each cell are its ground and its ink, in that order. */
typedef struct Mix {
    ArgandCompositeOptions options;     /* For single colors. */
    double shares[2];                   /* Of what comes above, on the ground and on a character. */
    ArgandRgba below[2], above[2];
} Mix;

static ArgandResult mix(const Mix *m, bool ink, ArgandRgba below, ArgandRgba above, uint64_t sample, ArgandRgba *out)
{
    ArgandCompositeOptions options = m->options;
    options.sample_index = sample;
    if (m->shares[ink] >= 1) return argand_rgba_composite(below, above, &options, out);
    ArgandColor source = argand_color_from_rgba(above), over;
    source.alpha *= m->shares[ink];
    const ArgandResult result = argand_color_composite(argand_color_from_rgba(below), source, &options, &over);
    return result == ARGAND_RESULT_OK ? argand_color_to_rgba(over, options.gamut, out) : result;
}

static bool inked(const ArgandShadeCell *cell)
{
    return cell->glyph.count && cell->style.foreground.alpha && !(cell->glyph.count == 1 && *cell->glyph.data == ' ');
}

/* The ink as it is seen: over the ground of its own cell. */
static ArgandRgba ink_of(const ArgandShadeCell *cell)
{
    ArgandRgba ink = cell->style.foreground;
    if (ink.alpha < 255 && cell->style.background.alpha) (void)argand_rgba_composite(cell->style.background, ink, NULL, &ink);
    return ink;
}

static ArgandShadeCell bare(ArgandRgba ground) { return (ArgandShadeCell){.style = {.background = ground}}; }

/* Operators that keep the picture below where it is, and take from the one above its alpha, or what shows behind. */
static bool keeps_below(ArgandCompositeOperator operation)
{
    return operation == ARGAND_COMPOSITE_CLEAR || operation == ARGAND_COMPOSITE_DESTINATION ||
           (operation >= ARGAND_COMPOSITE_DESTINATION_OVER && operation <= ARGAND_COMPOSITE_DESTINATION_ATOP);
}

static ArgandResult channels(const Mix *m, const ArgandShadeCell *below, const ArgandShadeCell *above, uint64_t sample, ArgandShadeCell *out)
{
    const bool over = inked(above), under = inked(below), held = over && under && argand_shade_same_glyph(below, above);
    const bool taken = over && !(under && keeps_below(m->options.operation));
    ArgandRgba ground = m->below[0], ink = ground;
    if (taken && under && !held) ground = ink = argand_cell_flattened(below->glyph, m->below[1], ground);
    if (under && (held || !taken)) ink = m->below[1];
    const bool hidden = taken ? same(m->above[0], m->above[1]) : same(m->below[0], m->below[1]);
    ArgandShadeCell made = taken ? *above : *below;
    ArgandResult result = mix(m, false, ground, m->above[0], sample, &made.style.background);
    if (result == ARGAND_RESULT_OK && (taken || under)) result = mix(m, true, ink, m->above[taken], sample, &made.style.foreground);
    if (result != ARGAND_RESULT_OK) return result;
    /* A character that nothing is seen of any more is gone, unless it was not to be seen before. */
    if ((taken || under) && !hidden && same(made.style.foreground, made.style.background)) made = bare(made.style.background);
    *out = made;
    return ARGAND_RESULT_OK;
}

/* The four mixes of the colors of two cells, as far as they are to be seen. */
typedef struct Table { bool seen[2][2]; ArgandRgba color[2][2]; } Table;

static ArgandResult table_of(const Mix *m, const double below[POINTS], const double above[POINTS], Table *t)
{
    memset(t, 0, sizeof *t);
    for (unsigned i = 0; i < POINTS; ++i)
        for (unsigned k = 0; k < 4; ++k)
            if ((k >> 1 ? below[i] > 0 : below[i] < 1) && (k & 1 ? above[i] > 0 : above[i] < 1)) t->seen[k >> 1][k & 1] = true;
    for (unsigned k = 0; k < 4; ++k) {      /* Those that are not seen too: a full block has a ground. */
        const ArgandResult result = mix(m, false, m->below[k >> 1], m->above[k & 1], 0, &t->color[k >> 1][k & 1]);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

/* Whether what is seen of the mix does not change with the color below (`above` true) or above: then the other one's character can
 * stay, in the two colors of `out`. */
static bool stands(const Table *t, bool above, ArgandRgba out[2])
{
    for (unsigned k = 0; k < 2; ++k) {
        const bool a = above ? t->seen[0][k] : t->seen[k][0], b = above ? t->seen[1][k] : t->seen[k][1];
        const ArgandRgba x = t->color[above ? 0 : k][above ? k : 0], y = t->color[above ? 1 : k][above ? k : 1];
        if (a && b && !same(x, y)) return false;
        out[k] = b && !a ? y : x;
    }
    return true;
}

/* The colors of the points put together where a style sees less of a cell. */
static void coarsen(ArgandRgba points[POINTS], unsigned columns, unsigned rows)
{
    if (columns == ACROSS && rows == DOWN) return;
    const unsigned wide = ACROSS / columns, high = DOWN / rows;
    for (unsigned part = 0; part < columns * rows; ++part) {
        const unsigned x0 = part % columns * wide, y0 = part / columns * high;
        double sum[3] = {0}, alpha = 0;
        for (unsigned i = 0; i < wide * high; ++i) {
            const ArgandRgba p = points[(y0 + i / wide) * ACROSS + x0 + i % wide];
            sum[0] += argand_srgb_decode_byte(p.red) * p.alpha;
            sum[1] += argand_srgb_decode_byte(p.green) * p.alpha;
            sum[2] += argand_srgb_decode_byte(p.blue) * p.alpha;
            alpha += p.alpha;
        }
        ArgandRgba mean = {0};
        if (alpha > 0) mean = (ArgandRgba){argand_srgb_encode_byte(sum[0] / alpha), argand_srgb_encode_byte(sum[1] / alpha),
                                           argand_srgb_encode_byte(sum[2] / alpha), (uint8_t)round(alpha / (wide * high))};
        for (unsigned i = 0; i < wide * high; ++i) points[(y0 + i / wide) * ACROSS + x0 + i % wide] = mean;
    }
}

ArgandResult argand_cell_blend_points(const CellBlend *how, ArgandRgba points[32], ArgandCellPoint cell, ArgandShadeCell *out)
{
    ArgandShadeCell made = {.columns = 1};
    coarsen(points, how->fit.columns, how->fit.rows);
    const ArgandResult result = argand_fit_points(&how->fit, points, cell, &made.glyph, &made.style);
    if (result != ARGAND_RESULT_OK) return result;
    *out = made.glyph.count == 1 && *made.glyph.data == ' ' ? bare(made.style.background) : made;
    return ARGAND_RESULT_OK;
}

/* Each point throws its own dice, so there is nothing to look up. */
static ArgandResult dissolved(const CellBlend *how, const Mix *m, const ArgandShadeCell cells[2], const double cover[2][POINTS], uint64_t sample,
                              ArgandCellPoint place, ArgandShadeCell *out)
{
    ArgandRgba points[POINTS];
    bool unchanged = true, taken = true;
    for (unsigned i = 0; i < POINTS; ++i) {
        const ArgandRgba below = argand_ink_mixed(m->below[1], m->below[0], cover[0][i]), above = argand_ink_mixed(m->above[1], m->above[0], cover[1][i]);
        const ArgandResult result = mix(m, false, below, above, sample * POINTS + i, &points[i]);
        if (result != ARGAND_RESULT_OK) return result;
        unchanged = unchanged && same(points[i], below);
        taken = taken && same(points[i], above);
    }
    if (!unchanged && !taken) return argand_cell_blend_points(how, points, place, out);
    *out = cells[!unchanged];
    return ARGAND_RESULT_OK;
}

static ArgandResult pictures(const CellBlend *how, const Mix *m, const ArgandShadeCell cells[2], const double cover[2][POINTS], uint64_t sample,
                             ArgandCellPoint place, ArgandShadeCell *out)
{
    if (m->options.blend == ARGAND_BLEND_DISSOLVE) return dissolved(how, m, cells, cover, sample, place, out);
    Table t;
    ArgandResult result = table_of(m, cover[0], cover[1], &t);
    if (result != ARGAND_RESULT_OK) return result;
    bool unchanged = true, taken = true, level = true;
    const ArgandRgba *first = NULL;
    for (unsigned k = 0; k < 4; ++k) {
        if (!t.seen[k >> 1][k & 1]) continue;
        const ArgandRgba *color = &t.color[k >> 1][k & 1];
        if (!first) first = color;
        unchanged = unchanged && same(*color, m->below[k >> 1]);
        taken = taken && same(*color, m->above[k & 1]);
        level = level && same(*color, *first);
    }
    if (unchanged || taken) { *out = cells[!unchanged]; return ARGAND_RESULT_OK; }
    if (!how->fit.terminal) {
        /* A full block under glass is all of one color, and stays the character it is. */
        const bool block = cells[0].glyph.count && !cells[1].glyph.count && !t.seen[0][0] && !t.seen[0][1] && !same(t.color[0][0], t.color[1][0]);
        if (level && !block) { *out = bare(*first); return ARGAND_RESULT_OK; }
        /* A shape that keeps to two colors, whatever lies on its other side, is the closest there is: it stays. */
        for (unsigned above = 2; above--;) {
            ArgandRgba color[2];
            if (!cells[above].glyph.count || !stands(&t, above, color)) continue;
            ArgandShadeCell made = cells[above];
            made.style = (ArgandCellStyle){.foreground = color[1], .background = color[0]};
            *out = made;
            return ARGAND_RESULT_OK;
        }
    }
    ArgandRgba points[POINTS];
    for (unsigned i = 0; i < POINTS; ++i) {
        const double kb = cover[0][i], ka = cover[1][i];
        if ((kb <= 0 || kb >= 1) && (ka <= 0 || ka >= 1)) { points[i] = t.color[kb >= 1][ka >= 1]; continue; }
        /* A shade is alike everywhere, and a bar in its rows: the point before, or the one above, is often the same mix. */
        const unsigned back = i && cover[0][i - 1] == kb && cover[1][i - 1] == ka ? 1 : i >= ACROSS && cover[0][i - ACROSS] == kb && cover[1][i - ACROSS] == ka ? ACROSS : 0;
        if (back) { points[i] = points[i - back]; continue; }
        result = mix(m, false, argand_ink_mixed(m->below[1], m->below[0], kb), argand_ink_mixed(m->above[1], m->above[0], ka), 0, &points[i]);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return argand_cell_blend_points(how, points, place, out);
}

ArgandResult argand_cell_blend_at(const CellBlend *how, const ArgandShadeCell *below, const ArgandShadeCell *above, const double shares[2],
                                  uint64_t index, ArgandCellPoint place, ArgandShadeCell *out)
{
    ArgandShadeCell cells[2] = {*below, *above};
    Mix m = {.options = how->composite, .shares = {shares[0], shares[1]}};
    m.options.method = ARGAND_COMPOSITE_METHOD_CHANNELS;
    m.options.glyphs = 0;
    const bool under = inked(below), over = inked(above);
    /* Nothing lies above: every cell of a pane but the few it touches. */
    if (!over && !above->style.background.alpha && m.options.operation == ARGAND_COMPOSITE_SOURCE_OVER) { *out = *below; return ARGAND_RESULT_OK; }
    m.below[0] = below->style.background;
    m.below[1] = under ? ink_of(below) : m.below[0];
    m.above[0] = above->style.background;
    m.above[1] = over ? ink_of(above) : m.above[0];
    double cover[2][POINTS] = {{0}};
    const uint64_t sample = m.options.sample_index + index;
    if (how->composite.method == ARGAND_COMPOSITE_METHOD_SUBCELL && below->columns != 2 && above->columns != 2 &&
        (!under || argand_cell_glyph_cover(below->glyph, cover[0])) && (!over || argand_cell_glyph_cover(above->glyph, cover[1]))) {
        if (!over) cells[1] = bare(m.above[0]);
        cells[1].style.foreground = over ? m.above[1] : cells[1].style.foreground;
        return pictures(how, &m, cells, (const double (*)[POINTS])cover, sample, place, out);
    }
    return channels(&m, below, above, sample, out);
}

static bool cell_valid(const ArgandShadeCell *cell) { return cell && (!cell->glyph.count || (cell->glyph.data && (cell->columns == 1 || cell->columns == 2))); }

ArgandResult argand_cell_blend(const ArgandShadeCell *below, const ArgandShadeCell *above, const ArgandCellBlendOptions *options, ArgandShadeCell *out)
{
    if (!out || !cell_valid(below) || !cell_valid(above) || (options && !argand_cell_composite_valid(&options->composite))) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandFitTerminal terminal;
    if (options && options->terminal) {
        const ArgandResult result = argand_fit_terminal(options->terminal, ARGAND_FIT_OKLAB, &terminal);
        if (result != ARGAND_RESULT_OK) return result;
    }
    const CellBlend how = argand_cell_blend_ready(options ? &options->composite : NULL, ARGAND_GLYPHS_AS_DRAWN, options && options->terminal ? &terminal : NULL);
    return argand_cell_blend_at(&how, below, above, (const double[2]){1, 1}, 0, options ? options->cell : (ArgandCellPoint){0}, out);
}
