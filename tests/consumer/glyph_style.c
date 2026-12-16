/* The glyph style of a tree: every component that samples a picture draws it in the style asked for, comes back to the
 * same cells without one, and everything else stays as it was. */
#include <argand/canvas.h>
#include <argand/cell_fit.h>
#include <argand/cell_layer.h>
#include <argand/color_map.h>
#include <argand/component.h>
#include <argand/frame.h>
#include <argand/layer_raster.h>
#include <argand/paint.h>
#include <argand/paint_mix.h>
#include <argand/paint_view.h>
#include <argand/scene.h>
#include <argand/scene_graph.h>
#include <argand/scene_simulation.h>
#include <argand/scene_spatial.h>
#include <argand/shade.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "glyph style line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

enum { COLUMNS = 30, ROWS = 10, CELLS = COLUMNS * ROWS, STYLES = ARGAND_GLYPHS_SHAPES_SEXTANTS + 1 };
static const ArgandCellSize size = {COLUMNS, ROWS};

typedef struct Cell { uint32_t scalar; ArgandCellStyle style; } Cell;

static uint32_t scalar_of(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (!g.count) return 32;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}

static void cells_of(const ArgandFrame *frame, Cell out[CELLS])
{
    memset(out, 0, CELLS * sizeof *out);
    for (int y = 0; y < ROWS; ++y)
        for (int x = 0; x < COLUMNS; ++x) {
            ArgandCellView view;
            OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view));
            out[y * COLUMNS + x] = (Cell){scalar_of(view.glyph), view.style};
        }
}

static bool same(const Cell *a, const Cell *b)
{
    for (int i = 0; i < CELLS; ++i)
        if (a[i].scalar != b[i].scalar || memcmp(&a[i].style.foreground, &b[i].style.foreground, sizeof(ArgandRgba)) ||
            memcmp(&a[i].style.background, &b[i].style.background, sizeof(ArgandRgba))) return false;
    return true;
}

static bool wedge(uint32_t c) { return (c >= 0x1fb3c && c <= 0x1fb6f) || (c >= 0x25e2 && c <= 0x25e5) || c == 0x1fb9a || c == 0x1fb9b; }
static bool half(uint32_t c) { return c == 0x2580 || c == 0x2584; }
static bool side(uint32_t c) { return c == 0x258c || c == 0x2590; }
static bool quarter(uint32_t c) { return half(c) || side(c) || (c >= 0x2596 && c <= 0x259f); }
static bool sixth(uint32_t c) { return side(c) || (c >= 0x1fb00 && c <= 0x1fb3b); }
static bool eighth(uint32_t c) { return quarter(c) || (c >= 0x1cd00 && c <= 0x1cde5) || (c >= 0x1fb82 && c <= 0x1fb8b) || (c >= 0x2581 && c <= 0x2588) || c == 0x1fbe6 || c == 0x1fbe7 ||
                                         (c >= 0x1cea0 && c <= 0x1ceab); }
static bool dots(uint32_t c) { return c >= 0x2800 && c <= 0x28ff; }

/* Whether a style can draw a character: a blank and a full cell belong to all of them, the half blocks to every block style (cell_fit.h). */
static bool belongs(ArgandGlyphStyle style, uint32_t c)
{
    if (c == 32 || c == 0x2588) return true;
    switch (style) {
    case ARGAND_GLYPHS_CELL: return false;
    case ARGAND_GLYPHS_HALF_BLOCK: return half(c);
    case ARGAND_GLYPHS_QUADRANT: return quarter(c);
    case ARGAND_GLYPHS_SEXTANT: return half(c) || sixth(c);
    case ARGAND_GLYPHS_OCTANT: return eighth(c);
    case ARGAND_GLYPHS_WEDGE: return wedge(c) || half(c) || side(c) || (c >= 0x2581 && c <= 0x258f);
    case ARGAND_GLYPHS_BRAILLE: return dots(c);
    case ARGAND_GLYPHS_FINEST: return quarter(c) || sixth(c) || eighth(c) || wedge(c);
    case ARGAND_GLYPHS_SHAPES: return dots(c) || eighth(c) || wedge(c) || (c >= 0x2581 && c <= 0x258f);
    case ARGAND_GLYPHS_GLOW: return dots(c);
    case ARGAND_GLYPHS_SHADES: return dots(c) || eighth(c) || wedge(c) || (c >= 0x2581 && c <= 0x258f) || (c >= 0x2591 && c <= 0x2593);
    case ARGAND_GLYPHS_SHAPES_SEXTANTS: return dots(c) || eighth(c) || sixth(c) || wedge(c) || (c >= 0x2581 && c <= 0x258f);
    default: return true;
    }
}

