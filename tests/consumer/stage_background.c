/* The stock stage backgrounds (<argand/stage_background.h>): every name
 * resolves to a valid record of its pattern kind; every background moves;
 * the stock plasma draws a pinned frame; the grid, seed, stars, novas and
 * impulses change frames; out-of-range records are refused and impulses are
 * copied; both formulas can be replaced in the layers; and the backdrop's
 * `stage` field with `stageOptions` draws the same frames as the C calls,
 * refusing an unknown name, options without a stage, a stage with a window
 * background and options out of range. */
#include <argand/backdrop.h>
#include <argand/scene.h>
#include <argand/scene_spatial.h>
#include <argand/stage_background.h>
#include <argand/surface.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellSize screen = {80, 24};
static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};

static uint32_t scalar_of(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (!g.count) return 32;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}

static uint32_t packed(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

/* FNV-1a over each cell's scalar, foreground and background as decimal
 * text "s f b\n", the order of an example's --dump. */
static uint64_t digest(const ArgandFrame *frame)
{
    uint64_t h = 1469598103934665603ull;
    const ArgandCellSize size = argand_frame_size(frame);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)) return 0;
            char line[64];
            const int n = snprintf(line, sizeof line, "%u %u %u\n", scalar_of(cell.glyph), packed(cell.style.foreground),
                                   packed(cell.style.background));
            for (int i = 0; i < n; ++i) { h ^= (unsigned char)line[i]; h *= 1099511628211ull; }
        }
    return h;
}

static size_t differ(const ArgandFrame *a, const ArgandFrame *b)
{
    if (!a || !b) return SIZE_MAX;
    const ArgandCellSize size = argand_frame_size(a);
    size_t n = 0;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView p, q;
            if (argand_frame_cell(a, (ArgandCellPoint){x, y}, &p) || argand_frame_cell(b, (ArgandCellPoint){x, y}, &q) ||
                scalar_of(p.glyph) != scalar_of(q.glyph) || packed(p.style.foreground) != packed(q.style.foreground) ||
                packed(p.style.background) != packed(q.style.background))
                ++n;
        }
    return n;
}

/* A copy of the frame a tree publishes with the layers as its backdrop. */
static ArgandFrame *frame_of(const ArgandBackdropLayer *layers, size_t count, ArgandTimeUs time)
{
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandFrame *out = NULL;
    if (argand_tree_create(NULL, &tree)) return NULL;
    const ArgandBackdropOptions o = {.layers = layers, .count = count, .view = {.background = {0x10, 0x13, 0x19, 255}}, .repaint_us = 1000};
    ArgandResult r = argand_backdrop_mount(tree, (ArgandNodeId){0}, plain, &o, &node);
    if (!r) r = argand_tree_tick(tree, time, ARGAND_MOTION_FULL);
    if (!r) r = argand_tree_publish(tree, screen);
    if (!r) {
        ArgandSurfaceView root;
        const ArgandSurfaceLayer copy = {.source = argand_tree_frame(tree), .region = {{0, 0}, screen}, .opacity = 1};
        if (argand_frame_create(NULL, screen, &out) || argand_surface_root(out, &root) || argand_surface_compose(&root, &copy, 1)) {
            argand_frame_destroy(out);
            out = NULL;
        }
    }
    argand_tree_destroy(tree);
    return out;
}

static ArgandFrame *stage_frame(const ArgandStageBackground *b, ArgandTimeUs time)
{
    ArgandStage *stage;
    ArgandBackdropLayer layers[ARGAND_STAGE_LAYERS];
    if (argand_stage_create(NULL, b, &stage)) return NULL;
    ArgandFrame *frame = argand_stage_layers(stage, layers) ? NULL : frame_of(layers, ARGAND_STAGE_LAYERS, time);
    argand_stage_destroy(stage);
    return frame;
}

static size_t moved(const ArgandStageBackground *b, ArgandTimeUs t0, ArgandTimeUs t1)
{
    ArgandFrame *a = stage_frame(b, t0), *c = stage_frame(b, t1);
    const size_t n = differ(a, c);
    argand_frame_destroy(a);
    argand_frame_destroy(c);
    return n;
}

