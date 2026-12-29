#include <argand/canvas.h>
#include <argand/cell_fit.h>
#include <argand/color.h>
#include <argand/component.h>
#include <argand/frame.h>
#include <argand/text.h>
#include <argand/mix.h>
#include <argand/present.h>
#include <argand/shade.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The outlines a painter draws, from the Unicode names like the tables of the fit, but by another road: what covers a
 * sample is worked out here from the shape itself. */
#include "../../src/glyph_outlines.inc"

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "cell fit line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

enum { QUADRANTS = ARGAND_GLYPH_SET_QUADRANTS, SEXTANTS = ARGAND_GLYPH_SET_SEXTANTS, OCTANTS = ARGAND_GLYPH_SET_OCTANTS,
       EIGHTHS = ARGAND_GLYPH_SET_EIGHTHS, WEDGES = ARGAND_GLYPH_SET_WEDGES };

static const ArgandRgba dark = {20, 24, 48, 255}, light = {250, 190, 90, 255};

static uint32_t scalar_of(const ArgandSampledCell *cell)
{
    const unsigned char *b = (const unsigned char *)cell->glyph;
    CHECK(cell->glyph_size == 1 || cell->glyph_size == 3 || cell->glyph_size == 4);
    return cell->glyph_size == 1 ? b[0] : cell->glyph_size == 3 ? (b[0] & 15u) << 12 | (b[1] & 63u) << 6 | (b[2] & 63u) :
           (b[0] & 7u) << 18 | (b[1] & 63u) << 12 | (b[2] & 63u) << 6 | (b[3] & 63u);
}

/* Whether a character has ink at a point of its cell, 0 to 1 across and down. */
static bool inked(uint32_t scalar, double x, double y)
{
    if (scalar == ' ') return false;
    if (scalar >= 0x2800 && scalar <= 0x28ff) {     /* Dots 1 to 8, each taken as all of its eighth. */
        static const unsigned char dot[8] = {0, 3, 1, 4, 2, 5, 6, 7};
        return (scalar - 0x2800) >> dot[(unsigned)(y * 4) * 2 + (x >= .5)] & 1;
    }
    const unsigned right = x >= .5, quarter = (unsigned)(y * 4) * 2 + right;
    if (scalar == 0x2580) return y < .5;
    if (scalar >= 0x2581 && scalar <= 0x2588) return y >= 1 - (scalar - 0x2580) / 8.0;
    if (scalar >= 0x2589 && scalar <= 0x258f) return x < (0x2590 - scalar) / 8.0;
    if (scalar == 0x2590) return right;
    if (scalar >= 0x2596 && scalar <= 0x259f) {
        static const unsigned char parts[10] = {4, 8, 1, 13, 9, 7, 11, 2, 6, 14};
        return parts[scalar - 0x2596] >> ((y >= .5) * 2 + right) & 1;
    }
    if (scalar >= 0x1fb00 && scalar <= 0x1fb3b) {
        unsigned parts = scalar - 0x1fb00 + 1;
        parts += parts >= 0x15;
        parts += parts >= 0x2a;
        return parts >> ((unsigned)(y * 3) * 2 + right) & 1;
    }
    if (scalar >= 0x1cd00 && scalar <= 0x1cde5) return octant_parts[scalar - 0x1cd00] >> quarter & 1;
    for (size_t i = 0; i < sizeof octants_elsewhere / sizeof *octants_elsewhere; ++i)
        if (octants_elsewhere[i].scalar == scalar) return octants_elsewhere[i].parts >> quarter & 1;
    CHECK(scalar >= 0x1fb3c && scalar <= 0x1fb6f);
    const size_t wedge = scalar - 0x1fb3c, points = wedge_outlines[wedge].points;
    bool in = false;
    for (size_t i = 0; i < points; ++i) {
        const uint8_t *a = wedge_outlines[wedge].at[i], *b = wedge_outlines[wedge].at[(i + 1) % points];
        const double ay = a[1] / 6.0, by = b[1] / 6.0, ax = a[0] / 6.0, bx = b[0] / 6.0;
        if ((ay > y) != (by > y) && x < ax + (bx - ax) * (y - ay) / (by - ay)) in = !in;
    }
    return in;
}

static double apart(ArgandRgba a, ArgandRgba b)
{
    ArgandColor p, q;
    CHECK(argand_color_convert(argand_color_from_rgba(a), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &p) == ARGAND_RESULT_OK &&
          argand_color_convert(argand_color_from_rgba(b), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &q) == ARGAND_RESULT_OK);
    double sum = 0;
    for (int k = 0; k < 3; ++k) sum += (p.channel[k] - q.channel[k]) * (p.channel[k] - q.channel[k]);
    return sum;
}

/* How far the cell is from the samples, by its picture. */
static double error_of(const ArgandSampledCell *cell, const ArgandRgba *samples, ArgandCellSize grid)
{
    double sum = 0;
    const uint32_t scalar = scalar_of(cell);
    for (uint32_t i = 0; i < grid.columns * grid.rows; ++i) {
        const double x = (i % grid.columns + .5) / grid.columns, y = (i / grid.columns + .5) / grid.rows;
        sum += apart(inked(scalar, x, y) ? cell->style.foreground : cell->style.background, samples[i]);
    }
    return sum;
}