/* A picture as a document, and the style its own sampling is, if it is one. `letters`: it also has characters of its own, a card's text or the twinkling points of a stage, which stay. */
static const struct Picture { const char *name, *json; ArgandGlyphStyle own; bool letters; } pictures[] = {
    {"plot", "{\"op\":\"plot\",\"id\":\"v\",\"parent\":\"page\",\"kind\":\"pie\",\"sampling\":\"half-block\",\"sampleColors\":true,\"foreground\":\"#59b8b0\","
             "\"data\":[{\"x\":0,\"y\":3,\"color\":\"#e58492\"},{\"x\":1,\"y\":5,\"color\":\"#71c2bc\"},{\"x\":2,\"y\":2,\"color\":\"#d9c08a\"}]}", ARGAND_GLYPHS_HALF_BLOCK, false},
    {"line", "{\"op\":\"plot\",\"id\":\"v\",\"parent\":\"page\",\"kind\":\"line\",\"sampling\":\"braille\",\"foreground\":\"#59b8b0\",\"autoX\":true,\"autoY\":true,"
             "\"data\":[{\"x\":0,\"y\":3},{\"x\":1,\"y\":5},{\"x\":2,\"y\":2},{\"x\":3,\"y\":7}]}", ARGAND_GLYPHS_BRAILLE, false},
    {"digits", "{\"op\":\"digits\",\"id\":\"v\",\"parent\":\"page\",\"value\":2083,\"face\":\"segments\",\"sampling\":\"braille\",\"stroke\":1,\"foreground\":\"#af88bb\"}", ARGAND_GLYPHS_BRAILLE, false},
    {"model-view", "[{\"op\":\"mesh\",\"id\":\"m\",\"obj\":\"v 0 1 0\\nv 1 0 1\\nv 1 0 -1\\nv -1 0 0\\nf 1 2 3\\nf 1 3 4\\nf 1 4 2\\nf 2 4 3\\n\"},"
                   "{\"op\":\"model-view\",\"id\":\"v\",\"parent\":\"page\",\"mesh\":\"m\",\"elevation\":0.32,\"azimuth\":0.6,\"distance\":3,\"fieldOfView\":0.9,"
                   "\"tint\":\"#69a9a5\",\"background\":\"#101319\",\"sample\":{\"mode\":\"half-block\",\"average\":\"linear\"}}]", ARGAND_GLYPHS_HALF_BLOCK, false},
    {"backdrop stage", "{\"op\":\"backdrop\",\"id\":\"v\",\"parent\":\"page\",\"stage\":\"plasma\",\"view\":{\"background\":\"#0c0d16\"}}", ARGAND_GLYPHS_AS_DRAWN, true},
    {"backdrop sky", "{\"op\":\"backdrop\",\"id\":\"v\",\"parent\":\"page\",\"layers\":[{\"kind\":\"field\",\"field\":{\"sky\":\"haze\",\"skyOptions\":{\"background\":\"#0c0d16\","
                     "\"hazeDepth\":0.55,\"hazeEnergy\":0.9,\"hazeTurnSeconds\":120}}},{\"kind\":\"stars\",\"stars\":{\"sky\":\"source\",\"skyOptions\":{\"density\":9}}}],"
                     "\"view\":{\"background\":\"#0c0d16\"}}", ARGAND_GLYPHS_AS_DRAWN, true},
    {"window background", "{\"op\":\"shade\",\"id\":\"v\",\"parent\":\"page\",\"background\":\"aurora\",\"backgroundOptions\":{\"sampling\":\"braille\",\"starDensity\":0,"
                          "\"palette\":{\"colors\":[\"#647795\",\"#af88bb\",\"#69a9a5\",\"#b89477\",\"#7f73ad\"],\"background\":\"#101319\",\"ink\":\"#dfd8cc\"}}}", ARGAND_GLYPHS_BRAILLE, false},
    {"layer view", "{\"op\":\"layer-view\",\"id\":\"v\",\"parent\":\"page\",\"raster\":{\"sampling\":\"hybrid\"},\"background\":\"#101319\","
                   "\"draws\":[{\"surfaceField\":\"silk-tide\",\"surfaceFieldOptions\":{\"x\":20,\"y\":6,\"continuous\":true}}]}", ARGAND_GLYPHS_AS_DRAWN, false},
    {"simulation", "{\"op\":\"simulation-view\",\"id\":\"v\",\"parent\":\"page\",\"preferred\":{\"columns\":30,\"rows\":10},\"background\":\"#101319\",\"sampling\":\"braille\",\"meshSampling\":\"hybrid\","
                   "\"camera\":{\"position\":[0,8,8],\"pitch\":-45,\"roll\":12,\"span\":12,\"orthographic\":true},"
                   "\"triangles\":[{\"a\":[-4,0,-3],\"b\":[-4,0,3],\"c\":[4,0,-3],\"color\":\"#466675\",\"alpha\":1,\"surface\":1},"
                   "{\"a\":[4,0,-3],\"b\":[-4,0,3],\"c\":[4,0,3],\"color\":\"#9a8c73\",\"alpha\":1,\"surface\":1}],\"surfaces\":[{\"id\":1}]}", ARGAND_GLYPHS_AS_DRAWN, false},
    {"graph", "{\"op\":\"graph-scene\",\"id\":\"v\",\"parent\":\"page\",\"nodes\":[{\"id\":1,\"pinned\":true,\"position\":[-30,20,0],\"from\":[-30,20,0],\"card\":{\"minColumns\":4,\"maxColumns\":6,\"rows\":[{\"text\":\"one\",\"color\":\"#59b8b0\"}]}},"
              "{\"id\":2,\"pinned\":true,\"position\":[30,-20,0],\"from\":[30,-20,0],\"card\":{\"minColumns\":4,\"maxColumns\":6,\"rows\":[{\"text\":\"two\",\"color\":\"#59b8b0\"}]}}],"
              "\"edges\":[{\"source\":1,\"target\":2,\"color\":\"#59b8b0\",\"opacity\":0.9}],\"fixed\":true,\"background\":\"#0a1921\",\"raster\":{\"sampling\":\"hybrid\"},\"edgeTag\":{\"owner\":1073741824,\"role\":\"detail\",\"priority\":2,\"sampling\":\"braille\"}}", ARGAND_GLYPHS_AS_DRAWN, true},
};

