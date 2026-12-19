/* A cell as ShadyTerm draws it: two groups of samples, and the character whose shape is the closest to theirs.
 * The rules are those of the `shapes` style of shadyterm (https://github.com/arf-io/shadyterm) by DLV, Apache-2.0,
 * written again in C: the split, the octant by vote, the limit for braille and the contrast of its dots. Other than there,
 * a solid shape goes before dots, a half block before one that is hardly better, and a color is that of all that lies
 * under its part of the character. What is added is a cell that is clear in places, for a picture over something else, and two sets more: SHADES puts the shade blocks
 * U+2591 to U+2593 where no shape comes near, for a mix of the two colors, and SEXTANTS adds the sextants, whose rows are
 * thirds, to the octants. */
#include "glyphs_internal.h"
#include "cell_fit_internal.h"
#include "color_internal.h"

#include <stdlib.h>
#include <string.h>

#include "glyph_geometry.inc"

enum {
    SAMPLES = 32,
    BRAILLE_LIMIT = 5,      /* Where the lighter group has no more samples than this, it can be dots. */
    SPECK = 64,             /* Dots are for colors further apart than this in some channel, */
    FAINT_SPECK = 16,       /* or than this where one is at least twice as light: a star in a dark sky. */
    HOLD = 4,               /* A character that was there stays with this many more samples wrong than the best. */
    TOLERANCE = 2           /* Two colors no further apart than this in any channel are one. */
};

/* The wedges U+1FB3C to U+1FB67 of the table; the last eight of it are triangles that no edge makes. */
enum { WEDGES = 44 };
/* The samples behind each sextant: its parts are the rows 0 to 2, 3 and 4, and 5 to 7 of the eight. */
static const uint32_t sextant_masks[64] = {
    0x00000000, 0x00000333, 0x00000ccc, 0x00000fff, 0x00033000, 0x00033333, 0x00033ccc, 0x00033fff,
    0x000cc000, 0x000cc333, 0x000ccccc, 0x000ccfff, 0x000ff000, 0x000ff333, 0x000ffccc, 0x000fffff,
    0x33300000, 0x33300333, 0x33300ccc, 0x33300fff, 0x33333000, 0x33333333, 0x33333ccc, 0x33333fff,
    0x333cc000, 0x333cc333, 0x333ccccc, 0x333ccfff, 0x333ff000, 0x333ff333, 0x333ffccc, 0x333fffff,
    0xccc00000, 0xccc00333, 0xccc00ccc, 0xccc00fff, 0xccc33000, 0xccc33333, 0xccc33ccc, 0xccc33fff,
    0xccccc000, 0xccccc333, 0xcccccccc, 0xcccccfff, 0xcccff000, 0xcccff333, 0xcccffccc, 0xcccfffff,
    0xfff00000, 0xfff00333, 0xfff00ccc, 0xfff00fff, 0xfff33000, 0xfff33333, 0xfff33ccc, 0xfff33fff,
    0xfffcc000, 0xfffcc333, 0xfffccccc, 0xfffccfff, 0xfffff000, 0xfffff333, 0xfffffccc, 0xffffffff};
/* Where the closest shape has more samples wrong than this, SHADES draws a mix. */
enum { SHADE_LIMIT = 6 };
static const char shade_glyphs[3][4] = {"\xe2\x96\x91", "\xe2\x96\x92", "\xe2\x96\x93"};

static const GlyphShape corners[2] = {{"\xe2\x97\xa2", 0xfeecc880}, {"\xe2\x97\xa3", 0xf7733110}};

static unsigned ones(uint32_t v)
{
#if defined(__GNUC__) || defined(__clang__)
    return (unsigned)__builtin_popcount(v);
#else
    v -= v >> 1 & 0x55555555u;
    v = (v & 0x33333333u) + (v >> 2 & 0x33333333u);
    return ((v + (v >> 4)) & 0x0f0f0f0fu) * 0x01010101u >> 24;
#endif
}

/* The 2 x 2 samples behind one part of an octant, which is also one dot of braille. */
static uint32_t behind(unsigned part) { return 0x33u << (part / 2 * 8 + part % 2 * 2); }

typedef struct Group { double light[3]; unsigned alpha, count; } Group;

static void add(Group *g, ArgandRgba c)
{
    g->light[0] += c.alpha * argand_srgb_decode_byte(c.red);
    g->light[1] += c.alpha * argand_srgb_decode_byte(c.green);
    g->light[2] += c.alpha * argand_srgb_decode_byte(c.blue);
    g->alpha += c.alpha;
    ++g->count;
}