/* Every mask of a set's own parts comes back as itself, whichever of the two colors is the lighter. */
static void parts(uint32_t rows, uint32_t glyphs)
{
    const ArgandCellSize grid = {2, rows};
    for (unsigned mask = 0; mask < 1u << rows * 2; ++mask) {
        ArgandRgba samples[8];
        for (unsigned i = 0; i < rows * 2; ++i) samples[i] = mask >> i & 1 ? light : dark;
        ArgandSampledCell cell;
        CHECK(argand_cell_fit(samples, grid, glyphs, &cell) == ARGAND_RESULT_OK);
        CHECK(error_of(&cell, samples, grid) < 1e-4 && !cell.owner);
        ArgandGlyphMetrics metrics;
        CHECK(argand_glyph_measure((ArgandByteView){cell.glyph, cell.glyph_size}, (ArgandWidthPolicy){ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, &metrics) == ARGAND_RESULT_OK && metrics.columns == 1);
        /* The share of the cell that a mix reads is the one it has. */
        unsigned on = 0;
        for (unsigned i = 0; i < rows * 2; ++i) on += inked(scalar_of(&cell), (i % 2 + .5) / 2, (i / 2 + .5) / rows);
        const ArgandRgba read = argand_glyph_flatten((ArgandByteView){cell.glyph, cell.glyph_size}, (ArgandCellStyle){{255, 255, 255, 255}, {0, 0, 0, 255}},
                                                     &(ArgandMixRules){.flatten = ARGAND_FLATTEN_SHAPES});
        CHECK(abs(read.red - (int)(255.0 * on / (rows * 2) + .5)) <= 1);
    }
}

static void wedges(void)
{
    const ArgandCellSize grid = {4, 8};
    for (uint32_t scalar = 0x1fb3c; scalar <= 0x1fb6f; ++scalar)
        for (int swap = 0; swap < 2; ++swap) {
            ArgandRgba samples[32];
            for (unsigned i = 0; i < 32; ++i)
                samples[i] = inked(scalar, (i % 4 + .5) / 4 + 1e-6, (i / 4 + .5) / 8 + 1e-6) != (bool)swap ? light : dark;
            const uint32_t sets[] = {WEDGES, 0, ARGAND_GLYPH_SET_FINEST | OCTANTS};
            for (int s = 0; s < 3; ++s) {
                ArgandSampledCell cell;
                CHECK(argand_cell_fit(samples, grid, sets[s], &cell) == ARGAND_RESULT_OK);
                /* Two samples may lie on the edge itself. */
                CHECK(error_of(&cell, samples, grid) < 2.6 * apart(light, dark));
            }
        }
}

static double noise(unsigned *state)
{
    *state = *state * 1664525u + 1013904223u;
    return (*state >> 8) / 16777216.0;
}

/* Over edges at any angle, gradients and noise, more sets are never worse than fewer, and the fit is close to the best
 * character there is. */
static void nearest(void)
{
    unsigned state = 7;
    double fitted = 0, best = 0;
    for (int round = 0; round < 400; ++round) {
        ArgandRgba samples[32];
        const double turn = noise(&state) * 6.283185307179586, across = cos(turn), down = sin(turn), middle = noise(&state) * .6 - .3;
        const double steep = round % 3 == 0 ? 1 : 12, rough = round % 5 == 0 ? 60 : 4;
        for (unsigned i = 0; i < 32; ++i) {
            double t = (((i % 4 + .5) / 4 - .5) * across + ((i / 4 + .5) / 8 - .5) * down * 2 - middle) * steep + .5;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            samples[i] = (ArgandRgba){(uint8_t)(30 + 160 * t + rough * noise(&state)), (uint8_t)(60 + 100 * t + rough * noise(&state)),
                                      (uint8_t)(150 - 100 * t + rough * noise(&state)), 255};
        }
        const ArgandCellSize grid = {4, 8};
        double single[5], all;
        static const uint32_t sets[5] = {QUADRANTS, SEXTANTS, OCTANTS, EIGHTHS, WEDGES};
        ArgandSampledCell cell;
        for (int s = 0; s < 5; ++s) {
            CHECK(argand_cell_fit(samples, grid, sets[s], &cell) == ARGAND_RESULT_OK);
            single[s] = error_of(&cell, samples, grid);
        }
        CHECK(argand_cell_fit(samples, grid, 31, &cell) == ARGAND_RESULT_OK);
        all = error_of(&cell, samples, grid);
        for (int s = 0; s < 5; ++s) CHECK(all <= single[s] + .003);
        fitted += all;
        /* Every character there is, with the mean of what lies under its ink and beside it. */
        double least = 1e9;
        for (uint32_t scalar = 0x2580; scalar <= 0x1fb6f; ++scalar) {
            if (scalar == 0x2591) scalar = 0x2596;
            if (scalar == 0x25a0) scalar = 0x1cd00;
            if (scalar == 0x1cde6) scalar = 0x1fb00;
            double sum[2][4] = {{0}};
            for (unsigned i = 0; i < 32; ++i) {
                const bool on = inked(scalar, (i % 4 + .5) / 4 + 1e-6, (i / 4 + .5) / 8 + 1e-6);
                ArgandColor c;
                CHECK(argand_color_convert(argand_color_from_rgba(samples[i]), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &c) == ARGAND_RESULT_OK);
                for (int k = 0; k < 3; ++k) sum[on][k] += c.channel[k];
                ++sum[on][3];
            }
            double off = 0;
            for (unsigned i = 0; i < 32; ++i) {
                const bool on = inked(scalar, (i % 4 + .5) / 4 + 1e-6, (i / 4 + .5) / 8 + 1e-6);
                ArgandColor c;
                CHECK(argand_color_convert(argand_color_from_rgba(samples[i]), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &c) == ARGAND_RESULT_OK);
                for (int k = 0; k < 3; ++k) off += pow(c.channel[k] - sum[on][k] / sum[on][3], 2);
            }
            if (off < least) least = off;
        }
        best += least;
    }
    printf("  the fit is %.1f%% from the best character\n", 100 * (fitted / best - 1));
    CHECK(fitted < best * 1.08);
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

static void flat_and_clear(void)
{
    ArgandRgba samples[32];
    ArgandSampledCell cell;
    for (unsigned i = 0; i < 32; ++i) samples[i] = light;
    CHECK(argand_cell_fit(samples, (ArgandCellSize){4, 8}, 0, &cell) == ARGAND_RESULT_OK);
    CHECK(cell.glyph_size == 1 && cell.glyph[0] == ' ' && same(cell.style.background, light) && same(cell.style.foreground, light));
    samples[5].green = (uint8_t)(samples[5].green + 1);
    CHECK(argand_cell_fit(samples, (ArgandCellSize){4, 8}, 0, &cell) == ARGAND_RESULT_OK && cell.glyph[0] == ' ' && cell.style.background.alpha == 255);
    /* What is clear stays the background, so that what lies beneath shows through it. */
    static const uint32_t sets[] = {0, QUADRANTS, SEXTANTS, OCTANTS, WEDGES, EIGHTHS, 31};
    for (unsigned mask = 1; mask < 255; ++mask)
        for (size_t s = 0; s < sizeof sets / sizeof *sets; ++s) {
            for (unsigned i = 0; i < 8; ++i) samples[i] = mask >> i & 1 ? light : (ArgandRgba){0};
            CHECK(argand_cell_fit(samples, (ArgandCellSize){2, 4}, sets[s], &cell) == ARGAND_RESULT_OK);
            CHECK(cell.glyph[0] == ' ' || cell.style.foreground.alpha >= cell.style.background.alpha);
            if (sets[s] == OCTANTS) {
                CHECK(same(cell.style.foreground, light) && !cell.style.background.alpha);
                for (unsigned i = 0; i < 8; ++i) CHECK(inked(scalar_of(&cell), (i % 2 + .5) / 2, (i / 2 + .5) / 4) == (mask >> i & 1));
            }
        }
}

static void refusals(void)
{
    ArgandRgba samples[32] = {{0}};
    ArgandSampledCell cell, before;
    memset(&cell, 7, sizeof cell);
    before = cell;
    CHECK(argand_cell_fit(NULL, (ArgandCellSize){2, 4}, 0, &cell) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_fit(samples, (ArgandCellSize){2, 4}, 0, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* HALF_BLOCKS and BRAILLE say what a terminal shows; a fit refuses them, alone or with its own sets. */
    CHECK(argand_cell_fit(samples, (ArgandCellSize){2, 4}, ARGAND_GLYPH_SET_HALF_BLOCKS, &cell) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_fit(samples, (ArgandCellSize){2, 4}, ARGAND_GLYPH_SET_BRAILLE | ARGAND_GLYPH_SET_QUADRANTS, &cell) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_fit(samples, (ArgandCellSize){2, 4}, 2048, &cell) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_fit(samples, (ArgandCellSize){2, 4}, ARGAND_GLYPH_SET_SHADES | ARGAND_GLYPH_SET_QUADRANTS, &cell) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_fit(samples, (ArgandCellSize){2, 4}, ARGAND_GLYPH_SET_GLOW | ARGAND_GLYPH_SET_SHAPES, &cell) == ARGAND_RESULT_INVALID_ARGUMENT);
    static const ArgandCellSize wrong[] = {{0, 0}, {1, 1}, {2, 1}, {2, 5}, {2, 8}, {4, 4}, {3, 8}, {8, 4}};
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; ++i) CHECK(argand_cell_fit(samples, wrong[i], 0, &cell) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!memcmp(&cell, &before, sizeof cell));
}

/* The modes of the sample canvas and the layouts of a shade are the same fit. */
static ArgandResult slope(void *context, const ArgandSubcellQuery *query, ArgandRgba *color, double *level)
{
    if (context) ++*(unsigned *)context;
    *level = 0;
    *color = query->position.x * 2 + query->position.y < 1.3 ? light : dark;
    return ARGAND_RESULT_OK;
}

/* A smooth field: no edge to look for more closely. */
static ArgandResult gentle(void *context, const ArgandSubcellQuery *query, ArgandRgba *color, double *level)
{
    ++*(unsigned *)context;
    *level = 0;
    const uint8_t shade = (uint8_t)(100 + query->position.x * 20 + query->position.y * 10);
    *color = (ArgandRgba){shade, shade, shade, 255};
    return ARGAND_RESULT_OK;
}

/* A level edge drawn with the wedges is level: the block that ends at its height, and no tooth. */
static void level_edges(void)
{
    static const char *const below[8] = {"", "\xe2\x96\x81", "\xe2\x96\x82", "\xe2\x96\x83", "\xe2\x96\x84", "\xe2\x96\x85", "\xe2\x96\x86", "\xe2\x96\x87"};
    for (unsigned height = 1; height < 8; ++height) {
        ArgandRgba samples[32];
        for (unsigned i = 0; i < 32; ++i) samples[i] = i / 4 >= 8 - height ? light : dark;
        ArgandSampledCell cell;
        CHECK(argand_cell_fit(samples, (ArgandCellSize){4, 8}, WEDGES, &cell) == ARGAND_RESULT_OK);
        /* A half is drawn with either of its blocks. */
        const bool upper = height == 4 && cell.glyph_size == 3 && !memcmp(cell.glyph, "\xe2\x96\x80", 3);
        CHECK(cell.glyph_size == 3 && (upper || !memcmp(cell.glyph, below[height], 3)));
        const ArgandRgba ink = upper ? cell.style.background : cell.style.foreground;
        CHECK(ink.red == light.red && ink.green == light.green && ink.blue == light.blue);
    }
}

/* The way of ShadyTerm: the same choices as its own tests ask of it, and cells that are clear in places. */
static ArgandSampledCell shaped_in(uint32_t bright, ArgandRgba ink, ArgandRgba paper, uint32_t way)
{
    ArgandRgba samples[32];
    for (unsigned i = 0; i < 32; ++i) samples[i] = bright >> i & 1 ? ink : paper;
    ArgandSampledCell cell;
    CHECK(argand_cell_fit(samples, (ArgandCellSize){4, 8}, way, &cell) == ARGAND_RESULT_OK);
    return cell;
}

static ArgandSampledCell shaped(uint32_t bright, ArgandRgba ink, ArgandRgba paper) { return shaped_in(bright, ink, paper, ARGAND_GLYPH_SET_SHAPES); }

static bool is(const ArgandSampledCell *cell, const char *glyph) { return cell->glyph_size == strlen(glyph) && !memcmp(cell->glyph, glyph, cell->glyph_size); }

static void shapes(void)
{
    const ArgandRgba ink = {200, 60, 20, 255}, paper = {20, 40, 90, 255}, none = {0};
    /* One color, or two that nobody tells apart, is a space. */
    ArgandSampledCell cell = shaped(0, ink, paper);
    CHECK(is(&cell, " ") && same(cell.style.background, paper));
    cell = shaped(0x0000ffffu, (ArgandRgba){22, 41, 88, 255}, paper);
    CHECK(is(&cell, " ") && cell.style.background.red == 21);
    /* A light that barely appears is dots, in a stronger color. What is dark before a light is no dot: it would be a hole. */
    cell = shaped(1, ink, paper);
    CHECK(is(&cell, "\xe2\xa0\x81") && same(cell.style.background, paper) && cell.style.foreground.red == 255 && cell.style.foreground.green == 70 && cell.style.foreground.blue == 0);
    cell = shaped(0x7fffffffu, ink, paper);
    CHECK(is(&cell, " ") && cell.style.background.red > 190 && cell.style.background.red < 200);
    /* A half block is taken before a shape that is better by a sample or two, and then each color is that of all that lies
     * under its half: what does not follow the shape is blended in and not lost. */
    cell = shaped(0x0001ffffu, ink, paper);
    CHECK(is(&cell, "\xe2\x96\x84") && same(cell.style.background, ink) && cell.style.foreground.red > 50 && cell.style.foreground.blue < 90);
    cell = shaped(0x0000fffeu, ink, paper);
    CHECK(is(&cell, "\xe2\x96\x84") && cell.style.background.red < 200 && same(cell.style.foreground, paper));
    /* A solid shape goes before dots: a part that is whole, the eighth at the foot, a wedge in the corner. */
    cell = shaped(0x00000033u, ink, paper);
    CHECK(!is(&cell, "\xe2\xa0\x81") && same(cell.style.foreground, ink) && same(cell.style.background, paper));
    cell = shaped(0xf0000000u, ink, paper);
    CHECK(is(&cell, "\xe2\x96\x81") && same(cell.style.foreground, ink));
    cell = shaped(0x31000000u, ink, paper);
    CHECK(is(&cell, "\xf0\x9f\xac\xbc") && same(cell.style.foreground, ink));
    /* And a speck in a color that is close is the ground of a surface, with no dot in it. */
    cell = shaped(1, (ArgandRgba){60, 70, 110, 255}, paper);
    CHECK(is(&cell, " ") && cell.style.background.red > 20 && cell.style.background.red < 30);
    /* Halves and parts are kept exactly, and so are the corners, the wedges and the eighths. */
    cell = shaped(0x0000ffffu, ink, paper);
    CHECK(is(&cell, "\xe2\x96\x80") && same(cell.style.foreground, ink) && same(cell.style.background, paper));
    cell = shaped(0xfeecc880u, ink, paper);
    CHECK(is(&cell, "\xe2\x97\xa2") && same(cell.style.foreground, ink));
    cell = shaped(~0xfeecc880u, ink, paper);
    CHECK(is(&cell, "\xe2\x97\xa2") && same(cell.style.foreground, paper) && same(cell.style.background, ink));
    cell = shaped(0xfff00000u, ink, paper);
    CHECK(is(&cell, "\xe2\x96\x83") && same(cell.style.foreground, ink));
    cell = shaped(0xfec88000u, ink, paper);
    CHECK(is(&cell, "\xf0\x9f\xad\x8a") && same(cell.style.foreground, ink));
    /* Over clearness the shape is the ink, whole, and what is beneath shows past it. */
    cell = shaped(0xfeecc880u, ink, none);
    CHECK(is(&cell, "\xe2\x97\xa2") && same(cell.style.foreground, ink) && !cell.style.background.alpha);
    cell = shaped(~0xfeecc880u, ink, none);
    CHECK(same(cell.style.foreground, ink) && !cell.style.background.alpha && !is(&cell, "\xe2\x97\xa2"));
    cell = shaped(1, ink, none);
    CHECK(is(&cell, "\xe2\xa0\x81") && same(cell.style.foreground, ink) && !cell.style.background.alpha);
    cell = shaped(0, ink, none);
    CHECK(is(&cell, " ") && !cell.style.background.alpha);
    /* Any pattern at all has its character and two solid colors. */
    uint32_t pattern = 0x9e3779b9u;
    for (unsigned n = 0; n < 20000; ++n) {
        pattern ^= pattern << 13; pattern ^= pattern >> 17; pattern ^= pattern << 5;
        cell = shaped(pattern, ink, paper);
        CHECK(cell.glyph_size && cell.glyph_size <= 4 && cell.style.foreground.alpha == 255 && cell.style.background.alpha == 255);
    }
    ArgandRgba samples[32] = {ink};
    CHECK(argand_cell_fit(samples, (ArgandCellSize){4, 8}, ARGAND_GLYPH_SET_SHAPES | QUADRANTS, &cell) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_fit(samples, (ArgandCellSize){4, 4}, ARGAND_GLYPH_SET_SHAPES, &cell) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_fit(NULL, (ArgandCellSize){4, 8}, ARGAND_GLYPH_SET_SHAPES, &cell) == ARGAND_RESULT_INVALID_ARGUMENT);
}

/* The three ways added to ShadyTerm's shapes: a mix where no shape fits, the sextants, and the glow. */
static void more_ways(void)
{
    const ArgandRgba ink = {200, 60, 20, 255}, paper = {20, 40, 90, 255};
    /* A checkerboard of samples: no shape comes near it, so SHADES mixes the two colors half and half. */
    ArgandSampledCell cell = shaped(0x5a5a5a5au, ink, paper);
    CHECK(!is(&cell, "\xe2\x96\x92"));
    cell = shaped_in(0x5a5a5a5au, ink, paper, ARGAND_GLYPH_SET_SHADES);
    CHECK(is(&cell, "\xe2\x96\x92") && same(cell.style.foreground, ink) && same(cell.style.background, paper));
    /* A shape that fits takes no shade. */
    cell = shaped_in(0x0000ffffu, ink, paper, ARGAND_GLYPH_SET_SHADES);
    CHECK(is(&cell, "\xe2\x96\x80"));
    /* The left half of the top two thirds is a sextant exactly; octants come within two samples of it. */
    cell = shaped(0x00033333u, ink, paper);
    CHECK(!is(&cell, "\xf0\x9f\xac\x84"));
    cell = shaped_in(0x00033333u, ink, paper, ARGAND_GLYPH_SET_SHAPES_SEXTANTS);
    CHECK(is(&cell, "\xf0\x9f\xac\x84") && same(cell.style.foreground, ink) && same(cell.style.background, paper));
    /* The glow: every dot of a white cell lit, on a dim copy of it; black is nothing; grey lights half the dots, brighter. */
    ArgandRgba white[32], grey[32], black[32];
    for (unsigned i = 0; i < 32; ++i) {
        white[i] = (ArgandRgba){255, 255, 255, 255};
        grey[i] = (ArgandRgba){128, 128, 128, 255};
        black[i] = (ArgandRgba){0, 0, 0, 255};
    }
    CHECK(argand_cell_fit(white, (ArgandCellSize){4, 8}, ARGAND_GLYPH_SET_GLOW, &cell) == ARGAND_RESULT_OK);
    CHECK(is(&cell, "\xe2\xa3\xbf") && cell.style.foreground.red == 255 && cell.style.background.red > 80 && cell.style.background.red < 110);
    CHECK(argand_cell_fit(black, (ArgandCellSize){4, 8}, ARGAND_GLYPH_SET_GLOW, &cell) == ARGAND_RESULT_OK);
    CHECK(is(&cell, " ") && cell.style.background.red == 0);
    CHECK(argand_cell_fit(grey, (ArgandCellSize){4, 8}, ARGAND_GLYPH_SET_GLOW, &cell) == ARGAND_RESULT_OK);
    unsigned dots = 0;
    for (unsigned bits = ((unsigned char)cell.glyph[1] - 0xa0u) << 6 | ((unsigned char)cell.glyph[2] - 0x80u); bits; bits &= bits - 1) ++dots;
    CHECK(cell.glyph_size == 3 && (unsigned char)cell.glyph[0] == 0xe2 && dots == 4 && cell.style.foreground.red > 160 && cell.style.background.red < 50);
    /* The sampling modes and glyph styles have their names. */
    static const char *const names[] = {"glow", "shades", "shapes-sextants"};
    for (unsigned i = 0; i < 3; ++i) {
        ArgandGlyphStyle mode;
        ArgandGlyphStyle style;
        CHECK(argand_glyph_style_parse(names[i], &mode) == ARGAND_RESULT_OK && mode == (ArgandGlyphStyle)(ARGAND_GLYPHS_GLOW + i));
        CHECK(argand_glyph_style_parse(names[i], &style) == ARGAND_RESULT_OK && style == (ArgandGlyphStyle)(ARGAND_GLYPHS_GLOW + i) && !strcmp(argand_glyph_style_name(style), names[i]));
    }
}

static void modes(void)
{
    static const uint32_t sets[] = {QUADRANTS, SEXTANTS, OCTANTS, WEDGES, ARGAND_GLYPH_SET_FINEST, ARGAND_GLYPH_SET_SHAPES, ARGAND_GLYPH_SET_GLOW, ARGAND_GLYPH_SET_SHADES,
                                    ARGAND_GLYPH_SET_SHAPES_SEXTANTS};
    static const char *const names[] = {"quadrant", "sextant", "octant", "wedge", "finest", "shapes", "glow", "shades", "shapes-sextants"};
    static const ArgandGlyphStyle styles[] = {ARGAND_GLYPHS_QUADRANT, ARGAND_GLYPHS_SEXTANT, ARGAND_GLYPHS_OCTANT, ARGAND_GLYPHS_WEDGE, ARGAND_GLYPHS_FINEST,
                                              ARGAND_GLYPHS_SHAPES, ARGAND_GLYPHS_GLOW, ARGAND_GLYPHS_SHADES, ARGAND_GLYPHS_SHAPES_SEXTANTS};
    for (unsigned m = 0; m < 9; ++m) {
        ArgandGlyphStyle mode;
        CHECK(argand_glyph_style_parse(names[m], &mode) == ARGAND_RESULT_OK && mode == styles[m]);
        ArgandCellSamples cell = {0};
        ArgandRgba colors[8], points[32];
        for (unsigned i = 0; i < 8; ++i) {
            const ArgandSubcellQuery at = {.position = {(i % 2 + .5) / 2, (i / 2 + .5) / 4}};
            double level;
            CHECK(slope(NULL, &at, &colors[i], &level) == ARGAND_RESULT_OK);
            cell.pixels[i] = (ArgandCanvasPixel){.color = colors[i], .owner = 9, .covered = i == 3};
        }
        ArgandSampledCell wanted, got;
        CHECK(argand_cell_fit(colors, (ArgandCellSize){2, 4}, sets[m], &wanted) == ARGAND_RESULT_OK && argand_cell_sample(&cell, mode, &got) == ARGAND_RESULT_OK);
        CHECK(got.owner == 9 && got.glyph_size == wanted.glyph_size && !memcmp(got.glyph, wanted.glyph, got.glyph_size) &&
              same(got.style.foreground, wanted.style.foreground) && same(got.style.background, wanted.style.background));
        /* Where an edge goes through the cell, the layouts with edges at an angle look four times as closely. */
        const uint32_t rows = m == 0 ? 2 : m == 1 ? 3 : m == 2 ? 4 : 8, columns = m < 3 ? 2 : 4;
        for (uint32_t i = 0; i < rows * columns; ++i) {
            const ArgandSubcellQuery at = {.position = {(i % columns + .5) / columns, (i / columns + .5) / rows}};
            double level;
            CHECK(slope(NULL, &at, &points[i], &level) == ARGAND_RESULT_OK);
        }
        CHECK(argand_cell_fit(points, (ArgandCellSize){columns, rows}, sets[m], &wanted) == ARGAND_RESULT_OK);
        ArgandSubcellPaint paint = {.layout = styles[m], .sample = slope};
        unsigned taken = 0;
        paint.sample_context = &taken;
        const ArgandShadeSample sample = {.size = {1, 1}};
        ArgandShadeCell shaded = {0};
        bool keep = true;
        CHECK(argand_shade_subcells(&paint, &sample, &shaded, &keep) == ARGAND_RESULT_OK && shaded.columns == 1);
        CHECK(shaded.glyph.count == wanted.glyph_size && !memcmp(shaded.glyph.data, wanted.glyph, wanted.glyph_size) &&
              same(shaded.style.foreground, wanted.style.foreground) && same(shaded.style.background, wanted.style.background));
        CHECK(taken == (m < 3 ? rows * 2 : 40));
        taken = 0;
        paint.sample = gentle;
        CHECK(argand_shade_subcells(&paint, &sample, &shaded, &keep) == ARGAND_RESULT_OK && taken == (m < 3 ? rows * 2 : 8));
        /* A style the part does not draw, and one that is not a style. */
        static const ArgandGlyphStyle not_subcells[] = {ARGAND_GLYPHS_HYBRID, ARGAND_GLYPHS_SAMPLES, ARGAND_GLYPHS_DITHER, (ArgandGlyphStyle)(ARGAND_GLYPHS_DITHER + 1)};
        for (unsigned k = 0; k < 4; ++k) {
            paint.layout = not_subcells[k];
            CHECK(argand_shade_subcells(&paint, &sample, &shaded, &keep) == ARGAND_RESULT_INVALID_ARGUMENT);
        }
        static const ArgandGlyphStyle not_samples[] = {ARGAND_GLYPHS_HALF_COLUMNS, ARGAND_GLYPHS_SAMPLES, ARGAND_GLYPHS_DITHER, (ArgandGlyphStyle)(ARGAND_GLYPHS_DITHER + 1)};
        for (unsigned k = 0; k < 4; ++k) CHECK(argand_cell_sample(&cell, not_samples[k], &got) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    ArgandGlyphStyle mode = ARGAND_GLYPHS_CELL;
    CHECK(argand_glyph_style_parse("half-block", &mode) == ARGAND_RESULT_OK && mode == ARGAND_GLYPHS_HALF_BLOCK);
    CHECK(argand_glyph_style_parse("cell", &mode) == ARGAND_RESULT_OK && mode == ARGAND_GLYPHS_CELL);
    static const char *const wrong[] = {"", " ", "quad", "quadrants", "cell half-block", "half-block ", "finest wedge", "upper-lower", "halves"};
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; ++i) CHECK(argand_glyph_style_parse(wrong[i], &mode) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
}

/* What a mix over a character sees: nothing changes for those that programs draw already. */
static void shares(void)
{
#define INK(text) argand_glyph_ink((ArgandByteView){text, sizeof text - 1})
    CHECK(!INK("\xe2\x96\x83").coverage && !INK("\xe2\x96\x83").decorative && !INK("\xe2\x96\x9a").coverage && !INK("\xe2\x96\x9a").decorative);
    CHECK(!INK("\xe2\x96\x8c").coverage && INK("\xe2\x96\x8c").decorative && !INK("\xe2\x96\x8c").tint);
    CHECK(INK("\xf0\x9f\xac\x80").coverage == 1 / 6.0 && INK("\xf0\x9f\xac\x80").tint && INK("\xf0\x9f\xac\x80").decorative);
    CHECK(INK("\xf0\x9c\xb4\x80").coverage == 1 / 8.0 && INK("\xf0\x9c\xb7\xa5").coverage == 7 / 8.0 && INK("\xf0\x9f\xaf\xa6").coverage == 1 / 4.0);
    CHECK(!INK("\xf0\x9f\x99\x82").decorative && !INK("\xf0\x9c\xb7\xa6").decorative);
#undef INK
    const ArgandMixRules shapes = {.flatten = ARGAND_FLATTEN_SHAPES}, unknown = {.flatten = (ArgandFlatten)(ARGAND_FLATTEN_SHAPES + 1)};
    CHECK(argand_mix_rules_valid(&shapes) && !argand_mix_rules_valid(&unknown));
}

/* ---- a terminal of fewer colors ---- */

typedef struct Lab { double v[3]; } Lab;

static Lab lab_of(ArgandRgba c)
{
    ArgandColor out;
    CHECK(argand_color_convert(argand_color_from_rgba(c), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &out) == ARGAND_RESULT_OK);
    return (Lab){{out.channel[0], out.channel[1], out.channel[2]}};
}

static double between(Lab a, Lab b)
{
    return sqrt((a.v[0] - b.v[0]) * (a.v[0] - b.v[0]) + (a.v[1] - b.v[1]) * (a.v[1] - b.v[1]) + (a.v[2] - b.v[2]) * (a.v[2] - b.v[2]));
}

/* What a cell shows on the whole. */
static Lab shown(const ArgandSampledCell *cell)
{
    const Lab ink = lab_of(cell->style.foreground), paper = lab_of(cell->style.background);
    const uint32_t scalar = scalar_of(cell);
    static const char ramp[] = " .:-=+*#%@";
    double cover = 0;
    if (scalar >= 0x2591 && scalar <= 0x2593) cover = (scalar - 0x2590) / 4.0;
    else if (scalar < 0x80) cover = (double)(strchr(ramp, (int)scalar) - ramp) / 9;
    else for (unsigned i = 0; i < 32; ++i) cover += inked(scalar, (i % 4 + .5) / 4 + 1e-6, (i / 4 + .5) / 8 + 1e-6) / 32.0;
    Lab out;
    for (int k = 0; k < 3; ++k) out.v[k] = paper.v[k] + (ink.v[k] - paper.v[k]) * cover;
    return out;
}

enum { WIDE = 64, HIGH = 8 };
typedef enum Way { LEVEL, UPRIGHT, SLANTED } Way;

static double place_on(Way way, double x, double y)
{
    return way == LEVEL ? x / WIDE : way == UPRIGHT ? y / HIGH : (x + 2 * y) / (WIDE + 2 * HIGH);
}

static void sweep_cell(ArgandRgba from, ArgandRgba to, Way way, unsigned x, unsigned y, ArgandRgba samples[32])
{
    for (unsigned i = 0; i < 32; ++i) {
        ArgandColor color;
        CHECK(argand_color_mix(argand_color_from_rgba(from), argand_color_from_rgba(to), place_on(way, x + (i % 4 + .5) / 4, y + (i / 4 + .5) / 8),
                               (ArgandColorInterpolation){.space = ARGAND_COLOR_OKLAB, .gamut = ARGAND_GAMUT_REDUCE_CHROMA}, &color) == ARGAND_RESULT_OK);
        CHECK(argand_color_to_rgba(color, ARGAND_GAMUT_REDUCE_CHROMA, &samples[i]) == ARGAND_RESULT_OK);
    }
}

typedef struct Quality { double worst, mean; unsigned bands; } Quality;

/* How far the mean of each 4 x 4 cells is from the sweep's, and how many bands there are: columns next to each other whose
 * mean stands still while the sweep goes on by more than a tenth of the way from black to white. (Every dither has more
 * steps than one color for each cell has, and smaller ones: steps by themselves are no bands.) */
static const double band = .1;
static Quality quality(Lab got[HIGH][WIDE], Lab want[HIGH][WIDE])
{
    Quality q = {0};
    for (unsigned by = 0; by < HIGH; by += 4)
        for (unsigned bx = 0; bx < WIDE; bx += 4) {
            Lab a = {{0}}, b = {{0}};
            for (unsigned i = 0; i < 16; ++i)
                for (int k = 0; k < 3; ++k) {
                    a.v[k] += got[by + i / 4][bx + i % 4].v[k] / 16;
                    b.v[k] += want[by + i / 4][bx + i % 4].v[k] / 16;
                }
            const double d = between(a, b);
            q.worst = fmax(q.worst, d);
            q.mean += d / (WIDE * HIGH / 16.0);
        }
    Lab first = {{0}}, begun = {{0}}, last = {{0}};
    for (unsigned x = 0; x <= WIDE; ++x) {
        Lab column = {{0}}, asked = {{0}};
        if (x < WIDE) for (unsigned y = 0; y < HIGH; ++y) for (int k = 0; k < 3; ++k) { column.v[k] += got[y][x].v[k] / HIGH; asked.v[k] += want[y][x].v[k] / HIGH; }
        if (!x || x == WIDE || between(first, column) > .005) {
            q.bands += x && between(begun, last) > band;
            first = column;
            begun = asked;
        }
        last = asked;
    }
    return q;
}

static bool of_palette(ArgandRgba c, ArgandPaletteView p)
{
    for (size_t i = 0; i < p.count; ++i) if (same(p.colors[i], c)) return true;
    return false;
}

static ArgandCellFitOptions fewer(ArgandPaletteView palette, uint32_t glyphs, unsigned x, unsigned y)
{
    return (ArgandCellFitOptions){.glyphs = glyphs, .terminal = {.depth = ARGAND_DEPTH_PALETTE, .palette = palette}, .cell = {(int32_t)x, (int32_t)y}};
}

static void sweeps(ArgandPaletteView palette, const char *name, uint32_t glyphs, double most_worst, double most_mean)
{
    static const ArgandRgba ends[][2] = {
        {{0, 0, 0, 255}, {255, 255, 255, 255}}, {{20, 24, 72, 255}, {250, 190, 90, 255}}, {{0, 95, 135, 255}, {215, 95, 175, 255}},
        {{205, 0, 0, 255}, {229, 229, 229, 255}}, {{8, 40, 30, 255}, {90, 220, 160, 255}},
    };
    Quality all = {0}, plain = {0};
    double means = 0, plain_means = 0;
    for (size_t e = 0; e < sizeof ends / sizeof *ends; ++e)
        for (Way way = LEVEL; way <= SLANTED; ++way) {
            static Lab got[HIGH][WIDE], want[HIGH][WIDE], near[HIGH][WIDE];
            for (unsigned y = 0; y < HIGH; ++y)
                for (unsigned x = 0; x < WIDE; ++x) {
                    ArgandRgba samples[32], middle;
                    sweep_cell(ends[e][0], ends[e][1], way, x, y, samples);
                    const ArgandCellFitOptions o = fewer(palette, glyphs, x, y);
                    ArgandSampledCell cell;
                    CHECK(argand_cell_fit_for(samples, (ArgandCellSize){4, 8}, &o, &cell) == ARGAND_RESULT_OK && !cell.owner);
                    CHECK(of_palette(cell.style.foreground, palette) && of_palette(cell.style.background, palette));
                    got[y][x] = shown(&cell);
                    Lab sum = {{0}};
                    for (unsigned i = 0; i < 32; ++i) { const Lab l = lab_of(samples[i]); for (int k = 0; k < 3; ++k) sum.v[k] += l.v[k] / 32; }
                    want[y][x] = sum;
                    /* What the presenter does with the cell's color by itself. */
                    size_t index;
                    CHECK(argand_color_to_rgba((ArgandColor){.space = ARGAND_COLOR_OKLAB, .channel = {sum.v[0], sum.v[1], sum.v[2]}, .alpha = 1}, ARGAND_GAMUT_CLIP, &middle) == ARGAND_RESULT_OK);
                    CHECK(argand_palette_nearest(palette, argand_color_from_rgba(middle), ARGAND_GAMUT_CLIP, &index) == ARGAND_RESULT_OK);
                    near[y][x] = lab_of(palette.colors[index]);
                }
            const Quality a = quality(got, want), b = quality(near, want);
            all.worst = fmax(all.worst, a.worst);
            plain.worst = fmax(plain.worst, b.worst);
            means += a.mean / 15;
            plain_means += b.mean / 15;
            if (way == LEVEL) { all.bands += a.bands; plain.bands += b.bands; }
        }
    printf("%s sets %u: worst %.4f mean %.4f bands %u; nearest color: worst %.4f mean %.4f bands %u\n", name, glyphs, all.worst, means, all.bands, plain.worst, plain_means, plain.bands);
    CHECK(all.worst <= most_worst && means <= most_mean);
    CHECK(all.worst < plain.worst && means < plain_means && all.bands < plain.bands);
}

/* A shape in two colors of the palette is that shape in those colors. */
static void palette_identity(ArgandPaletteView palette)
{
    const ArgandRgba a = palette.colors[4], b = palette.colors[11];
    static const struct { uint32_t rows, set; } grids[] = {{2, QUADRANTS}, {3, SEXTANTS}, {4, OCTANTS}};
    for (size_t g = 0; g < 3; ++g)
        for (unsigned mask = 0; mask < 1u << grids[g].rows * 2; ++mask) {
            ArgandRgba samples[8];
            for (unsigned i = 0; i < grids[g].rows * 2; ++i) samples[i] = mask >> i & 1 ? a : b;
            const ArgandCellFitOptions o = fewer((ArgandPaletteView){(ArgandRgba[]){a, b, b}, 3}, grids[g].set, 0, 0);
            ArgandSampledCell cell;
            CHECK(argand_cell_fit_for(samples, (ArgandCellSize){2, grids[g].rows}, &o, &cell) == ARGAND_RESULT_OK);
            CHECK(error_of(&cell, samples, (ArgandCellSize){2, grids[g].rows}) < 1e-6);
        }
}

static uint32_t seeded(uint32_t *seed) { *seed ^= *seed << 13; *seed ^= *seed >> 17; return *seed ^= *seed << 5; }

static void random_cell(uint32_t *seed, ArgandRgba samples[32])
{
    ArgandRgba two[2];
    for (int k = 0; k < 2; ++k) { const uint32_t v = seeded(seed); two[k] = (ArgandRgba){(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), v >> 24 < 200 ? 255 : (uint8_t)(v >> 24)}; }
    const uint32_t split = seeded(seed), kind = seeded(seed) % 4;
    const int slope = (int)(seeded(seed) % 9) - 4, level = (int)(seeded(seed) % 24);
    for (int i = 0; i < 32; ++i) {
        const bool on = kind == 0 ? split >> i & 1 : kind == 1 ? i / 4 * 3 + i % 4 * slope > level : kind == 2 ? i % 4 * 6 > level : true;
        samples[i] = two[on];
        if (kind == 3) samples[i].red = (uint8_t)(samples[i].red / 2 + i * 3);
    }
}

/* Whether a character belongs to the sets, the half blocks among them. */
static bool allowed(uint32_t scalar, uint32_t glyphs)
{
    if (scalar == ' ' || scalar == 0x2588 || scalar == 0x2580 || scalar == 0x2584 || scalar == 0x258c || scalar == 0x2590) return true;
    if (scalar >= 0x2591 && scalar <= 0x2593) return glyphs & ARGAND_GLYPH_SET_SHADES;
    if (scalar >= 0x2596 && scalar <= 0x259f) return glyphs & (QUADRANTS | OCTANTS);
    if (scalar >= 0x2581 && scalar <= 0x258f) return glyphs & (EIGHTHS | WEDGES) || (glyphs & OCTANTS && (scalar == 0x2582 || scalar == 0x2586));
    if (scalar >= 0x2800 && scalar <= 0x28ff) return glyphs & ARGAND_GLYPH_SET_BRAILLE;
    if (scalar >= 0x1fb00 && scalar <= 0x1fb3b) return glyphs & SEXTANTS;
    if (scalar >= 0x1fb3c && scalar <= 0x1fb6f) return glyphs & WEDGES;
    return glyphs & OCTANTS;
}

/* Every combination of sets, in every kind of terminal, stays among the characters it may use. */
static void glyph_sets(ArgandPaletteView palette)
{
    static const uint32_t bit[] = {QUADRANTS, SEXTANTS, OCTANTS, EIGHTHS, WEDGES, ARGAND_GLYPH_SET_SHADES, ARGAND_GLYPH_SET_BRAILLE, ARGAND_GLYPH_SET_HALF_BLOCKS};
    uint32_t seed = 2463534242u;
    for (uint32_t pick = 1; pick < 256; ++pick)
        for (unsigned kind = 0; kind < 24; ++kind) {
            uint32_t glyphs = 0;
            for (unsigned k = 0; k < 8; ++k) if (pick >> k & 1) glyphs |= bit[k];
            ArgandCellFitOptions o = fewer(palette, glyphs, pick % 5, kind);
            o.terminal.depth = (ArgandColorDepth)(kind % 3);
            const bool wide = kind / 3 & 1, lacks = kind / 6 & 1, ascii = kind / 12 & 1;
            o.terminal.width.ambiguous = wide ? ARGAND_WIDTH_TWO : ARGAND_WIDTH_ONE;
            o.terminal.lacks = lacks ? ARGAND_GLYPH_SET_BRAILLE | ARGAND_GLYPH_SET_HALF_BLOCKS : 0;
            o.terminal.ascii = ascii;
            /* SHADES alone is a way of its own, of many sets. */
            const uint32_t sets = glyphs == ARGAND_GLYPH_SET_SHADES ? glyphs | OCTANTS | EIGHTHS | WEDGES | ARGAND_GLYPH_SET_BRAILLE : glyphs;
            for (unsigned n = 0; n < 12; ++n) {
                ArgandRgba samples[32];
                random_cell(&seed, samples);
                ArgandSampledCell cell;
                CHECK(argand_cell_fit_for(samples, (ArgandCellSize){4, 8}, &o, &cell) == ARGAND_RESULT_OK);
                const uint32_t scalar = scalar_of(&cell);
                const bool block = scalar >= 0x2580 && scalar <= 0x259f;
                if (ascii) CHECK(scalar < 0x80 && (o.terminal.depth != ARGAND_DEPTH_TRUECOLOR || scalar == ' '));
                else if (scalar == '@') CHECK(wide && o.terminal.depth == ARGAND_DEPTH_MONO);
                else CHECK(allowed(scalar, sets));
                CHECK(!wide || !block);
                CHECK(!lacks || (scalar != 0x2580 && scalar != 0x2584 && (scalar < 0x2800 || scalar > 0x28ff)));
                if (o.terminal.depth == ARGAND_DEPTH_PALETTE) CHECK(of_palette(cell.style.foreground, palette) && of_palette(cell.style.background, palette));
                if (o.terminal.depth == ARGAND_DEPTH_MONO && scalar != ' ')
                    CHECK(same(cell.style.foreground, (ArgandRgba){255, 255, 255, 255}) && same(cell.style.background, (ArgandRgba){0, 0, 0, 255}));
            }
        }
}

/* Black to white without a color: more and more of the cell is filled. */
static void without_colors(void)
{
    static const uint32_t sets[] = {0, ARGAND_GLYPH_SET_BRAILLE, EIGHTHS, OCTANTS, ARGAND_GLYPH_SET_GLOW};
    for (unsigned way = 0; way < 6; ++way) {
        /* How far a cell may be off is where nothing and the first of the ramp are equally good by the design's weights: for a
         * shade of a quarter m2 = 5/4 (1/4 - m)2, for an eighth in its place the same with a quarter of its structure, for a
         * letter of a ninth as for a shade. */
        const double most = way == 0 ? .1320 : way < 5 ? .1748 : .0587;
        double before = -1;
        for (unsigned level = 0; level <= 32; ++level) {
            ArgandRgba samples[32];
            ArgandColor grey = {.space = ARGAND_COLOR_OKLAB, .channel = {level / 32.0, 0, 0}, .alpha = 1};
            CHECK(argand_color_to_rgba(grey, ARGAND_GAMUT_CLIP, &samples[0]) == ARGAND_RESULT_OK);
            for (unsigned i = 1; i < 32; ++i) samples[i] = samples[0];
            const ArgandCellFitOptions o = {.glyphs = way < 5 ? sets[way] : 0, .terminal = {.depth = ARGAND_DEPTH_MONO, .ascii = way == 5}};
            ArgandSampledCell cell;
            CHECK(argand_cell_fit_for(samples, (ArgandCellSize){4, 8}, &o, &cell) == ARGAND_RESULT_OK);
            const double light = scalar_of(&cell) == 0x2588 ? 1 : shown(&cell).v[0];
            CHECK(light >= before - 1e-9 && fabs(light - level / 32.0) <= most);
            CHECK(level || (scalar_of(&cell) == ' '));
            CHECK(level < 32 || scalar_of(&cell) == (way == 5 ? '@' : 0x2588));
            before = light;
        }
    }
    /* A color is only its light. */
    ArgandRgba samples[32];
    for (unsigned i = 0; i < 32; ++i) samples[i] = i / 4 < 4 ? (ArgandRgba){255, 240, 0, 255} : (ArgandRgba){0, 0, 90, 255};
    const ArgandCellFitOptions o = {.terminal = {.depth = ARGAND_DEPTH_MONO}};
    ArgandSampledCell cell;
    CHECK(argand_cell_fit_for(samples, (ArgandCellSize){4, 8}, &o, &cell) == ARGAND_RESULT_OK && scalar_of(&cell) == 0x2580);
    for (unsigned i = 0; i < 32; ++i) samples[i] = i / 4 >= 4 ? (ArgandRgba){255, 240, 0, 255} : (ArgandRgba){0, 0, 90, 255};
    CHECK(argand_cell_fit_for(samples, (ArgandCellSize){4, 8}, &o, &cell) == ARGAND_RESULT_OK && scalar_of(&cell) == 0x2584);
}

/* The middle between two colors in dots is a chessboard that goes on from cell to cell, also where the one color is the
 * nearer in one cell and the other in the next. */
static void chessboard(void)
{
    const ArgandRgba two[2] = {{0, 0, 0, 255}, {255, 255, 255, 255}}, other[2] = {two[1], two[0]};
    for (unsigned way = 0; way < 4; ++way) {
        ArgandRgba grey, samples[32];
        CHECK(argand_color_to_rgba((ArgandColor){.space = ARGAND_COLOR_OKLAB, .channel = {way & 1 ? .485 : .515}, .alpha = 1}, ARGAND_GAMUT_CLIP, &grey) == ARGAND_RESULT_OK);
        for (unsigned i = 0; i < 32; ++i) samples[i] = grey;
        for (unsigned y = 0; y < 3; ++y)
            for (unsigned x = 0; x < 3; ++x) {
                const ArgandCellFitOptions o = fewer((ArgandPaletteView){way & 2 ? other : two, 2}, ARGAND_GLYPH_SET_BRAILLE, x, y);
                ArgandSampledCell cell;
                CHECK(argand_cell_fit_for(samples, (ArgandCellSize){4, 8}, &o, &cell) == ARGAND_RESULT_OK);
                const bool white = same(cell.style.foreground, two[1]);
                for (unsigned k = 0; k < 8; ++k)
                    CHECK((inked(scalar_of(&cell), (k % 2 + .5) / 2, (k / 2 + .5) / 4) == white) == ((k % 2 + k / 2) % 2 == 0));
            }
    }
}

static void fewer_refusals(ArgandPaletteView palette)
{
    ArgandRgba samples[32], many[257];
    uint32_t seed = 7;
    ArgandSampledCell cell = {.glyph = "k", .glyph_size = 1}, first, second;
    const ArgandCellSize grid = {4, 8};
    for (unsigned n = 0; n < 400; ++n) {
        random_cell(&seed, samples);
        CHECK(argand_cell_fit(samples, grid, 0, &first) == ARGAND_RESULT_OK && argand_cell_fit_for(samples, grid, NULL, &second) == ARGAND_RESULT_OK);
        CHECK(!memcmp(&first, &second, sizeof first));
        const ArgandCellFitOptions zero = {0}, named = {.glyphs = OCTANTS | ARGAND_GLYPH_SET_SHADES | ARGAND_GLYPH_SET_BRAILLE};
        CHECK(argand_cell_fit_for(samples, grid, &zero, &second) == ARGAND_RESULT_OK && !memcmp(&first, &second, sizeof first));
        CHECK(argand_cell_fit(samples, grid, OCTANTS, &first) == ARGAND_RESULT_OK && argand_cell_fit_for(samples, grid, &named, &second) == ARGAND_RESULT_OK);
        CHECK(!memcmp(&first, &second, sizeof first));
    }
#define REFUSED(want, ...) do { const ArgandCellFitOptions o = {__VA_ARGS__}; CHECK(argand_cell_fit_for(samples, grid, &o, &cell) == (want) && cell.glyph_size == 1 && cell.glyph[0] == 'k'); } while (0)
    REFUSED(ARGAND_RESULT_INVALID_ARGUMENT, .glyphs = 2048);
    REFUSED(ARGAND_RESULT_INVALID_ARGUMENT, .glyphs = ARGAND_GLYPH_SET_GLOW | QUADRANTS);
    REFUSED(ARGAND_RESULT_INVALID_ARGUMENT, .terminal.depth = (ArgandColorDepth)3);
    REFUSED(ARGAND_RESULT_INVALID_ARGUMENT, .terminal.width.ambiguous = (ArgandWidthChoice)3);
    REFUSED(ARGAND_RESULT_INVALID_ARGUMENT, .terminal.lacks = QUADRANTS);
    REFUSED(ARGAND_RESULT_INVALID_ARGUMENT, .terminal = {.depth = ARGAND_DEPTH_PALETTE, .palette = {NULL, 2}});
    for (unsigned i = 0; i < 257; ++i) many[i] = (ArgandRgba){(uint8_t)i, 0, 0, i == 9 ? 254 : 255};
    REFUSED(ARGAND_RESULT_INVALID_ARGUMENT, .terminal = {.depth = ARGAND_DEPTH_PALETTE, .palette = {many, 256}});
    REFUSED(ARGAND_RESULT_OUT_OF_RANGE, .terminal = {.depth = ARGAND_DEPTH_PALETTE, .palette = {many, 257}});
#undef REFUSED
    ArgandCellFitOptions o = fewer(palette, 0, 0, 0);
    CHECK(argand_cell_fit_for(NULL, grid, &o, &cell) == ARGAND_RESULT_INVALID_ARGUMENT && argand_cell_fit_for(samples, (ArgandCellSize){3, 3}, &o, &cell) == ARGAND_RESULT_INVALID_ARGUMENT &&
          argand_cell_fit_for(samples, grid, &o, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* No palette is the xterm palette. */
    ArgandRgba stock[ARGAND_XTERM256_COLORS];
    CHECK(argand_xterm256_palette(stock, ARGAND_XTERM256_COLORS) == ARGAND_RESULT_OK);
    for (unsigned n = 0; n < 100; ++n) {
        random_cell(&seed, samples);
        ArgandCellFitOptions a = fewer((ArgandPaletteView){0}, 0, n, n / 3), b = fewer((ArgandPaletteView){stock, ARGAND_XTERM256_COLORS}, 0, n, n / 3);
        CHECK(argand_cell_fit_for(samples, grid, &a, &first) == ARGAND_RESULT_OK && argand_cell_fit_for(samples, grid, &b, &second) == ARGAND_RESULT_OK && !memcmp(&first, &second, sizeof first));
    }
    /* Clear stays clear; half clear lies on the matte. */
    memset(samples, 0, sizeof samples);
    CHECK(argand_cell_fit_for(samples, grid, &o, &cell) == ARGAND_RESULT_OK && scalar_of(&cell) == ' ' && !cell.style.background.alpha);
    const ArgandRgba pair[2] = {palette.colors[1], palette.colors[4]};
    for (unsigned i = 0; i < 16; ++i) samples[i] = pair[0];
    o.terminal.palette = (ArgandPaletteView){pair, 2};
    o.terminal.matte = pair[1];
    CHECK(argand_cell_fit_for(samples, grid, &o, &cell) == ARGAND_RESULT_OK && scalar_of(&cell) == 0x2580);
    CHECK(same(cell.style.foreground, pair[0]) && same(cell.style.background, pair[1]));
}

/* A tree knows what the terminal shows, and paints once more when that changes. */
static void told(ArgandPaletteView palette)
{
    ArgandTree *tree;
    ArgandTerminalColors has;
    const ArgandCellSize size = {4, 2};
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK && argand_tree_terminal_colors(tree, &has) == ARGAND_RESULT_OK);
    CHECK(has.depth == ARGAND_DEPTH_TRUECOLOR && !has.palette.count && !has.palette.colors && !has.ascii && !has.width.ambiguous && !has.lacks);
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_OK);
    ArgandRgba twice[3] = {palette.colors[4], palette.colors[11], palette.colors[4]};
    ArgandTerminalColors shows = {.depth = ARGAND_DEPTH_PALETTE, .palette = {twice, 3}, .matte = {1, 2, 3, 0}, .ascii = true, .width = {ARGAND_WIDTH_TWO, ARGAND_WIDTH_ONE},
                                  .lacks = ARGAND_GLYPH_SET_BRAILLE};
    CHECK(argand_tree_set_terminal_colors(tree, &shows) == ARGAND_RESULT_OK);
    twice[0] = palette.colors[2];                   /* The tree has its own. */
    CHECK(argand_tree_terminal_colors(tree, &has) == ARGAND_RESULT_OK && has.depth == ARGAND_DEPTH_PALETTE && has.palette.count == 2 &&
          same(has.palette.colors[0], palette.colors[4]) && same(has.palette.colors[1], palette.colors[11]) && same(has.matte, shows.matte) && has.ascii &&
          has.width.ambiguous == ARGAND_WIDTH_TWO && has.width.emoji == ARGAND_WIDTH_ONE && has.lacks == ARGAND_GLYPH_SET_BRAILLE);
    ArgandDamageView damage;
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_OK && argand_tree_damage(tree, &damage) == ARGAND_RESULT_OK && damage.reason == ARGAND_DAMAGE_GLYPHS);
    /* The same again is no change, and neither is one that is refused. */
    CHECK(argand_tree_set_terminal_colors(tree, &has) == ARGAND_RESULT_OK && argand_tree_publish(tree, size) == ARGAND_RESULT_OK &&
          argand_tree_damage(tree, &damage) == ARGAND_RESULT_OK && damage.reason != ARGAND_DAMAGE_GLYPHS);
    shows.lacks = QUADRANTS;
    CHECK(argand_tree_set_terminal_colors(tree, &shows) == ARGAND_RESULT_INVALID_ARGUMENT && argand_tree_terminal_colors(tree, &has) == ARGAND_RESULT_OK && has.ascii);
    CHECK(argand_tree_set_terminal_colors(tree, NULL) == ARGAND_RESULT_OK && argand_tree_terminal_colors(tree, &has) == ARGAND_RESULT_OK && has.depth == ARGAND_DEPTH_TRUECOLOR && !has.ascii);
    CHECK(argand_tree_set_terminal_colors(NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT && argand_tree_terminal_colors(tree, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

static int fewer_colors(void)
{
    ArgandRgba stock[ARGAND_XTERM256_COLORS];
    CHECK(argand_xterm256_palette(stock, ARGAND_XTERM256_COLORS) == ARGAND_RESULT_OK);
    const ArgandPaletteView ansi16 = {stock, 16}, xterm = {stock, ARGAND_XTERM256_COLORS};
    static const uint32_t sets[] = {0, ARGAND_GLYPH_SET_BRAILLE, EIGHTHS, OCTANTS, ARGAND_GLYPH_SET_SHAPES};
    for (size_t i = 0; i < sizeof sets / sizeof *sets; ++i) {
        /* The recorded figures. */
        sweeps(ansi16, "ansi16", sets[i], i ? .2338 : .2074, i ? .0603 : .0561);
        if (i < 2) sweeps(xterm, "xterm256", sets[i], .0683, i ? .0132 : .0122);
    }
    palette_identity(ansi16);
    glyph_sets(ansi16);
    without_colors();
    chessboard();
    fewer_refusals(ansi16);
    told(ansi16);
    puts("cell fit for fewer colors: ok");
    return 0;
}

/* ---- The space a fit works in ---- */

enum { SPACES = 4 };
static const ArgandColorSpace spaces[SPACES] = {ARGAND_COLOR_OKLAB, ARGAND_COLOR_OKLCH, ARGAND_COLOR_LINEAR_SRGB, ARGAND_COLOR_SRGB};
static const double light_of[3] = {.2126, .7152, .0722};

static ArgandCellFitOptions in_space(ArgandColorSpace space, uint32_t glyphs)
{
    return (ArgandCellFitOptions){.glyphs = glyphs, .set = ARGAND_CELL_FIT_SET_SPACE, .space = space};
}

static ArgandColor as(ArgandRgba c, ArgandColorSpace space)
{
    ArgandColor out;
    CHECK(argand_color_convert(argand_color_from_rgba(c), space, ARGAND_GAMUT_CLIP, &out) == ARGAND_RESULT_OK);
    return out;
}

/* How far a cell is from its samples as a space measures it, by the picture of the cell. OKLCH is measured on OKLab's axes. */
static double error_in(const ArgandSampledCell *cell, const ArgandRgba *samples, ArgandCellSize grid, ArgandColorSpace space)
{
    const bool lab = space == ARGAND_COLOR_OKLAB || space == ARGAND_COLOR_OKLCH;
    const uint32_t scalar = scalar_of(cell);
    double sum = 0;
    for (uint32_t i = 0; i < grid.columns * grid.rows; ++i) {
        const double x = (i % grid.columns + .5) / grid.columns + 1e-6, y = (i / grid.columns + .5) / grid.rows + 1e-6;
        const ArgandColor p = as(inked(scalar, x, y) ? cell->style.foreground : cell->style.background, lab ? ARGAND_COLOR_OKLAB : space),
                          q = as(samples[i], lab ? ARGAND_COLOR_OKLAB : space);
        for (int k = 0; k < 3; ++k) sum += (lab ? 1 : light_of[k]) * pow(p.channel[k] - q.channel[k], 2);
    }
    return sum;
}

/* Each space's fit is as good in its own measure as those of the others are in it. */
static void best_in_its_own(void)
{
    enum { CELLS = 6000 };
    static const uint32_t sets[] = {0, QUADRANTS, ARGAND_GLYPH_SET_FINEST | OCTANTS};
    const ArgandCellSize grid = {4, 8};
    /* Two bytes off by a half, and samples that are taken as one color. */
    const double small = 32 * pow(1 / 256., 2);
    for (size_t g = 0; g < sizeof sets / sizeof *sets; ++g) {
        unsigned worse[SPACES] = {0}, other = 0;
        double total[SPACES][SPACES] = {{0}};       /* The measure, then the fit. */
        uint32_t seed = 11 + (uint32_t)g;
        for (unsigned n = 0; n < CELLS; ++n) {
            ArgandRgba samples[32];
            ArgandSampledCell cell[SPACES], stock;
            random_cell(&seed, samples);
            for (unsigned i = 0; i < 32; ++i) samples[i].alpha = 255;
            for (int f = 0; f < SPACES; ++f) {
                const ArgandCellFitOptions o = in_space(spaces[f], sets[g]);
                CHECK(argand_cell_fit_for(samples, grid, &o, &cell[f]) == ARGAND_RESULT_OK && !cell[f].owner && allowed(scalar_of(&cell[f]), sets[g] ? sets[g] : ARGAND_GLYPH_SET_FINEST));
            }
            /* OKLab is what is taken where nothing is said, and the space without its bit; OKLCH has the same axes. */
            const ArgandCellFitOptions unsaid = {.glyphs = sets[g]}, said = {.glyphs = sets[g], .space = ARGAND_COLOR_LINEAR_SRGB};
            CHECK(argand_cell_fit_for(samples, grid, &unsaid, &stock) == ARGAND_RESULT_OK && !memcmp(&stock, &cell[0], sizeof stock) && !memcmp(&stock, &cell[1], sizeof stock));
            CHECK(argand_cell_fit_for(samples, grid, &said, &stock) == ARGAND_RESULT_OK && !memcmp(&stock, &cell[2], sizeof stock));
            other += memcmp(&cell[3], &cell[0], sizeof stock) != 0;
            for (int m = 0; m < SPACES; ++m) {
                double error[SPACES], least = 1e9;
                for (int f = 0; f < SPACES; ++f) total[m][f] += error[f] = error_in(&cell[f], samples, grid, spaces[m]);
                for (int f = 0; f < SPACES; ++f) if (f != m) least = fmin(least, error[f]);
                worse[m] += error[m] > least * 1.15 + small;
            }
        }
        for (int m = 0; m < SPACES; ++m)
            printf("sets %2u measured in %-11s fitted in oklab %.3f linear-srgb %.3f srgb %.3f; its own is worse than another in %u of %u cells\n", sets[g],
                   argand_color_space_name(spaces[m]), total[m][0], total[m][2], total[m][3], worse[m], CELLS);
        for (int m = 0; m < SPACES; ++m) CHECK(worse[m] <= CELLS / 100);
        CHECK(other > CELLS / 4);
        CHECK(total[2][2] < total[2][0] && total[2][2] < total[2][3] && total[3][3] < total[3][0] && total[3][3] < total[3][2] && total[0][0] < total[0][2] && total[0][0] < total[0][3]);
    }
}

/* A shape in two colors is that shape in those colors in every space, the two only a few steps apart in blue as well. */
static void every_space_identity(ArgandPaletteView palette)
{
    static const struct { uint32_t rows, set; } grids[] = {{2, QUADRANTS}, {3, SEXTANTS}, {4, OCTANTS}};
    static const ArgandRgba pairs[][2] = {{{20, 24, 48, 255}, {250, 190, 90, 255}}, {{90, 90, 200, 255}, {90, 90, 206, 255}}, {{0, 0, 0, 255}, {0, 0, 255, 255}},
                                          {{200, 40, 40, 255}, {40, 104, 40, 255}}, {{255, 255, 255, 255}, {252, 255, 255, 255}}, {{12, 200, 90, 255}, {0, 0, 0, 0}}};
    for (int f = 0; f < SPACES; ++f)
        for (size_t p = 0; p < sizeof pairs / sizeof *pairs; ++p)
            /* White and a white of three bytes less red are one color to the fit in OKLab, as they always were. */
            for (size_t g = f < 2 && p == 4 ? 3 : 0; g < 3; ++g)
                for (unsigned mask = 1; mask + 1 < 1u << grids[g].rows * 2; ++mask) {
                    ArgandRgba samples[8];
                    const ArgandCellSize grid = {2, grids[g].rows};
                    for (unsigned i = 0; i < grids[g].rows * 2; ++i) samples[i] = pairs[p][mask >> i & 1];
                    ArgandCellFitOptions o = in_space(spaces[f], grids[g].set);
                    ArgandSampledCell cell;
                    CHECK(argand_cell_fit_for(samples, grid, &o, &cell) == ARGAND_RESULT_OK && scalar_of(&cell) != ' ');
                    for (unsigned i = 0; i < grids[g].rows * 2; ++i)
                        CHECK(same(inked(scalar_of(&cell), (i % 2 + .5) / 2, (i / 2 + .5) / grids[g].rows) ? cell.style.foreground : cell.style.background, samples[i]));
                    if (p) continue;
                    for (unsigned i = 0; i < grids[g].rows * 2; ++i) samples[i] = palette.colors[mask >> i & 1 ? 4 : 11];
                    /* The fit tries the four entries nearest to the mean, so these two are all there are. */
                    o.terminal = (ArgandTerminalColors){.depth = ARGAND_DEPTH_PALETTE, .palette = {(ArgandRgba[]){palette.colors[4], palette.colors[11]}, 2}};
                    CHECK(argand_cell_fit_for(samples, grid, &o, &cell) == ARGAND_RESULT_OK && error_of(&cell, samples, grid) < 1e-6);
                }
}

/* Without colors a cell is filled by its light, and each space has its own: a grey of 128 is half in sRGB, near a fifth in
 * linear light and three fifths in OKLab. A color counts by the light it carries. */
static void light_in_every_space(void)
{
    static const struct { ArgandRgba color; double filled[SPACES]; } wanted[] = {
        {{128, 128, 128, 255}, {.6, .6, .216, .502}}, {{0, 255, 0, 255}, {.866, .866, .7152, .7152}}, {{0, 0, 255, 255}, {.452, .452, .0722, .0722}},
        {{255, 255, 255, 255}, {1, 1, 1, 1}}, {{0, 0, 0, 255}, {0, 0, 0, 0}},
    };
    for (size_t w = 0; w < sizeof wanted / sizeof *wanted; ++w)
        for (int f = 0; f < SPACES; ++f) {
            ArgandRgba samples[32];
            for (unsigned i = 0; i < 32; ++i) samples[i] = wanted[w].color;
            ArgandCellFitOptions o = in_space(spaces[f], ARGAND_GLYPH_SET_BRAILLE);
            o.terminal.depth = ARGAND_DEPTH_MONO;
            ArgandSampledCell cell;
            CHECK(argand_cell_fit_for(samples, (ArgandCellSize){4, 8}, &o, &cell) == ARGAND_RESULT_OK);
            double filled = 0;
            for (unsigned i = 0; i < 8; ++i) filled += inked(scalar_of(&cell), (i % 2 + .5) / 2, (i / 2 + .5) / 4) / 8.;
            CHECK(same(cell.style.foreground, (ArgandRgba){255, 255, 255, 255}) || !filled);
            /* The figure of dots in without_colors: nothing and a full cell win a little beyond the middle. */
            CHECK(fabs(filled - wanted[w].filled[f]) <= .1748);
        }
}

/* The mean of two strong colors in OKLab may lie outside sRGB. */
static void outside_srgb(void)
{
    ArgandRgba samples[8];
    const ArgandRgba blue = {0, 0, 255, 255}, green = {0, 255, 0, 255};
    for (unsigned i = 0; i < 8; ++i) samples[i] = (i % 2 + i / 2) % 2 ? blue : green;
    const ArgandCellSize grid = {2, 4};
    ArgandSampledCell stock, cell;
    ArgandCellFitOptions o = {.glyphs = QUADRANTS};
    CHECK(argand_cell_fit(samples, grid, QUADRANTS, &stock) == ARGAND_RESULT_OK && argand_cell_fit_for(samples, grid, &o, &cell) == ARGAND_RESULT_OK && !memcmp(&stock, &cell, sizeof cell));
    /* The colors of the cell are the mean of all here, or of the points under its ink: find that mean again. */
    o.gamut = ARGAND_GAMUT_REDUCE_CHROMA;
    CHECK(argand_cell_fit_for(samples, grid, &o, &cell) == ARGAND_RESULT_OK && memcmp(&stock, &cell, sizeof cell));
    const ArgandColor a = as(blue, ARGAND_COLOR_OKLAB), b = as(green, ARGAND_COLOR_OKLAB), got = as(cell.style.background, ARGAND_COLOR_OKLCH), was = as(stock.style.background, ARGAND_COLOR_OKLCH);
    ArgandColor mean = {.space = ARGAND_COLOR_OKLAB, .channel = {(a.channel[0] + b.channel[0]) / 2, (a.channel[1] + b.channel[1]) / 2, (a.channel[2] + b.channel[2]) / 2}, .alpha = 1}, polar;
    CHECK(argand_color_convert(mean, ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP, &polar) == ARGAND_RESULT_OK);
    CHECK(scalar_of(&cell) == ' ' && fabs(got.channel[0] - polar.channel[0]) < .004 && fabs(got.channel[2] - polar.channel[2]) < 2 && got.channel[1] < polar.channel[1]);
    CHECK(fabs(was.channel[0] - polar.channel[0]) > .004 || fabs(was.channel[2] - polar.channel[2]) > 2);
    cell = (ArgandSampledCell){.glyph = "k", .glyph_size = 1};
    o.gamut = ARGAND_GAMUT_REJECT;
    CHECK(argand_cell_fit_for(samples, grid, &o, &cell) == ARGAND_RESULT_OUT_OF_RANGE && cell.glyph[0] == 'k');
    /* In linear light and in sRGB a mean is never outside; nor are two colors that are kept. */
    for (int f = 2; f < SPACES; ++f) {
        ArgandCellFitOptions in = in_space(spaces[f], QUADRANTS);
        CHECK(argand_cell_fit_for(samples, grid, &in, &stock) == ARGAND_RESULT_OK);
        in.gamut = ARGAND_GAMUT_REJECT;
        CHECK(argand_cell_fit_for(samples, grid, &in, &cell) == ARGAND_RESULT_OK && !memcmp(&stock, &cell, sizeof cell));
        const double part = spaces[f] == ARGAND_COLOR_SRGB ? 128 : 188;
        CHECK(!cell.style.background.red && fabs(cell.style.background.green - part) <= 1 && fabs(cell.style.background.blue - part) <= 1);
    }
    for (unsigned i = 0; i < 8; ++i) samples[i] = i < 4 ? blue : green;
    /* The octants are the parts of this grid, so nothing is blended. */
    o.glyphs = OCTANTS;
    for (int gamut = ARGAND_GAMUT_CLIP; gamut <= ARGAND_GAMUT_REJECT; ++gamut) {
        o.gamut = (ArgandGamutPolicy)gamut;
        CHECK(argand_cell_fit_for(samples, grid, &o, &cell) == ARGAND_RESULT_OK);
        for (unsigned i = 0; i < 8; ++i)
            CHECK(same(inked(scalar_of(&cell), (i % 2 + .5) / 2, (i / 2 + .5) / 4) ? cell.style.foreground : cell.style.background, samples[i]));
    }
}

static int in_spaces(void)
{
    ArgandRgba stock[ARGAND_XTERM256_COLORS], samples[32];
    CHECK(argand_xterm256_palette(stock, ARGAND_XTERM256_COLORS) == ARGAND_RESULT_OK);
    const ArgandPaletteView ansi16 = {stock, 16};
    best_in_its_own();
    every_space_identity(ansi16);
    light_in_every_space();
    outside_srgb();
    /* What has a way of its own keeps it, and clear stays clear. */
    uint32_t seed = 5;
    static const uint32_t own[] = {ARGAND_GLYPH_SET_SHAPES, ARGAND_GLYPH_SET_SHADES, ARGAND_GLYPH_SET_SHAPES_SEXTANTS, ARGAND_GLYPH_SET_GLOW};
    ArgandSampledCell cell, first;
    for (unsigned n = 0; n < 200; ++n) {
        random_cell(&seed, samples);
        const ArgandCellFitOptions o = in_space(spaces[n % SPACES], own[n / 4 % 4]);
        CHECK(argand_cell_fit(samples, (ArgandCellSize){4, 8}, own[n / 4 % 4], &first) == ARGAND_RESULT_OK && argand_cell_fit_for(samples, (ArgandCellSize){4, 8}, &o, &cell) == ARGAND_RESULT_OK);
        CHECK(!memcmp(&first, &cell, sizeof cell));
    }
    memset(samples, 0, sizeof samples);
    for (int f = 0; f < SPACES; ++f) {
        const ArgandCellFitOptions o = in_space(spaces[f], 0);
        CHECK(argand_cell_fit_for(samples, (ArgandCellSize){4, 8}, &o, &cell) == ARGAND_RESULT_OK && scalar_of(&cell) == ' ' && !cell.style.background.alpha);
    }
    cell = (ArgandSampledCell){.glyph = "k", .glyph_size = 1};
#define REFUSED(...) do { const ArgandCellFitOptions o = {__VA_ARGS__}; CHECK(argand_cell_fit_for(samples, (ArgandCellSize){4, 8}, &o, &cell) == ARGAND_RESULT_INVALID_ARGUMENT && cell.glyph[0] == 'k'); } while (0)
    REFUSED(.space = ARGAND_COLOR_HSL);
    REFUSED(.set = ARGAND_CELL_FIT_SET_SPACE, .space = ARGAND_COLOR_HSV);
    REFUSED(.space = ARGAND_COLOR_CMYK);
    REFUSED(.space = (ArgandColorSpace)(ARGAND_COLOR_DEFAULT + 1));
    REFUSED(.space = (ArgandColorSpace)-1);
    REFUSED(.set = 2);
    REFUSED(.gamut = (ArgandGamutPolicy)9);
    REFUSED(.gamut = (ArgandGamutPolicy)-1);
    REFUSED(.space = ARGAND_COLOR_HSL, .terminal.depth = ARGAND_DEPTH_MONO);
#undef REFUSED
    puts("cell fit in every space: ok");
    return 0;
}

int main(int count, char **words)
{
    if (count > 1 && !strcmp(words[1], "spaces")) return in_spaces();
    if (count > 1 && !strcmp(words[1], "palette")) return fewer_colors();
    parts(2, QUADRANTS);
    parts(3, SEXTANTS);
    parts(4, OCTANTS);
    wedges();
    nearest();
    flat_and_clear();
    refusals();
    level_edges();
    modes();
    shapes();
    more_ways();
    shares();
    puts("cell fit: ok");
    return 0;
}
