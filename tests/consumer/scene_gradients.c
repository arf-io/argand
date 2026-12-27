/* gradient-fill, gradient-text and glass-panel in a scene draw what the C calls draw; the gradients pack
 * has every target and shape in it. */
#include <argand/color_reduction.h>
#include <argand/glass.h>
#include <argand/layout.h>
#include <argand/gradient_fill.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *about = "";
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene gradients line %d %s: %s\n", __LINE__, about, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {24, 6};

static ArgandScene *made(const char *json)
{
    ArgandScene *scene;
    CHECK(!argand_scene_create(NULL, NULL, &scene) && !argand_scene_register_stock(scene));
    if (argand_scene_command(scene, (ArgandByteView){json, strlen(json)})) fprintf(stderr, "%s\n", argand_scene_error(scene));
    CHECK(!argand_scene_error(scene)[0]);
    return scene;
}

static void refuses(const char *json)
{
    ArgandScene *scene;
    about = json;
    CHECK(!argand_scene_create(NULL, NULL, &scene) && !argand_scene_register_stock(scene));
    CHECK(argand_scene_command(scene, (ArgandByteView){json, strlen(json)}) && argand_scene_error(scene)[0]);
    argand_scene_destroy(scene);
    about = "";
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

static void same_frames(const ArgandFrame *a, const ArgandFrame *b)
{
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView p, q;
            CHECK(!argand_frame_cell(a, (ArgandCellPoint){x, y}, &p) && !argand_frame_cell(b, (ArgandCellPoint){x, y}, &q));
            CHECK(p.glyph.count == q.glyph.count && (!p.glyph.count || !memcmp(p.glyph.data, q.glyph.data, p.glyph.count)));
            CHECK(same(p.style.background, q.style.background) && (!p.glyph.count || same(p.style.foreground, q.style.foreground)));
        }
}

static const ArgandFrame *drawn(ArgandScene *scene)
{
    const ArgandFrame *frame;
    CHECK(!argand_scene_advance(scene, 0, ARGAND_MOTION_FULL) && !argand_scene_render(scene, size, &frame));
    return frame;
}

static ArgandGradientStop stop(double at, ArgandRgba color) { return (ArgandGradientStop){.position = at, .color = argand_color_from_rgba(color)}; }

static void fill_op(void)
{
    ArgandScene *scene = made("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#ff0000\"},{\"position\":1,\"color\":\"#0000ff\"}],"
                              "\"shape\":\"radial\",\"from\":[12,3],\"to\":[24,3],\"target\":\"cell\",\"glyphs\":[\"wedges\",\"sextants\"]}");
    const ArgandFrame *from_scene = drawn(scene);
    const ArgandGradientStop stops[] = {stop(0, (ArgandRgba){255, 0, 0, 255}), stop(1, (ArgandRgba){0, 0, 255, 255})};
    const ArgandGradientFill fill = {.gradient = {.stops = stops, .count = 2}, .shape = ARGAND_GRADIENT_RADIAL, .from = {12, 3}, .to = {24, 3},
                                     .target = ARGAND_GRADIENT_CELL, .glyphs = ARGAND_GLYPH_SET_WEDGES | ARGAND_GLYPH_SET_SEXTANTS};
    ArgandTree *tree;
    ArgandNodeId node;
    const ArgandFrame *from_c;
    CHECK(!argand_tree_create(NULL, &tree) && !argand_gradient_fill_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){0}, &fill, &node));
    CHECK(!argand_tree_tick(tree, 0, ARGAND_MOTION_FULL) && !argand_tree_publish(tree, size) && (from_c = argand_tree_frame(tree)));
    same_frames(from_scene, from_c);
    /* Set again: another picture. Refused: the one before stays. */
    ArgandGradientFill other = fill;
    other.shape = ARGAND_GRADIENT_CONIC;
    CHECK(!argand_gradient_fill_set(tree, node, &other) && !argand_tree_tick(tree, 0, ARGAND_MOTION_FULL) && !argand_tree_publish(tree, size) && (from_c = argand_tree_frame(tree)));
    ArgandCellView a, b;
    CHECK(!argand_frame_cell(from_c, (ArgandCellPoint){0, 0}, &a) && !argand_frame_cell(from_scene, (ArgandCellPoint){0, 0}, &b) && !same(a.style.background, b.style.background));
    other.gradient.count = 0;
    CHECK(argand_gradient_fill_set(tree, node, &other) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_gradient_fill_set(tree, (ArgandNodeId){0}, &fill) != ARGAND_RESULT_OK);
    argand_tree_destroy(tree);
    argand_scene_destroy(scene);
}