static ArgandRgba mean(const Group *g)
{
    if (!g->alpha) return (ArgandRgba){0};
    return (ArgandRgba){argand_srgb_encode_byte(g->light[0] / g->alpha), argand_srgb_encode_byte(g->light[1] / g->alpha),
                        argand_srgb_encode_byte(g->light[2] / g->alpha), (uint8_t)((g->alpha + g->count / 2) / g->count)};
}

static bool near_to(int a, int b) { return a - b <= TOLERANCE && b - a <= TOLERANCE; }

static bool alike(ArgandRgba a, ArgandRgba b)
{
    return near_to(a.red, b.red) && near_to(a.green, b.green) && near_to(a.blue, b.blue) && near_to(a.alpha, b.alpha);
}

static bool stand_apart(ArgandRgba a, ArgandRgba b)
{
    const int d[3] = {abs(a.red - b.red), abs(a.green - b.green), abs(a.blue - b.blue)};
    const int most = d[0] > d[1] ? d[0] > d[2] ? d[0] : d[2] : d[1] > d[2] ? d[1] : d[2];
    const int light = a.red + a.green + a.blue, other = b.red + b.green + b.blue;
    return most > SPECK || (most > FAINT_SPECK && (light >= 2 * other || other >= 2 * light));
}

static uint8_t past(uint8_t dot, uint8_t rest)
{
    const int v = (2 * rest + 3 * (dot - rest) + 1) / 2;       /* Half as far again: a dot is smaller than what it stands for. */
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

static unsigned channel_of(ArgandRgba c, unsigned channel) { return channel == 0 ? c.red : channel == 1 ? c.green : channel == 2 ? c.blue : c.alpha; }

static ArgandResult blank(ArgandRgba color, ArgandByteView *glyph, ArgandCellStyle *style)
{
    *glyph = (ArgandByteView){" ", 1};
    *style = (ArgandCellStyle){.foreground = color, .background = color};
    return ARGAND_RESULT_OK;
}

/* The colors on and off a shape: what lies there, all of it, so that what does not follow the shape is mixed in. */
static void under(const ArgandRgba samples[32], uint32_t mask, ArgandRgba *ink, ArgandRgba *paper)
{
    Group on = {0}, off = {0};
    for (unsigned i = 0; i < SAMPLES; ++i) add(mask >> i & 1u ? &on : &off, samples[i]);
    *ink = mean(&on);
    *paper = mean(&off);
}

/* A character that could be drawn, and how far it is from the split: twice the samples that are wrong, and something for
 * what is less plain. Every font has the half blocks and they meet without a seam, so one that is as good but for two
 * samples is taken. */
typedef struct Choice { const char *glyph; uint32_t mask; unsigned wrong, cost; } Choice;
enum { PLAIN = 0, EIGHTH = 3, PARTS = 4, SLANT = 5 };

static void consider(Choice *best, const char *glyph, uint32_t mask, uint32_t split, bool clear, unsigned extra)
{
    unsigned wrong = ones(mask ^ split);
    if (!clear && wrong > SAMPLES / 2) wrong = SAMPLES - wrong;     /* the same shape with its colors changed over */
    const unsigned cost = wrong * 2 + extra;
    if (cost < best->cost) *best = (Choice){glyph, mask, wrong, cost};
}

static void consider_all(Choice *best, uint32_t split, bool clear, const GlyphShape *shapes, unsigned count, unsigned extra)
{
    for (unsigned i = 0; i < count; ++i) consider(best, shapes[i].utf8, shapes[i].mask, split, clear, extra);
}

static const GlyphShape halves[4] = {{"\xe2\x96\x84", 0xffff0000u}, {"\xe2\x96\x80", 0x0000ffffu}, {"\xe2\x96\x8c", 0x33333333u}, {"\xe2\x96\x90", 0xccccccccu}};

ArgandResult argand_cell_shapes_marked(const ArgandRgba samples[32], const uint8_t marks[32], ArgandGlyphStyle layout, ArgandByteView *glyph, ArgandCellStyle *style)
{
    uint8_t low = marks[0], high = marks[0];
    for (unsigned i = 1; i < SAMPLES; ++i) {
        if (marks[i] < low) low = marks[i];
        if (marks[i] > high) high = marks[i];
    }
    Choice best = {halves[0].utf8, halves[0].mask, 0, ~0u};
    if (low != high) {
        uint32_t split = 0;
        for (unsigned i = 0; i < SAMPLES; ++i) split |= (uint32_t)(marks[i] > (low + high) / 2) << i;
        consider_all(&best, split, false, halves, 4, PLAIN);
        consider(&best, " ", 0, split, false, PARTS);
        const bool all = layout >= ARGAND_GLYPHS_FINEST && layout <= ARGAND_GLYPHS_SHAPES_SEXTANTS;
        if (layout == ARGAND_GLYPHS_QUADRANT || layout == ARGAND_GLYPHS_SEXTANT || layout == ARGAND_GLYPHS_FINEST || layout == ARGAND_GLYPHS_SHAPES_SEXTANTS)
            for (unsigned i = 1; i < 63; ++i) consider(&best, glyph_sextants[i], sextant_masks[i], split, false, SLANT);
        if (all || layout == ARGAND_GLYPHS_OCTANT) {
            unsigned parts = 0;
            uint32_t shape = 0;
            for (unsigned part = 0; part < 8; ++part)
                if (ones(split & behind(part)) >= 2u) { parts |= 1u << part; shape |= behind(part); }
            consider(&best, glyph_octants[parts], shape, split, false, PARTS);
        }
        if (all || layout == ARGAND_GLYPHS_WEDGE) {
            consider_all(&best, split, false, glyph_wedges, WEDGES, SLANT);
            consider_all(&best, split, false, corners, 2, SLANT);
        }
        if (all || layout == ARGAND_GLYPHS_WEDGE) consider_all(&best, split, false, glyph_eighths, sizeof glyph_eighths / sizeof *glyph_eighths, EIGHTH);
    }
    ArgandRgba ink, paper;
    under(samples, best.mask, &ink, &paper);
    if (!best.mask || best.mask == ~0u) return blank(best.mask ? ink : paper, glyph, style);
    if (alike(ink, paper)) {
        under(samples, 0, &ink, &paper);
        return blank(paper, glyph, style);
    }
    *glyph = (ArgandByteView){best.glyph, strlen(best.glyph)};
    *style = (ArgandCellStyle){.foreground = ink, .background = paper};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cell_shapes_held(const ArgandRgba samples[32], ArgandShapeSet set, ArgandHeldShape *held, ArgandByteView *glyph, ArgandCellStyle *style)
{
    const ArgandHeldShape had = held ? *held : (ArgandHeldShape){0};
    if (held) *held = (ArgandHeldShape){0};
    ArgandRgba low = samples[0], high = samples[0];
    for (unsigned i = 1; i < SAMPLES; ++i) {
        const ArgandRgba c = samples[i];
        if (c.red < low.red) low.red = c.red;
        if (c.red > high.red) high.red = c.red;
        if (c.green < low.green) low.green = c.green;
        if (c.green > high.green) high.green = c.green;
        if (c.blue < low.blue) low.blue = c.blue;
        if (c.blue > high.blue) high.blue = c.blue;
        if (c.alpha < low.alpha) low.alpha = c.alpha;
        if (c.alpha > high.alpha) high.alpha = c.alpha;
    }
    if (!memcmp(&low, &high, sizeof low)) return blank(samples[0], glyph, style);
    /* Where some samples are clearer than others those are the ground: a character can only be put on what is beneath. */
    const bool clear = !near_to(low.alpha, high.alpha);
    unsigned channel = 3;
    if (!clear) {
        static const unsigned char order[3] = {1, 0, 2};
        unsigned widest = 0;
        for (unsigned k = 0; k < 3; ++k) {
            const unsigned range = channel_of(high, order[k]) - channel_of(low, order[k]);
            if (range >= widest) { widest = range; channel = order[k]; }
        }
    }
    const unsigned middle = (channel_of(low, channel) + channel_of(high, channel)) / 2;
    uint32_t bright = 0;
    Group group[2] = {0};
    for (unsigned i = 0; i < SAMPLES; ++i) {
        const unsigned in = channel_of(samples[i], channel) > middle;
        bright |= (uint32_t)in << i;
        add(&group[in], samples[i]);
    }
    ArgandRgba ink = mean(&group[1]), paper = mean(&group[0]);
    if (!bright || alike(ink, paper)) {
        for (unsigned k = 0; k < 3; ++k) group[0].light[k] += group[1].light[k];
        group[0].alpha += group[1].alpha;
        group[0].count += group[1].count;
        return blank(mean(&group[0]), glyph, style);
    }

    const unsigned lit = ones(bright);
    const bool rare = lit <= SAMPLES / 2;
    /* The best octant is known at once: a part goes to the side most of its samples are on, and on a tie to the rarer
     * color, so that thin lines stay. Only the others have to be looked through. */
    unsigned parts = 0;
    uint32_t shape = 0;
    for (unsigned part = 0; part < 8; ++part)
        if (ones(bright & behind(part)) >= (rare ? 2u : 3u)) { parts |= 1u << part; shape |= behind(part); }
    const unsigned missed = ones(shape ^ bright);        /* Never above 16: each part has at most two samples wrong. */
    Choice best = {glyph_octants[parts], shape, missed, missed * 2 + PARTS};
    if (missed) {
        consider_all(&best, bright, clear, halves, 4, PLAIN);
        if (set == ARGAND_SHAPE_SET_SEXTANTS)
            for (unsigned i = 1; i < 63; ++i) consider(&best, glyph_sextants[i], sextant_masks[i], bright, clear, PARTS);
        consider_all(&best, bright, clear, glyph_wedges, WEDGES, PARTS);
        consider_all(&best, bright, clear, corners, 2, PARTS);
        consider_all(&best, bright, clear, glyph_eighths, sizeof glyph_eighths / sizeof *glyph_eighths, EIGHTH);
    }
    /* The character there was stays while it is nearly as good, and takes the new colors: what moves a little should not
     * go from one kind of character to another and back. */
    bool stays = false;
    if (had.glyph && !clear) {
        Choice kept = {.cost = ~0u};
        consider(&kept, had.glyph, had.mask, bright, clear, PLAIN);
        if (kept.wrong <= best.wrong + HOLD) { best = kept; stays = true; }
    }
    /* Where a light barely appears and no solid shape is near, it is a speck, and a speck is dots: a star. What is solid stays
     * solid, and so does what is dark before a light: dots have the other color between them, which in the edge of a surface shows as holes. Two colors that are
     * close are a surface too. Nothing can be dotted with clearness. */
    const unsigned few = rare ? lit : SAMPLES - lit;
    const bool dotted = had.dots && !clear && few <= BRAILLE_LIMIT + HOLD;
    const unsigned lights[2] = {(unsigned)ink.red + ink.green + ink.blue, (unsigned)paper.red + paper.green + paper.blue};
    if ((rare || !clear) && (clear || (rare ? lights[0] > lights[1] : lights[1] > lights[0])) && (dotted || (!stays && few <= BRAILLE_LIMIT && best.wrong * 2 > few)) && (clear || stand_apart(ink, paper))) {
        if (held) held->dots = true;
        const uint32_t marks = rare ? bright : ~bright;
        const ArgandRgba dot = rare ? ink : paper, rest = rare ? paper : ink;
        static const unsigned char braille_bits[8] = {1, 8, 2, 16, 4, 32, 64, 128};
        unsigned mask = 0;
        for (unsigned part = 0; part < 8; ++part)
            if (marks & behind(part)) mask |= braille_bits[part];
        *glyph = (ArgandByteView){argand_braille_glyphs[mask], 3};
        *style = (ArgandCellStyle){.foreground = clear ? dot : (ArgandRgba){past(dot.red, rest.red), past(dot.green, rest.green), past(dot.blue, rest.blue), dot.alpha},
                                   .background = rest};
        return ARGAND_RESULT_OK;
    }

    if (!best.mask || best.mask == ~0u) {
        for (unsigned k = 0; k < 3; ++k) group[0].light[k] += group[1].light[k];
        group[0].alpha += group[1].alpha;
        group[0].count += group[1].count;
        return blank(mean(&group[0]), glyph, style);
    }
    if (set == ARGAND_SHAPE_SET_SHADES && best.wrong > SHADE_LIMIT && !clear) {
        /* Nothing has the shape of these samples: a mix of the two colors, as much of the ink as there is. */
        const unsigned share = (lit * 4 + SAMPLES / 2) / SAMPLES;      /* In quarters: 1, 2 or 3, as the limit for braille leaves it. */
        *glyph = (ArgandByteView){shade_glyphs[share < 1 ? 0 : share > 3 ? 2 : share - 1], 3};
        *style = (ArgandCellStyle){.foreground = ink, .background = paper};
        return ARGAND_RESULT_OK;
    }
    if (held) *held = (ArgandHeldShape){.glyph = best.glyph, .mask = best.mask};
    if (!clear && best.mask != bright) under(samples, best.mask, &ink, &paper);
    *glyph = (ArgandByteView){best.glyph, strlen(best.glyph)};
    *style = (ArgandCellStyle){.foreground = ink, .background = paper};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cell_shapes_in(const ArgandRgba samples[32], ArgandShapeSet set, ArgandByteView *glyph, ArgandCellStyle *style)
{
    return argand_cell_shapes_held(samples, set, NULL, glyph, style);
}

ArgandResult argand_cell_shapes(const ArgandRgba samples[32], ArgandByteView *glyph, ArgandCellStyle *style)
{
    return argand_cell_shapes_in(samples, ARGAND_SHAPE_SET_SHAPES, glyph, style);
}
