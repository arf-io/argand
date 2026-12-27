/* Glass over what is drawn (glass.h): the tint, the frost and the refraction on a surface, and the panel of glass that follows what
 * moves beneath it. */
#include <argand/glass.h>
#include <argand/layout.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t round_of;
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "glass panel line %d, round %zu: %s\n", __LINE__, round_of, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

enum { COLUMNS = 24, ROWS = 8 };
static const ArgandCellSize size = {COLUMNS, ROWS};
static const ArgandCellRect everywhere = {{0, 0}, {COLUMNS, ROWS}};
static const ArgandNodeId none = {0};
static const ArgandMountOptions plain = {.enabled = true};
static const ArgandRgba night = {20, 24, 48, 255}, gold = {250, 190, 90, 255}, sea = {60, 120, 200, 128}, white = {255, 255, 255, 255}, clear = {0, 0, 0, 0};
static const char wide[] = "\xe7\x95\x8c", upper[] = "\xe2\x96\x80", lower[] = "\xe2\x96\x84", left[] = "\xe2\x96\x8c", right[] = "\xe2\x96\x90", full[] = "\xe2\x96\x88";

typedef struct Memory { size_t live, asked, fail_at; } Memory;

static void *take(void *context, size_t bytes, size_t alignment)
{
    Memory *m = context;
    (void)alignment;
    if (++m->asked == m->fail_at) return NULL;
    void *p = malloc(bytes);
    if (p) ++m->live;
    return p;
}

static void give(void *context, void *address, size_t bytes, size_t alignment)
{
    (void)bytes;
    (void)alignment;
    if (address) --((Memory *)context)->live;
    free(address);
}

typedef struct Stage { ArgandFrame *frame; ArgandSurfaceView view; } Stage;

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }
static ArgandByteView text(const char *bytes) { return (ArgandByteView){bytes, strlen(bytes)}; }

static void put(const Stage *s, int32_t x, int32_t y, const char *glyph, uint8_t columns, ArgandRgba ink)
{
    CHECK(!argand_surface_glyph(&s->view, (ArgandCellPoint){x, y}, text(glyph), columns, (ArgandCellStyle){.foreground = ink}, 7));
}

static Stage bare(Memory *memory)
{
    Stage s;
    const ArgandAllocator allocator = {memory, take, give};
    CHECK(!argand_frame_create(memory ? &allocator : NULL, size, &s.frame) && !argand_surface_root(s.frame, &s.view));
    CHECK(!argand_surface_fill(&s.view, everywhere, night, 3));
    return s;
}

/* A letter, a wide character and halves of cells. */
static Stage stage(Memory *memory)
{
    Stage s = bare(memory);
    put(&s, 1, 1, "a", 1, white);
    put(&s, 4, 1, wide, 2, white);
    put(&s, 8, 1, upper, 1, gold);
    put(&s, 8, 3, left, 1, gold);
    return s;
}

static ArgandCellView at(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellView out;
    CHECK(!argand_frame_cell(frame, (ArgandCellPoint){x, y}, &out));
    return out;
}

static ArgandCellBackground ground(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellBackground out;
    CHECK(!argand_frame_background(frame, (ArgandCellPoint){x, y}, &out));
    return out;
}

static bool is(ArgandCellView c, const char *glyph) { return c.glyph.count == strlen(glyph) && !memcmp(c.glyph.data, glyph, c.glyph.count); }

static bool alike(const ArgandFrame *a, const ArgandFrame *b, bool owners)
{
    for (int32_t y = 0; y < ROWS; ++y)
        for (int32_t x = 0; x < COLUMNS; ++x) {
            const ArgandCellView p = at(a, x, y), q = at(b, x, y);
            const ArgandCellBackground g = ground(a, x, y), h = ground(b, x, y);
            if (!same(g.color, h.color) || (owners && g.owner != h.owner) || p.glyph.count != q.glyph.count) return false;
            if (!p.glyph.count) continue;
            if (memcmp(p.glyph.data, q.glyph.data, p.glyph.count) || p.lead.x != q.lead.x || !same(p.style.foreground, q.style.foreground)) return false;
        }
    return true;
}

