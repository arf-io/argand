/* One cell laid over another (cell_blend.h). */
#include <argand/canvas.h>
#include <argand/cell_blend.h>
#include <argand/cell_fit.h>
#include <argand/color.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "cell blend line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

enum { POINTS = 32, SETS = 9 };

static const ArgandRgba night = {20, 24, 48, 255}, gold = {250, 190, 90, 255}, rose = {220, 40, 90, 255}, clear = {0, 0, 0, 0};
static const ArgandCompositeOptions subcell = {.space = ARGAND_COLOR_LINEAR_SRGB, .method = ARGAND_COMPOSITE_METHOD_SUBCELL};
static const uint32_t sets[SETS] = {0, ARGAND_GLYPH_SET_QUADRANTS, ARGAND_GLYPH_SET_SEXTANTS, ARGAND_GLYPH_SET_OCTANTS, ARGAND_GLYPH_SET_EIGHTHS,
                                    ARGAND_GLYPH_SET_WEDGES, ARGAND_GLYPH_SET_FINEST, ARGAND_GLYPH_SET_SHAPES, ARGAND_GLYPH_SET_HALF_BLOCKS};

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }
static bool same_glyph(const ArgandShadeCell *a, const ArgandShadeCell *b)
{
    return a->glyph.count == b->glyph.count && (!a->glyph.count || (a->columns == b->columns && !memcmp(a->glyph.data, b->glyph.data, a->glyph.count)));
}

static bool same_cell(const ArgandShadeCell *a, const ArgandShadeCell *b)
{
    return same_glyph(a, b) && same(a->style.background, b->style.background) && (!a->glyph.count || same(a->style.foreground, b->style.foreground));
}

static ArgandShadeCell cell(const char *glyph, ArgandRgba ink, ArgandRgba ground)
{
    const size_t size = strlen(glyph);
    return (ArgandShadeCell){.glyph = {glyph, size}, .columns = size ? 1 : 0, .style = {.foreground = ink, .background = ground}};
}

static ArgandRgba faint(ArgandRgba color, uint8_t alpha) { color.alpha = alpha; return color; }

static ArgandRgba over(ArgandRgba below, ArgandRgba above, ArgandCompositeOptions options)
{
    ArgandRgba out;
    options.method = ARGAND_COMPOSITE_METHOD_CHANNELS;
    options.glyphs = 0;
    CHECK(argand_rgba_composite(below, above, &options, &out) == ARGAND_RESULT_OK);
    return out;
}

static ArgandShadeCell blended(ArgandShadeCell below, ArgandShadeCell above, const ArgandCompositeOptions *composite)
{
    const ArgandCellBlendOptions options = {.composite = *composite};
    ArgandShadeCell out;
    CHECK(argand_cell_blend(&below, &above, &options, &out) == ARGAND_RESULT_OK);
    return out;
}

static uint32_t scalar_of(ArgandByteView glyph)
{
    const unsigned char *b = (const unsigned char *)glyph.data;
    return glyph.count == 1 ? b[0] : glyph.count == 3 ? (b[0] & 15u) << 12 | (b[1] & 63u) << 6 | (b[2] & 63u) :
           (b[0] & 7u) << 18 | (b[1] & 63u) << 12 | (b[2] & 63u) << 6 | (b[3] & 63u);
}

static void write_scalar(uint32_t scalar, char out[5])
{
    memset(out, 0, 5);
    if (scalar < 0x80) { out[0] = (char)scalar; return; }
    const unsigned size = scalar < 0x10000 ? 3 : 4;
    for (unsigned i = size; --i;) { out[i] = (char)(0x80 | (scalar & 63)); scalar >>= 6; }
    out[0] = (char)((size == 3 ? 0xe0 : 0xf0) | scalar);
}