static size_t changed(const ArgandStageBackground *a, const ArgandStageBackground *b, ArgandTimeUs t)
{
    ArgandFrame *x = stage_frame(a, t), *y = stage_frame(b, t);
    const size_t n = differ(x, y);
    argand_frame_destroy(x);
    argand_frame_destroy(y);
    return n;
}

static void names(void)
{
    CHECK(argand_stage_background_count() == 12);
    static const char *const kinds[] = {"solid", "linear", "diagonal", "wave", "rotating-linear", "plasma", "concentric",
                                        "moire", "aurora", "interference", "chevrons", "diamond"};
    for (size_t i = 0; i < argand_stage_background_count(); ++i) {
        ArgandNameInfo info;
        size_t index = 99;
        OK(argand_stage_background_info(i, &info));
        CHECK(!strcmp(info.name, kinds[i]) && info.description && info.description[0]);
        OK(argand_stage_background_find(info.name, &index));
        CHECK(index == i);
        ArgandStageBackground b;
        OK(argand_stage_background_stock(info.name, &b));
        CHECK(argand_stage_background_valid(&b) && b.pattern.kind == (ArgandPattern)i && b.grid == ARGAND_GLYPHS_HALF_BLOCK && b.stars);
        /* Every background moves: its pattern, or its stars over a solid. */
        CHECK(moved(&b, 0, 1300000) > 0);
    }
    ArgandNameInfo info;
    size_t index;
    CHECK(argand_stage_background_info(12, &info) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_stage_background_find("no-such", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandStageBackground b = {.seed = 42};
    CHECK(argand_stage_background_stock("no-such", &b) == ARGAND_RESULT_INVALID_ARGUMENT && b.seed == 42);
    ArgandStage *stage;
    CHECK(argand_stage_create(NULL, NULL, &stage) == ARGAND_RESULT_OK && argand_stage_background(stage)->pattern.kind == ARGAND_PATTERN_PLASMA);
    argand_stage_destroy(stage);
}

static void pinned(void)
{
    /* The stock plasma at 1.3 s on 80 x 24, as stage_sheet --size 80x24
     * --time 1300 kind=scene s.stars=1 dumps it. */
    ArgandStageBackground b;
    OK(argand_stage_background_stock("plasma", &b));
    ArgandFrame *frame = stage_frame(&b, 1300000);
    CHECK(frame && digest(frame) == UINT64_C(0xd0da89f8d5aa5646));
    argand_frame_destroy(frame);
    /* Motion off holds the clock: the same frame at every time. */
    b.pattern.motion = false;
    CHECK(moved(&b, 0, 4000000) == 0);
}

static void parameters(void)
{
    ArgandStageBackground stock, b;
    OK(argand_stage_background_stock("aurora", &stock));
    b = stock; b.grid = ARGAND_GLYPHS_BRAILLE;
    CHECK(changed(&stock, &b, 900000) > 100);
    b = stock; b.grid = ARGAND_GLYPHS_CELL; b.ink = (ArgandRgba){255, 0, 0, 255};
    CHECK(changed(&stock, &b, 900000) > 100);
    b = stock; b.seed = 99;
    CHECK(changed(&stock, &b, 900000) > 0);
    b = stock; b.stars = false;
    CHECK(changed(&stock, &b, 900000) > 0);
    b = stock; b.star_density = 400; b.star_peak = 1000;
    CHECK(changed(&stock, &b, 900000) > 0);
    b = stock; b.nova_chance = 1000; b.nova_cycle_ms = 1200; b.nova_duration_ms = 900;
    CHECK(changed(&stock, &b, 400000) > 0);
    /* A ripple spreads: it changes cells while it lives and none after. */
    ArgandStageImpulse ripple = {.x = 40 * 256, .y = 12 * 256, .at_ms = 100, .strength = 1000, .kind = ARGAND_STAGE_RIPPLE, .id = 5};
    b = stock; b.impulses = &ripple; b.impulse_count = 1; b.ripple_opacity = 1000;
    CHECK(changed(&stock, &b, 50000) == 0);
    CHECK(changed(&stock, &b, 900000) > 10);
    CHECK(changed(&stock, &b, 100000 + 3300000) == 0);
    /* The stage keeps its own copy of the impulses. */
    ArgandStage *stage;
    OK(argand_stage_create(NULL, &b, &stage));
    ripple.x = 0;
    CHECK(argand_stage_background(stage)->impulses[0].x == 40 * 256 && argand_stage_background(stage)->impulses != &ripple);
    argand_stage_destroy(stage);
}

static void refusals(void)
{
    ArgandStageBackground stock, b;
    OK(argand_stage_background_stock("plasma", &stock));
    ArgandStageImpulse e = {.kind = ARGAND_STAGE_RIPPLE, .strength = 500};
#define REFUSED(change) do { b = stock; change; CHECK(!argand_stage_background_valid(&b)); \
        ArgandStage *s = NULL; CHECK(argand_stage_create(NULL, &b, &s) == ARGAND_RESULT_INVALID_ARGUMENT && !s); } while (0)
    REFUSED(b.grid = (ArgandGlyphStyle)4);
    REFUSED(b.star_min_ms = 0);
    REFUSED(b.star_density = 1001);
    REFUSED(b.star_glyph_count = 0);
    REFUSED(b.star_glyphs = NULL);
    REFUSED(b.star_color_count = 0);
    REFUSED(b.star_colors = NULL);
    REFUSED(b.nova_glyph_count = 0);
    REFUSED(b.nova_glyphs = NULL);
    REFUSED(b.pattern.palette = NULL);
    REFUSED(b.pattern.palette_count = 0);
    REFUSED(b.nova_cycle_ms = 0);
    REFUSED(b.ripple_width = 0);
    REFUSED(b.ripple_rings = 17);
    REFUSED(b.pattern.scale = 0);
    REFUSED(b.impulse_count = 1);
    REFUSED(b.impulses = &e; b.impulse_count = 129);
    REFUSED(e.kind = (ArgandStageImpulseKind)2; b.impulses = &e; b.impulse_count = 1);
    REFUSED(e.kind = ARGAND_STAGE_NOVA; e.strength = 1001; b.impulses = &e; b.impulse_count = 1);
#undef REFUSED
    CHECK(argand_stage_create(NULL, &stock, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_stage_layers(NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
}

/* Replaced formulas: the stars painted, then a mark of our own; and a
 * pattern field hook in place of the pattern. */
static ArgandResult marked(void *user, const ArgandBackdropView *view, ArgandCellLayer *cells)
{
    ArgandResult r = argand_stage_stars_paint(user, view, cells);
    ArgandDrawnCell cell;
    if (!r) r = argand_cell_layer_get(cells, (ArgandCellPoint){3, 3}, &cell);
    cell.scalar = 'X';
    return r ? r : argand_cell_layer_set(cells, (ArgandCellPoint){3, 3}, cell);
}

static ArgandResult flat(void *user, const ArgandPatternMaterial *material, uint64_t time_us, int32_t x, int32_t y, ArgandRgba *out)
{
    (void)user; (void)material; (void)time_us; (void)x; (void)y;
    *out = (ArgandRgba){40, 80, 120, 255};
    return ARGAND_RESULT_OK;
}

static void replaced(void)
{
    ArgandStageBackground b;
    OK(argand_stage_background_stock("wave", &b));
    ArgandStage *stage;
    ArgandBackdropLayer layers[ARGAND_STAGE_LAYERS];
    OK(argand_stage_create(NULL, &b, &stage));
    OK(argand_stage_layers(stage, layers));
    CHECK(layers[0].kind == ARGAND_BACKDROP_LAYER_FIELD && layers[0].field.scalar == argand_stage_field_scalar &&
          layers[1].kind == ARGAND_BACKDROP_LAYER_PAINT && layers[1].paint.paint == argand_stage_stars_paint);
    ArgandFrame *before = frame_of(layers, ARGAND_STAGE_LAYERS, 700000);
    layers[1].paint.paint = marked;
    ArgandFrame *after = frame_of(layers, ARGAND_STAGE_LAYERS, 700000);
    CHECK(differ(before, after) == 1);
    ArgandCellView cell;
    CHECK(after && !argand_frame_cell(after, (ArgandCellPoint){3, 3}, &cell) && scalar_of(cell.glyph) == 'X');
    argand_frame_destroy(before);
    argand_frame_destroy(after);
    argand_stage_destroy(stage);
    /* The pattern's own hook replaces the field: with stars off, every cell
     * is that one color. */
    b.pattern.field = (ArgandPatternFieldHook){.color = flat};
    b.stars = false;
    ArgandFrame *field = stage_frame(&b, 700000);
    size_t other = 0;
    for (int32_t y = 0; field && y < 24; ++y)
        for (int32_t x = 0; x < 80; ++x)
            if (argand_frame_cell(field, (ArgandCellPoint){x, y}, &cell) || packed(cell.style.background) != 0x285078) ++other;
    CHECK(field && other == 0);
    argand_frame_destroy(field);
}

/* ---- the scene field ---- */

static ArgandResult command(ArgandScene *scene, const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static ArgandScene *scene_of(const char *doc)
{
    ArgandScene *scene;
    if (argand_scene_create(NULL, NULL, &scene) || argand_scene_register_stock(scene) || argand_scene_register_spatial(scene)) return NULL;
    if (command(scene, doc)) {
        fprintf(stderr, "scene refused %s: %s\n", doc, argand_scene_error(scene));
        argand_scene_destroy(scene);
        return NULL;
    }
    return scene;
}

static size_t scene_differs(ArgandScene *scene, ArgandTimeUs time, const ArgandFrame *c)
{
    const ArgandFrame *view;
    if (!scene || !c || argand_scene_advance(scene, time, ARGAND_MOTION_FULL) || argand_scene_render(scene, screen, &view)) return SIZE_MAX;
    return differ(view, c);
}

static void scene_fields(void)
{
    /* The stock name alone, and every kind of option, against the C record. */
    ArgandScene *scene = scene_of("{\"op\":\"backdrop\",\"id\":\"b\",\"stage\":\"moire\",\"view\":{\"background\":\"#101319\"},\"frameUs\":1000}");
    ArgandStageBackground b;
    OK(argand_stage_background_stock("moire", &b));
    for (ArgandTimeUs t = 0; t <= 2600000; t += 1300000) {
        ArgandFrame *c = stage_frame(&b, t);
        CHECK(scene_differs(scene, t, c) == 0);
        argand_frame_destroy(c);
    }
    argand_scene_destroy(scene);

    scene = scene_of("{\"op\":\"backdrop\",\"id\":\"b\",\"stage\":\"concentric\",\"view\":{\"background\":\"#101319\"},\"frameUs\":1000,"
                     "\"stageOptions\":{\"pattern\":{\"periodMs\":2500,\"palette\":[\"#6939c7\",\"#ec509d\",\"#ff9966\"],\"base\":\"#10121b\","
                     "\"focus\":\"radial\",\"origin\":[3,-2],\"reverse\":true},\"grid\":\"braille\",\"seed\":11,\"starDensity\":200,"
                     "\"starGlyphs\":[42,43,10022],\"starColors\":[\"#ffffff\",\"#808080\"],\"novaChance\":900,\"novaCycleMs\":1200,"
                     "\"novaDurationMs\":900,\"novaGlyphs\":[46,111,79],\"rippleRings\":4,\"rippleWidth\":600,\"rippleSpeed\":5000,"
                     "\"impulses\":[{\"x\":20,\"y\":10,\"atMs\":0,\"strength\":1000,\"kind\":\"ripple\",\"id\":5},"
                     "{\"x\":60.5,\"y\":15,\"atMs\":100,\"strength\":500,\"kind\":\"nova\",\"id\":9}]}}");
    OK(argand_stage_background_stock("concentric", &b));
    b.pattern.period_ms = 2500;
    static const ArgandRgba palette[] = {{0x69, 0x39, 0xc7, 255}, {0xec, 0x50, 0x9d, 255}, {0xff, 0x99, 0x66, 255}};
    static const uint32_t stars[] = {42, 43, 10022}, novas[] = {46, 111, 79};
    static const ArgandRgba colors[] = {{255, 255, 255, 255}, {128, 128, 128, 255}};
    b.pattern.palette_count = 3;
    b.pattern.palette = palette;
    b.pattern.base = (ArgandRgba){0x10, 0x12, 0x1b, 255};
    b.pattern.focus = ARGAND_PATTERN_FOCUS_RADIAL;
    b.pattern.origin_x = 3;
    b.pattern.origin_y = -2;
    b.pattern.reverse = true;
    b.grid = ARGAND_GLYPHS_BRAILLE;
    b.seed = 11;
    b.star_density = 200;
    b.star_glyph_count = 3; b.star_glyphs = stars;
    b.star_color_count = 2; b.star_colors = colors;
    b.nova_chance = 900; b.nova_cycle_ms = 1200; b.nova_duration_ms = 900;
    b.nova_glyph_count = 3; b.nova_glyphs = novas;
    b.ripple_rings = 4; b.ripple_width = 600; b.ripple_speed = 5000;
    const ArgandStageImpulse impulses[] = {{.x = 5120, .y = 2560, .at_ms = 0, .strength = 1000, .kind = ARGAND_STAGE_RIPPLE, .id = 5},
                                           {.x = 15488, .y = 3840, .at_ms = 100, .strength = 500, .kind = ARGAND_STAGE_NOVA, .id = 9}};
    b.impulses = impulses;
    b.impulse_count = 2;
    for (ArgandTimeUs t = 0; t <= 1500000; t += 300000) {
        ArgandFrame *c = stage_frame(&b, t);
        CHECK(scene_differs(scene, t, c) == 0);
        argand_frame_destroy(c);
    }
    /* The document's own layers draw after the stage's two, on cells: a
     * glyph starfield is taken, a sampled field is refused. */
    OK(command(scene, "{\"op\":\"backdrop\",\"id\":\"b\",\"stage\":\"concentric\",\"view\":{\"background\":\"#101319\"},\"frameUs\":1000,"
                      "\"layers\":[{\"kind\":\"stars\",\"stars\":{\"sky\":\"source\"}}]}"));
    const ArgandFrame *covered;
    CHECK(argand_scene_render(scene, screen, &covered) == ARGAND_RESULT_OK);
    CHECK(command(scene, "{\"op\":\"backdrop\",\"id\":\"b\",\"stage\":\"concentric\",\"layers\":[{\"kind\":\"field\","
                         "\"field\":{\"sky\":\"solid\"}}]}") != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), "Layers over a stage draw on cells") != NULL);
    static const char *const bad[] = {
        "{\"op\":\"backdrop\",\"id\":\"x\",\"stage\":\"no-such\"}",
        "{\"op\":\"backdrop\",\"id\":\"x\",\"stageOptions\":{\"seed\":3}}",
        "{\"op\":\"backdrop\",\"id\":\"x\",\"stage\":\"plasma\",\"windowBackground\":\"plasma\"}",
        "{\"op\":\"backdrop\",\"id\":\"x\",\"stage\":\"plasma\",\"stageOptions\":{\"starMinMs\":0}}",
        "{\"op\":\"backdrop\",\"id\":\"x\",\"stage\":\"plasma\",\"stageOptions\":{\"pattern\":{\"periodMs\":0}}}",
        "{\"op\":\"backdrop\",\"id\":\"x\",\"stage\":\"plasma\",\"stageOptions\":{\"starGlyphs\":[]}}",
        "{\"op\":\"backdrop\",\"id\":\"x\",\"stage\":\"plasma\",\"stageOptions\":{\"grid\":\"dots\"}}",
        "{\"op\":\"backdrop\",\"id\":\"x\",\"stage\":\"plasma\",\"stageOptions\":{\"impulses\":[{\"x\":1e12,\"y\":0}]}}",
        "{\"op\":\"backdrop\",\"id\":\"x\",\"stage\":\"plasma\",\"stageOptions\":{\"impulses\":[{\"strength\":1001}]}}",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        if (command(scene, bad[i]) == ARGAND_RESULT_OK) { ++failures; fprintf(stderr, "scene accepted %s\n", bad[i]); }

    /* The help lists every name, in the SDK's order. */
    ArgandJsonWriter *writer;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_help(scene, writer));
    const ArgandByteView help = argand_json_writer_view(writer);
    char *text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    const char *choices = strstr(text, "\"name\":\"stage\"");
    if (choices) choices = strstr(choices, "\"solid\",\"linear\",\"diagonal\"");
    CHECK(choices != NULL);
    for (size_t i = 0; choices && i < argand_stage_background_count(); ++i) {
        ArgandNameInfo info;
        OK(argand_stage_background_info(i, &info));
        const size_t n = strlen(info.name);
        CHECK(choices[0] == '"' && !strncmp(choices + 1, info.name, n) && choices[n + 1] == '"');
        choices += n + 2 + (choices[n + 2] == ',');
    }
    CHECK(strstr(text, "argand_stage_layers") != NULL);
    free(text);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
}

/* More colors and glyphs than the 32, 32 and 16 a background once held: the
 * stage keeps its own copy, and draws the stars past the old 32nd. */
static void many(void)
{
    ArgandStageBackground b;
    OK(argand_stage_background_stock("plasma", &b));
    ArgandRgba palette[40], colors[40];
    uint32_t stars[40], novas[20];
    for (uint32_t i = 0; i < 40; ++i) {
        palette[i] = (ArgandRgba){(uint8_t)(i * 6), 40, 200, 255};
        colors[i] = (ArgandRgba){200, (uint8_t)(i * 6), 90, 255};
        stars[i] = 0x2800 + 1 + i;
    }
    for (uint32_t i = 0; i < 20; ++i) novas[i] = 'a' + i;
    b.pattern.palette = palette; b.pattern.palette_count = 40;
    b.star_colors = colors; b.star_color_count = 40;
    b.star_glyphs = stars; b.star_glyph_count = 40;
    b.nova_glyphs = novas; b.nova_glyph_count = 20;
    b.star_density = 1000; b.star_duty = 1000; b.star_attack = 0;
    ArgandStage *stage;
    OK(argand_stage_create(NULL, &b, &stage));
    const ArgandStageBackground *kept = argand_stage_background(stage);
    CHECK(kept->star_glyphs != stars && kept->star_colors != colors && kept->pattern.palette != palette && kept->nova_glyphs != novas);
    stars[39] = 0; palette[39].red = 1; colors[39].green = 1; novas[19] = 0;
    CHECK(kept->star_glyph_count == 40 && kept->star_glyphs[39] == 0x2800 + 40 && kept->pattern.palette[39].red == 234 &&
          kept->star_colors[39].green == 234 && kept->nova_glyph_count == 20 && kept->nova_glyphs[19] == 'a' + 19);
    argand_stage_destroy(stage);
    stars[39] = 0x2800 + 40;
    ArgandFrame *frame = stage_frame(&b, 2000000);
    size_t late = 0;
    ArgandCellView cell;
    const ArgandCellSize size = frame ? argand_frame_size(frame) : (ArgandCellSize){0, 0};
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x)
            if (!argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) && scalar_of(cell.glyph) > 0x2800 + 32 &&
                scalar_of(cell.glyph) <= 0x2800 + 40) late++;
    CHECK(frame && late > 0);
    argand_frame_destroy(frame);
}

int main(void)
{
    names();
    many();
    pinned();
    parameters();
    refusals();
    replaced();
    scene_fields();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
