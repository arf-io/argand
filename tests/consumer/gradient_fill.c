/* Gradients in characters: every target on text and on empty cells, every shape, hard stops inside a cell, the space
 * colors mix in when none is named, and what is refused. */
#include <argand/cell_fit.h>
#include <argand/gradient_fill.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "gradient fill line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

enum { COLUMNS = 12, ROWS = 6 };
static const ArgandRgba red = {255, 0, 0, 255}, blue = {0, 0, 255, 255}, black = {0, 0, 0, 255}, white = {255, 255, 255, 255};
static const ArgandCellRect everywhere = {{0, 0}, {COLUMNS, ROWS}};

typedef struct Stage { ArgandFrame *frame; ArgandSurfaceView view; } Stage;

static Stage stage(void)
{
    Stage s;
    CHECK(!argand_frame_create(NULL, everywhere.size, &s.frame) && !argand_surface_root(s.frame, &s.view));
    CHECK(!argand_surface_fill(&s.view, everywhere, black, 7));
    return s;
}

static ArgandCellView cell(const Stage *s, int32_t x, int32_t y)
{
    ArgandCellView out;
    CHECK(!argand_frame_cell(s->frame, (ArgandCellPoint){x, y}, &out));
    return out;
}

static ArgandRgba ground(const Stage *s, int32_t x, int32_t y)
{
    ArgandCellBackground out;
    CHECK(!argand_frame_background(s->frame, (ArgandCellPoint){x, y}, &out));
    return out.color;
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

static bool near(ArgandRgba a, ArgandRgba b, int by)
{
    return abs(a.red - b.red) <= by && abs(a.green - b.green) <= by && abs(a.blue - b.blue) <= by && abs(a.alpha - b.alpha) <= by;
}

static void write_glyph(Stage *s, int32_t x, int32_t y, const char *text, uint8_t columns)
{
    CHECK(!argand_surface_glyph(&s->view, (ArgandCellPoint){x, y}, (ArgandByteView){text, strlen(text)}, columns,
                                (ArgandCellStyle){.foreground = white, .background = {0}}, 7));
}

static bool is_glyph(const ArgandCellView *c, const char *text) { return c->glyph.count == strlen(text) && !memcmp(c->glyph.data, text, c->glyph.count); }

/* Two stops at the ends, or two at one place: a hard edge there. */
typedef struct Stops { ArgandGradientStop at[4]; size_t count; } Stops;

static Stops ends(ArgandRgba a, ArgandRgba b)
{
    return (Stops){{{.position = 0, .color = argand_color_from_rgba(a)}, {.position = 1, .color = argand_color_from_rgba(b)}}, 2};
}

static Stops edge(ArgandRgba a, ArgandRgba b, double at)
{
    return (Stops){{{.position = 0, .color = argand_color_from_rgba(a)}, {.position = at, .color = argand_color_from_rgba(a)},
                    {.position = at, .color = argand_color_from_rgba(b)}, {.position = 1, .color = argand_color_from_rgba(b)}}, 4};
}

static ArgandGradientFill across(const Stops *stops, ArgandGradientTarget target)
{
    return (ArgandGradientFill){.gradient = {.stops = stops->at, .count = stops->count}, .shape = ARGAND_GRADIENT_LINEAR,
                                .from = {0, 0}, .to = {COLUMNS, 0}, .target = target};
}

/* What the gradient is at u, by the sampler alone. */
static ArgandRgba expected(const Stops *stops, double u, ArgandColorSpace space)
{
    const ArgandGradient g = {.stops = stops->at, .count = stops->count, .interpolation = {.space = space, .gamut = ARGAND_GAMUT_REDUCE_CHROMA}};
    ArgandColor color;
    ArgandRgba out;
    CHECK(!argand_gradient_sample(&g, u, &color) && !argand_color_to_rgba(color, ARGAND_GAMUT_REDUCE_CHROMA, &out));
    return out;
}

static void put(Stage *s, const ArgandGradientFill *fill) { CHECK(!argand_surface_fill_gradient(&s->view, everywhere, fill)); }

static void targets(void)
{
    const Stops stops = ends(red, blue);
    /* The ground of every cell is the gradient at its center, under text and where there is none; text keeps its ink. */
    Stage s = stage();
    write_glyph(&s, 3, 1, "a", 1);
    ArgandGradientFill fill = across(&stops, ARGAND_GRADIENT_BACKGROUND);
    put(&s, &fill);
    for (int32_t y = 0; y < ROWS; ++y)
        for (int32_t x = 0; x < COLUMNS; ++x) CHECK(near(ground(&s, x, y), expected(&stops, (x + .5) / COLUMNS, ARGAND_COLOR_OKLAB), 1));
    ArgandCellView c = cell(&s, 3, 1);
    CHECK(is_glyph(&c, "a") && same(c.style.foreground, white) && c.owner == 7);
    argand_frame_destroy(s.frame);

    /* The ink of every glyph is the gradient at the center of its footprint: between the two columns of a wide one.
     * Cells without a glyph, and every ground, stay. */
    s = stage();
    write_glyph(&s, 3, 1, "a", 1);
    write_glyph(&s, 6, 2, "\xe7\x95\x8c", 2);
    fill.target = ARGAND_GRADIENT_FOREGROUND;
    put(&s, &fill);
    c = cell(&s, 3, 1);
    CHECK(is_glyph(&c, "a") && near(c.style.foreground, expected(&stops, 3.5 / COLUMNS, ARGAND_COLOR_OKLAB), 1) && c.owner == 7);
    c = cell(&s, 6, 2);
    CHECK(is_glyph(&c, "\xe7\x95\x8c") && c.glyph_columns == 2 && near(c.style.foreground, expected(&stops, 7.0 / COLUMNS, ARGAND_COLOR_OKLAB), 1));
    CHECK(!cell(&s, 0, 0).glyph.count);
    for (int32_t x = 0; x < COLUMNS; ++x) CHECK(same(ground(&s, x, 1), black) && same(ground(&s, x, 2), black));
    argand_frame_destroy(s.frame);

    /* Both, from one gradient; with an offset for the ground; from a second gradient. */
    const Stops other = ends(black, white);
    for (int way = 0; way < 3; ++way) {
        s = stage();
        write_glyph(&s, 3, 1, "a", 1);
        fill = across(&stops, ARGAND_GRADIENT_BOTH);
        fill.offset = way == 1 ? .25 : 0;
        const ArgandGradient second = {.stops = other.at, .count = other.count};
        fill.background = way == 2 ? &second : NULL;
        put(&s, &fill);
        c = cell(&s, 3, 1);
        CHECK(near(c.style.foreground, expected(&stops, 3.5 / COLUMNS, ARGAND_COLOR_OKLAB), 1));
        CHECK(near(ground(&s, 3, 1), expected(way == 2 ? &other : &stops, 3.5 / COLUMNS + fill.offset, ARGAND_COLOR_OKLAB), 1));
        CHECK(!cell(&s, 0, 0).glyph.count && near(ground(&s, 0, 0), expected(way == 2 ? &other : &stops, .5 / COLUMNS + fill.offset, ARGAND_COLOR_OKLAB), 1));
        argand_frame_destroy(s.frame);
    }

    /* Inside the cell: a text glyph stays, with the gradient under it. */
    s = stage();
    write_glyph(&s, 3, 1, "a", 1);
    fill = across(&stops, ARGAND_GRADIENT_CELL);
    put(&s, &fill);
    c = cell(&s, 3, 1);
    CHECK(is_glyph(&c, "a") && same(c.style.foreground, white));
    CHECK(near(ground(&s, 3, 1), expected(&stops, 3.5 / COLUMNS, ARGAND_COLOR_OKLAB), 1));
    argand_frame_destroy(s.frame);
}

/* An edge inside a cell is drawn there: at an eighth of its height, and at a quarter or the half of its width. */
static void hard_stops(void)
{
    static const struct { double at; bool down; const char *glyph; bool ink_first; } cases[] = {
        {1 / 8.0, true, "\xe2\x96\x87", false}, {3 / 8.0, true, "\xe2\x96\x85", false}, {5 / 8.0, true, "\xe2\x96\x83", false}, {7 / 8.0, true, "\xe2\x96\x81", false},
        {1 / 4.0, false, "\xe2\x96\x8e", true}, {3 / 4.0, false, "\xe2\x96\x8a", true},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        Stage s = stage();
        const Stops stops = edge(red, blue, (2 + cases[i].at) / 4);
        ArgandGradientFill fill = across(&stops, ARGAND_GRADIENT_CELL);
        fill.to = cases[i].down ? (ArgandPoint){0, 4} : (ArgandPoint){4, 0};
        fill.glyphs = ARGAND_GLYPH_SET_EIGHTHS;
        put(&s, &fill);
        const ArgandCellView c = cases[i].down ? cell(&s, 1, 2) : cell(&s, 2, 1);
        CHECK(is_glyph(&c, cases[i].glyph));
        CHECK(near(c.style.foreground, cases[i].ink_first ? red : blue, 1) && near(c.style.background, cases[i].ink_first ? blue : red, 1));
        /* The cells beside it are whole. */
        CHECK(near(cases[i].down ? ground(&s, 1, 1) : ground(&s, 1, 1), red, 1) && near(cases[i].down ? ground(&s, 1, 3) : ground(&s, 3, 1), blue, 1));
        argand_frame_destroy(s.frame);
    }
    /* A half needs no set but the least, and lies beneath what was drawn: over a half block of our own both halves stay. */
    Stage s = stage();
    write_glyph(&s, 1, 2, "\xe2\x96\x80", 1);
    const Stops clear = ends((ArgandRgba){255, 0, 0, 0}, (ArgandRgba){255, 0, 0, 0});
    ArgandGradientFill fill = across(&clear, ARGAND_GRADIENT_CELL);
    fill.glyphs = ARGAND_GLYPH_SET_QUADRANTS;
    put(&s, &fill);
    const ArgandCellView c = cell(&s, 1, 2);
    CHECK(is_glyph(&c, "\xe2\x96\x80") && near(c.style.foreground, white, 1) && near(c.style.background, black, 1));
    argand_frame_destroy(s.frame);

    /* An edge at an angle takes a wedge, and never a glyph of a set that was not asked for. */
    s = stage();
    const Stops slope = edge(red, blue, .5);
    fill = across(&slope, ARGAND_GRADIENT_CELL);
    fill.to = (ArgandPoint){COLUMNS, ROWS};
    fill.glyphs = ARGAND_GLYPH_SET_WEDGES;
    put(&s, &fill);
    int wedges = 0;
    for (int32_t y = 0; y < ROWS; ++y)
        for (int32_t x = 0; x < COLUMNS; ++x) {
            const ArgandCellView w = cell(&s, x, y);
            if (w.glyph.count != 4) continue;
            const unsigned char *b = (const unsigned char *)w.glyph.data;
            const uint32_t scalar = (b[0] & 7u) << 18 | (b[1] & 63u) << 12 | (b[2] & 63u) << 6 | (b[3] & 63u);
            CHECK(scalar >= 0x1fb3c && scalar <= 0x1fb6f);
            ++wedges;
        }
    CHECK(wedges > 0);
    argand_frame_destroy(s.frame);
}

/* Every shape by its formula, a row counting as two columns, or as the caller says. */
static void shapes(void)
{
    const Stops stops = ends(black, white);
    const double turn = 6.2831853071795864769;
    for (int shape = ARGAND_GRADIENT_LINEAR; shape <= ARGAND_GRADIENT_DIAMOND; ++shape)
        for (int aspect = 0; aspect < 2; ++aspect) {
            Stage s = stage();
            const double tall = aspect ? 1 : 2, dx = 4, dy = 2 * tall;
            ArgandGradientFill fill = across(&stops, ARGAND_GRADIENT_BACKGROUND);
            fill.shape = (ArgandGradientShape)shape;
            fill.from = (ArgandPoint){6, 3};
            fill.to = (ArgandPoint){10, 5};
            fill.aspect = aspect ? 1 : 0;
            put(&s, &fill);
            for (int32_t y = 0; y < ROWS; ++y)
                for (int32_t x = 0; x < COLUMNS; ++x) {
                    const double qx = x + .5 - 6, qy = (y + .5 - 3) * tall, length = sqrt(dx * dx + dy * dy);
                    double u = shape == ARGAND_GRADIENT_LINEAR ? (qx * dx + qy * dy) / (length * length) :
                               shape == ARGAND_GRADIENT_RADIAL ? sqrt(qx * qx + qy * qy) / length :
                               shape == ARGAND_GRADIENT_CONIC ? (atan2(qy, qx) - atan2(dy, dx)) / turn : (fabs(qx) + fabs(qy)) / length;
                    if (shape == ARGAND_GRADIENT_CONIC) u -= floor(u);
                    CHECK(near(ground(&s, x, y), expected(&stops, u, ARGAND_COLOR_OKLAB), 1));
                }
            argand_frame_destroy(s.frame);
        }
    /* No line given: from the left edge to the right. */
    Stage s = stage();
    ArgandGradientFill fill = across(&stops, ARGAND_GRADIENT_BACKGROUND);
    fill.to = (ArgandPoint){0, 0};
    put(&s, &fill);
    CHECK(near(ground(&s, 0, 0), expected(&stops, .5 / COLUMNS, ARGAND_COLOR_OKLAB), 1) && near(ground(&s, 11, 5), expected(&stops, 11.5 / COLUMNS, ARGAND_COLOR_OKLAB), 1));
    argand_frame_destroy(s.frame);
}

/* None named is OKLab; one named in the gradient counts, the fill's own before it, and sRGB, whose name is zero, with its bit. */
static void oklab_default(void)
{
    const Stops stops = ends(red, blue);
    const ArgandColorInterpolation oklab = {.space = ARGAND_COLOR_OKLAB, .gamut = ARGAND_GAMUT_REDUCE_CHROMA}, linear = {.space = ARGAND_COLOR_LINEAR_SRGB};
    ArgandGradientFill ways[6];
    for (int i = 0; i < 6; ++i) ways[i] = across(&stops, ARGAND_GRADIENT_BACKGROUND);
    ways[1].interpolation = oklab;
    ways[2].gradient.interpolation = linear;
    ways[3].gradient.interpolation = oklab;
    ways[3].interpolation = linear;
    ways[4].set = ARGAND_GRADIENT_SET_INTERPOLATION;                /* sRGB */
    ways[5].gradient.interpolation = linear;
    ways[5].set = ARGAND_GRADIENT_SET_INTERPOLATION;                /* sRGB again: the fill's own goes first */
    static const ArgandColorSpace space[6] = {ARGAND_COLOR_OKLAB, ARGAND_COLOR_OKLAB, ARGAND_COLOR_LINEAR_SRGB, ARGAND_COLOR_LINEAR_SRGB, ARGAND_COLOR_SRGB, ARGAND_COLOR_SRGB};
    ArgandRgba first[COLUMNS];
    for (int i = 0; i < 6; ++i) {
        Stage s = stage();
        put(&s, &ways[i]);
        for (int32_t x = 0; x < COLUMNS; ++x) {
            CHECK(near(ground(&s, x, 0), expected(&stops, (x + .5) / COLUMNS, space[i]), 1));
            if (!i) first[x] = ground(&s, x, 0);
            else if (i == 1) CHECK(same(ground(&s, x, 0), first[x]));
        }
        argand_frame_destroy(s.frame);
    }
    CHECK(!same(expected(&stops, .5, ARGAND_COLOR_OKLAB), expected(&stops, .5, ARGAND_COLOR_SRGB)));
}

static void refused(const ArgandGradientFill *fill, ArgandCellRect rect, ArgandResult with)
{
    Stage s = stage();
    write_glyph(&s, 3, 1, "a", 1);
    CHECK(argand_surface_fill_gradient(&s.view, rect, fill) == with);
    for (int32_t y = 0; y < ROWS; ++y)
        for (int32_t x = 0; x < COLUMNS; ++x) {
            const ArgandCellView c = cell(&s, x, y);
            CHECK(same(ground(&s, x, y), black) && (x == 3 && y == 1 ? is_glyph(&c, "a") && same(c.style.foreground, white) : !c.glyph.count));
        }
    argand_frame_destroy(s.frame);
}

/* Inside a cell the mix is at its points whatever the method says; SUBCELL may bring the characters, and is for no other target. */
static void subcell(void)
{
    const Stops stops = ends(red, blue);
    static const uint32_t pairs[][2] = {{0, 0}, {0, ARGAND_GLYPH_SET_SEXTANTS}, {ARGAND_GLYPH_SET_SEXTANTS, 0}, {ARGAND_GLYPH_SET_SEXTANTS, ARGAND_GLYPH_SET_SEXTANTS}};
    for (size_t k = 0; k < sizeof pairs / sizeof *pairs; ++k) {
        Stage a = stage(), b = stage();
        write_glyph(&a, 5, 2, "\xe2\x96\x80", 1);
        write_glyph(&b, 5, 2, "\xe2\x96\x80", 1);
        ArgandGradientFill fill = across(&stops, ARGAND_GRADIENT_CELL);
        fill.shape = ARGAND_GRADIENT_DIAMOND;
        fill.composite.blend = ARGAND_BLEND_SCREEN;
        fill.glyphs = k ? ARGAND_GLYPH_SET_SEXTANTS : 0;
        put(&a, &fill);
        fill.glyphs = pairs[k][0];
        fill.composite.method = ARGAND_COMPOSITE_METHOD_SUBCELL;
        fill.composite.glyphs = pairs[k][1];
        put(&b, &fill);
        for (int32_t y = 0; y < ROWS; ++y)
            for (int32_t x = 0; x < COLUMNS; ++x) {
                const ArgandCellView p = cell(&a, x, y), q = cell(&b, x, y);
                CHECK(p.glyph.count == q.glyph.count && (!p.glyph.count || (!memcmp(p.glyph.data, q.glyph.data, p.glyph.count) && same(p.style.foreground, q.style.foreground))) &&
                      same(p.style.background, q.style.background));
            }
        argand_frame_destroy(a.frame);
        argand_frame_destroy(b.frame);
    }
    ArgandGradientFill fill = across(&stops, ARGAND_GRADIENT_CELL);
    fill.composite.method = ARGAND_COMPOSITE_METHOD_SUBCELL;
    fill.glyphs = ARGAND_GLYPH_SET_SEXTANTS;
    fill.composite.glyphs = ARGAND_GLYPH_SET_QUADRANTS;                     /* Two answers. */
    refused(&fill, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    fill.glyphs = 0;
    fill.composite.glyphs = UINT32_C(1) << 30;
    refused(&fill, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    fill.composite.method = ARGAND_COMPOSITE_METHOD_CHANNELS;
    fill.composite.glyphs = ARGAND_GLYPH_SET_QUADRANTS;                     /* Channels draws no characters. */
    refused(&fill, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    fill.composite.glyphs = 0;
    fill.composite.method = ARGAND_COMPOSITE_METHOD_SUBCELL;
    for (int target = ARGAND_GRADIENT_BACKGROUND; target < ARGAND_GRADIENT_CELL; ++target) {
        fill.target = (ArgandGradientTarget)target;
        refused(&fill, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    }
}

static void refusals(void)
{
    const Stops stops = ends(red, blue);
    const ArgandGradientFill good = across(&stops, ARGAND_GRADIENT_CELL);
    Stage s = stage();
    CHECK(argand_surface_fill_gradient(NULL, everywhere, &good) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_surface_fill_gradient(&s.view, everywhere, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(s.frame);
    refused(&good, (ArgandCellRect){{0, 0}, {0, 3}}, ARGAND_RESULT_INVALID_ARGUMENT);
    refused(&good, (ArgandCellRect){{0, 0}, {3, 0}}, ARGAND_RESULT_INVALID_ARGUMENT);
    refused(&good, (ArgandCellRect){{COLUMNS, 0}, {3, 3}}, ARGAND_RESULT_OUT_OF_RANGE);
    refused(&good, (ArgandCellRect){{-3, 0}, {3, 3}}, ARGAND_RESULT_OUT_OF_RANGE);
    refused(&good, (ArgandCellRect){{INT32_MAX, INT32_MAX}, {3, 3}}, ARGAND_RESULT_OUT_OF_RANGE);

    ArgandGradientFill bad = good;
    bad.target = (ArgandGradientTarget)(ARGAND_GRADIENT_CELL + 1);
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    bad = good;
    bad.shape = (ArgandGradientShape)(ARGAND_GRADIENT_DIAMOND + 1);
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    bad = good;
    bad.interpolation.space = (ArgandColorSpace)(ARGAND_COLOR_DEFAULT + 1);
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    bad = good;
    bad.glyphs = 1u << 30;
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    bad = good;
    bad.set = 1u << 30;
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    bad = good;
    bad.from = bad.to = (ArgandPoint){2, 2};
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    bad = good;
    bad.to.x = NAN;
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    bad = good;
    bad.aspect = -1;
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    bad = good;
    bad.composite.blend = (ArgandBlendMode)(ARGAND_BLEND_DISSOLVE + 1);
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    /* Lines so long or so short that their square is no number. */
    bad = good;
    bad.to = (ArgandPoint){1e200, 0};
    refused(&bad, everywhere, ARGAND_RESULT_OUT_OF_RANGE);
    bad.to = (ArgandPoint){1e-200, 0};
    refused(&bad, everywhere, ARGAND_RESULT_OUT_OF_RANGE);
    bad.from = (ArgandPoint){-1e200, 0};
    bad.to = (ArgandPoint){0};
    refused(&bad, everywhere, ARGAND_RESULT_OUT_OF_RANGE);
    bad = good;
    bad.aspect = 1e200;
    refused(&bad, everywhere, ARGAND_RESULT_OUT_OF_RANGE);
    bad.aspect = 1e-200;
    refused(&bad, everywhere, ARGAND_RESULT_OUT_OF_RANGE);
    /* What only one target reads is refused beside another. */
    bad = good;
    bad.background = &good.gradient;
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);

    bad = good;
    bad.gradient.count = 0;
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    bad = good;
    bad.gradient.stops = NULL;
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    Stops turned = stops;
    turned.at[0].position = 1;
    turned.at[1].position = 0;
    bad = across(&turned, ARGAND_GRADIENT_CELL);
    refused(&bad, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);

    /* As many stops as the limit, and one more. */
    ArgandGradientStop *many = calloc(ARGAND_GRADIENT_STOPS + 1, sizeof *many);
    CHECK(many);
    for (size_t i = 0; i <= ARGAND_GRADIENT_STOPS; ++i) many[i] = (ArgandGradientStop){.position = (double)i / ARGAND_GRADIENT_STOPS, .color = argand_color_from_rgba(red)};
    bad = good;
    bad.gradient.stops = many;
    bad.gradient.count = ARGAND_GRADIENT_STOPS + 1;
    refused(&bad, everywhere, ARGAND_RESULT_OUT_OF_RANGE);
    bad.gradient.count = ARGAND_GRADIENT_STOPS;
    s = stage();
    put(&s, &bad);
    CHECK(near(ground(&s, 5, 3), red, 1));
    argand_frame_destroy(s.frame);
    free(many);
}

/* A rectangle that is partly in the view colors that part, as from its own corner; the cells beside it stay. */
static void clipped(void)
{
    const Stops stops = ends(red, blue);
    Stage s = stage();
    ArgandGradientFill fill = across(&stops, ARGAND_GRADIENT_BACKGROUND);
    CHECK(!argand_surface_fill_gradient(&s.view, (ArgandCellRect){{-2, 1}, {6, 2}}, &fill));
    CHECK(near(ground(&s, 0, 1), expected(&stops, 2.5 / COLUMNS, ARGAND_COLOR_OKLAB), 1) && near(ground(&s, 3, 2), expected(&stops, 5.5 / COLUMNS, ARGAND_COLOR_OKLAB), 1));
    CHECK(same(ground(&s, 4, 1), black) && same(ground(&s, 0, 0), black) && same(ground(&s, 0, 3), black));
    argand_frame_destroy(s.frame);
}

/* A mask thins the gradient once, with a tap that listens and without: over black, a half of red is a half. */
typedef struct Heard { int fills, glyphs, blends; bool drop; ArgandRgba ink, ground; } Heard;

static ArgandResult hear_glyph(void *user, ArgandPlacedGlyph *glyph, bool *keep)
{
    Heard *h = user;
    ++h->glyphs;
    h->ink = glyph->style.foreground;
    *keep = !h->drop;
    return ARGAND_RESULT_OK;
}

static ArgandResult hear_fill(void *user, ArgandSurfaceFill *fill, bool *keep)
{
    Heard *h = user;
    ++h->fills;
    h->ground = fill->color;
    *keep = !h->drop;
    return ARGAND_RESULT_OK;
}

static ArgandResult hear_blend(void *user, ArgandSurfaceBlend *cell)
{
    ++((Heard *)user)->blends;
    if (cell->fill) cell->style.foreground = cell->beneath.foreground;
    else cell->style.background = cell->beneath.background;
    return ARGAND_RESULT_OK;
}

static void masks_and_taps(void)
{
    uint8_t alpha[COLUMNS * ROWS];
    for (size_t i = 0; i < sizeof alpha; ++i) alpha[i] = i % COLUMNS < 4 ? 0 : i % COLUMNS < 8 ? 128 : 255;
    const ArgandSurfaceMask mask = {.kind = ARGAND_SHAPE_ALPHA, .bounds = everywhere, .alpha = alpha, .stride = COLUMNS, .count = sizeof alpha};
    const Stops one = ends(red, red);
    static const ArgandGradientTarget targets_of[] = {ARGAND_GRADIENT_BACKGROUND, ARGAND_GRADIENT_FOREGROUND, ARGAND_GRADIENT_BOTH, ARGAND_GRADIENT_CELL};
    for (size_t t = 0; t < 4; ++t) {
        ArgandFrame *without = NULL;
        for (int way = 0; way < 4; ++way) {     /* No tap, one that listens, one that composes too, one that drops. */
            Stage s = stage();
            for (int32_t x = 0; x < COLUMNS; ++x) write_glyph(&s, x, 1, "a", 1);
            Heard heard = {.drop = way == 3};
            const ArgandSurfaceTap tap = {.glyph = hear_glyph, .fill = hear_fill, .user = &heard, .blend = way == 2 ? hear_blend : NULL};
            ArgandSurfaceView under;
            CHECK(!argand_surface_child(&s.view, everywhere, &mask, &under));
            if (way) under.tap = &tap;
            ArgandGradientFill fill = across(&one, targets_of[t]);
            fill.set = ARGAND_GRADIENT_SET_COMPOSITE;           /* Mixed as bytes, so that a half is 128. */
            CHECK(!argand_surface_fill_gradient(&under, everywhere, &fill));
            const bool grounds = t != 1, inks = t == 1 || t == 2, dropped = way == 3;
            for (int32_t x = 0; x < COLUMNS; ++x) {
                const uint8_t share = x < 4 || dropped ? 0 : x < 8 ? 128 : 255;
                const ArgandCellView c = cell(&s, x, 1);
                CHECK(is_glyph(&c, "a") && c.owner == 7);
                CHECK(near(ground(&s, x, 1), grounds ? (ArgandRgba){share, 0, 0, 255} : black, 1));
                CHECK(near(ground(&s, x, 3), grounds ? (ArgandRgba){share, 0, 0, 255} : black, 1));
                CHECK(near(c.style.foreground, inks ? (ArgandRgba){255, (uint8_t)(255 - share), (uint8_t)(255 - share), 255} : white, 1));
            }
            CHECK(!way || ((heard.fills > 0) == grounds && (heard.glyphs > 0) == inks && (heard.blends > 0) == (way == 2)));
            CHECK(!way || ((!grounds || same(heard.ground, red)) && (!inks || same(heard.ink, red))));
            if (!way) without = s.frame;
            else {
                /* Who listens and changes nothing changes nothing. */
                Stage first = {.frame = without};
                for (int32_t y = 0; !dropped && y < ROWS; ++y)
                    for (int32_t x = 0; x < COLUMNS; ++x) {
                        const ArgandCellView a = cell(&first, x, y), b = cell(&s, x, y);
                        CHECK(same(ground(&first, x, y), ground(&s, x, y)) && a.owner == b.owner && a.glyph.count == b.glyph.count &&
                              (!a.glyph.count || same(a.style.foreground, b.style.foreground)));
                    }
                argand_frame_destroy(s.frame);
            }
        }
        argand_frame_destroy(without);
    }
    /* A translucent gradient on a ground that is translucent itself is laid once, whoever listens. */
    ArgandRgba clear[2];
    for (int way = 0; way < 2; ++way) {
        Stage s;
        CHECK(!argand_frame_create(NULL, everywhere.size, &s.frame) && !argand_surface_root(s.frame, &s.view));
        Heard heard = {0};
        const ArgandSurfaceTap tap = {.glyph = hear_glyph, .fill = hear_fill, .user = &heard};
        if (way) s.view.tap = &tap;
        const Stops thin = ends((ArgandRgba){255, 0, 0, 100}, (ArgandRgba){255, 0, 0, 100});
        const ArgandGradientFill fill = across(&thin, ARGAND_GRADIENT_CELL);
        put(&s, &fill);
        clear[way] = ground(&s, 5, 3);
        argand_frame_destroy(s.frame);
    }
    CHECK(near(clear[0], (ArgandRgba){255, 0, 0, 100}, 1) && same(clear[0], clear[1]));
}

/* Along one axis every row, or every column, is the same picture, but where something else lies beneath. */
static void repeats(void)
{
    const Stops stops = ends(red, blue);
    for (int down = 0; down < 2; ++down) {
        Stage s = stage();
        write_glyph(&s, 5, 3, "\xe2\x96\x80", 1);
        ArgandGradientFill fill = across(&stops, ARGAND_GRADIENT_CELL);
        fill.to = down ? (ArgandPoint){0, ROWS} : (ArgandPoint){COLUMNS, 0};
        fill.composite.blend = ARGAND_BLEND_SCREEN;
        put(&s, &fill);
        for (int32_t y = 0; y < ROWS; ++y)
            for (int32_t x = 0; x < COLUMNS; ++x) {
                const ArgandCellView a = cell(&s, x, y), b = down ? cell(&s, 0, y) : cell(&s, x, 0);
                const bool alike = a.glyph.count == b.glyph.count && (!a.glyph.count || !memcmp(a.glyph.data, b.glyph.data, a.glyph.count)) &&
                                   same(a.style.background, b.style.background) && (!a.glyph.count || same(a.style.foreground, b.style.foreground));
                CHECK(alike == !(x == 5 && y == 3));
            }
        argand_frame_destroy(s.frame);
    }
}

/* What a cell shows, against one that the fit made. */
static bool fitted(const Stage *s, int32_t x, int32_t y, const ArgandSampledCell *want)
{
    const ArgandCellView c = cell(s, x, y);
    if (!same(c.style.background, want->style.background)) return false;
    if (want->glyph_size == 1 && want->glyph[0] == ' ') return !c.glyph.count || is_glyph(&c, " ");
    return c.glyph.count == want->glyph_size && !memcmp(c.glyph.data, want->glyph, want->glyph_size) && same(c.style.foreground, want->style.foreground);
}

/* CELL for a terminal of fewer colors: each cell is what the fit makes of its points there, copies along an axis too, in the
 * colors of the palette and no others. */
static void fewer_colors(void)
{
    static const ArgandRgba few[] = {{0, 0, 0, 255}, {170, 0, 0, 255}, {0, 0, 170, 255}, {170, 170, 170, 255}, {255, 255, 255, 255}};
    const Stops stops = ends(black, (ArgandRgba){230, 220, 240, 255});
    const ArgandTerminalColors shows[] = {{.depth = ARGAND_DEPTH_PALETTE, .palette = {few, 5}}, {.depth = ARGAND_DEPTH_PALETTE}, {.depth = ARGAND_DEPTH_MONO},
                                          {.depth = ARGAND_DEPTH_PALETTE, .palette = {few, 5}, .ascii = true}, {.ascii = true}, {.lacks = ARGAND_GLYPH_SET_HALF_BLOCKS}, {.ascii = false}};
    const uint32_t sets[] = {0, ARGAND_GLYPH_SET_FINEST, ARGAND_GLYPH_SET_SHADES | ARGAND_GLYPH_SET_QUADRANTS, ARGAND_GLYPH_SET_GLOW,
                             ARGAND_GLYPH_SET_HALF_BLOCKS, ARGAND_GLYPH_SET_BRAILLE};
    for (size_t t = 0; t < sizeof shows / sizeof *shows; ++t)
        for (size_t g = 0; g < sizeof sets / sizeof *sets; ++g)
            for (int way = 0; way < 3; ++way) {
                const bool colored = shows[t].depth == ARGAND_DEPTH_TRUECOLOR;
                Stage s = stage();
                ArgandGradientFill fill = across(&stops, ARGAND_GRADIENT_CELL);
                fill.terminal = &shows[t];
                fill.glyphs = sets[g];
                fill.to = way == 0 ? (ArgandPoint){COLUMNS, 0} : way == 1 ? (ArgandPoint){0, ROWS} : (ArgandPoint){COLUMNS, ROWS};
                put(&s, &fill);
                const double long_way = fill.to.x * fill.to.x + 4 * fill.to.y * fill.to.y;
                unsigned drawn = 0;
                for (int32_t y = 0; y < ROWS; ++y)
                    for (int32_t x = 0; x < COLUMNS; ++x) {
                        ArgandRgba points[32];
                        for (unsigned i = 0; i < 32; ++i) {
                            const double px = x + (i % 4 + .5) / 4, py = y + (i / 4 + .5) / 8;
                            points[i] = expected(&stops, (px * fill.to.x + 4 * py * fill.to.y) / long_way, ARGAND_COLOR_OKLAB);
                        }
                        const ArgandCellFitOptions o = {.glyphs = sets[g] ? sets[g] : colored ? ARGAND_GLYPH_SET_FINEST : 0, .terminal = shows[t], .cell = {x, y}};
                        ArgandSampledCell want;
                        CHECK(!argand_cell_fit_for(points, (ArgandCellSize){4, 8}, &o, &want) && fitted(&s, x, y, &want));
                        drawn += want.glyph[0] != ' ';
                    }
                /* It is mixed, and not a color for each cell; half blocks alone have no ramp to mix with. */
                CHECK(colored || sets[g] == ARGAND_GLYPH_SET_HALF_BLOCKS || drawn > COLUMNS);
                argand_frame_destroy(s.frame);
            }
    /* A terminal that shows everything is no other than none told; other targets do not read one, and a bad one is refused. */
    Stage a = stage(), b = stage();
    ArgandGradientFill fill = across(&stops, ARGAND_GRADIENT_CELL);
    const ArgandTerminalColors all = {0};
    put(&a, &fill);
    fill.terminal = &all;
    put(&b, &fill);
    for (int32_t y = 0; y < ROWS; ++y)
        for (int32_t x = 0; x < COLUMNS; ++x) {
            const ArgandCellView p = cell(&a, x, y), q = cell(&b, x, y);
            CHECK(p.glyph.count == q.glyph.count && (!p.glyph.count || (!memcmp(p.glyph.data, q.glyph.data, p.glyph.count) && same(p.style.foreground, q.style.foreground))) &&
                  same(p.style.background, q.style.background));
        }
    argand_frame_destroy(a.frame);
    argand_frame_destroy(b.frame);
    fill.target = ARGAND_GRADIENT_BACKGROUND;
    refused(&fill, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    fill.target = ARGAND_GRADIENT_CELL;
    const ArgandTerminalColors clear = {.depth = ARGAND_DEPTH_PALETTE, .palette = {&(ArgandRgba){1, 2, 3, 4}, 1}}, wrong = {.lacks = ARGAND_GLYPH_SET_QUADRANTS};
    fill.terminal = &clear;
    refused(&fill, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
    fill.terminal = &wrong;
    refused(&fill, everywhere, ARGAND_RESULT_INVALID_ARGUMENT);
}

/* On a tree: what it was told counts, for a style of the tree too, and the palette of a fill is its own copy. */
static void on_a_tree(void)
{
    const Stops stops = ends(black, white);
    ArgandRgba few[] = {{0, 0, 0, 255}, {255, 255, 255, 255}, {128, 128, 128, 255}};
    ArgandTerminalColors shows = {.depth = ARGAND_DEPTH_PALETTE, .palette = {few, 3}};
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandGradientFill fill = across(&stops, ARGAND_GRADIENT_CELL);
    CHECK(!argand_tree_create(NULL, &tree) && !argand_gradient_fill_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){0}, &fill, &node));
    static const ArgandGlyphStyle styles[] = {ARGAND_GLYPHS_AS_DRAWN, ARGAND_GLYPHS_CELL, ARGAND_GLYPHS_HALF_BLOCK, ARGAND_GLYPHS_BRAILLE};
    for (unsigned own = 0; own < 2; ++own)
        for (size_t k = 0; k < sizeof styles / sizeof *styles; ++k) {
            CHECK(!argand_tree_set_terminal_colors(tree, own ? NULL : &shows) && !argand_tree_set_glyph_style(tree, styles[k]));
            fill.terminal = own ? &shows : NULL;
            CHECK(!argand_gradient_fill_set(tree, node, &fill));
            if (own) few[2] = red;                  /* After the set: the fill has its own. */
            CHECK(!argand_tree_tick(tree, 0, ARGAND_MOTION_FULL) && !argand_tree_publish(tree, everywhere.size));
            few[2] = (ArgandRgba){128, 128, 128, 255};
            unsigned glyphs = 0, halves = 0, dots = 0;
            for (int32_t y = 0; y < ROWS; ++y)
                for (int32_t x = 0; x < COLUMNS; ++x) {
                    ArgandCellView c;
                    CHECK(!argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &c));
                    bool known = false, inked = !c.glyph.count || is_glyph(&c, " ");
                    for (unsigned i = 0; i < 3; ++i) { known = known || same(c.style.background, few[i]); inked = inked || same(c.style.foreground, few[i]); }
                    CHECK(known && inked);
                    if (!c.glyph.count || is_glyph(&c, " ")) continue;
                    ++glyphs;
                    halves += is_glyph(&c, "\xe2\x96\x80") || is_glyph(&c, "\xe2\x96\x84");
                    dots += c.glyph.count == 3 && (unsigned char)c.glyph.data[0] == 0xe2 && (unsigned char)c.glyph.data[1] >= 0xa0;
                }
            if (styles[k] == ARGAND_GLYPHS_AS_DRAWN) CHECK(glyphs > COLUMNS);
            if (styles[k] == ARGAND_GLYPHS_CELL) CHECK(!glyphs);
            if (styles[k] == ARGAND_GLYPHS_HALF_BLOCK) CHECK(glyphs == halves);
            if (styles[k] == ARGAND_GLYPHS_BRAILLE) CHECK(glyphs > COLUMNS && glyphs == dots);
        }
    argand_tree_destroy(tree);
}

/* The lightness of a color as OKLab has it. */
static double light(ArgandRgba c)
{
    ArgandColor out;
    CHECK(!argand_color_convert(argand_color_from_rgba(c), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &out));
    return out.channel[0];
}

/* A sweep around the hues in OKLCH keeps its lightness to a fiftieth; between the same ends sRGB dips. */
static void hue_sweep(void)
{
    enum { WIDE = 48 };
    double dip[2] = {0};
    const ArgandGradientStop hues[] = {{.position = 0, .color = {.space = ARGAND_COLOR_OKLCH, .channel = {.7, .1, 30, 0}, .alpha = 1}},
                                       {.position = 1, .color = {.space = ARGAND_COLOR_OKLCH, .channel = {.7, .1, 210, 0}, .alpha = 1}}};
    for (int way = 0; way < 2; ++way) {
        Stage s;
        CHECK(!argand_frame_create(NULL, (ArgandCellSize){WIDE, 1}, &s.frame) && !argand_surface_root(s.frame, &s.view));
        const ArgandGradientFill fill = {.gradient = {.stops = hues, .count = 2}, .set = way ? ARGAND_GRADIENT_SET_INTERPOLATION : 0,
                                         .interpolation = {.space = way ? ARGAND_COLOR_SRGB : ARGAND_COLOR_OKLCH, .gamut = ARGAND_GAMUT_REDUCE_CHROMA}};
        CHECK(!argand_surface_fill_gradient(&s.view, (ArgandCellRect){{0, 0}, {WIDE, 1}}, &fill));
        for (int32_t x = 0; x < WIDE; ++x) dip[way] = fmax(dip[way], fabs(light(ground(&s, x, 0)) - .7));
        argand_frame_destroy(s.frame);
    }
    if (dip[0] > .02 || dip[1] < 1.5 * dip[0]) fprintf(stderr, "lightness is off by %.4f in OKLCH, %.4f in sRGB\n", dip[0], dip[1]);
    CHECK(dip[0] <= .02 && dip[1] >= 1.5 * dip[0]);
    printf("lightness of a hue sweep: off by %.4f in OKLCH, %.4f in sRGB\n", dip[0], dip[1]);
}

int main(int argc, char **argv)
{
    /* Two names of the design in one program: gradient_oklab_default, and gradient_targets for the rest. */
    if (argc > 1 && !strcmp(argv[1], "oklab")) {
        oklab_default();
        hue_sweep();
        puts("gradient_oklab_default: no space named is OKLab, sRGB is there for the asking");
        return 0;
    }
    targets();
    hard_stops();
    shapes();
    subcell();
    refusals();
    clipped();
    masks_and_taps();
    repeats();
    fewer_colors();
    on_a_tree();
    puts("gradient_targets: 4 targets, 4 shapes, edges inside a cell, refusals");
    return 0;
}