/* The color of the left, right, upper or lower half of a cell: 0 to 3. The fit may draw a half either way round. */
static ArgandRgba half(const ArgandFrame *frame, int32_t x, int32_t y, unsigned side)
{
    static const char *const glyphs[] = {left, right, upper, lower};
    const ArgandCellView c = at(frame, x, y);
    if (!c.glyph.count) return ground(frame, x, y).color;
    if (is(c, full) || is(c, glyphs[side])) return c.style.foreground;
    CHECK(is(c, glyphs[side ^ 1]));
    return ground(frame, x, y).color;
}

/* What a cell looks like from afar. */
static ArgandRgba mean(const ArgandFrame *frame, int32_t x, int32_t y)
{
    static const ArgandMixRules shapes = {.flatten = ARGAND_FLATTEN_SHAPES};
    const ArgandCellView c = at(frame, x, y);
    return argand_glyph_flatten(c.glyph, (ArgandCellStyle){.foreground = c.style.foreground, .background = ground(frame, x, y).color}, &shapes);
}

static bool near(ArgandRgba a, ArgandRgba b, int by) { return abs(a.red - b.red) <= by && abs(a.green - b.green) <= by && abs(a.blue - b.blue) <= by; }

/* ---- the surface ---- */

static void tints(void)
{
    /* Clear glass is no glass. */
    Stage s = stage(NULL), want = stage(NULL);
    CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){0}, 5) && alike(s.frame, want.frame, true));
    CHECK(!argand_surface_glass(&s.view, (ArgandCellRect){{0, 0}, {0, 4}}, &(ArgandGlass){.tint = sea}, 5) && alike(s.frame, want.frame, true));
    CHECK(!argand_surface_glass(&s.view, (ArgandCellRect){{40, 0}, {4, 4}}, &(ArgandGlass){.tint = sea, .frost = 2}, 5) && alike(s.frame, want.frame, true));

    /* A tint alone is a fill with the blend: inside the cells and in OKLab, or as it is given. */
    static const ArgandCompositeOptions stock = {.space = ARGAND_COLOR_DEFAULT, .gamut = ARGAND_GAMUT_DEFAULT, .method = ARGAND_COMPOSITE_METHOD_SUBCELL};
    static const ArgandCompositeOptions given[] = {{0}, {.space = ARGAND_COLOR_LINEAR_SRGB}, {.blend = ARGAND_BLEND_MULTIPLY, .method = ARGAND_COMPOSITE_METHOD_SUBCELL}};
    CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.tint = sea}, 5) && !argand_surface_blend_fill(&want.view, everywhere, sea, &stock, 5));
    CHECK(alike(s.frame, want.frame, true) && is(at(s.frame, 1, 1), "a") && is(at(s.frame, 4, 1), wide) && ground(s.frame, 0, 0).owner == 5);
    const ArgandRgba usual = ground(s.frame, 0, 0).color;
    argand_frame_destroy(s.frame);
    argand_frame_destroy(want.frame);
    for (round_of = 0; round_of < sizeof given / sizeof *given; ++round_of) {
        s = stage(NULL), want = stage(NULL);
        CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.tint = sea, .composite = given[round_of], .as_given = true}, 5));
        CHECK(!argand_surface_blend_fill(&want.view, everywhere, sea, &given[round_of], 5) && alike(s.frame, want.frame, true));
        CHECK(!same(ground(s.frame, 0, 0).color, usual));
        argand_frame_destroy(s.frame);
        argand_frame_destroy(want.frame);
    }
    round_of = 0;
}