static ArgandByteView written(uint32_t c, char out[4])
{
    if (c < 0x80) { out[0] = (char)c; return (ArgandByteView){out, 1}; }
    if (c < 0x10000) { out[0] = (char)(0xe0 | (c >> 12)); out[1] = (char)(0x80 | ((c >> 6) & 63)); out[2] = (char)(0x80 | (c & 63)); return (ArgandByteView){out, 3}; }
    out[0] = (char)(0xf0 | (c >> 18)); out[1] = (char)(0x80 | ((c >> 12) & 63)); out[2] = (char)(0x80 | ((c >> 6) & 63)); out[3] = (char)(0x80 | (c & 63));
    return (ArgandByteView){out, 4};
}

/* A picture in a message: + is a cell of another colour than the first. */
static void show(const Cell *cells)
{
    for (int i = 0; i < CELLS; ++i) {
        char glyph[4];
        const ArgandRgba ground = cells[i].style.background, first = cells[0].style.background;
        const bool other = ground.red != first.red || ground.green != first.green || ground.blue != first.blue;
        const ArgandByteView text = written(cells[i].scalar == 32 && other ? '+' : cells[i].scalar, glyph);
        fprintf(stderr, "%.*s%s", (int)text.count, text.data, (i + 1) % COLUMNS ? "" : "|\n");
    }
}

static ArgandScene *scene_of(const char *json)
{
    ArgandScene *scene = NULL;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_spatial(scene));
    OK(argand_scene_register_graph(scene));
    OK(argand_scene_register_simulation(scene));
    static const char page[] = "{\"op\":\"panel\",\"id\":\"page\",\"fill\":\"#101319\"}";
    OK(argand_scene_command(scene, (ArgandByteView){page, strlen(page)}));
    if (argand_scene_command(scene, (ArgandByteView){json, strlen(json)}) != ARGAND_RESULT_OK) {
        fprintf(stderr, "%s\n%s\n", argand_scene_error(scene), json);
        exit(EXIT_FAILURE);
    }
    OK(argand_scene_advance(scene, 2000000, ARGAND_MOTION_FULL));
    return scene;
}

