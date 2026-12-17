#include <argand/canvas.h>
#include <argand/cell_fit.h>
#include <argand/color.h>
#include <argand/frame.h>
#include <argand/text.h>
#include <argand/mix.h>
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

int main(void)
{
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
