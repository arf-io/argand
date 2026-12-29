/* The character and the two colors closest to the samples of a cell. */
#include "cell_fit_internal.h"
#include "color_internal.h"
#include "present_internal.h"

#include <string.h>

#include "glyph_geometry.inc"

enum { ACROSS = 4, DOWN = 8, FINE = ACROSS * DOWN, ALL_GLYPHS = 31, NEAREST_WEDGES = 3, NEAREST_MOST = 2 * NEAREST_WEDGES };

/* A color to measure with: its place on the axes times alpha, and alpha. In linear light and in sRGB each axis is drawn
 * out by the root of the light its color carries, so that a square of a distance counts them by that light. */
typedef struct Tone { double v[4]; } Tone;

/* The roots of 0.2126, 0.7152 and 0.0722. */
static const double root[3] = {0.46108567533594014, 0.845694980474639, 0.26870057685088805};

static Tone tone_of(ArgandRgba c, ArgandFitAxes axes)
{
    if (!c.alpha) return (Tone){{0}};
    if (axes != ARGAND_FIT_OKLAB) {
        const double a = c.alpha / 255.0;
        const uint8_t byte[3] = {c.red, c.green, c.blue};
        Tone out = {{0, 0, 0, a}};
        for (unsigned k = 0; k < 3; ++k) out.v[k] = (axes == ARGAND_FIT_SRGB ? byte[k] / 255.0 : argand_srgb_decode_byte(byte[k])) * root[k] * a;
        return out;
    }
    const double r = argand_srgb_decode_byte(c.red), g = argand_srgb_decode_byte(c.green), b = argand_srgb_decode_byte(c.blue), a = c.alpha / 255.0;
    if (c.red == c.green && c.green == c.blue) return (Tone){{argand_cbrt(r) * a, 0, 0, a}};
    const double l = argand_cbrt(0.4122214708*r + 0.5363325363*g + 0.0514459929*b);
    const double m = argand_cbrt(0.2119034982*r + 0.6806995451*g + 0.1073969566*b);
    const double s = argand_cbrt(0.0883024619*r + 0.2817188376*g + 0.6299787005*b);
    return (Tone){{(0.2104542553*l + 0.7936177850*m - 0.0040720468*s) * a, (1.9779984951*l - 2.4285922050*m + 0.4505937099*s) * a,
                   (0.0259040371*l + 0.7827717662*m - 0.8086757660*s) * a, a}};
}

/* How light a color is, from 0 for black to 1 for white, and that light by itself: grey on the axes of a cell without colors. */
static double light_of(const double v[3], ArgandFitAxes axes) { return axes == ARGAND_FIT_OKLAB ? v[0] : v[0] * root[0] + v[1] * root[1] + v[2] * root[2]; }

static void only_light(double v[3], ArgandFitAxes axes)
{
    v[0] = light_of(v, axes);
    v[1] = v[2] = 0;
}

static ArgandResult color_of(Tone sum, unsigned count, ArgandFitSpace space, ArgandRgba *out)
{
    const double alpha = sum.v[3];
    *out = (ArgandRgba){0};
    if (alpha < count / 510.0) return ARGAND_RESULT_OK;
    const uint8_t opacity = (uint8_t)(alpha / count * 255 + .5);
    if (space.axes != ARGAND_FIT_OKLAB) {
        uint8_t byte[3];
        for (unsigned k = 0; k < 3; ++k) {
            const double value = sum.v[k] / alpha / root[k];
            byte[k] = space.axes == ARGAND_FIT_SRGB ? (uint8_t)(fmin(value, 1) * 255 + .5) : argand_srgb_encode_byte(value);
        }
        *out = (ArgandRgba){byte[0], byte[1], byte[2], opacity};
        return ARGAND_RESULT_OK;
    }
    const double light = sum.v[0] / alpha, a = sum.v[1] / alpha, b = sum.v[2] / alpha;
    if (space.gamut != ARGAND_GAMUT_CLIP) {
        const ArgandResult result = argand_color_to_rgba((ArgandColor){.space = ARGAND_COLOR_OKLAB, .channel = {light, a, b}, .alpha = 1}, space.gamut, out);
        out->alpha = result == ARGAND_RESULT_OK ? opacity : 0;
        return result;
    }
    double l = light + 0.3963377774*a + 0.2158037573*b, m = light - 0.1055613458*a - 0.0638541728*b, s = light - 0.0894841775*a - 1.2914855480*b;
    l *= l * l;
    m *= m * m;
    s *= s * s;
    *out = (ArgandRgba){argand_srgb_encode_byte(fmax(0, 4.0767416621*l - 3.3077115913*m + 0.2309699292*s)),
                        argand_srgb_encode_byte(fmax(0, -1.2684380046*l + 2.6097574011*m - 0.3413193965*s)),
                        argand_srgb_encode_byte(fmax(0, -0.0041960863*l - 0.7034186147*m + 1.7076147010*s)),
                        opacity};
    return ARGAND_RESULT_OK;
}

static unsigned bits(uint32_t v)
{
    v -= v >> 1 & 0x55555555u;
    v = (v & 0x33333333u) + (v >> 2 & 0x33333333u);
    return ((v + (v >> 4)) & 0x0f0f0f0fu) * 0x01010101u >> 24;
}

static void add(Tone *sum, const Tone *t) { for (unsigned k = 0; k < 4; ++k) sum->v[k] += t->v[k]; }

static double square(const Tone *t) { return t->v[0]*t->v[0] + t->v[1]*t->v[1] + t->v[2]*t->v[2] + t->v[3]*t->v[3]; }

typedef struct Fit {
    const Tone *tone;
    unsigned count;
    uint32_t all;
    /* Some samples are clearer than others: those belong to the background, so a shape is tried both ways round. */
    bool clear;
    bool wide;                  /* The blocks U+2580 to U+259F are two cells wide here: none of them. */
    bool halves_lack;           /* The terminal has no upper and lower half. */
    struct Duo *duo;            /* Two colors that are given (see below), and not looked for. */
    Tone whole;
    /* The best so far: what its two colors explain of the samples, the
     * samples under its ink, and its glyph. */
    double explained;
    uint32_t mask;
    Tone ink;
    const char *glyph;
} Fit;