static void render(ArgandScene *scene, Cell out[CELLS])
{
    const ArgandFrame *frame = NULL;
    OK(argand_scene_render(scene, size, &frame));
    cells_of(frame, out);
}

static void every_picture(void)
{
    static Cell drawn[CELLS], now[CELLS], styled[STYLES][CELLS];
    for (size_t p = 0; p < sizeof pictures / sizeof *pictures; ++p) {
        ArgandScene *scene = scene_of(pictures[p].json);
        ArgandTree *tree = argand_scene_tree(scene);
        CHECK(argand_tree_glyph_style(tree) == ARGAND_GLYPHS_AS_DRAWN);
        render(scene, drawn);
        for (int s = 1; s < STYLES; ++s) {
            OK(argand_tree_set_glyph_style(tree, (ArgandGlyphStyle)s));
            CHECK(argand_tree_glyph_style(tree) == (ArgandGlyphStyle)s);
            render(scene, styled[s]);
            int shaped = 0;
            for (int i = 0; i < CELLS; ++i) {
                const uint32_t c = styled[s][i].scalar;
                shaped += c != 32 && c != 0x2588;
                if (!belongs((ArgandGlyphStyle)s, c) && !(pictures[p].letters && c == drawn[i].scalar)) {
                    fprintf(stderr, "%s in %s: U+%04X at %d,%d\n", pictures[p].name, argand_glyph_style_name((ArgandGlyphStyle)s), (unsigned)c, i % COLUMNS, i / COLUMNS);
                    exit(EXIT_FAILURE);
                }
            }
            /* The finer styles have edges to show in every one of these pictures; SHAPES calls a slope too gentle to be seen
             * within a cell one color. */
            const bool gentle = (s == ARGAND_GLYPHS_SHAPES || s == ARGAND_GLYPHS_SHADES || s == ARGAND_GLYPHS_SHAPES_SEXTANTS) && !strcmp(pictures[p].name, "window background");
            if (s != ARGAND_GLYPHS_CELL && !shaped && !gentle) fprintf(stderr, "%s has no shapes in %s\n", pictures[p].name, argand_glyph_style_name((ArgandGlyphStyle)s));
            CHECK(s == ARGAND_GLYPHS_CELL || shaped || gentle);
            const bool equal = same(styled[s], drawn);
            if (equal != ((ArgandGlyphStyle)s == pictures[p].own)) {
                fprintf(stderr, "%s in %s: %s\n", pictures[p].name, argand_glyph_style_name((ArgandGlyphStyle)s), equal ? "as drawn" : "not as drawn");
                show(drawn);
                show(styled[s]);
            }
            CHECK(equal == ((ArgandGlyphStyle)s == pictures[p].own));
            /* Where every edge is level or upright the wedges and the finest come to the same: both have the eighths. */
            int angled = 0;
            for (int i = 0; i < CELLS; ++i) angled += wedge(styled[s][i].scalar);
            for (int other = 1; other < s; ++other) {
                if (!same(styled[s], styled[other]) || (gentle && !shaped)) continue;
                /* The shades and the sextants are SHAPES where no cell needs them. */
                if ((s == ARGAND_GLYPHS_SHADES || s == ARGAND_GLYPHS_SHAPES_SEXTANTS) && (other == ARGAND_GLYPHS_SHAPES || other == ARGAND_GLYPHS_SHADES)) continue;
                /* And SHAPES are octants where every edge is one of theirs. */
                if ((s == ARGAND_GLYPHS_SHAPES || s == ARGAND_GLYPHS_SHADES || s == ARGAND_GLYPHS_SHAPES_SEXTANTS) && other == ARGAND_GLYPHS_OCTANT && !angled) continue;
                if (s != ARGAND_GLYPHS_FINEST || other != ARGAND_GLYPHS_WEDGE || angled)
                    fprintf(stderr, "%s: %s as %s\n", pictures[p].name, argand_glyph_style_name((ArgandGlyphStyle)s), argand_glyph_style_name((ArgandGlyphStyle)other));
                CHECK(s == ARGAND_GLYPHS_FINEST && other == ARGAND_GLYPHS_WEDGE && !angled);
            }
        }
        /* The same cells again without a style, and again in one after the tree has been made anew. */
        OK(argand_tree_set_glyph_style(tree, ARGAND_GLYPHS_AS_DRAWN));
        render(scene, now);
        CHECK(same(now, drawn));
        argand_scene_destroy(scene);
    }
}

