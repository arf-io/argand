/* Cells laid over cells of a surface with a blend, and layers that do so (cell_blend.h, surface.h). */
#include <argand/cell_blend.h>
#include <argand/component.h>
#include <argand/surface.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "cell blend surface line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

enum { COLUMNS = 14, ROWS = 5 };
static const ArgandCellRect everywhere = {{0, 0}, {COLUMNS, ROWS}};
static const ArgandRgba night = {20, 24, 48, 255}, gold = {250, 190, 90, 255}, glass = {60, 120, 200, 128}, white = {255, 255, 255, 255}, clear = {0, 0, 0, 0};
static const ArgandCompositeOptions channels = {.space = ARGAND_COLOR_LINEAR_SRGB};
static const ArgandCompositeOptions subcell = {.space = ARGAND_COLOR_LINEAR_SRGB, .method = ARGAND_COMPOSITE_METHOD_SUBCELL};
static const char wide[] = "\xe7\x95\x8c", upper[] = "\xe2\x96\x80", left[] = "\xe2\x96\x8c";

typedef struct Stage { ArgandFrame *frame; ArgandSurfaceView view; } Stage;

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }
static ArgandByteView text(const char *bytes) { return (ArgandByteView){bytes, strlen(bytes)}; }

static void put(Stage *s, int32_t x, int32_t y, const char *glyph, uint8_t columns, ArgandRgba ink, ArgandOwnerToken owner)
{
    CHECK(!argand_surface_glyph(&s->view, (ArgandCellPoint){x, y}, text(glyph), columns, (ArgandCellStyle){.foreground = ink}, owner));
}