/* A direction of hue without a space sweeps through oklch; without a direction a space unsaid is oklab, and one said stays. */
static void hues(void)
{
    static const char *const how[] = {"\"hue\":\"longer\"", "\"hue\":\"longer\",\"space\":\"oklch\"", "\"hue\":\"longer\",\"space\":\"oklab\"",
                                      "\"gamut\":\"reduce-chroma\"", "\"space\":\"oklab\""};
    ArgandScene *scenes[5];
    const ArgandFrame *frames[5];
    for (int i = 0; i < 5; ++i) {
        char json[400];
        snprintf(json, sizeof json, "{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#ff0000\"},{\"position\":1,\"color\":\"#0000ff\"}],"
                 "\"interpolation\":{%s}}", how[i]);
        scenes[i] = made(json);
        frames[i] = drawn(scenes[i]);
    }
    same_frames(frames[0], frames[1]);
    same_frames(frames[2], frames[3]);
    same_frames(frames[2], frames[4]);
    ArgandCellView a, b;
    CHECK(!argand_frame_cell(frames[0], (ArgandCellPoint){12, 0}, &a) && !argand_frame_cell(frames[2], (ArgandCellPoint){12, 0}, &b) && !same(a.style.background, b.style.background));
    for (int i = 0; i < 5; ++i) argand_scene_destroy(scenes[i]);
}

static void text_op(void)
{
    ArgandScene *scene = made("{\"op\":\"gradient-text\",\"id\":\"t\",\"text\":\"Poof, colors\",\"stops\":[{\"color\":\"#ff0000\"},{\"position\":1,\"color\":\"#0000ff\"}],"
                              "\"under\":{\"stops\":[{\"color\":\"#000000\"},{\"position\":1,\"color\":\"#ffffff\"}]}}");
    const ArgandFrame *frame = drawn(scene);
    ArgandCellView first, last;
    CHECK(!argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &first) && !argand_frame_cell(frame, (ArgandCellPoint){11, 0}, &last));
    CHECK(first.glyph.count == 1 && first.glyph.data[0] == 'P' && last.glyph.data[0] == 's');
    CHECK(first.style.foreground.red > first.style.foreground.blue && last.style.foreground.blue > last.style.foreground.red);
    CHECK(first.style.background.red < last.style.background.red);
    argand_scene_destroy(scene);
}

/* A depth by name is a palette of the fill's own, whatever the terminal shows. */
static void depths(void)
{
    static const struct { const char *name; ArgandColorDepth depth; const char *palette; } named[] = {
        {"truecolor", ARGAND_DEPTH_TRUECOLOR, NULL}, {"xterm256", ARGAND_DEPTH_PALETTE, "xterm256"}, {"ansi16", ARGAND_DEPTH_PALETTE, "ansi16"}, {"mono", ARGAND_DEPTH_MONO, NULL}};
    const ArgandGradientStop stops[] = {stop(0, (ArgandRgba){20, 30, 60, 255}), stop(1, (ArgandRgba){250, 220, 160, 255})};
    for (size_t i = 0; i < sizeof named / sizeof *named; ++i) {
        about = named[i].name;
        char json[320];
        CHECK(snprintf(json, sizeof json, "{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#141e3c\"},{\"position\":1,\"color\":\"#fadca0\"}],"
                       "\"target\":\"cell\",\"depth\":\"%s\"}", named[i].name) < (int)sizeof json);
        ArgandScene *scene = made(json);
        const ArgandFrame *from_scene = drawn(scene), *from_c;
        ArgandColorReduction palette = {.count = 0};
        CHECK(!named[i].palette || !argand_color_reduction(named[i].palette, &palette));
        const ArgandTerminalColors shows = {.depth = named[i].depth, .palette = {palette.count ? palette.colors : NULL, palette.count}};
        const ArgandGradientFill fill = {.gradient = {.stops = stops, .count = 2}, .target = ARGAND_GRADIENT_CELL, .terminal = &shows};
        ArgandTree *tree;
        ArgandNodeId node;
        CHECK(!argand_tree_create(NULL, &tree) && !argand_gradient_fill_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){0}, &fill, &node));
        CHECK(!argand_tree_tick(tree, 0, ARGAND_MOTION_FULL) && !argand_tree_publish(tree, size) && (from_c = argand_tree_frame(tree)));
        same_frames(from_scene, from_c);
        argand_tree_destroy(tree);
        argand_scene_destroy(scene);
    }
    about = "";
}