/* A style is the host's choice: a snapshot does not hold it and a restore keeps it. */
static void restored(void)
{
    static Cell before[CELLS], after[CELLS];
    ArgandScene *scene = scene_of(pictures[0].json);
    OK(argand_tree_set_glyph_style(argand_scene_tree(scene), ARGAND_GLYPHS_SEXTANT));
    render(scene, before);
    ArgandJsonWriter *writer = NULL;
    OK(argand_json_writer_create(NULL, 1 << 20, &writer));
    OK(argand_scene_snapshot(scene, writer));
    const ArgandByteView text = argand_json_writer_view(writer);
    CHECK(!strstr(text.data, "sextant"));
    OK(argand_scene_restore(scene, text));
    CHECK(argand_tree_glyph_style(argand_scene_tree(scene)) == ARGAND_GLYPHS_SEXTANT);
    render(scene, after);
    CHECK(same(before, after));
    argand_json_writer_destroy(writer);

    /* So does a scene that starts over, with the colors the tree is shown through. */
    ArgandPagePalette velvet, tidal;
    OK(argand_page_palette_get(0, &velvet));
    OK(argand_page_palette_get(1, &tidal));
    ArgandColorMap *map = NULL;
    OK(argand_color_map_story(NULL, &velvet, &tidal, &map));
    OK(argand_tree_set_color_map(argand_scene_tree(scene), map));
    render(scene, before);
    char again[1024];
    const int length = snprintf(again, sizeof again, "[{\"op\":\"reset\"},{\"op\":\"panel\",\"id\":\"page\",\"fill\":\"#101319\"},%s]", pictures[0].json);
    CHECK(length > 0 && (size_t)length < sizeof again);
    OK(argand_scene_command(scene, (ArgandByteView){again, (size_t)length}));
    OK(argand_scene_advance(scene, 2000000, ARGAND_MOTION_FULL));
    CHECK(argand_tree_glyph_style(argand_scene_tree(scene)) == ARGAND_GLYPHS_SEXTANT);
    render(scene, after);
    CHECK(same(before, after));
    argand_scene_destroy(scene);
    argand_color_map_destroy(map);
}

/* ---- what is drawn over a picture ---- */

static const ArgandRgba light = {240, 240, 240, 255}, dark = {20, 20, 20, 255}, red = {200, 0, 0, 255};

/* A diagonal edge, so a finer style finds shapes. */
static ArgandResult edge(void *context, const ArgandSubcellQuery *query, ArgandRgba *color, double *level)
{
    (void)context;
    const bool on = query->position.y * 2 > query->position.x;
    *color = on ? light : dark;
    *level = on;
    return ARGAND_RESULT_OK;
}

typedef struct Over { ArgandGlyphStyle seen; ArgandResult set; bool fill; ArgandTree *tree; } Over;

/* A character over every cell, or a fill that keeps the ink that shades. */
static ArgandResult over(void *user, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Over *v = user;
    v->seen = argand_paint_glyph_style(paint);
    v->set = argand_tree_set_glyph_style(v->tree, ARGAND_GLYPHS_CELL);
    const ArgandMixOptions options = {.ink = ARGAND_MIX_INK_TINTED, .erase = ARGAND_MIX_ERASE_TEXT};
    if (v->fill) return argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, assigned}, red, .5, &options);
    ArgandResult result = ARGAND_RESULT_OK;
    for (int i = 0; i < CELLS && result == ARGAND_RESULT_OK; ++i)
        result = argand_paint_mix_glyph(paint, (ArgandCellPoint){i % COLUMNS, i / COLUMNS}, (ArgandByteView){"o", 1}, red, .5, NULL);
    return result;
}

static int apart(ArgandRgba a, ArgandRgba b)
{
    const int r = abs(a.red - b.red), g = abs(a.green - b.green), c = abs(a.blue - b.blue);
    return r > g ? (r > c ? r : c) : g > c ? g : c;
}