static void refracts(void)
{
    /* By whole cells characters are to be read where they went; the edges go on. */
    Stage s = stage(NULL);
    CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.refraction = {2, 1}}, 5));
    CHECK(is(at(s.frame, 3, 2), "a") && !at(s.frame, 1, 1).glyph.count && is(at(s.frame, 6, 2), wide) && at(s.frame, 7, 2).lead.x == 6);
    CHECK(is(at(s.frame, 10, 2), upper) && is(at(s.frame, 10, 4), left) && same(ground(s.frame, 0, 0).color, night) && ground(s.frame, 0, 0).owner == 5);
    argand_frame_destroy(s.frame);

    /* By a part of a cell the halves move on, into the next cell. */
    s = stage(NULL);
    CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.refraction = {.5, 0}}, 5));
    CHECK(same(half(s.frame, 8, 3, 0), night) && same(half(s.frame, 8, 3, 1), gold) && !at(s.frame, 9, 3).glyph.count);
    argand_frame_destroy(s.frame);
    s = stage(NULL);
    CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.refraction = {0, -.5}}, 5));
    CHECK(same(half(s.frame, 8, 0, 3), gold) && same(half(s.frame, 8, 0, 2), night) && !at(s.frame, 8, 1).glyph.count);
    argand_frame_destroy(s.frame);

    /* The glass shows what lies beside it, and leaves it. */
    s = stage(NULL);
    CHECK(!argand_surface_glass(&s.view, (ArgandCellRect){{9, 0}, {4, 6}}, &(ArgandGlass){.refraction = {1, 0}}, 5));
    CHECK(is(at(s.frame, 8, 1), upper) && at(s.frame, 8, 1).owner == 7 && is(at(s.frame, 9, 1), upper) && at(s.frame, 9, 1).owner == 5 && ground(s.frame, 8, 0).owner == 3);
    argand_frame_destroy(s.frame);

    /* However far: what is at the edge. */
    s = stage(NULL);
    for (int32_t y = 0; y < ROWS; ++y) put(&s, 0, y, full, 1, gold);
    CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.refraction = {1e9, 0}}, 5));
    for (int32_t x = 0; x < COLUMNS; ++x) CHECK(same(mean(s.frame, x, 6), gold));
    argand_frame_destroy(s.frame);
}

static int warmth(ArgandRgba color) { return color.red - color.blue; }