/* Either number of a point can be an expression, so a gradient travels with the scene's clock. */
static void moves(void)
{
    ArgandScene *moving = made("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#141e3c\"},{\"position\":1,\"color\":\"#fadca0\"}],\"address\":\"repeat\","
                               "\"from\":[{\"expression\":{\"wave\":{\"shape\":\"saw\",\"periodUs\":4000000,\"min\":0,\"max\":12}}},0],"
                               "\"to\":[{\"expression\":{\"wave\":{\"shape\":\"saw\",\"periodUs\":4000000,\"min\":12,\"max\":24}}},2]}");
    ArgandScene *early = made("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#141e3c\"},{\"position\":1,\"color\":\"#fadca0\"}],\"address\":\"repeat\","
                              "\"from\":[0,0],\"to\":[12,2]}");
    ArgandScene *late = made("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#141e3c\"},{\"position\":1,\"color\":\"#fadca0\"}],\"address\":\"repeat\","
                             "\"from\":[3,0],\"to\":[15,2]}");
    same_frames(drawn(moving), drawn(early));
    const ArgandFrame *frame;
    CHECK(!argand_scene_advance(moving, 1000000, ARGAND_MOTION_FULL) && !argand_scene_render(moving, size, &frame));
    same_frames(frame, drawn(late));
    argand_scene_destroy(moving);
    argand_scene_destroy(early);
    argand_scene_destroy(late);
}

/* What the pack has in it, by name. That a scene takes its components is the pack check's to say (argand-stage --check-packs). */
static void pack(const char *path)
{
    FILE *file = fopen(path, "rb");
    CHECK(file && !fseek(file, 0, SEEK_END));
    const long length = ftell(file);
    CHECK(length > 0 && !fseek(file, 0, SEEK_SET));
    char *text = malloc((size_t)length + 1);
    CHECK(text && fread(text, 1, (size_t)length, file) == (size_t)length);
    fclose(file);
    text[length] = 0;
    CHECK(strstr(text, "\"gradient-fill\"") && strstr(text, "\"gradient-text\""));
    static const char *const wanted[] = {"\"background\"", "\"both\"", "\"cell\"", "\"radial\"", "\"conic\"", "\"diamond\""};
    for (size_t i = 0; i < sizeof wanted / sizeof *wanted; ++i) { about = wanted[i]; CHECK(strstr(text, wanted[i])); }
    about = "";
    free(text);
}

/* A pane of glass over a fill. */
#define UNDER "{\"op\":\"box\",\"id\":\"b\",\"kind\":\"stack\",\"item\":{\"growColumns\":true,\"growRows\":true}}"
#define PICTURE "{\"op\":\"gradient-fill\",\"id\":\"g\",\"parent\":\"b\",\"stops\":[{\"color\":\"#ff0000\"},{\"position\":1,\"color\":\"#0000ff\"}],\"shape\":\"diamond\",\"address\":\"reflect\",\"to\":[6,2],\"target\":\"cell\"}"

static ArgandScene *glazed(const char *glass)
{
    ArgandScene *scene = made(UNDER);
    CHECK(!argand_scene_command(scene, (ArgandByteView){PICTURE, sizeof PICTURE - 1}));
    if (argand_scene_command(scene, (ArgandByteView){glass, strlen(glass)})) fprintf(stderr, "%s\n", argand_scene_error(scene));
    CHECK(!argand_scene_error(scene)[0]);
    return scene;
}

