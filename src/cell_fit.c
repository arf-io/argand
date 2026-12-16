/* The character and the two colors closest to the samples of a cell. */
#include "cell_fit_internal.h"
#include "color_internal.h"

#include <string.h>

#include "glyph_geometry.inc"

enum { ACROSS = 4, DOWN = 8, FINE = ACROSS * DOWN, ALL_GLYPHS = 31, NEAREST_WEDGES = 3, NEAREST_MOST = 2 * NEAREST_WEDGES };

/* A color to measure with: OKLab times alpha, and alpha. */
typedef struct Tone { double v[4]; } Tone;

static Tone tone_of(ArgandRgba c)
{
    if (!c.alpha) return (Tone){{0}};
    const double r = argand_srgb_decode_byte(c.red), g = argand_srgb_decode_byte(c.green), b = argand_srgb_decode_byte(c.blue), a = c.alpha / 255.0;
    if (c.red == c.green && c.green == c.blue) return (Tone){{argand_cbrt(r) * a, 0, 0, a}};
    const double l = argand_cbrt(0.4122214708*r + 0.5363325363*g + 0.0514459929*b);
    const double m = argand_cbrt(0.2119034982*r + 0.6806995451*g + 0.1073969566*b);
    const double s = argand_cbrt(0.0883024619*r + 0.2817188376*g + 0.6299787005*b);
    return (Tone){{(0.2104542553*l + 0.7936177850*m - 0.0040720468*s) * a, (1.9779984951*l - 2.4285922050*m + 0.4505937099*s) * a,
                   (0.0259040371*l + 0.7827717662*m - 0.8086757660*s) * a, a}};
}

static ArgandRgba color_of(Tone sum, unsigned count)
{
    const double alpha = sum.v[3];
    if (alpha < count / 510.0) return (ArgandRgba){0};
    const double light = sum.v[0] / alpha, a = sum.v[1] / alpha, b = sum.v[2] / alpha;
    double l = light + 0.3963377774*a + 0.2158037573*b, m = light - 0.1055613458*a - 0.0638541728*b, s = light - 0.0894841775*a - 1.2914855480*b;
    l *= l * l;
    m *= m * m;
    s *= s * s;
    return (ArgandRgba){argand_srgb_encode_byte(fmax(0, 4.0767416621*l - 3.3077115913*m + 0.2309699292*s)),
                        argand_srgb_encode_byte(fmax(0, -1.2684380046*l + 2.6097574011*m - 0.3413193965*s)),
                        argand_srgb_encode_byte(fmax(0, -0.0041960863*l - 0.7034186147*m + 1.7076147010*s)),
                        (uint8_t)(alpha / count * 255 + .5)};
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
    Tone whole;
    /* The best so far: what its two colors explain of the samples, the
     * samples under its ink, and its glyph. */
    double explained;
    uint32_t mask;
    Tone ink;
    const char *glyph;
} Fit;

static void candidate(Fit *f, uint32_t mask, const char *glyph)
{
    if (!mask || mask == f->all) return;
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
    if (f->clear) keep *= 2;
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
    if (way == ARGAND_CELL_GLYPHS_GLOW) return argand_cell_glow(points, glyph, style);
    return argand_cell_shapes_in(points, way == ARGAND_CELL_GLYPHS_SHADES ? ARGAND_SHAPE_SET_SHADES : way == ARGAND_CELL_GLYPHS_SHAPES_SEXTANTS ? ARGAND_SHAPE_SET_SEXTANTS : ARGAND_SHAPE_SET_SHAPES,
                                 glyph, style);
}