static void frosts(void)
{
    /* What is alike everywhere stays so to the last bit, and through nothing nothing is seen. */
    Stage s = bare(NULL), want = bare(NULL);
    CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.frost = 7.3}, 3) && alike(s.frame, want.frame, true));
    argand_frame_destroy(want.frame);
    argand_frame_destroy(s.frame);
    CHECK(!argand_frame_create(NULL, size, &s.frame) && !argand_surface_root(s.frame, &s.view));
    put(&s, 5, 3, full, 1, gold);
    CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.frost = 1}, 5));
    const ArgandCellView thin = at(s.frame, 5, 3);
    const ArgandRgba color = thin.glyph.count ? thin.style.foreground : ground(s.frame, 5, 3).color;
    CHECK(color.alpha && color.alpha < 255 && near((ArgandRgba){color.red, color.green, color.blue, 255}, gold, 2));   /* Thinner, and not darker. */
    CHECK(!at(s.frame, 15, 3).glyph.count && !ground(s.frame, 15, 3).color.alpha);
    argand_frame_destroy(s.frame);

    /* A letter is no longer one, but its color is there; frost does not go beyond its reach. */
    s = stage(NULL);
    CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.frost = 1}, 5));
    CHECK(!is(at(s.frame, 1, 1), "a") && !is(at(s.frame, 4, 1), wide) && mean(s.frame, 1, 1).red > night.red && mean(s.frame, 5, 1).red > night.red);
    CHECK(same(mean(s.frame, 15, 1), night) && !at(s.frame, 15, 1).glyph.count);
    argand_frame_destroy(s.frame);

    /* A stripe becomes a hill: as warm on either side, colder the further away, lower the more frost there is. */
    int peak = warmth(gold) + 1;
    for (round_of = 0; round_of < 6; ++round_of) {
        const double frost = .4 + .7 * (double)round_of;
        s = bare(NULL);
        for (int32_t y = 0; y < ROWS; ++y) put(&s, 11, y, full, 1, gold);
        CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.frost = frost}, 5));
        for (int32_t y = 0; y < ROWS; ++y) {
            CHECK(warmth(mean(s.frame, 11, y)) < peak);
            for (int32_t away = 1; away < 9; ++away) {
                const ArgandRgba one = mean(s.frame, 11 - away, y), other = mean(s.frame, 11 + away, y);
                CHECK(near(one, other, 3) && warmth(one) <= warmth(mean(s.frame, 12 - away, y)));
                if (away >= (int32_t)ceil(frost) + 1) CHECK(same(one, night) && same(other, night));
            }
        }
        peak = warmth(mean(s.frame, 11, 3));
        argand_frame_destroy(s.frame);
    }
    round_of = 0;

    /* Color comes in from beside the glass, and none goes out. */
    s = bare(NULL);
    for (int32_t y = 0; y < ROWS; ++y) put(&s, 5, y, full, 1, gold);
    CHECK(!argand_surface_glass(&s.view, (ArgandCellRect){{6, 0}, {8, ROWS}}, &(ArgandGlass){.frost = 3}, 5));
    CHECK(warmth(mean(s.frame, 6, 2)) > warmth(night) + 40 && is(at(s.frame, 5, 2), full) && at(s.frame, 5, 2).owner == 7 && same(ground(s.frame, 4, 2).color, night) && ground(s.frame, 4, 2).owner == 3);
    argand_frame_destroy(s.frame);

    /* The tint lies on the frost. */
    s = bare(NULL), want = bare(NULL);
    for (int32_t y = 0; y < ROWS; ++y) put(&s, 11, y, full, 1, gold), put(&want, 11, y, full, 1, gold);
    CHECK(!argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.frost = 2, .tint = sea}, 5));
    CHECK(!argand_surface_glass(&want.view, everywhere, &(ArgandGlass){.frost = 2}, 5) && !argand_surface_glass(&want.view, everywhere, &(ArgandGlass){.tint = sea}, 5));
    CHECK(alike(s.frame, want.frame, true));
    argand_frame_destroy(s.frame);
    argand_frame_destroy(want.frame);
}

/* A mask leaves the glass where it covers, a part of it where it does so in part. */
static void masks(void)
{
    static const uint8_t alpha[4] = {0, 255, 128, 128};
    Stage s = bare(NULL);
    for (int32_t x = 0; x < COLUMNS; ++x) put(&s, x, 2, full, 1, gold);
    ArgandSurfaceView view;
    const ArgandSurfaceMask mask = {.kind = ARGAND_SHAPE_ALPHA, .bounds = {{0, 0}, {4, 1}}, .alpha = alpha, .stride = 4, .count = 4};
    CHECK(!argand_surface_child(&s.view, (ArgandCellRect){{0, 1}, {4, 1}}, &mask, &view));
    CHECK(!argand_surface_glass(&view, (ArgandCellRect){{0, 0}, {4, 1}}, &(ArgandGlass){.frost = 2, .tint = sea}, 5));
    const ArgandRgba whole = mean(s.frame, 1, 1), part = mean(s.frame, 2, 1);
    CHECK(same(ground(s.frame, 0, 1).color, night) && ground(s.frame, 0, 1).owner == 3 && !at(s.frame, 0, 1).glyph.count);
    CHECK(whole.red > part.red && part.red > night.red && whole.blue > part.blue && part.blue > night.blue && ground(s.frame, 2, 1).owner == 5);
    argand_frame_destroy(s.frame);

    /* A letter stays under a tint, and is there or not under a frost. */
    for (round_of = 0; round_of < 2; ++round_of) {
        const uint8_t covers[1] = {round_of ? 200 : 100};
        const ArgandSurfaceMask thin = {.kind = ARGAND_SHAPE_ALPHA, .bounds = {{0, 0}, {1, 1}}, .alpha = covers, .stride = 1, .count = 1};
        for (unsigned frosted = 0; frosted < 2; ++frosted) {
            s = stage(NULL);
            CHECK(!argand_surface_child(&s.view, (ArgandCellRect){{1, 1}, {1, 1}}, &thin, &view));
            CHECK(!argand_surface_glass(&view, (ArgandCellRect){{0, 0}, {1, 1}}, &(ArgandGlass){.frost = frosted, .tint = sea}, 5));
            const ArgandCellView letter = at(s.frame, 1, 1);
            CHECK(is(letter, "a") == !(frosted && round_of) && ground(s.frame, 1, 1).color.blue > night.blue && ground(s.frame, 1, 1).color.blue < 200);
            if (!frosted) CHECK(letter.style.foreground.red < white.red && letter.style.foreground.red > 60);
            argand_frame_destroy(s.frame);
        }
    }
    round_of = 0;
}