static void over_a_picture(void)
{
    static Cell bare[CELLS], written_over[CELLS], filled[CELLS];
    static const ArgandMixRules shapes = {.flatten = ARGAND_FLATTEN_SHAPES};
    ArgandTree *tree = NULL;
    OK(argand_tree_create(NULL, &tree));
    ArgandNodeId node;
    const ArgandShadeViewOptions options = {.subcells = {.layout = ARGAND_SUBCELL_UPPER_LOWER, .sample = edge, .ink = light, .paper = dark}, .region = {{0, 0}, size}, .preferred = size};
    OK(argand_shade_view_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){0}, &options, &node));
    for (int s = 0; s < STYLES; ++s) {
        OK(argand_tree_set_glyph_style(tree, (ArgandGlyphStyle)s));
        OK(argand_tree_set_paint_hook(tree, node, NULL));
        OK(argand_tree_publish(tree, size));
        cells_of(argand_tree_frame(tree), bare);
        for (int fill = 0; fill < 2; ++fill) {
            Over v = {.seen = (ArgandGlyphStyle)-1, .fill = fill, .tree = tree};
            const ArgandPaintHook hook = {.after = over, .user = &v};
            OK(argand_tree_set_paint_hook(tree, node, &hook));
            OK(argand_tree_publish(tree, size));
            cells_of(argand_tree_frame(tree), fill ? filled : written_over);
            CHECK(v.seen == (ArgandGlyphStyle)s);
            CHECK(v.set == ARGAND_RESULT_WRONG_PHASE && argand_tree_glyph_style(tree) == (ArgandGlyphStyle)s);
        }
        int shaped = 0;
        for (int i = 0; i < CELLS; ++i) {
            char glyph[4];
            const uint32_t c = bare[i].scalar;
            const ArgandByteView text = written(c, glyph);
            /* A character stands on the one color its cell read as: the ink by the share of the cell it fills (mix.c holds
             * the shares to the characters' areas). */
            const ArgandRgba ground = argand_glyph_flatten(text, bare[i].style, &shapes);
            if (written_over[i].scalar != 'o' || apart(written_over[i].style.background, ground) > 1) {
                const ArgandRgba got = written_over[i].style.background;
                fprintf(stderr, "%s: over U+%04X at %d: %d %d %d, not %d %d %d\n", argand_glyph_style_name((ArgandGlyphStyle)s), (unsigned)c, i, got.red, got.green, got.blue,
                        ground.red, ground.green, ground.blue);
                exit(EXIT_FAILURE);
            }
            /* A fill keeps every shape of the picture, and its ink takes the color as the ground does. */
            const bool shade = c != 32 && c != 0x2588;
            shaped += shade;
            if (!shade) continue;
            CHECK(filled[i].scalar == c);
            CHECK(apart(filled[i].style.background, argand_rgba_mix(bare[i].style.background, red, .5, NULL)) <= 1);
            CHECK(apart(filled[i].style.foreground, argand_rgba_mix(bare[i].style.foreground, red, .5, NULL)) <= 1);
        }
        CHECK(s == ARGAND_GLYPHS_CELL || shaped > 4);
    }
    argand_tree_destroy(tree);
}