/* A letter with a link and bold, a wide character, a block, two spaces and bare ground. */
static Stage stage(ArgandRgba ground)
{
    Stage s;
    CHECK(!argand_frame_create(NULL, everywhere.size, &s.frame) && !argand_surface_root(s.frame, &s.view));
    CHECK(!argand_surface_fill(&s.view, everywhere, ground, 3));
    CHECK(!argand_surface_link(&s.view, text("https://example.org/")) && !argand_surface_letters(&s.view, ARGAND_LETTERS_BOLD));
    put(&s, 1, 1, "a", 1, white, 7);
    CHECK(!argand_surface_link(&s.view, (ArgandByteView){0}) && !argand_surface_letters(&s.view, 0));
    put(&s, 4, 1, wide, 2, white, 7);
    put(&s, 8, 1, upper, 1, gold, 8);
    put(&s, 11, 1, " ", 1, white, 9);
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

static bool alike(const ArgandFrame *a, const ArgandFrame *b)
{
    for (int32_t y = 0; y < ROWS; ++y)
        for (int32_t x = 0; x < COLUMNS; ++x) {
            const ArgandCellView p = at(a, x, y), q = at(b, x, y);
            const ArgandCellBackground g = ground(a, x, y), h = ground(b, x, y);
            if (!same(g.color, h.color) || g.owner != h.owner || p.glyph.count != q.glyph.count) return false;
            if (!p.glyph.count) continue;
            if (memcmp(p.glyph.data, q.glyph.data, p.glyph.count) || p.lead.x != q.lead.x || p.glyph_columns != q.glyph_columns || p.owner != q.owner) return false;
            if (!same(p.style.foreground, q.style.foreground) || p.letters != q.letters || p.link.count != q.link.count) return false;
        }
    return true;
}

static ArgandRgba over(ArgandRgba below, ArgandRgba above, const ArgandCompositeOptions *options)
{
    ArgandCompositeOptions apiece = *options;
    ArgandRgba out;
    apiece.method = ARGAND_COMPOSITE_METHOD_CHANNELS;
    apiece.glyphs = 0;
    CHECK(!argand_rgba_composite(below, above, &apiece, &out));
    return out;
}

/* A pane of glass: grounds and inks take its color, and what is written keeps its bytes, owner, link and letters. */
static void panes(void)
{
    static const ArgandOwnerToken owners[] = {5, 0};
    for (unsigned k = 0; k < 2; ++k)
        for (unsigned m = 0; m < 2; ++m) {
            Stage s = stage(night);
            const ArgandCompositeOptions *how = m ? &subcell : &channels;
            CHECK(!argand_surface_blend_fill(&s.view, everywhere, glass, how, owners[k]));
            const ArgandRgba under = over(night, glass, how), letter = over(white, glass, how);
            const ArgandCellView a = at(s.frame, 1, 1), w = at(s.frame, 4, 1), half = at(s.frame, 8, 1), space = at(s.frame, 11, 1);
            CHECK(is(a, "a") && a.owner == 7 && a.letters == ARGAND_LETTERS_BOLD && a.link.count == 20 && same(a.style.foreground, letter));
            CHECK(is(w, wide) && w.glyph_columns == 2 && w.owner == 7 && same(w.style.foreground, letter) && at(s.frame, 5, 1).lead.x == 4);
            CHECK(is(half, upper) && half.owner == 8 && same(half.style.foreground, over(gold, glass, how)));
            CHECK(is(space, " ") && space.owner == 9 && !at(s.frame, 0, 0).glyph.count);
            for (int32_t y = 0; y < ROWS; ++y)
                for (int32_t x = 0; x < COLUMNS; ++x) CHECK(same(ground(s.frame, x, y).color, under) && ground(s.frame, x, y).owner == (owners[k] ? 5u : 3u));
            argand_frame_destroy(s.frame);
        }

    /* Nothing laid on is nothing changed; opaque glass leaves only itself. */
    Stage s = stage(night), before = stage(night);
    CHECK(!argand_surface_blend_fill(&s.view, everywhere, clear, &subcell, 5) && alike(s.frame, before.frame));
    CHECK(!argand_surface_blend_fill(&s.view, (ArgandCellRect){{0, 0}, {0, 3}}, glass, &subcell, 5) && alike(s.frame, before.frame));
    CHECK(!argand_surface_blend_fill(&s.view, everywhere, gold, NULL, 5));
    CHECK(!at(s.frame, 1, 1).glyph.count && !at(s.frame, 4, 1).glyph.count && !at(s.frame, 8, 1).glyph.count && same(ground(s.frame, 5, 1).color, gold));
    argand_frame_destroy(before.frame);
    argand_frame_destroy(s.frame);

    /* Glass over half of a wide character colors that ground, and leaves the character whole. */
    s = stage(night);
    CHECK(!argand_surface_blend_fill(&s.view, (ArgandCellRect){{5, 0}, {3, 3}}, glass, &subcell, 5));
    CHECK(is(at(s.frame, 4, 1), wide) && same(at(s.frame, 4, 1).style.foreground, white) && same(ground(s.frame, 4, 1).color, night));
    CHECK(same(ground(s.frame, 5, 1).color, over(night, glass, &subcell)));
    argand_frame_destroy(s.frame);
}

/* Every cell is what argand_cell_blend makes of the two. */
static void cells(void)
{
    ArgandShadeCell above[COLUMNS * ROWS];
    memset(above, 0, sizeof above);
    for (int32_t x = 0; x < COLUMNS; ++x) {
        above[COLUMNS + x] = (ArgandShadeCell){text(left), 1, {.foreground = {200, 40, 40, 160}, .background = {40, 200, 90, (uint8_t)(x * 18)}}};
        above[3 * COLUMNS + x] = (ArgandShadeCell){.style = {.background = {40, 200, 90, (uint8_t)(x * 18)}}};
    }
    above[COLUMNS + 8] = (ArgandShadeCell){text(left), 1, {.foreground = {240, 180, 80, 255}}};      /* Nearly the color of the upper half beneath: three quarters are gold. */
    above[COLUMNS + 4] = (ArgandShadeCell){.style = {.background = glass}};
    above[COLUMNS + 5] = (ArgandShadeCell){.style = {.background = glass}};
    above[2 * COLUMNS + 2] = (ArgandShadeCell){text("b"), 1, {.foreground = gold}};
    above[2 * COLUMNS + 6] = (ArgandShadeCell){text(wide), 2, {.foreground = gold, .background = glass}};
    above[2 * COLUMNS + 7] = (ArgandShadeCell){text("x"), 1, {.foreground = gold, .background = glass}};
    for (unsigned m = 0; m < 2; ++m) {
        const ArgandCompositeOptions how = m ? subcell : channels;
        Stage s = stage(night), before = stage(night);
        CHECK(!argand_surface_blend_cells(&s.view, everywhere, above, &how, 5));
        for (int32_t y = 0; y < ROWS; ++y)
            for (int32_t x = 0; x < COLUMNS; ++x) {
                if ((y == 1 && (x == 4 || x == 5)) || (y == 2 && x == 7)) continue;
                const ArgandCellView was = at(before.frame, x, y), now = at(s.frame, x, y);
                const ArgandShadeCell under = {was.glyph, was.glyph_columns, {.foreground = was.style.foreground, .background = night}};
                const ArgandCellBlendOptions options = {.composite = how, .cell = {x, y}};
                ArgandShadeCell made;
                CHECK(!argand_cell_blend(&under, &above[y * COLUMNS + x], &options, &made));
                CHECK(same(ground(s.frame, x, y).color, made.style.background) && now.glyph.count == made.glyph.count);
                CHECK(!made.glyph.count || (!memcmp(now.glyph.data, made.glyph.data, made.glyph.count) && same(now.style.foreground, made.style.foreground)));
            }
        const ArgandCellView letter = at(s.frame, 2, 2), two = at(s.frame, 6, 2);
        CHECK(is(letter, "b") && letter.owner == 5 && ground(s.frame, 2, 2).owner == 3 && is(two, wide) && two.owner == 5 && at(s.frame, 7, 2).lead.x == 6);
        CHECK(same(ground(s.frame, 7, 2).color, over(night, glass, &how)) && is(at(s.frame, 4, 1), wide));
        /* A half that is laid across another is one of the quadrants where the points are mixed, and only itself with channels. */
        const ArgandCellView mixed = at(s.frame, 8, 1);
        CHECK(is(mixed, m ? "\xe2\x96\x9b" : left) && mixed.owner == 5);
        argand_frame_destroy(before.frame);
        argand_frame_destroy(s.frame);
    }
}

/* A mask thins the glass, and what lies outside of the view stays. */
static void masks(void)
{
    static const uint8_t alpha[] = {0, 128, 255, 255};
    const ArgandSurfaceMask mask = {.kind = ARGAND_SHAPE_ALPHA, .bounds = {{0, 0}, {4, 1}}, .alpha = alpha, .stride = 4, .count = 4};
    Stage s = stage(night);
    ArgandSurfaceView part;
    CHECK(!argand_surface_child(&s.view, (ArgandCellRect){{3, 1}, {4, 1}}, &mask, &part));
    CHECK(!argand_surface_blend_fill(&part, (ArgandCellRect){{-2, -2}, {30, 30}}, (ArgandRgba){200, 0, 0, 255}, &subcell, 5));
    CHECK(same(ground(s.frame, 3, 1).color, night) && ground(s.frame, 3, 1).owner == 3 && same(ground(s.frame, 7, 1).color, night) && same(ground(s.frame, 4, 0).color, night));
    CHECK(!same(ground(s.frame, 4, 1).color, night) && same(ground(s.frame, 5, 1).color, (ArgandRgba){200, 0, 0, 255}));
    /* The ink of the wide character takes the least of its two cells: it is still there. */
    CHECK(is(at(s.frame, 4, 1), wide) && !same(at(s.frame, 4, 1).style.foreground, white));
    argand_frame_destroy(s.frame);
}

static void layer(Stage *s, const ArgandFrame *source, const ArgandCompositeOptions *how, double opacity)
{
    const ArgandSurfaceLayer one = {.source = source, .region = everywhere, .opacity = opacity, .owners = ARGAND_SURFACE_OWNERS_SHARED, .composite = how};
    CHECK(!argand_surface_compose(&s->view, &one, 1));
}

/* A layer without options is what it was; with them it is the same mix as cells laid down. */
static void layers(void)
{
    Stage above;
    CHECK(!argand_frame_create(NULL, everywhere.size, &above.frame) && !argand_surface_root(above.frame, &above.view));
    CHECK(!argand_surface_fill(&above.view, (ArgandCellRect){{0, 0}, {COLUMNS, 3}}, glass, 11));
    CHECK(!argand_surface_letters(&above.view, ARGAND_LETTERS_ITALIC));
    put(&above, 1, 0, "q", 1, gold, 12);
    put(&above, 8, 1, left, 1, gold, 12);
    put(&above, 6, 2, wide, 2, gold, 12);

    Stage plain = stage(night), mixed = stage(night), fitted = stage(night);
    layer(&plain, above.frame, NULL, 1);
    layer(&mixed, above.frame, &channels, 1);
    layer(&fitted, above.frame, &subcell, 1);
    for (int32_t y = 0; y < ROWS; ++y)
        for (int32_t x = 0; x < COLUMNS; ++x) {
            CHECK(ground(plain.frame, x, y).owner == ground(mixed.frame, x, y).owner);
            CHECK(x == 8 || same(ground(plain.frame, x, y).color, ground(mixed.frame, x, y).color));
        }
    const Stage *both[] = {&mixed, &fitted};
    for (unsigned k = 0; k < 2; ++k) {
        const ArgandFrame *f = both[k]->frame;
        CHECK(is(at(f, 1, 0), "q") && at(f, 1, 0).owner == 12 && at(f, 1, 0).letters == ARGAND_LETTERS_ITALIC && ground(f, 1, 0).owner == 11);
        CHECK(is(at(f, 1, 1), "a") && at(f, 1, 1).owner == 7 && at(f, 1, 1).letters == ARGAND_LETTERS_BOLD && at(f, 1, 1).link.count == 20);
        CHECK(is(at(f, 6, 2), wide) && at(f, 6, 2).owner == 12 && at(f, 7, 2).lead.x == 6 && same(ground(f, 3, 4).color, night));
    }
    CHECK(is(at(mixed.frame, 8, 1), left) && !is(at(fitted.frame, 8, 1), left));

    /* The layer leaves a source of its own as it was, also when that is the frame it lies on. */
    Stage self = stage(night), copy = stage(night);
    layer(&self, self.frame, &subcell, .5);
    layer(&copy, copy.frame, &channels, 0);
    Stage fresh = stage(night);
    CHECK(alike(copy.frame, fresh.frame) && is(at(self.frame, 1, 1), "a") && same(at(self.frame, 1, 1).style.foreground, white));
    Stage *all[] = {&above, &plain, &mixed, &fitted, &self, &copy, &fresh};
    for (size_t k = 0; k < sizeof all / sizeof *all; ++k) argand_frame_destroy(all[k]->frame);
}

/* An error leaves the frame as it was, though cells before it could be mixed. */
static void refusals(void)
{
    Stage s = stage(night), before = stage(night);
    /* Green halfway to blue around the hues leaves sRGB. */
    ArgandCompositeOptions strict = channels;
    strict.space = ARGAND_COLOR_OKLCH;
    strict.gamut = ARGAND_GAMUT_REJECT;
    ArgandCompositeOptions wrong = subcell;
    wrong.glyphs = UINT32_MAX;
    CHECK(argand_surface_blend_fill(&s.view, everywhere, glass, &wrong, 5) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_surface_blend_fill(NULL, everywhere, glass, NULL, 5) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_surface_blend_cells(&s.view, everywhere, NULL, NULL, 5) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_paint_blend_fill(NULL, everywhere, glass, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_paint_blend_cells(NULL, everywhere, NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandShadeCell some[COLUMNS * ROWS];
    for (size_t k = 0; k < COLUMNS * ROWS; ++k) some[k] = (ArgandShadeCell){.style = {.background = glass}};
    some[COLUMNS * ROWS - 1] = (ArgandShadeCell){text("a"), 3, {.foreground = white}};
    CHECK(argand_surface_blend_cells(&s.view, everywhere, some, &subcell, 5) == ARGAND_RESULT_INVALID_ARGUMENT);
    some[COLUMNS * ROWS - 1] = (ArgandShadeCell){text("\xff"), 1, {.foreground = white}};
    CHECK(argand_surface_blend_cells(&s.view, everywhere, some, &subcell, 5) != ARGAND_RESULT_OK);
    const ArgandSurfaceLayer one = {.source = before.frame, .region = everywhere, .opacity = 1, .composite = &wrong};
    CHECK(argand_surface_compose(&s.view, &one, 1) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* What the core refuses in the last cell only: the ones before it stay as they were too. */
    for (size_t k = 0; k < COLUMNS * ROWS; ++k) some[k] = (ArgandShadeCell){.style = {.background = {0, 0, 0, 255}}};
    some[COLUMNS * ROWS - 1] = (ArgandShadeCell){.style = {.background = {0, 255, 0, 128}}};
    ArgandRgba out;
    const ArgandRgba blue = {0, 0, 255, 255};
    CHECK(argand_rgba_composite(blue, some[COLUMNS * ROWS - 1].style.background, &strict, &out) != ARGAND_RESULT_OK);
    for (Stage *each = &s;; each = &before) {
        CHECK(!argand_surface_fill(&each->view, (ArgandCellRect){{COLUMNS - 1, ROWS - 1}, {1, 1}}, blue, 3));
        if (each == &before) break;
    }
    CHECK(argand_surface_blend_cells(&s.view, everywhere, some, &strict, 5) != ARGAND_RESULT_OK);
    CHECK(alike(s.frame, before.frame));
    argand_frame_destroy(before.frame);
    argand_frame_destroy(s.frame);
}

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints bound, ArgandCellSize *out)
{
    (void)state; (void)context;
    *out = (ArgandCellSize){bound.columns.min, bound.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state; (void)context; (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_glass(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)state;
    const ArgandCellRect all = {{0, 0}, size};
    const ArgandShadeCell block = {text(left), 1, {.foreground = gold}};
    ArgandResult result = argand_paint_fill(paint, all, night);
    if (result == ARGAND_RESULT_OK) result = argand_paint_blend_cells(paint, (ArgandCellRect){{1, 1}, {1, 1}}, &block, &subcell);
    return result == ARGAND_RESULT_OK ? argand_paint_blend_fill(paint, all, glass, &subcell) : result;
}

static void painted(void)
{
    static const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint_glass};
    ArgandTree *tree;
    ArgandNodeId node;
    CHECK(!argand_tree_create(NULL, &tree) && !argand_tree_mount(tree, (ArgandNodeId){0}, &ops, NULL, (ArgandMountOptions){0}, &node));
    CHECK(!argand_tree_publish(tree, everywhere.size));
    const ArgandFrame *f = argand_tree_frame(tree);
    CHECK(same(ground(f, 3, 3).color, over(night, glass, &subcell)) && ground(f, 3, 3).owner == argand_node_owner(node));
    CHECK(is(at(f, 1, 1), left) && at(f, 1, 1).owner == argand_node_owner(node) && same(at(f, 1, 1).style.foreground, over(gold, glass, &subcell)));
    argand_tree_destroy(tree);
}

int main(void)
{
    panes();
    cells();
    masks();
    layers();
    refusals();
    painted();
    puts("cell_blend_surface: panes, cells, masks, layers, refusals, paint");
    return EXIT_SUCCESS;
}