/* Whether a character can come from a set, by the lists of cell_fit.h. */
static bool of_set(ArgandByteView glyph, uint32_t set)
{
    if (!glyph.count) return true;
    const uint32_t s = scalar_of(glyph);
    const bool halves = s == 0x2580 || s == 0x2584, full = s == 0x2588, quadrants = halves || full || s == 0x258c || s == 0x2590 || (s >= 0x2596 && s <= 0x259f);
    const bool sextants = s >= 0x1fb00 && s <= 0x1fb3b, wedges = s >= 0x1fb3c && s <= 0x1fb6f, eighths = s >= 0x2581 && s <= 0x258f;
    const bool octants = (s >= 0x1cd00 && s <= 0x1cde5) || s == 0x2582 || s == 0x2586 || (s >= 0x1cea0 && s <= 0x1ceaf) || (s >= 0x1fb82 && s <= 0x1fb86) || (s >= 0x1fbe0 && s <= 0x1fbef);
    if (!set) set = ARGAND_GLYPH_SET_FINEST;
    if (set == ARGAND_GLYPH_SET_QUADRANTS) return quadrants;
    if (set == ARGAND_GLYPH_SET_SEXTANTS) return quadrants || sextants;
    if (set == ARGAND_GLYPH_SET_OCTANTS) return quadrants || octants;
    if (set == ARGAND_GLYPH_SET_EIGHTHS) return halves || full || eighths || s == 0x2590 || s == 0x2594 || s == 0x2595;
    if (set == ARGAND_GLYPH_SET_WEDGES) return halves || full || wedges || eighths || s == 0x2590 || s == 0x2594 || s == 0x2595;     /* With the eighths. */
    if (set == ARGAND_GLYPH_SET_FINEST) return quadrants || sextants || wedges || eighths || s == 0x2594 || s == 0x2595;
    if (set == ARGAND_GLYPH_SET_SHAPES) return quadrants || octants || wedges || eighths || s == 0x2594 || s == 0x2595 || s == 0x25e2 || s == 0x25e3 || (s >= 0x2800 && s <= 0x28ff);
    return halves || full || s == 0x258c || s == 0x2590;     /* Lying and upright: they belong to every set. */
}

/* Every block character a cell can hold, and four that are none: a letter, one with an accent, an emoji and a wide one. */
static size_t characters(char out[][5])
{
    static const struct { uint32_t first, last; } blocks[] = {{0x2580, 0x2595}, {0x2596, 0x259f}, {0x25e2, 0x25e3}, {0x2801, 0x28ff}, {0x1fb00, 0x1fb6f}, {0x1cd00, 0x1cde5}};
    size_t count = 0;
    for (size_t i = 0; i < sizeof blocks / sizeof *blocks; ++i)
        for (uint32_t s = blocks[i].first; s <= blocks[i].last; ++s) write_scalar(s, out[count++]);
    strcpy(out[count++], "A");
    strcpy(out[count++], "e\xcc\x81");
    strcpy(out[count++], "\xe2\x98\x85");
    strcpy(out[count++], "\xe7\x95\x8c");
    return count;
}

/* What the design promises of every character (ARGAND-3-CELL-FIT.md 5). */
static void properties(void)
{
    static char all[1200][5];
    const size_t count = characters(all), blocks = count - 4;
    CHECK(count == 635);
    size_t kept = 0, drawn = 0;
    for (unsigned set = 0; set < SETS; ++set) {
        ArgandCompositeOptions options = subcell;
        options.glyphs = sets[set];
        for (size_t i = 0; i < count; ++i) {
            ArgandShadeCell below = cell(all[i], gold, night), text = cell("x", clear, clear);
            if (i == count - 1) below.columns = 2;
            /* Nothing above: the cell below, be it a character that nobody sees. */
            const ArgandShadeCell nothing[3] = {cell("", clear, clear), cell("\xe2\x96\x8c", clear, clear), text};
            for (unsigned k = 0; k < 3; ++k) {
                const ArgandShadeCell out = blended(below, nothing[k], &options);
                CHECK(same_cell(&out, &below));
            }
            /* All of the cell above: that cell, whatever lay beneath. */
            ArgandShadeCell above = cell(all[i], rose, night);
            above.columns = below.columns;
            for (unsigned k = 0; k < 4; ++k) {
                const ArgandShadeCell under = cell(k == 0 ? "" : k == 1 ? "\xe2\x96\x9a" : k == 2 ? "B" : "\xe2\xa0\xbf", gold, night), out = blended(under, above, &options);
                CHECK(same_cell(&out, &above));
            }
            const ArgandShadeCell wall = cell("", clear, rose), walled = blended(below, wall, &options);
            CHECK(same_cell(&walled, &wall));
            /* A pane of glass: the character stays, in the colors of the glass over its own. */
            const ArgandShadeCell pane = cell("", clear, faint(rose, 96)), seen = blended(below, pane, &options);
            CHECK(same_glyph(&seen, &below) && same(seen.style.foreground, over(gold, pane.style.background, options)) &&
                  same(seen.style.background, over(night, pane.style.background, options)));
            ++kept;
        }
        /* Shapes over shapes: the character is one of the set, or of the two that were there. */
        uint32_t dice = 1;
        for (unsigned trial = 0; trial < 1500; ++trial) {
            dice = dice * 1664525u + 1013904223u;
            const size_t a = (dice >> 8) % blocks, b = (dice >> 16) % blocks;
            const uint8_t alpha = (uint8_t)(dice >> 24);
            const ArgandShadeCell below = cell(all[a], gold, night), above = cell(all[b], faint(rose, alpha), faint(night, trial % 3 ? 0 : alpha / 2));
            const ArgandShadeCell out = blended(below, above, &options);
            CHECK(same_glyph(&out, &below) || same_glyph(&out, &above) || of_set(out.glyph, sets[set]));
            CHECK(out.style.background.alpha == 255 && (!out.glyph.count || out.style.foreground.alpha == 255));
            drawn += !same_glyph(&out, &below) && !same_glyph(&out, &above) && out.glyph.count;
        }
    }
    CHECK(kept == count * SETS && drawn > 1000);
}