/* The style of one raster, under a tree or without one. */
static void one_raster(void)
{
    ArgandLayerRaster *raster = NULL;
    ArgandLayerRasterOptions options = {.cells = {2, 1}, .sampling = ARGAND_SAMPLE_BRAILLE, .glyphs = (ArgandGlyphStyle)STYLES};
    CHECK(argand_layer_raster_create(NULL, &options, &raster) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.glyphs = (ArgandGlyphStyle)-1;
    CHECK(argand_layer_raster_create(NULL, &options, &raster) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.glyphs = ARGAND_GLYPHS_QUADRANT;
    OK(argand_layer_raster_create(NULL, &options, &raster));
    OK(argand_layer_raster_clear(raster, (ArgandRgba){0, 0, 0, 255}));
    ArgandSampledCell cell;
    OK(argand_layer_raster_cell(raster, (ArgandCellPoint){0, 0}, &cell));
    CHECK(belongs(ARGAND_GLYPHS_QUADRANT, scalar_of((ArgandByteView){cell.glyph, cell.glyph_size})));
    argand_layer_raster_destroy(raster);
}

static void names(void)
{
    static const ArgandSamplingMode modes[STYLES] = {ARGAND_SAMPLE_HYBRID, ARGAND_SAMPLE_CELL, ARGAND_SAMPLE_HALF_BLOCK, ARGAND_SAMPLE_QUADRANT, ARGAND_SAMPLE_SEXTANT, ARGAND_SAMPLE_OCTANT,
                                                     ARGAND_SAMPLE_WEDGE, ARGAND_SAMPLE_BRAILLE, ARGAND_SAMPLE_FINEST, ARGAND_SAMPLE_SHAPES, ARGAND_SAMPLE_GLOW, ARGAND_SAMPLE_SHADES, ARGAND_SAMPLE_SHAPES_SEXTANTS};
    static const ArgandSubcellLayout layouts[STYLES] = {ARGAND_SUBCELL_LEFT_RIGHT, ARGAND_SUBCELL_CELL, ARGAND_SUBCELL_UPPER_LOWER, ARGAND_SUBCELL_QUADRANTS, ARGAND_SUBCELL_SEXTANTS,
                                                        ARGAND_SUBCELL_OCTANTS, ARGAND_SUBCELL_WEDGES, ARGAND_SUBCELL_BRAILLE, ARGAND_SUBCELL_FINEST, ARGAND_SUBCELL_SHAPES, ARGAND_SUBCELL_GLOW, ARGAND_SUBCELL_SHADES,
                                                        ARGAND_SUBCELL_SHAPES_SEXTANTS};
    for (int s = 0; s < STYLES; ++s) {
        ArgandGlyphStyle back = (ArgandGlyphStyle)-1;
        CHECK(argand_glyph_style_name((ArgandGlyphStyle)s));
        OK(argand_glyph_style_parse(argand_glyph_style_name((ArgandGlyphStyle)s), &back));
        CHECK(back == (ArgandGlyphStyle)s);
        CHECK(argand_glyph_style_sampling((ArgandGlyphStyle)s, ARGAND_SAMPLE_HYBRID) == modes[s]);
        CHECK(argand_glyph_style_layout((ArgandGlyphStyle)s, ARGAND_SUBCELL_LEFT_RIGHT) == layouts[s]);
        /* The name of a style is the name of its sampling mode. */
        ArgandSamplingMode mode;
        if (s) { OK(argand_sampling_mode_parse(argand_glyph_style_name((ArgandGlyphStyle)s), &mode)); CHECK(mode == modes[s]); }
    }
    ArgandGlyphStyle kept = ARGAND_GLYPHS_WEDGE;
    CHECK(argand_glyph_style_parse("sextants", &kept) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY && kept == ARGAND_GLYPHS_WEDGE);
    CHECK(argand_glyph_style_parse(NULL, &kept) == ARGAND_RESULT_INVALID_ARGUMENT && argand_glyph_style_parse("cell", NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!argand_glyph_style_name((ArgandGlyphStyle)STYLES) && !argand_glyph_style_name((ArgandGlyphStyle)-1));
    CHECK(argand_glyph_style_sampling((ArgandGlyphStyle)STYLES, ARGAND_SAMPLE_BRAILLE) == ARGAND_SAMPLE_BRAILLE);
    CHECK(argand_glyph_style_layout((ArgandGlyphStyle)-1, ARGAND_SUBCELL_BRAILLE) == ARGAND_SUBCELL_BRAILLE);
    CHECK(argand_paint_glyph_style(NULL) == ARGAND_GLYPHS_AS_DRAWN && argand_tree_glyph_style(NULL) == ARGAND_GLYPHS_AS_DRAWN);
}

static void refused(void)
{
    ArgandTree *tree = NULL;
    OK(argand_tree_create(NULL, &tree));
    CHECK(argand_tree_set_glyph_style(NULL, ARGAND_GLYPHS_CELL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_set_glyph_style(tree, (ArgandGlyphStyle)STYLES) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_set_glyph_style(tree, (ArgandGlyphStyle)-1) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_glyph_style(tree) == ARGAND_GLYPHS_AS_DRAWN);
    argand_tree_destroy(tree);
}

int main(void)
{
    names();
    refused();
    one_raster();
    every_picture();
    restored();
    over_a_picture();
    return EXIT_SUCCESS;
}