static void duo_shape(const Fit *f, uint32_t mask, const char *glyph);

/* U+2580 to U+259F. */
static bool block(const char *glyph) { return !strncmp(glyph, "\xe2\x96", 2) && (unsigned char)glyph[2] < 0xa0; }

static bool absent(const Fit *f, const char *glyph)
{
    return (f->wide && block(glyph)) || (f->halves_lack && (!strcmp(glyph, "\xe2\x96\x80") || !strcmp(glyph, "\xe2\x96\x84")));
}

static void candidate(Fit *f, uint32_t mask, const char *glyph)
{
    if (!mask || mask == f->all || absent(f, glyph)) return;
    if (f->duo) { duo_shape(f, mask, glyph); return; }
    Tone ink = {{0}}, paper;
    unsigned inked = 0;
    for (unsigned i = 0; i < f->count; ++i) if (mask >> i & 1) { add(&ink, &f->tone[i]); ++inked; }
    for (unsigned k = 0; k < 4; ++k) paper.v[k] = f->whole.v[k] - ink.v[k];
    if (f->clear && ink.v[3] / inked + 1.0 / 512 < paper.v[3] / (f->count - inked)) return;
    const double explained = square(&ink) / inked + square(&paper) / (f->count - inked);
    if (explained <= f->explained * (1 + 1e-9)) return;
    f->explained = explained;
    f->mask = mask;
    f->ink = ink;
    f->glyph = glyph;
}

static unsigned widest(const Fit *f, double *low, double *high)
{
    unsigned channel = 0;
    double range = -1;
    for (unsigned k = 0; k < 4; ++k) {
        double least = f->tone[0].v[k], most = least;
        for (unsigned i = 1; i < f->count; ++i) {
            least = fmin(least, f->tone[i].v[k]);
            most = fmax(most, f->tone[i].v[k]);
        }
        if (most - least > range) { range = most - least; channel = k; *low = least; *high = most; }
    }
    return channel;
}

/* Whether the samples differ by more than a byte's step in some color, where the axes are drawn out and the step is shorter. */
static bool drawn_out(const Fit *f, ArgandFitAxes axes)
{
    for (unsigned k = 0; k < 3 && axes != ARGAND_FIT_OKLAB; ++k) {
        double least = f->tone[0].v[k], most = least;
        for (unsigned i = 1; i < f->count; ++i) {
            least = fmin(least, f->tone[i].v[k]);
            most = fmax(most, f->tone[i].v[k]);
        }
        if (most - least > root[k] / 256) return true;
    }
    return false;
}

/* The grid is exactly the parts of the glyphs: split the samples in the
 * order of the channel that varies most, at every place. */
static void split_parts(Fit *f, unsigned channel, const char (*glyphs)[5])
{
    unsigned order[8];
    for (unsigned i = 0; i < f->count; ++i) {
        unsigned at = i;
        for (; at && f->tone[order[at - 1]].v[channel] < f->tone[i].v[channel]; --at) order[at] = order[at - 1];
        order[at] = i;
    }
    uint32_t mask = 0;
    for (unsigned i = 0; i + 1 < f->count; ++i) {
        mask |= 1u << order[i];
        candidate(f, mask, glyphs[mask]);
        if (f->clear) candidate(f, mask ^ f->all, glyphs[mask ^ f->all]);
    }
}

/* Which samples belong to the lighter or stronger of two colors: above the
 * middle of the channel that varies most, then nearer to the mean of those. */
static uint32_t split_fine(const Fit *f, unsigned channel, double middle)
{
    uint32_t mask = 0;
    for (unsigned i = 0; i < f->count; ++i) if (f->tone[i].v[channel] > middle) mask |= 1u << i;
    Tone in = {{0}}, out;
    const unsigned count = bits(mask);
    if (!count || count == f->count) return mask;
    for (unsigned i = 0; i < f->count; ++i) if (mask >> i & 1) add(&in, &f->tone[i]);
    for (unsigned k = 0; k < 4; ++k) {
        out.v[k] = (f->whole.v[k] - in.v[k]) / (f->count - count);
        in.v[k] /= count;
    }
    const double level = (square(&in) - square(&out)) / 2;
    uint32_t nearer = 0;
    for (unsigned i = 0; i < f->count; ++i) {
        double along = 0;
        for (unsigned k = 0; k < 4; ++k) along += f->tone[i].v[k] * (in.v[k] - out.v[k]);
        if (along > level) nearer |= 1u << i;
    }
    return nearer;
}

/* Parts of two columns: each takes the side most of its samples are on, and
 * on a tie the rarer side, so that thin lines stay. */
static void vote(Fit *f, uint32_t split, unsigned rows, const char (*glyphs)[5])
{
    static const unsigned char starts[3][5] = {{0, 4, 8}, {0, 3, 5, 8}, {0, 2, 4, 6, 8}};
    const unsigned char *start = starts[rows - 2];
    const bool rare = bits(split) <= FINE / 2;
    uint32_t mask = 0;
    unsigned parts = 0;
    for (unsigned k = 0; k < rows * 2; ++k) {
        const unsigned top = start[k / 2], height = start[k / 2 + 1] - top;
        const uint32_t column = (k % 2 ? 0xccccccccu : 0x33333333u) >> (FINE - height * ACROSS), part = column << top * ACROSS;
        const unsigned on = 2 * bits(split & part), size = 2 * height;
        if (on > size || (on == size && rare)) { mask |= part; parts |= 1u << k; }
    }
    candidate(f, mask, glyphs[parts]);
    if (f->clear) candidate(f, mask ^ f->all, glyphs[parts ^ ((1u << rows * 2) - 1)]);
}