/* The points of a character of quadrants or halves, from its name in the block of Unicode. */
static bool quarter_inked(uint32_t scalar, unsigned point)
{
    static const unsigned char parts[10] = {4, 8, 1, 13, 9, 7, 11, 2, 6, 14};
    const unsigned right = point % 4 >= 2, low = point / 4 >= 4, part = low * 2 + right;
    if (scalar == 0x2580) return !low;
    if (scalar == 0x2584) return low;
    if (scalar == 0x2588) return true;
    if (scalar == 0x258c) return !right;
    if (scalar == 0x2590) return right;
    CHECK(scalar >= 0x2596 && scalar <= 0x259f);
    return parts[scalar - 0x2596] >> part & 1;
}

static ArgandRgba at(const ArgandShadeCell *c, unsigned point)
{
    return c->glyph.count && quarter_inked(scalar_of(c->glyph), point) ? c->style.foreground : c->style.background;
}

static double apart(ArgandRgba a, ArgandRgba b)
{
    ArgandColor x, y;
    CHECK(argand_color_convert(argand_color_from_rgba(a), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &x) == ARGAND_RESULT_OK);
    CHECK(argand_color_convert(argand_color_from_rgba(b), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &y) == ARGAND_RESULT_OK);
    double sum = 0;
    for (unsigned k = 0; k < 3; ++k) sum += (x.channel[k] - y.channel[k]) * (x.channel[k] - y.channel[k]);
    return sum;
}

/* The picture, not the letters of it: what comes out is what the two cells make together, or the closest to it. */
static void pictures(void)
{
    /* The left half over the upper half is three quarters, in the two colors. */
    ArgandShadeCell out = blended(cell("\xe2\x96\x80", rose, night), cell("\xe2\x96\x8c", rose, clear), &subcell);
    const ArgandShadeCell three = cell("\xe2\x96\x9b", rose, night);
    bool turned = scalar_of(out.glyph) != 0x259b;       /* The same picture with ink and ground changed is as good. */
    for (unsigned i = 0; i < POINTS; ++i) CHECK(same(at(&out, i), at(&three, i)));
    CHECK(!turned || scalar_of(out.glyph) == 0x2597);
    /* By its channels it is the left half on a ground that took the color of the other. */
    ArgandCompositeOptions channels = {.space = ARGAND_COLOR_LINEAR_SRGB};
    out = blended(cell("\xe2\x96\x80", rose, night), cell("\xe2\x96\x8c", rose, clear), &channels);
    CHECK(scalar_of(out.glyph) == 0x258c && same(out.style.foreground, rose) && !same(out.style.background, night) && !same(out.style.background, rose));
    /* A shape over plain ground is itself, thinned or not. */
    out = blended(cell("", clear, night), cell("\xe2\xa3\x80", faint(gold, 128), clear), &subcell);
    CHECK(scalar_of(out.glyph) == 0x28c0 && same(out.style.background, night) && same(out.style.foreground, over(night, faint(gold, 128), subcell)));
    /* A blend that comes to one color leaves no character. */
    ArgandCompositeOptions multiply = subcell;
    multiply.blend = ARGAND_BLEND_MULTIPLY;
    out = blended(cell("\xe2\x96\x9a", gold, night), cell("", clear, (ArgandRgba){0, 0, 0, 255}), &multiply);
    CHECK(!out.glyph.count && same(out.style.background, (ArgandRgba){0, 0, 0, 255}));
    const ArgandShadeCell chess = cell("\xe2\x96\x9a", gold, night);
    out = blended(chess, cell("", clear, (ArgandRgba){255, 255, 255, 255}), &multiply);
    CHECK(same_cell(&out, &chess));
    /* A shade is a mix everywhere: over halves it is fitted, and lies between its two colors. */
    out = blended(cell("\xe2\x96\x80", gold, night), cell("\xe2\x96\x92", rose, clear), &subcell);
    CHECK(out.glyph.count && quarter_inked(scalar_of(out.glyph), 0) != quarter_inked(scalar_of(out.glyph), 31));
    CHECK(!same(at(&out, 0), gold) && !same(at(&out, 0), rose) && !same(at(&out, 31), night) && !same(at(&out, 31), rose));

    /* Of quadrants over quadrants, no other two colors on the characters that were there come closer. */
    static const uint32_t quadrants[] = {0x2580, 0x2584, 0x258c, 0x2590, 0x2596, 0x2597, 0x2598, 0x2599, 0x259a, 0x259b, 0x259c, 0x259d, 0x259e, 0x259f};
    enum { MANY = sizeof quadrants / sizeof *quadrants };
    unsigned better = 0;
    for (unsigned pair = 0; pair < MANY * MANY; ++pair) {
        char a[5], b[5];
        write_scalar(quadrants[pair / MANY], a);
        write_scalar(quadrants[pair % MANY], b);
        const ArgandShadeCell below = cell(a, gold, night), above = cell(b, faint(rose, 170), clear);
        const ArgandShadeCell fitted = blended(below, above, &subcell), apiece = blended(below, above, &channels);
        double ours = 0, theirs = 0;
        for (unsigned i = 0; i < POINTS; ++i) {
            const ArgandRgba wanted = over(at(&below, i), at(&above, i), channels);
            ours += apart(wanted, at(&fitted, i));
            theirs += apart(wanted, at(&apiece, i));
        }
        CHECK(ours <= theirs + 1e-3);
        better += ours < theirs - 1e-3;
    }
    CHECK(better > MANY * MANY / 2);
}