static void refuses(void)
{
    const ArgandGlass wrong[] = {
        {.frost = -1}, {.frost = NAN}, {.frost = ARGAND_GLASS_FROST_MAX + .1}, {.refraction = {INFINITY, 0}}, {.refraction = {0, NAN}},
        {.composite = {.blend = (ArgandBlendMode)99}}, {.composite = {.glyphs = 1u << 30}},
        {.composite = {.glyphs = ARGAND_GLYPH_SET_QUADRANTS}, .as_given = true}, {.composite = {.method = (ArgandCompositeMethod)9}, .as_given = true}};
    Memory memory = {0};
    Stage s = stage(&memory), before = stage(NULL);
    ArgandTree *tree;
    ArgandNodeId node;
    CHECK(!argand_tree_create(NULL, &tree));
    for (round_of = 0; round_of < sizeof wrong / sizeof *wrong; ++round_of) {
        CHECK(argand_surface_glass(&s.view, everywhere, &wrong[round_of], 5) == ARGAND_RESULT_INVALID_ARGUMENT && alike(s.frame, before.frame, true));
        CHECK(argand_glass_panel_mount(tree, none, plain, &(ArgandGlassPanelOptions){.glass = wrong[round_of]}, &node) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    round_of = 0;
    CHECK(argand_surface_glass(NULL, everywhere, &(ArgandGlass){0}, 5) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_surface_glass(&s.view, everywhere, NULL, 5) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_paint_glass(NULL, everywhere, &(ArgandGlass){0}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_glass_panel_mount(tree, none, plain, NULL, &node) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);

    /* A color that is refused, and memory that is not there, leave what was drawn. */
    const ArgandGlass strict = {.tint = {0, 255, 0, 128}, .frost = 1, .composite = {.space = ARGAND_COLOR_OKLCH, .gamut = ARGAND_GAMUT_REJECT}};
    Stage blue = bare(NULL), kept = bare(NULL);
    CHECK(!argand_surface_fill(&blue.view, everywhere, (ArgandRgba){0, 0, 255, 255}, 3) && !argand_surface_fill(&kept.view, everywhere, (ArgandRgba){0, 0, 255, 255}, 3));
    CHECK(argand_surface_glass(&blue.view, everywhere, &strict, 5) == ARGAND_RESULT_OUT_OF_RANGE && alike(blue.frame, kept.frame, true));
    argand_frame_destroy(blue.frame);
    argand_frame_destroy(kept.frame);
    const size_t live = memory.live;
    for (round_of = 1;; ++round_of) {
        memory.asked = 0;
        memory.fail_at = round_of;
        const ArgandResult result = argand_surface_glass(&s.view, everywhere, &(ArgandGlass){.frost = 1, .tint = sea}, 5);
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && alike(s.frame, before.frame, true) && memory.live == live);
    }
    CHECK(round_of > 2 && memory.live == live);
    round_of = memory.fail_at = 0;
    argand_frame_destroy(s.frame);
    argand_frame_destroy(before.frame);
    CHECK(!memory.live);
}

/* ---- the panel ---- */

static ArgandLabelOptions words(const char *bytes)
{
    return (ArgandLabelOptions){.text = text(bytes), .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .color = {.foreground = gold}, .tab_stop = 4}};
}

typedef struct Room { ArgandTree *tree; ArgandNodeId beneath, glass, child; } Room;

static ArgandGlassPanelOptions panel_of(double frost)
{
    ArgandGlassPanelOptions out = {.panel = {.framed = true, .border = {.foreground = white}, .title = words("Notes")}, .glass = {.tint = sea, .frost = frost}};
    return out;
}

/* A page of text, and over the middle of it a panel of glass with a word in it. */
static Room room(const char *page, const ArgandGlassPanelOptions *panel)
{
    static const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK, .fallback = {.grow_columns = true, .grow_rows = true}};
    ArgandBoxLayout inner = stack;
    inner.padding = (ArgandBoxInsets){.left = 4, .top = 1, .right = 4, .bottom = 1};
    Room r;
    ArgandNodeId box, middle;
    CHECK(!argand_tree_create(NULL, &r.tree) && !argand_box_layout_mount(r.tree, none, plain, &stack, &box));
    const ArgandLabelOptions label = words(page), word = words("Hello");
    ArgandPanelOptions dark = {.fill = night};
    ArgandNodeId back;
    CHECK(!argand_panel_mount(r.tree, box, plain, &dark, &back) && !argand_label_mount(r.tree, back, plain, &label, &r.beneath));
    CHECK(!argand_box_layout_mount(r.tree, box, plain, &inner, &middle) && !argand_glass_panel_mount(r.tree, middle, plain, panel, &r.glass));
    CHECK(!argand_label_mount(r.tree, r.glass, plain, &word, &r.child));
    return r;
}