ArgandResult argand_cell_fit_glyph(const ArgandRgba *samples, ArgandCellSize grid, uint32_t glyphs, ArgandByteView *glyph, ArgandCellStyle *style)
{
    if (glyphs == ARGAND_CELL_GLYPHS_SHAPES || glyphs == ARGAND_CELL_GLYPHS_SHADES || glyphs == ARGAND_CELL_GLYPHS_SHAPES_SEXTANTS || glyphs == ARGAND_CELL_GLYPHS_GLOW)
        return shapes(samples, grid, glyphs, glyph, style);
    const bool coarse = grid.columns == 2 && grid.rows >= 2 && grid.rows <= 4;
    if (!samples || !glyph || !style || glyphs & ~(uint32_t)ALL_GLYPHS || !(coarse || (grid.columns == ACROSS && grid.rows == DOWN)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!glyphs) glyphs = ARGAND_CELL_GLYPHS_FINEST;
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
        tone[i] = from < i ? tone[from] : tone_of(samples[i]);
    }
    const bool exact = coarse && glyphs == (grid.rows == 2 ? ARGAND_CELL_GLYPHS_QUADRANTS : grid.rows == 3 ? ARGAND_CELL_GLYPHS_SEXTANTS : ARGAND_CELL_GLYPHS_OCTANTS);
    Fit f = {.tone = tone, .count = count};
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
    if (high - low > 1.0 / 256) {
        f.explained = flat;
        if (exact) {
            split_parts(&f, channel, grid.rows == 2 ? glyph_quadrants : grid.rows == 3 ? glyph_sextants : glyph_octants);
        } else {
            const uint32_t split = split_fine(&f, channel, (low + high) / 2);
            candidate(&f, 0x0000ffffu, glyph_quadrants[3]);
            candidate(&f, 0x33333333u, glyph_quadrants[5]);
            if (f.clear) {
                candidate(&f, 0xffff0000u, glyph_quadrants[12]);
                candidate(&f, 0xccccccccu, glyph_quadrants[10]);
            }
            if (glyphs & ARGAND_CELL_GLYPHS_QUADRANTS) vote(&f, split, 2, glyph_quadrants);
            /* No wedge has an edge that is level or upright: with the wedges one came out as teeth. */
            const bool straight = (split & 0x11111111u) * 15 == split || (split & 15) * 0x11111111u == split;
            if (glyphs & (ARGAND_CELL_GLYPHS_EIGHTHS | ARGAND_CELL_GLYPHS_WEDGES)) nearest(&f, split, glyph_eighths, sizeof glyph_eighths / sizeof *glyph_eighths, 1);
            if (glyphs & ARGAND_CELL_GLYPHS_SEXTANTS) vote(&f, split, 3, glyph_sextants);
            if (glyphs & ARGAND_CELL_GLYPHS_OCTANTS) vote(&f, split, 4, glyph_octants);
            if (glyphs & ARGAND_CELL_GLYPHS_WEDGES && !straight) nearest(&f, split, glyph_wedges, sizeof glyph_wedges / sizeof *glyph_wedges, NEAREST_WEDGES);
        }
    }
    /* A shape that takes away little of the difference is noise. */
    if (!f.glyph || squares - f.explained > .95 * (squares - flat)) {
        const ArgandRgba mean = color_of(f.whole, f.count);
        *glyph = (ArgandByteView){" ", 1};
        *style = (ArgandCellStyle){.foreground = mean, .background = mean};
        return ARGAND_RESULT_OK;
    }
    const unsigned inked = bits(f.mask);
    Tone paper;
    for (unsigned k = 0; k < 4; ++k) paper.v[k] = f.whole.v[k] - f.ink.v[k];
    *glyph = (ArgandByteView){f.glyph, strlen(f.glyph)};
    *style = (ArgandCellStyle){.foreground = color_of(f.ink, inked), .background = color_of(paper, f.count - inked)};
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
    if (scalar == 0x25e2 || scalar == 0x25e3) { *share = .5; return true; }     /* A corner of ARGAND_CELL_GLYPHS_SHAPES. */
    if (scalar >= 0x1fb3c && scalar <= 0x1fb6f) { *share = bits(glyph_wedges[scalar - 0x1fb3c].mask) / (double)FINE; return true; }
    if (scalar < 0x1cd00 || scalar > 0x1fbef) return false;
    /* Octants stand in the order of their parts, but for those that had a character before. */
    const char wanted[4] = {(char)(0xf0 | scalar >> 18), (char)(0x80 | (scalar >> 12 & 63)), (char)(0x80 | (scalar >> 6 & 63)), (char)(0x80 | (scalar & 63))};
    for (unsigned parts = scalar <= 0x1cde5 ? scalar - 0x1cd00 : 0; parts < 256; ++parts)
        if (!memcmp(glyph_octants[parts], wanted, sizeof wanted)) { *share = bits(parts) / 8.0; return true; }
    return false;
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