/* Letters are no picture of points, in either cell. */
static void letters(void)
{
    static const ArgandCompositeMethod both[2] = {ARGAND_COMPOSITE_METHOD_CHANNELS, ARGAND_COMPOSITE_METHOD_SUBCELL};
    for (unsigned k = 0; k < 2; ++k) {
        ArgandCompositeOptions options = {.space = ARGAND_COLOR_OKLAB, .method = both[k]};
        const ArgandRgba glass = faint(rose, 100);
        ArgandShadeCell out = blended(cell("A", gold, night), cell("", clear, glass), &options);
        CHECK(scalar_of(out.glyph) == 'A' && same(out.style.foreground, over(gold, glass, options)) && same(out.style.background, over(night, glass, options)));
        /* A letter takes the place of what was there, whose color stays in the ground. */
        out = blended(cell("\xe2\x96\x80", gold, night), cell("A", rose, clear), &options);
        CHECK(scalar_of(out.glyph) == 'A' && same(out.style.foreground, rose) && !same(out.style.background, night) && !same(out.style.background, gold));
        out = blended(cell("", clear, night), cell("A", rose, clear), &options);
        CHECK(scalar_of(out.glyph) == 'A' && same(out.style.background, night));
        /* The same letter again: ink on ink. */
        out = blended(cell("A", gold, night), cell("A", glass, clear), &options);
        CHECK(scalar_of(out.glyph) == 'A' && same(out.style.background, night) && same(out.style.foreground, over(gold, glass, options)));
        /* A shape above a letter takes its place too. */
        out = blended(cell("A", gold, night), cell("\xe2\x96\x84", rose, clear), &options);
        CHECK(scalar_of(out.glyph) == 0x2584 && same(out.style.foreground, rose));
        /* A wall hides it, but one that nobody could read stays what it was. */
        out = blended(cell("A", gold, night), cell("", clear, rose), &options);
        CHECK(!out.glyph.count && same(out.style.background, rose));
        out = blended(cell("A", night, night), cell("", clear, glass), &options);
        CHECK(scalar_of(out.glyph) == 'A');
        /* Operators that keep what is below keep its letter; one that cuts by the source cuts by its letter. */
        options.operation = ARGAND_COMPOSITE_DESTINATION;
        out = blended(cell("A", gold, night), cell("B", rose, night), &options);
        const ArgandShadeCell whole = cell("A", gold, night);
        CHECK(same_cell(&out, &whole));
        options.operation = ARGAND_COMPOSITE_DESTINATION_IN;
        out = blended(cell("", clear, night), cell("B", rose, clear), &options);
        CHECK(scalar_of(out.glyph) == 'B' && same(out.style.foreground, night) && !out.style.background.alpha);
        options.operation = ARGAND_COMPOSITE_CLEAR;
        out = blended(cell("A", gold, night), cell("B", rose, night), &options);
        CHECK(!out.glyph.count && !out.style.background.alpha);
    }
    /* A wide one keeps its two columns. */
    ArgandShadeCell wide = cell("\xe7\x95\x8c", gold, night);
    wide.columns = 2;
    const ArgandShadeCell out = blended(wide, cell("", clear, faint(rose, 100)), &subcell);
    CHECK(out.columns == 2 && same_glyph(&out, &wide));
}