static void glass_op(void)
{
    ArgandScene *scene = glazed("{\"op\":\"glass-panel\",\"id\":\"p\",\"parent\":\"b\",\"tint\":\"#00c08060\",\"frost\":1.5,\"refraction\":{\"x\":0.5,\"y\":-1},\"framed\":true,"
                                "\"border\":{\"foreground\":\"#ffffff\"},\"title\":{\"text\":\"GLASS\",\"style\":{\"foreground\":\"#ffff00\"}},\"padding\":{\"left\":1}}");
    const ArgandGradientStop stops[] = {stop(0, (ArgandRgba){255, 0, 0, 255}), stop(1, (ArgandRgba){0, 0, 255, 255})};
    const ArgandGradientFill fill = {.gradient = {.stops = stops, .count = 2, .address = ARGAND_PAINT_REFLECT}, .shape = ARGAND_GRADIENT_DIAMOND, .to = {6, 2}, .target = ARGAND_GRADIENT_CELL};
    ArgandGlassPanelOptions glass = {.panel = {.framed = true, .padding = {.left = 1}, .border = {.foreground = {255, 255, 255, 255}},
                                               .title = {.text = {"GLASS", 5}, .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .color = {.foreground = {255, 255, 0, 255}}, .tab_stop = 4}}},
                                     .glass = {.tint = {0, 0xC0, 0x80, 0x60}, .frost = 1.5, .refraction = {0.5, -1}}};
    ArgandTree *tree;
    ArgandNodeId root, node;
    const ArgandFrame *from_c, *plain, *from_scene = drawn(scene);
    const ArgandMountOptions mount = {0};
    CHECK(!argand_tree_create(NULL, &tree) && !argand_box_layout_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){0}, &(ArgandBoxLayout){.kind = ARGAND_BOX_LAYOUT_STACK, .fallback = {.grow_columns = true, .grow_rows = true}}, &root));
    CHECK(!argand_gradient_fill_mount(tree, root, mount, &fill, &node) && !argand_glass_panel_mount(tree, root, mount, &glass, &node));
    CHECK(!argand_tree_tick(tree, 0, ARGAND_MOTION_FULL) && !argand_tree_publish(tree, size) && (from_c = argand_tree_frame(tree)));
    same_frames(from_scene, from_c);

    /* Changed while it runs: the method by name, then back to the one of a document that names none. */
    ArgandScene *whole = glazed("{\"op\":\"glass-panel\",\"id\":\"p\",\"parent\":\"b\",\"tint\":\"#00c08060\",\"composite\":{\"method\":\"channels\"}}");
    ArgandScene *same_way = glazed("{\"op\":\"glass-panel\",\"id\":\"p\",\"parent\":\"b\",\"tint\":\"#00c08060\"}");
    ArgandScene *bare = glazed("{\"op\":\"glass-panel\",\"id\":\"p\",\"parent\":\"b\"}");
    ArgandScene *none = made(UNDER);
    CHECK(!argand_scene_command(none, (ArgandByteView){PICTURE, sizeof PICTURE - 1}));
    same_frames(drawn(bare), plain = drawn(none));   /* Clear glass is no glass. */
    ArgandCellView a, b;
    int kept = 0, chosen = 0;
    const ArgandFrame *channels = drawn(whole), *cells = drawn(same_way);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            CHECK(!argand_frame_cell(channels, (ArgandCellPoint){x, y}, &a) && !argand_frame_cell(plain, (ArgandCellPoint){x, y}, &b));
            kept += a.glyph.count == b.glyph.count && !memcmp(a.glyph.data, b.glyph.data, a.glyph.count);
            CHECK(!argand_frame_cell(cells, (ArgandCellPoint){x, y}, &b));
            chosen += !same(a.style.background, b.style.background) || !same(a.style.foreground, b.style.foreground);
        }
    /* One color over a cell mixes with each of its two: every character stays, and both methods agree. */
    CHECK(kept == (int)(size.columns * size.rows) && !chosen);
    /* Where each point has its own dice they do not: changed while it runs, it is what it would have been from the start. */
    static const char set_whole[] = "{\"op\":\"glass-panel\",\"id\":\"p\",\"parent\":\"b\",\"tint\":\"#00c08060\",\"composite\":{\"method\":\"channels\",\"blend\":\"dissolve\"}}";
    static const char set_cells[] = "{\"op\":\"glass-panel\",\"id\":\"p\",\"parent\":\"b\",\"tint\":\"#00c08060\",\"composite\":{\"method\":\"subcell\",\"blend\":\"dissolve\"}}";
    static const char set_stock[] = "{\"op\":\"glass-panel\",\"id\":\"p\",\"parent\":\"b\",\"tint\":\"#00c08060\",\"composite\":{\"blend\":\"dissolve\"}}";
    ArgandScene *again = glazed(set_whole), *dotted = glazed(set_cells), *left_out = glazed(set_stock);
    chosen = 0;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            CHECK(!argand_frame_cell(drawn(again), (ArgandCellPoint){x, y}, &a) && !argand_frame_cell(drawn(dotted), (ArgandCellPoint){x, y}, &b));
            chosen += a.glyph.count != b.glyph.count || (a.glyph.count && memcmp(a.glyph.data, b.glyph.data, a.glyph.count));
        }
    CHECK(chosen);
    same_frames(drawn(dotted), drawn(left_out));
    CHECK(!argand_scene_command(same_way, (ArgandByteView){set_whole, sizeof set_whole - 1}));
    same_frames(drawn(same_way), drawn(again));
    CHECK(!argand_scene_command(same_way, (ArgandByteView){set_cells, sizeof set_cells - 1}));
    same_frames(drawn(same_way), drawn(dotted));
    argand_scene_destroy(dotted);
    argand_scene_destroy(left_out);
    argand_scene_destroy(scene);
    argand_scene_destroy(whole);
    argand_scene_destroy(same_way);
    argand_scene_destroy(bare);
    argand_scene_destroy(none);
    argand_scene_destroy(again);
    argand_tree_destroy(tree);
    refuses("{\"op\":\"glass-panel\",\"id\":\"p\",\"frost\":-1}");
    refuses("{\"op\":\"glass-panel\",\"id\":\"p\",\"frost\":65}");
    refuses("{\"op\":\"glass-panel\",\"id\":\"p\",\"tint\":\"glassy\"}");
    refuses("{\"op\":\"glass-panel\",\"id\":\"p\",\"refraction\":{\"x\":1e12}}");
    refuses("{\"op\":\"glass-panel\",\"id\":\"p\",\"refraction\":[1,0]}");
    refuses("{\"op\":\"glass-panel\",\"id\":\"p\",\"composite\":{\"method\":\"channels\",\"glyphs\":[\"sextants\"]}}");
}