static void publish(const Room *r, ArgandTimeUs now) { CHECK(!argand_tree_tick(r->tree, now, ARGAND_MOTION_FULL) && !argand_tree_publish(r->tree, size)); }

static void panels(void)
{
    static const char *const pages[] = {"\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88 what lies beneath\n\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\nlines\nand lines",
                                        "x", "\n\n\nfurther down \xe2\x96\x8c\xe2\x96\x8c\xe2\x96\x8c\xe2\x96\x8c", ""};
    ArgandGlassPanelOptions panel = panel_of(1.5);
    char title[] = "Notes";
    panel.panel.title.text = text(title);
    Room r = room(pages[0], &panel);
    memset(title, '?', sizeof title - 1);      /* The words are copied. */
    publish(&r, 0);
    const ArgandFrame *shown = argand_tree_frame(r.tree);
    CHECK(is(at(shown, 4, 1), "\xe2\x94\x8c") && is(at(shown, 5, 1), "N") && is(at(shown, 5, 2), "H") && same(at(shown, 5, 2).style.foreground, gold));
    CHECK(is(at(shown, 0, 0), full) && !same(mean(shown, 6, 1), night) && !same(ground(shown, 15, 5).color, night));

    /* Whatever changes beneath, beside it, in it or of it: the picture is that of a tree which was never another. */
    ArgandTimeUs now = 0;
    for (round_of = 0; round_of < 24; ++round_of) {
        const char *page = pages[round_of % 4];
        panel = panel_of(.5 * (double)(round_of % 5));
        if (round_of % 3 == 1) panel.glass.refraction = (ArgandPoint){1.25, -.5};
        if (round_of % 7 == 3) panel.glass = (ArgandGlass){0};
        const ArgandLabelOptions label = words(page);
        CHECK(!argand_label_set(r.tree, r.beneath, &label));
        if (round_of % 2) publish(&r, now += 1000);
        CHECK(!argand_glass_panel_set(r.tree, r.glass, &panel));
        publish(&r, now += 1000);
        Room fresh = room(page, &panel);
        publish(&fresh, now);
        CHECK(alike(argand_tree_frame(r.tree), argand_tree_frame(fresh.tree), false));
        argand_tree_destroy(fresh.tree);
        /* The same with only the page changed. */
        const char *next = pages[(round_of + 1) % 4];
        const ArgandLabelOptions other = words(next);
        CHECK(!argand_label_set(r.tree, r.beneath, &other));
        publish(&r, now += 1000);
        fresh = room(next, &panel);
        publish(&fresh, now);
        CHECK(alike(argand_tree_frame(r.tree), argand_tree_frame(fresh.tree), false));
        argand_tree_destroy(fresh.tree);
    }
    round_of = 0;

    /* A panel is not a panel of glass. */
    CHECK(argand_panel_set(r.tree, r.glass, &panel.panel) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_glass_panel_set(r.tree, r.child, &panel) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_glass_panel_set(r.tree, r.glass, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    panel.glass.frost = -1;
    CHECK(argand_glass_panel_set(r.tree, r.glass, &panel) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(r.tree);

    /* As large as a panel with the same padding and frame. */
    ArgandTree *trees[2];
    ArgandNodeId node;
    panel = panel_of(2);
    panel.panel.fill = (ArgandRgba){9, 9, 9, 255};
    for (unsigned k = 0; k < 2; ++k) {
        CHECK(!argand_tree_create(NULL, &trees[k]));
        CHECK(!(k ? argand_glass_panel_mount(trees[k], none, plain, &panel, &node) : argand_panel_mount(trees[k], none, plain, &panel.panel, &node)));
        CHECK(!argand_tree_tick(trees[k], 0, ARGAND_MOTION_FULL) && !argand_tree_publish(trees[k], size));
    }
    CHECK(alike(argand_tree_frame(trees[0]), argand_tree_frame(trees[1]), false));      /* An opaque fill hides the glass. */
    argand_tree_destroy(trees[0]);
    argand_tree_destroy(trees[1]);
}

/* On a terminal of few colors the glass is drawn in those. */
static void few_colors(void)
{
    static const ArgandRgba palette[4] = {{0, 0, 0, 255}, {40, 60, 120, 255}, {200, 160, 80, 255}, {255, 255, 255, 255}};
    const ArgandTerminalColors shows = {.depth = ARGAND_DEPTH_PALETTE, .palette = {palette, 4}};
    for (round_of = 0; round_of < 2; ++round_of) {
        ArgandGlassPanelOptions panel = {.glass = {.frost = 2, .tint = round_of ? sea : clear}};
        Room r = room("\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\n\n\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88", &panel);
        CHECK(!argand_tree_set_terminal_colors(r.tree, &shows));
        publish(&r, 0);
        const ArgandFrame *shown = argand_tree_frame(r.tree);
        for (int32_t y = 3; y < ROWS - 1; ++y)
            for (int32_t x = 4; x < COLUMNS - 4; ++x) {
                bool there = false, inked = !at(shown, x, y).glyph.count;
                for (unsigned k = 0; k < 4; ++k) {
                    there = there || same(ground(shown, x, y).color, palette[k]);
                    inked = inked || same(at(shown, x, y).style.foreground, palette[k]);
                }
                CHECK(there && inked);
            }
        argand_tree_destroy(r.tree);
    }
    round_of = 0;
}

int main(void)
{
    tints();
    refracts();
    frosts();
    masks();
    refuses();
    panels();
    few_colors();
    return EXIT_SUCCESS;
}