/* Operators on shapes: cut one out of another. */
static void operators(void)
{
    ArgandCompositeOptions options = subcell;
    options.operation = ARGAND_COMPOSITE_DESTINATION_OUT;
    ArgandShadeCell out = blended(cell("", clear, night), cell("\xe2\x96\x8c", rose, clear), &options);
    for (unsigned i = 0; i < POINTS; ++i) CHECK(i % 4 < 2 ? !at(&out, i).alpha : same(at(&out, i), night));
    options.operation = ARGAND_COMPOSITE_SOURCE_IN;
    out = blended(cell("\xe2\x96\x80", gold, clear), cell("", clear, rose), &options);
    for (unsigned i = 0; i < POINTS; ++i) CHECK(i < 16 ? same(at(&out, i), rose) : !at(&out, i).alpha);
    options.operation = ARGAND_COMPOSITE_CLEAR;
    out = blended(cell("\xe2\x96\x80", gold, night), cell("", clear, clear), &options);
    CHECK(!out.glyph.count && !out.style.background.alpha);
    /* Translucent ink on a ground of its own lies on that ground first. */
    out = blended(cell("", clear, gold), cell("\xe2\x96\x80", faint(rose, 128), night), &subcell);
    CHECK(same(at(&out, 0), over(night, faint(rose, 128), subcell)) && same(at(&out, 31), night));
}

static void dissolve(void)
{
    ArgandCompositeOptions options = subcell;
    options.blend = ARGAND_BLEND_DISSOLVE;
    options.glyphs = ARGAND_GLYPH_SET_OCTANTS;
    const ArgandShadeCell below = cell("", clear, night), above = cell("", clear, faint(gold, 128));
    char held[8][5] = {{0}};
    unsigned different = 0, drawn = 0;
    for (unsigned i = 0; i < 8; ++i) {
        options.sample_index = i;
        const ArgandShadeCell out = blended(below, above, &options), again = blended(below, above, &options);
        CHECK(same_cell(&out, &again));
        drawn += out.glyph.count != 0;      /* The fit takes a shape that explains next to nothing of the dots for noise. */
        memcpy(held[i], out.glyph.data, out.glyph.count);
        different += i && strcmp(held[i], held[i - 1]) != 0;
    }
    CHECK(different > 4 && drawn > 5);
    options.seed = 7;
    const ArgandShadeCell seeded = blended(below, above, &options);
    CHECK(strncmp(held[7], seeded.glyph.data, seeded.glyph.count) != 0);
    /* The dice cannot hit nothing, nor miss all. */
    ArgandShadeCell out = blended(below, cell("", clear, faint(gold, 0)), &options);
    CHECK(same_cell(&out, &below));
    const ArgandShadeCell wall = cell("\xe2\x96\x80", gold, rose);
    out = blended(below, wall, &options);
    CHECK(same_cell(&out, &wall));
}