static void nearest(Fit *f, uint32_t split, const GlyphShape *shapes, unsigned count, unsigned keep)
{
    unsigned distance[NEAREST_MOST], chosen[NEAREST_MOST], used = 0;
    if (f->clear || f->duo) keep *= 2;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned off = bits(split ^ shapes[i].mask), d = off < FINE - off ? off : FINE - off;
        unsigned at = used;
        for (; at && distance[at - 1] > d; --at) if (at < keep) { distance[at] = distance[at - 1]; chosen[at] = chosen[at - 1]; }
        if (at < keep) { distance[at] = d; chosen[at] = i; if (used < keep) ++used; }
    }
    for (unsigned i = 0; i < used; ++i) candidate(f, shapes[chosen[i]].mask, shapes[chosen[i]].utf8);
}

static void blend(const Tone *coarse, unsigned rows, Tone fine[FINE])
{
    for (unsigned y = 0; y < DOWN; ++y) {
        const double down = fmin(fmax((y + .5) * rows / DOWN - .5, 0), rows - 1);
        const unsigned top = down >= rows - 1 ? rows - 2 : (unsigned)down;
        for (unsigned x = 0; x < ACROSS; ++x) {
            const double v = down - top, u = fmin(fmax(x / 2.0 - .25, 0), 1);
            const Tone *t = coarse + top * 2;
            for (unsigned k = 0; k < 4; ++k)
                fine[y * ACROSS + x].v[k] = (t[0].v[k] * (1 - u) + t[1].v[k] * u) * (1 - v) + (t[2].v[k] * (1 - u) + t[3].v[k] * u) * v;
        }
    }
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

/* A coarser grid gives each of the 4 x 8 samples the one it lies in: the character keeps the edges where they were seen. */
static ArgandResult shapes(const ArgandRgba *samples, ArgandCellSize grid, uint32_t way, ArgandByteView *glyph, ArgandCellStyle *style)
{
    const bool coarse = grid.columns == 2 && grid.rows >= 2 && grid.rows <= 4;
    if (!samples || !glyph || !style || !(coarse || (grid.columns == ACROSS && grid.rows == DOWN))) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandRgba fine[FINE];
    if (coarse) for (unsigned i = 0; i < FINE; ++i) fine[i] = samples[(2 * (i / ACROSS) + 1) * grid.rows / (2 * DOWN) * 2 + i % ACROSS / 2];
    const ArgandRgba *points = coarse ? fine : samples;
    if (way == ARGAND_GLYPH_SET_GLOW) return argand_cell_glow(points, glyph, style);
    return argand_cell_shapes_in(points, way == ARGAND_GLYPH_SET_SHADES ? ARGAND_SHAPE_SET_SHADES : way == ARGAND_GLYPH_SET_SHAPES_SEXTANTS ? ARGAND_SHAPE_SET_SEXTANTS : ARGAND_SHAPE_SET_SHAPES,
                                 glyph, style);
}

/* The shapes of the sets, and the half blocks: all that a split of the samples suggests. */
static void split_shapes(Fit *f, uint32_t split, uint32_t glyphs, bool turned)
{
    candidate(f, 0x0000ffffu, glyph_quadrants[3]);
    candidate(f, 0x33333333u, glyph_quadrants[5]);
    if (turned) {
        candidate(f, 0xffff0000u, glyph_quadrants[12]);
        candidate(f, 0xccccccccu, glyph_quadrants[10]);
    }
    if (glyphs & ARGAND_GLYPH_SET_QUADRANTS) vote(f, split, 2, glyph_quadrants);
    /* No wedge has an edge that is level or upright: with the wedges one came out as teeth. */
    const bool straight = (split & 0x11111111u) * 15 == split || (split & 15) * 0x11111111u == split;
    if (glyphs & (ARGAND_GLYPH_SET_EIGHTHS | ARGAND_GLYPH_SET_WEDGES)) nearest(f, split, glyph_eighths, sizeof glyph_eighths / sizeof *glyph_eighths, 1);
    if (glyphs & ARGAND_GLYPH_SET_SEXTANTS) vote(f, split, 3, glyph_sextants);
    if (glyphs & ARGAND_GLYPH_SET_OCTANTS) vote(f, split, 4, glyph_octants);
    if (glyphs & ARGAND_GLYPH_SET_WEDGES && !straight) nearest(f, split, glyph_wedges, sizeof glyph_wedges / sizeof *glyph_wedges, NEAREST_WEDGES);
}

/* In true color. HALF_BLOCKS alone, which argand_cell_fit does not take, is just those. */
static ArgandResult fit_true(const ArgandRgba *samples, ArgandCellSize grid, uint32_t glyphs, const ArgandFitTerminal *t, ArgandFitSpace space,
                             ArgandByteView *glyph, ArgandCellStyle *style)
{
    if (glyphs == ARGAND_GLYPH_SET_SHAPES || glyphs == ARGAND_GLYPH_SET_SHADES || glyphs == ARGAND_GLYPH_SET_SHAPES_SEXTANTS || glyphs == ARGAND_GLYPH_SET_GLOW)
        return shapes(samples, grid, glyphs, glyph, style);
    const bool coarse = grid.columns == 2 && grid.rows >= 2 && grid.rows <= 4;
    if (!samples || !glyph || !style || (glyphs & ~(uint32_t)ALL_GLYPHS && glyphs != ARGAND_GLYPH_SET_HALF_BLOCKS) || !(coarse || (grid.columns == ACROSS && grid.rows == DOWN)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!glyphs) glyphs = ARGAND_GLYPH_SET_FINEST;
    unsigned count = grid.columns * grid.rows, alike = 1;
    while (alike < count && same(samples[alike], samples[0])) ++alike;
    if (alike == count) {
        *glyph = (ArgandByteView){" ", 1};
        *style = (ArgandCellStyle){.foreground = samples[0], .background = samples[0]};
        return ARGAND_RESULT_OK;
    }
    Tone tone[FINE], fine[FINE];
    for (unsigned i = 0; i < count; ++i) {
        unsigned from = i;
        if (i && same(samples[i], samples[i - 1])) from = i - 1;
        else if (i >= grid.columns && same(samples[i], samples[i - grid.columns])) from = i - grid.columns;
        tone[i] = from < i ? tone[from] : tone_of(samples[i], space.axes);
    }
    const bool exact = coarse && glyphs == (grid.rows == 2 ? ARGAND_GLYPH_SET_QUADRANTS : grid.rows == 3 ? ARGAND_GLYPH_SET_SEXTANTS : ARGAND_GLYPH_SET_OCTANTS);
    Fit f = {.tone = tone, .count = count, .wide = t && t->wide, .halves_lack = t && t->lacks & ARGAND_GLYPH_SET_HALF_BLOCKS};
    if (coarse && !exact) {
        blend(tone, grid.rows, fine);
        f.tone = fine;
        f.count = FINE;
    }
    f.all = f.count == FINE ? UINT32_MAX : (1u << f.count) - 1;
    double squares = 0;
    for (unsigned i = 0; i < f.count; ++i) {
        f.clear = f.clear || f.tone[i].v[3] != f.tone[0].v[3];
        add(&f.whole, &f.tone[i]);
        squares += square(&f.tone[i]);
    }
    const double flat = square(&f.whole) / f.count;
    double low = 0, high = 0;
    const unsigned channel = widest(&f, &low, &high);
    if (high - low > 1.0 / 256 || drawn_out(&f, space.axes)) {
        f.explained = flat;
        if (exact) {
            split_parts(&f, channel, grid.rows == 2 ? glyph_quadrants : grid.rows == 3 ? glyph_sextants : glyph_octants);
        } else {
            const uint32_t split = split_fine(&f, channel, (low + high) / 2);
            split_shapes(&f, split, glyphs, f.clear);
        }
    }
    /* A shape that takes away little of the difference is noise. */
    if (!f.glyph || squares - f.explained > .95 * (squares - flat)) {
        ArgandRgba mean;
        const ArgandResult result = color_of(f.whole, f.count, space, &mean);
        if (result != ARGAND_RESULT_OK) return result;
        *glyph = (ArgandByteView){" ", 1};
        *style = (ArgandCellStyle){.foreground = mean, .background = mean};
        return ARGAND_RESULT_OK;
    }
    const unsigned inked = bits(f.mask);
    Tone paper;
    for (unsigned k = 0; k < 4; ++k) paper.v[k] = f.whole.v[k] - f.ink.v[k];
    ArgandCellStyle colors;
    ArgandResult result = color_of(f.ink, inked, space, &colors.foreground);
    if (result == ARGAND_RESULT_OK) result = color_of(paper, f.count - inked, space, &colors.background);
    if (result != ARGAND_RESULT_OK) return result;
    *glyph = (ArgandByteView){f.glyph, strlen(f.glyph)};
    *style = (ArgandCellStyle){.foreground = colors.foreground, .background = colors.background};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cell_fit_glyph(const ArgandRgba *samples, ArgandCellSize grid, uint32_t glyphs, ArgandByteView *glyph, ArgandCellStyle *style)
{
    return glyphs == ARGAND_GLYPH_SET_HALF_BLOCKS ? ARGAND_RESULT_INVALID_ARGUMENT : fit_true(samples, grid, glyphs, NULL, (ArgandFitSpace){0}, glyph, style);
}

/* ---- For a terminal of fewer colors ---- */

/* The order of the repertoire, by which equally good characters are chosen. */
enum { RANK_SPACE, RANK_FULL, RANK_HALVES, RANK_QUADRANTS, RANK_EIGHTHS, RANK_SEXTANTS, RANK_OCTANTS, RANK_WEDGES, RANK_SHADES, RANK_BRAILLE, RANK_ASCII };
enum { MOST_NEAR = 4, DOTS = 8 };

typedef struct Choice { double error; unsigned rank, ink, paper; const char *glyph; } Choice;

/* Two entries of the palette, how far each sample is from either, and the best choice so far. */
typedef struct Duo {
    const ArgandFitTerminal *terminal;
    unsigned ink, paper;
    double to_ink[FINE], to_paper[FINE], along[FINE];
    Choice *best;
} Duo;

static double apart(const double *a, const double *b)
{
    double sum = 0;
    for (unsigned k = 0; k < 3; ++k) sum += (a[k] - b[k]) * (a[k] - b[k]);
    return sum;
}

static void choose(Choice *best, Choice next)
{
    const bool less = next.error < best->error * (1 - 1e-6) - 1e-12, alike = next.error <= best->error * (1 + 1e-6) + 1e-12;
    if (!best->glyph || less || (alike && next.rank < best->rank)) *best = next;
}

static unsigned rank_of(const char *glyph)
{
    const unsigned char *b = (const unsigned char *)glyph;
    if (b[0] == 0xe2) {
        const unsigned scalar = 0x2580 + (b[1] - 0x96u) * 64 + (b[2] - 0x80u);
        return scalar == 0x2580 || scalar == 0x2584 || scalar == 0x258c || scalar == 0x2590 ? RANK_HALVES : scalar >= 0x2596 ? RANK_QUADRANTS : RANK_EIGHTHS;
    }
    return b[1] == 0x9c ? RANK_OCTANTS : b[2] < 0xac || (b[2] == 0xac && b[3] < 0xbc) ? RANK_SEXTANTS : b[2] > 0xad || (b[2] == 0xad && b[3] > 0xaf) ? RANK_OCTANTS : RANK_WEDGES;
}

/* A shape in the two colors, one way round and the other; in a terminal without colors the ink is always the white. */
static void duo_shape(const Fit *f, uint32_t mask, const char *glyph)
{
    const Duo *d = f->duo;
    double error = 0, turned = 0;
    for (unsigned i = 0; i < FINE; ++i) {
        const bool on = mask >> i & 1;
        error += on ? d->to_ink[i] : d->to_paper[i];
        turned += on ? d->to_paper[i] : d->to_ink[i];
    }
    const unsigned rank = rank_of(glyph);
    choose(d->best, (Choice){error, rank, d->ink, d->paper, glyph});
    if (d->terminal->depth != ARGAND_DEPTH_MONO) choose(d->best, (Choice){turned, rank, d->paper, d->ink, glyph});
}

/* As much ink as the mix has: the mean of the cell counts most, and where the ink lies a little. */
static void duo_ramp(const Fit *f, const Tone *mean, double cover, uint32_t mask, const char *glyph, unsigned rank)
{
    const Duo *d = f->duo;
    if (absent(f, glyph)) return;
    const double *ink = d->terminal->tone[d->ink], *paper = d->terminal->tone[d->paper];
    double middle[3], fine = 0;
    for (unsigned k = 0; k < 3; ++k) middle[k] = paper[k] + (ink[k] - paper[k]) * cover;
    /* A shade or a letter is the same everywhere in its cell; the others have their ink where it is. */
    if (!mask) for (unsigned i = 0; i < FINE; ++i) fine += apart(f->tone[i].v, middle);
    else for (unsigned i = 0; i < FINE; ++i) fine += mask >> i & 1 ? d->to_ink[i] : d->to_paper[i];
    choose(d->best, (Choice){FINE * apart(mean->v, middle) + .25 * fine, rank, d->ink, d->paper, glyph});
}

static const char *const ascii_ramp[10] = {" ", ".", ":", "-", "=", "+", "*", "#", "%", "@"};

/* The parts of 2 x 4 that are lit when `lit` of them are: in the order of a dither, which starts elsewhere in the cells of
 * odd columns and of odd rows. Four of them are a chessboard that goes on from cell to cell. */
static uint32_t dither(unsigned lit, ArgandCellPoint cell)
{
    static const unsigned char order[DOTS] = {0, 4, 3, 7, 1, 5, 2, 6};
    const unsigned right = cell.y & 1, below = (cell.x & 1) * 2 + (cell.y & 1);
    uint32_t parts = 0;
    for (unsigned i = 0; i < lit; ++i) {
        const unsigned x = (order[i] % 2 + right) % 2, y = (order[i] / 2 + below) % 4;
        parts |= 1u << (y * 2 + x);
    }
    return parts;
}

static uint32_t parts_mask(uint32_t parts, unsigned rows);

static const char *dots(uint32_t parts)
{
    static const unsigned char bit[DOTS] = {0, 3, 1, 4, 2, 5, 6, 7};        /* Where Unicode has each of the parts. */
    unsigned number = 0;
    for (unsigned k = 0; k < DOTS; ++k) if (parts >> k & 1) number |= 1u << bit[k];
    return argand_braille_glyphs[number];
}

static void ramps(const Fit *f, const Tone *mean, uint32_t glyphs, ArgandCellPoint cell)
{
    static const char *const shades[3] = {"\xe2\x96\x91", "\xe2\x96\x92", "\xe2\x96\x93"};
    static const char *const lower[7] = {"\xe2\x96\x81", "\xe2\x96\x82", "\xe2\x96\x83", "\xe2\x96\x84", "\xe2\x96\x85", "\xe2\x96\x86", "\xe2\x96\x87"};
    double share = 0;
    for (unsigned i = 0; i < FINE; ++i) share += f->duo->along[i] / FINE;
    if (f->duo->terminal->ascii) {
        const unsigned at = (unsigned)fmin(fmax(share * 9 + .5, 1), 8);
        duo_ramp(f, mean, at / 9.0, 0, ascii_ramp[at], RANK_ASCII);
        return;
    }
    const unsigned nearest = (unsigned)fmin(fmax(share * 8 + .5, 1), 7), quarters = (unsigned)fmin(fmax(share * 4 + .5, 1), 3);
    if (glyphs & ARGAND_GLYPH_SET_SHADES) duo_ramp(f, mean, quarters / 4.0, 0, shades[quarters - 1], RANK_SHADES);
    /* Where the ink lies counts as well, so the best is up to an eighth further from the half than the mix is. With the
     * nearest alone a cell could be a space again between one dot and two. */
    const unsigned further = share < .5 ? nearest - 1 : nearest + 1;
    for (unsigned way = 0; way < 2; ++way) {
        const unsigned eighths = way ? further : nearest;
        if (eighths < 1 || eighths > 7) break;
        if (glyphs & ARGAND_GLYPH_SET_EIGHTHS) {
            duo_ramp(f, mean, eighths / 8.0, UINT32_MAX << (8 - eighths) * ACROSS, lower[eighths - 1], eighths == 4 ? RANK_HALVES : RANK_EIGHTHS);
            const uint32_t row = (1u << eighths / 2) - 1;       /* From the left as well, where the samples have such an edge. */
            if (eighths == 2 || eighths == 6) duo_ramp(f, mean, eighths / 8.0, row * 0x11111111u, glyph_eighths[eighths == 2 ? 6 : 7].utf8, RANK_EIGHTHS);
            if (eighths == 4) duo_ramp(f, mean, .5, row * 0x11111111u, glyph_quadrants[5], RANK_HALVES);
        }
        const uint32_t lit = dither(eighths, cell);
        if (glyphs & ARGAND_GLYPH_SET_OCTANTS) duo_ramp(f, mean, eighths / 8.0, parts_mask(lit, 4), glyph_octants[lit], RANK_OCTANTS);
        if (glyphs & ARGAND_GLYPH_SET_BRAILLE) duo_ramp(f, mean, eighths / 8.0, parts_mask(lit, 4), dots(lit), RANK_BRAILLE);
    }
}

/* The sets under the names that are ways of their own in true color. */
static uint32_t shown_sets(uint32_t glyphs)
{
    const uint32_t shapes = ARGAND_GLYPH_SET_OCTANTS | ARGAND_GLYPH_SET_EIGHTHS | ARGAND_GLYPH_SET_WEDGES;
    switch (glyphs) {
    case 0: return ARGAND_GLYPH_SET_QUADRANTS | ARGAND_GLYPH_SET_SHADES | ARGAND_GLYPH_SET_BRAILLE;
    case ARGAND_GLYPH_SET_SHAPES: return shapes | ARGAND_GLYPH_SET_BRAILLE;
    case ARGAND_GLYPH_SET_SHADES: return shapes | ARGAND_GLYPH_SET_SHADES;
    case ARGAND_GLYPH_SET_GLOW: return ARGAND_GLYPH_SET_GLOW | ARGAND_GLYPH_SET_BRAILLE;
    case ARGAND_GLYPH_SET_SHAPES_SEXTANTS: return shapes | ARGAND_GLYPH_SET_SEXTANTS | ARGAND_GLYPH_SET_BRAILLE;
    default: return glyphs;
    }
}

enum { WITH_OTHERS = ALL_GLYPHS | ARGAND_GLYPH_SET_SHADES | ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE };

bool argand_fit_sets_valid(uint32_t glyphs)
{
    return !(glyphs & ~(uint32_t)WITH_OTHERS) || glyphs == ARGAND_GLYPH_SET_SHAPES || glyphs == ARGAND_GLYPH_SET_SHAPES_SEXTANTS || glyphs == ARGAND_GLYPH_SET_GLOW;
}

/* The samples as the terminal could show them at best: 4 x 8, opaque, and without a color where it has none. */
static bool shown_samples(const ArgandRgba *samples, ArgandCellSize grid, uint32_t glyphs, const ArgandFitTerminal *t, Tone tone[FINE])
{
    const bool coarse = grid.columns == 2;
    const bool exact = coarse && !(glyphs & ALL_GLYPHS & ~(uint32_t)(grid.rows == 2 ? ARGAND_GLYPH_SET_QUADRANTS : grid.rows == 3 ? ARGAND_GLYPH_SET_SEXTANTS : ARGAND_GLYPH_SET_OCTANTS));
    Tone seen[FINE] = {{{0}}};      /* gcc 16 does not see that the grid fills what is read of it */
    bool any = false;
    for (unsigned i = 0; i < grid.columns * grid.rows; ++i) {
        ArgandRgba color = {t->matte.red, t->matte.green, t->matte.blue, 255};
        any = any || samples[i].alpha;
        (void)argand_rgba_composite(color, samples[i], NULL, &color);
        seen[i] = tone_of(color, t->axes);
        if (t->depth == ARGAND_DEPTH_MONO) only_light(seen[i].v, t->axes);
    }
    if (!coarse) memcpy(tone, seen, sizeof seen);
    else if (!exact) blend(seen, grid.rows, tone);
    else for (unsigned i = 0; i < FINE; ++i) tone[i] = seen[(2 * (i / ACROSS) + 1) * grid.rows / (2 * DOWN) * 2 + i % ACROSS / 2];
    return any;
}

static ArgandResult fit_shown(const ArgandRgba *samples, ArgandCellSize grid, uint32_t glyphs, const ArgandFitTerminal *t, ArgandCellPoint cell,
                              ArgandByteView *glyph, ArgandCellStyle *style)
{
    glyphs = shown_sets(glyphs) & ~t->lacks;
    Tone tone[FINE], mean = {{0}};
    if (!shown_samples(samples, grid, glyphs, t, tone)) {
        *glyph = (ArgandByteView){" ", 1};
        *style = (ArgandCellStyle){.foreground = samples[0], .background = samples[0]};
        return ARGAND_RESULT_OK;
    }
    for (unsigned i = 0; i < FINE; ++i) add(&mean, &tone[i]);
    for (unsigned k = 0; k < 4; ++k) mean.v[k] /= FINE;
    unsigned near[MOST_NEAR], used = 0;
    double far[MOST_NEAR];
    for (unsigned i = 0; i < t->count; ++i) {
        const double d = apart(mean.v, t->tone[i]);
        unsigned at = used;
        for (; at && far[at - 1] > d; --at) if (at < MOST_NEAR) { far[at] = far[at - 1]; near[at] = near[at - 1]; }
        if (at < MOST_NEAR) { far[at] = d; near[at] = i; if (used < MOST_NEAR) ++used; }
    }
    const bool mono = t->depth == ARGAND_DEPTH_MONO;
    Choice best = {0};
    for (unsigned i = 0; i < used; ++i) {
        double error = 0;
        for (unsigned p = 0; p < FINE; ++p) error += apart(tone[p].v, t->tone[near[i]]);
        /* Without colors, white is a cell that is filled. */
        const bool fill = mono && near[i] == 1;
        const char *solid = !fill ? " " : t->ascii ? ascii_ramp[9] : !t->wide ? glyph_quadrants[15] : glyphs & ARGAND_GLYPH_SET_BRAILLE ? argand_braille_glyphs[255] : ascii_ramp[9];
        choose(&best, (Choice){error, fill ? RANK_FULL : RANK_SPACE, near[i], fill ? 0 : near[i], solid});
    }
    Duo duo = {.terminal = t, .best = &best};
    Fit f = {.tone = tone, .count = FINE, .all = UINT32_MAX, .wide = t->wide, .halves_lack = t->lacks & ARGAND_GLYPH_SET_HALF_BLOCKS, .duo = &duo};
    for (unsigned i = 0; i < used; ++i)
        for (unsigned k = i + 1; k < used; ++k) {
            /* The ink is the lighter of the two, so that along a sweep dots come to dots and no seam is where they turn. */
            const bool lighter = light_of(t->tone[near[i]], t->axes) > light_of(t->tone[near[k]], t->axes);
            duo.ink = lighter ? near[i] : near[k];
            duo.paper = lighter ? near[k] : near[i];
            const double *ink = t->tone[duo.ink], *paper = t->tone[duo.paper], length = apart(ink, paper);
            uint32_t split = 0;
            for (unsigned p = 0; p < FINE; ++p) {
                double along = 0;
                for (unsigned c = 0; c < 3; ++c) along += (tone[p].v[c] - paper[c]) * (ink[c] - paper[c]);
                duo.along[p] = fmin(fmax(along / length, 0), 1);
                duo.to_ink[p] = apart(tone[p].v, ink);
                duo.to_paper[p] = apart(tone[p].v, paper);
                if (duo.along[p] > .5) split |= 1u << p;
            }
            if (glyphs & ARGAND_GLYPH_SET_GLOW) { ramps(&f, &mean, glyphs, cell); continue; }
            if (!t->ascii && split && split != UINT32_MAX) {
                split_shapes(&f, split, glyphs, true);
                if (glyphs & ARGAND_GLYPH_SET_BRAILLE) {
                    uint32_t parts = 0;
                    for (unsigned p = 0; p < DOTS; ++p) {
                        const unsigned on = bits(split & 0x33u << (p / 2 * DOTS + p % 2 * 2));
                        if (on > 2 || (on == 2 && bits(split) <= FINE / 2)) parts |= 1u << p;
                    }
                    const uint32_t mask = parts_mask(parts, 4);
                    double error = 0;
                    for (unsigned p = 0; p < FINE; ++p) error += mask >> p & 1 ? duo.to_ink[p] : duo.to_paper[p];
                    if (mask) choose(&best, (Choice){error, RANK_BRAILLE, duo.ink, duo.paper, dots(parts)});
                }
            }
            ramps(&f, &mean, glyphs, cell);
        }
    *glyph = (ArgandByteView){best.glyph, strlen(best.glyph)};
    *style = (ArgandCellStyle){.foreground = t->color[best.ink], .background = t->color[best.paper]};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_fit_terminal(const ArgandTerminalColors *colors, ArgandFitAxes axes, ArgandFitTerminal *out)
{
    if ((unsigned)colors->depth > ARGAND_DEPTH_MONO || (unsigned)colors->width.ambiguous > ARGAND_WIDTH_TWO || (unsigned)colors->width.emoji > ARGAND_WIDTH_TWO ||
        colors->lacks & ~(uint32_t)(ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    out->depth = colors->depth;
    out->axes = axes;
    out->ascii = colors->ascii;
    out->width = colors->width;
    out->wide = colors->width.ambiguous == ARGAND_WIDTH_TWO;
    out->lacks = colors->lacks;
    out->matte = colors->matte;
    out->count = 0;
    if (colors->depth == ARGAND_DEPTH_TRUECOLOR) return ARGAND_RESULT_OK;
    static const ArgandRgba two[2] = {{0, 0, 0, 255}, {255, 255, 255, 255}};
    const ArgandPaletteView palette = colors->depth == ARGAND_DEPTH_MONO ? (ArgandPaletteView){two, 2} : colors->palette.count ? colors->palette : argand_xterm256_view();
    if (palette.count > 256) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!palette.colors) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < palette.count; ++i) {
        const ArgandRgba color = palette.colors[i];
        if (color.alpha != 255) return ARGAND_RESULT_INVALID_ARGUMENT;
        unsigned at = 0;
        while (at < out->count && !same(out->color[at], color)) ++at;
        if (at < out->count) continue;
        Tone tone = tone_of(color, axes);
        if (colors->depth == ARGAND_DEPTH_MONO) only_light(tone.v, axes);
        out->color[at] = color;
        memcpy(out->tone[at], tone.v, sizeof tone.v);
        ++out->count;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cell_fit_shown(const ArgandRgba *samples, ArgandCellSize grid, uint32_t glyphs, const ArgandFitTerminal *terminal,
                                   ArgandGamutPolicy gamut, ArgandCellPoint cell, ArgandByteView *glyph, ArgandCellStyle *style)
{
    const ArgandFitSpace space = {terminal->axes, gamut};
    const bool coarse = grid.columns == 2 && grid.rows >= 2 && grid.rows <= 4;
    if (!samples || !glyph || !style || !argand_fit_sets_valid(glyphs) || !(coarse || (grid.columns == ACROSS && grid.rows == DOWN))) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (terminal->depth != ARGAND_DEPTH_TRUECOLOR) return fit_shown(samples, grid, glyphs, terminal, cell, glyph, style);
    if (glyphs & WITH_OTHERS && glyphs != ARGAND_GLYPH_SET_SHADES) glyphs = glyphs & ALL_GLYPHS ? glyphs & ALL_GLYPHS : ARGAND_GLYPH_SET_HALF_BLOCKS;
    /* A space of the mean is left where there are no characters to choose from. */
    static const ArgandFitTerminal nothing = {.wide = true};
    if (terminal->ascii || (glyphs == ARGAND_GLYPH_SET_GLOW && terminal->lacks & ARGAND_GLYPH_SET_BRAILLE))
        return fit_true(samples, grid, ARGAND_GLYPH_SET_HALF_BLOCKS, &nothing, space, glyph, style);
    /* The ways of their own have blocks and dots among their shapes: where some of those lack, the sets they are made of. */
    if ((terminal->wide || terminal->lacks) && glyphs & (ARGAND_GLYPH_SET_SHAPES | ARGAND_GLYPH_SET_SHADES | ARGAND_GLYPH_SET_SHAPES_SEXTANTS))
        glyphs = shown_sets(glyphs) & ALL_GLYPHS;
    return fit_true(samples, grid, glyphs, terminal, space, glyph, style);
}

ArgandResult argand_cell_fit_for(const ArgandRgba *samples, ArgandCellSize grid, const ArgandCellFitOptions *options, ArgandSampledCell *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellFitOptions zero = {0}, *o = options ? options : &zero;
    ArgandFitAxes axes;
    if (o->set & ~(uint32_t)ARGAND_CELL_FIT_SET_SPACE || !argand_gamut_valid(o->gamut)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (o->space == ARGAND_COLOR_SRGB) axes = o->set & ARGAND_CELL_FIT_SET_SPACE ? ARGAND_FIT_SRGB : ARGAND_FIT_OKLAB;
    else if (o->space == ARGAND_COLOR_LINEAR_SRGB) axes = ARGAND_FIT_LINEAR;
    else if (o->space == ARGAND_COLOR_OKLAB || o->space == ARGAND_COLOR_OKLCH || o->space == ARGAND_COLOR_DEFAULT) axes = ARGAND_FIT_OKLAB;
    else return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandFitTerminal terminal;
    ArgandResult result = argand_fit_terminal(&o->terminal, axes, &terminal);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandByteView glyph;
    ArgandSampledCell cell = {0};
    result = argand_cell_fit_shown(samples, grid, o->glyphs, &terminal, o->gamut, o->cell, &glyph, &cell.style);
    if (result != ARGAND_RESULT_OK) return result;
    memcpy(cell.glyph, glyph.data, glyph.count);
    cell.glyph_size = glyph.count;
    *out = cell;
    return ARGAND_RESULT_OK;
}

bool argand_cell_glyph_share(uint32_t scalar, double *share)
{
    if (scalar >= 0x2580 && scalar <= 0x259f) {
        static const uint8_t eighths[32] = {4, 1, 2, 3, 4, 5, 6, 7, 8, 7, 6, 5, 4, 3, 2, 1, 4, 2, 4, 6, 1, 1, 2, 2, 2, 6, 4, 6, 6, 2, 4, 6};
        *share = eighths[scalar - 0x2580] / 8.0;
        return true;
    }
    if (scalar >= 0x2800 && scalar <= 0x28ff) { *share = bits(scalar - 0x2800) / 8.0; return true; }
    if (scalar >= 0x1fb00 && scalar <= 0x1fb3b) {
        unsigned parts = scalar - 0x1fb00 + 1;
        if (parts >= 0x15) ++parts;                /* The left and the right half have characters of their own. */
        if (parts >= 0x2a) ++parts;
        *share = bits(parts) / 6.0;
        return true;
    }
    if (scalar == 0x25e2 || scalar == 0x25e3) { *share = .5; return true; }     /* A corner of ARGAND_GLYPH_SET_SHAPES. */
    if (scalar >= 0x1fb3c && scalar <= 0x1fb6f) { *share = bits(glyph_wedges[scalar - 0x1fb3c].mask) / (double)FINE; return true; }
    if (scalar < 0x1cd00 || scalar > 0x1fbef) return false;
    /* Octants stand in the order of their parts, but for those that had a character before. */
    const char wanted[4] = {(char)(0xf0 | scalar >> 18), (char)(0x80 | (scalar >> 12 & 63)), (char)(0x80 | (scalar >> 6 & 63)), (char)(0x80 | (scalar & 63))};
    for (unsigned parts = scalar <= 0x1cde5 ? scalar - 0x1cd00 : 0; parts < 256; ++parts)
        if (!memcmp(glyph_octants[parts], wanted, sizeof wanted)) { *share = bits(parts) / 8.0; return true; }
    return false;
}

/* The points of parts in two columns and 2 to 4 rows. */
static uint32_t parts_mask(uint32_t parts, unsigned rows)
{
    static const unsigned char starts[3][5] = {{0, 4, 8}, {0, 3, 5, 8}, {0, 2, 4, 6, 8}};
    uint32_t mask = 0;
    for (unsigned k = 0; k < rows * 2; ++k)
        for (unsigned y = starts[rows - 2][k / 2]; parts >> k & 1 && y < starts[rows - 2][k / 2 + 1]; ++y) mask |= (k % 2 ? 12u : 3u) << y * ACROSS;
    return mask;
}

static bool table_mask(ArgandByteView glyph, const char (*table)[5], unsigned rows, uint32_t *mask)
{
    for (uint32_t parts = 1; parts < 1u << rows * 2; ++parts)
        if (strlen(table[parts]) == glyph.count && !memcmp(table[parts], glyph.data, glyph.count)) { *mask = parts_mask(parts, rows); return true; }
    return false;
}

bool argand_cell_glyph_cover(ArgandByteView glyph, double cover[32])
{
    if (glyph.count == 1 && *glyph.data == ' ') { for (unsigned i = 0; i < FINE; ++i) cover[i] = 0; return true; }
    if (glyph.count != 3 && glyph.count != 4) return false;
    const unsigned char *b = (const unsigned char *)glyph.data;
    const uint32_t scalar = glyph.count == 3 ? (b[0] & 15u) << 12 | (b[1] & 63u) << 6 | (b[2] & 63u) :
                            (b[0] & 7u) << 18 | (b[1] & 63u) << 12 | (b[2] & 63u) << 6 | (b[3] & 63u);
    uint32_t mask = 0;
    if (scalar >= 0x2589 && scalar <= 0x258f) {         /* From the left, in eighths of the width: half a point is half covered. */
        for (unsigned i = 0; i < FINE; ++i) cover[i] = fmin(fmax((0x2590 - scalar) / 2.0 - i % ACROSS, 0), 1);
        return true;
    }
    if (scalar == 0x2595) { for (unsigned i = 0; i < FINE; ++i) cover[i] = i % ACROSS == 3 ? .5 : 0; return true; }
    if (scalar >= 0x2591 && scalar <= 0x2593) { for (unsigned i = 0; i < FINE; ++i) cover[i] = (scalar - 0x2590) / 4.0; return true; }
    if (scalar == 0x2580) mask = 0x0000ffffu;
    else if (scalar >= 0x2581 && scalar <= 0x2588) mask = UINT32_MAX << (0x2588 - scalar) * ACROSS;
    else if (scalar == 0x2590) mask = 0xccccccccu;
    else if (scalar == 0x2594) mask = 0x0000000fu;
    else if (scalar == 0x25e2 || scalar == 0x25e3) mask = scalar == 0x25e2 ? 0xfeecc880u : 0xf7733110u;     /* The corners of cell_shapes.c. */
    else if (scalar >= 0x2800 && scalar <= 0x28ff) {
        static const unsigned char part[8] = {0, 2, 4, 1, 3, 5, 6, 7};      /* Unicode's order of the dots. */
        uint32_t parts = 0;
        for (unsigned k = 0; k < 8; ++k) if ((scalar - 0x2800) >> k & 1) parts |= 1u << part[k];
        mask = parts_mask(parts, 4);
    } else if (scalar >= 0x1fb3c && scalar <= 0x1fb6f) mask = glyph_wedges[scalar - 0x1fb3c].mask;
    else if (!table_mask(glyph, glyph_quadrants, 2, &mask) && !table_mask(glyph, glyph_sextants, 3, &mask) && !table_mask(glyph, glyph_octants, 4, &mask)) return false;
    for (unsigned i = 0; i < FINE; ++i) cover[i] = mask >> i & 1;
    return true;
}

ArgandResult argand_cell_fit(const ArgandRgba *samples, ArgandCellSize grid, uint32_t glyphs, ArgandSampledCell *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandByteView glyph;
    ArgandSampledCell cell = {0};
    const ArgandResult result = argand_cell_fit_glyph(samples, grid, glyphs, &glyph, &cell.style);
    if (result != ARGAND_RESULT_OK) return result;
    memcpy(cell.glyph, glyph.data, glyph.count);
    cell.glyph_size = glyph.count;
    *out = cell;
    return ARGAND_RESULT_OK;
}