int main(int argc, char **argv)
{
    fill_op();
    hues();
    text_op();
    depths();
    moves();
    glass_op();
    refuses("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#ffffff\"}],\"from\":[1]}");
    refuses("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#ffffff\"}],\"depth\":\"mono\"}");
    refuses("{\"op\":\"gradient-fill\",\"id\":\"g\"}");
    refuses("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#ffffff\"}],\"composite\":{\"method\":\"subcell\"}}");
    refuses("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#ffffff\"}],\"target\":\"cell\",\"composite\":{\"glyphs\":[\"sextants\"]}}");
    refuses("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#ffffff\"}],\"target\":\"cell\",\"composite\":{\"method\":\"points\"}}");
    /* The method and its characters by name are the ones of the fill. */
    ArgandScene *own = made("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#ff0000\"},{\"position\":1,\"color\":\"#0000ff\"}],\"shape\":\"diamond\",\"target\":\"cell\",\"glyphs\":[\"sextants\"]}");
    ArgandScene *mixed = made("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#ff0000\"},{\"position\":1,\"color\":\"#0000ff\"}],\"shape\":\"diamond\",\"target\":\"cell\","
                              "\"composite\":{\"method\":\"subcell\",\"glyphs\":[\"sextants\"]}}");
    same_frames(drawn(own), drawn(mixed));
    argand_scene_destroy(own);
    argand_scene_destroy(mixed);
    refuses("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[]}");
    refuses("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#ffffff\"}],\"shape\":\"cube\"}");
    refuses("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"color\":\"#ffffff\"}],\"target\":\"everything\"}");
    refuses("{\"op\":\"gradient-fill\",\"id\":\"g\",\"stops\":[{\"position\":1,\"color\":\"#ffffff\"},{\"position\":0,\"color\":\"#000000\"}]}");
    refuses("{\"op\":\"gradient-text\",\"id\":\"t\",\"text\":\"a\"}");
    if (argc > 1) pack(argv[1]);
    puts(argc > 1 ? "gradients pack: every target and shape" : "scene_gradients: the three ops draw as their C calls, and refuse");
    return 0;
}