/* Few colors: what comes out is what the terminal has. */
static void terminals(void)
{
    static const ArgandRgba four[4] = {{0, 0, 0, 255}, {255, 255, 255, 255}, {200, 0, 0, 255}, {0, 0, 200, 255}};
    ArgandTerminalColors terminal = {.depth = ARGAND_DEPTH_PALETTE, .palette = {four, 4}};
    ArgandCellBlendOptions options = {.composite = subcell, .terminal = &terminal};
    const ArgandShadeCell dots = cell("\xe2\xa0\xbf", four[1], four[0]), glass = cell("", clear, faint(rose, 90));
    unsigned pictures = 0;
    for (int32_t x = 0; x < 2; ++x) {
        options.cell.x = x;
        ArgandShadeCell out;
        CHECK(argand_cell_blend(&dots, &glass, &options, &out) == ARGAND_RESULT_OK);
        bool ground = false, ink = !out.glyph.count;
        for (unsigned k = 0; k < 4; ++k) { ground = ground || same(out.style.background, four[k]); ink = ink || same(out.style.foreground, four[k]); }
        CHECK(ground && ink);
        pictures += out.glyph.count != 0;
        CHECK(argand_cell_blend(&dots, &(ArgandShadeCell){0}, &options, &out) == ARGAND_RESULT_OK && same_cell(&out, &dots));
    }
    CHECK(pictures);
    terminal = (ArgandTerminalColors){.ascii = true};
    const ArgandShadeCell left = cell("\xe2\x96\x8c", rose, clear), upper = cell("\xe2\x96\x80", gold, night);
    ArgandShadeCell out;
    CHECK(argand_cell_blend(&upper, &left, &options, &out) == ARGAND_RESULT_OK);
    CHECK(out.glyph.count <= 1 && (!out.glyph.count || (*out.glyph.data > ' ' && *out.glyph.data < 127)));
    terminal = (ArgandTerminalColors){.depth = (ArgandColorDepth)99};
    CHECK(argand_cell_blend(&upper, &left, &options, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
}

static void refusals(void)
{
    const ArgandShadeCell below = cell("\xe2\x96\x80", gold, night), above = cell("\xe2\x96\x8c", faint(rose, 128), clear), mark = cell("?", gold, rose);
    ArgandShadeCell out = mark;
    ArgandCellBlendOptions options = {.composite = subcell};
    CHECK(argand_cell_blend(NULL, &above, &options, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_blend(&below, NULL, &options, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_cell_blend(&below, &above, &options, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandShadeCell wrong = above;
    wrong.columns = 3;
    CHECK(argand_cell_blend(&below, &wrong, &options, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.composite.glyphs = UINT32_C(1) << 30;
    CHECK(argand_cell_blend(&below, &above, &options, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.composite = (ArgandCompositeOptions){.glyphs = ARGAND_GLYPH_SET_QUADRANTS};    /* CHANNELS draws nothing. */
    CHECK(argand_cell_blend(&below, &above, &options, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.composite = (ArgandCompositeOptions){.method = (ArgandCompositeMethod)2};
    CHECK(argand_cell_blend(&below, &above, &options, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.composite = subcell;
    options.composite.space = ARGAND_COLOR_CMYK;
    CHECK(argand_cell_blend(&below, &above, &options, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* A color that sRGB does not have is refused, and nothing is written. */
    options.composite = subcell;
    options.composite.space = ARGAND_COLOR_OKLCH;
    options.composite.gamut = ARGAND_GAMUT_REJECT;
    const ArgandShadeCell blue = cell("\xe2\x96\x80", (ArgandRgba){0, 0, 255, 255}, (ArgandRgba){0, 0, 255, 255}), green = cell("", clear, (ArgandRgba){0, 255, 0, 128});
    CHECK(argand_cell_blend(&blue, &green, &options, &out) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(same_cell(&out, &mark));
    /* A single color has no points: there the method is refused as ever. */
    ArgandRgba color = gold;
    CHECK(argand_rgba_composite(night, rose, &subcell, &color) == ARGAND_RESULT_INVALID_ARGUMENT && same(color, gold));
    ArgandCanvas *canvas;
    CHECK(!argand_canvas_create(NULL, (ArgandCellSize){4, 4}, &canvas));
    CHECK(argand_canvas_point(canvas, (ArgandCellPoint){1, 1}, (ArgandCanvasInk){.color = rose, .composite = &subcell}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_canvas_fill(canvas, (ArgandCellRect){{0, 0}, {4, 4}}, (ArgandCanvasInk){.color = rose, .composite = &subcell}) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_canvas_destroy(canvas);
    /* No options are the mix of single colors. */
    CHECK(argand_cell_blend(&below, &above, NULL, &out) == ARGAND_RESULT_OK && scalar_of(out.glyph) == 0x258c);
    /* The result may go where one of the two was. */
    ArgandShadeCell place = below;
    const ArgandShadeCell wanted = blended(below, above, &subcell);
    options.composite = subcell;
    CHECK(argand_cell_blend(&place, &above, &options, &place) == ARGAND_RESULT_OK && same_cell(&place, &wanted));
}

int main(int count, char **arguments)
{
    if (count > 1 && !strcmp(arguments[1], "properties")) { properties(); return 0; }
    pictures();
    letters();
    operators();
    dissolve();
    terminals();
    refusals();
    return 0;
}
