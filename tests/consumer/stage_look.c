/* Stage inks and the stage digit face (<argand/stage_look.h>): every name
 * resolves; pinned colours for each animation over indices and times; the
 * animations move with index and time and solid does not; dim and pulse mix
 * toward the base; the paint sampler equals the colour function and holds
 * still under reduced motion; a palette paint replaces the stock palette;
 * refusals; the digit face's strokes and blanks; and the scene's paint
 * resource `stageInk` and digits face `stage` draw the C frames. */
#include <argand/layout.h>
#include <argand/material.h>
#include <argand/paint_sample.h>
#include <argand/pattern_material.h>
#include <argand/plot.h>
#include <argand/scene.h>
#include <argand/stage_look.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static uint32_t packed(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

/* FNV-1a over the colours of indices 0..39 at four times, as "0xRRGGBB\n". */
static uint64_t digest(const ArgandStageInk *ink)
{
    static const ArgandTimeUs times[] = {0, 470000, 1500000, 4000000};
    uint64_t h = 1469598103934665603ull;
    for (size_t t = 0; t < 4; ++t)
        for (int64_t i = 0; i < 40; ++i) {
            ArgandRgba c;
            if (argand_stage_ink_color(ink, i, times[t], &c)) return 0;
            char line[16];
            const int n = snprintf(line, sizeof line, "%06x\n", packed(c));
            for (int k = 0; k < n; ++k) { h ^= (unsigned char)line[k]; h *= 1099511628211ull; }
        }
    return h;
}

static void names(void)
{
    CHECK(argand_stage_ink_count() == 4);
    static const char *const expected[] = {"solid", "hsv", "palette", "oklch"};
    for (size_t i = 0; i < 4; ++i) {
        ArgandStageInkInfo info;
        size_t index = 9;
        ArgandStageInk ink;
        OK(argand_stage_ink_info(i, &info));
        CHECK(!strcmp(info.name, expected[i]) && info.description[0]);
        OK(argand_stage_ink_find(info.name, &index));
        CHECK(index == i);
        OK(argand_stage_ink_stock(info.name, &ink));
        CHECK(argand_stage_ink_valid(&ink) && ink.hue == (ArgandStageHue)i && ink.hue_step == 17 && ink.hue_speed == 24);
    }
    ArgandStageInkInfo info;
    size_t index;
    ArgandStageInk ink = {.hue_step = 5};
    CHECK(argand_stage_ink_info(4, &info) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_stage_ink_find("rainbow", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_stage_ink_stock("rainbow", &ink) == ARGAND_RESULT_INVALID_ARGUMENT && ink.hue_step == 5);
}

static void pinned(void)
{
    /* Pinned to the stage-sheet example's colours: the same digests come from
     * its own formulas (libm sine table and sRGB decode) at the commit before
     * the move. */
    static const uint64_t digests[4] = {UINT64_C(0xabf01e68ec697883), UINT64_C(0x2f4bb4fe2578ca62), UINT64_C(0xcafb7ae39c581df9),
                                        UINT64_C(0x99f8720cf984bae7)};
    for (size_t i = 0; i < 4; ++i) {
        ArgandStageInk ink;
        OK(argand_stage_ink_info(i, &(ArgandStageInkInfo){0}));
        OK(argand_stage_ink_stock(i == 0 ? "solid" : i == 1 ? "hsv" : i == 2 ? "palette" : "oklch", &ink));
        const uint64_t d = digest(&ink);
        CHECK(d == digests[i]);
    }
    /* Exact colours: integer HSV at hue 0 is red at the stock saturation
     * and brightness; OKLCH at lightness 0 and 1000 is black and white. */
    ArgandStageInk ink;
    ArgandRgba c;
    OK(argand_stage_ink_stock("hsv", &ink));
    ink.hue_step = 0;
    OK(argand_stage_ink_color(&ink, 0, 0, &c));
    CHECK(packed(c) == ((uint32_t)(830 * 255 / 1000) << 16 | (uint32_t)((830 - 830 * 620 / 1000) * 255 / 1000) << 8 |
                        (uint32_t)((830 - 830 * 620 / 1000) * 255 / 1000)));
    OK(argand_stage_ink_stock("oklch", &ink));
    ink.brightness = 0;
    OK(argand_stage_ink_color(&ink, 3, 900000, &c));
    CHECK(packed(c) == 0);
    ink.brightness = 1000;
    OK(argand_stage_ink_color(&ink, 3, 900000, &c));
    CHECK(packed(c) == 0xffffff);
}

static void motion(void)
{
    for (size_t i = 0; i < 4; ++i) {
        ArgandStageInkInfo info;
        ArgandStageInk ink;
        ArgandRgba a, b, c;
        OK(argand_stage_ink_info(i, &info));
        OK(argand_stage_ink_stock(info.name, &ink));
        OK(argand_stage_ink_color(&ink, 0, 0, &a));
        OK(argand_stage_ink_color(&ink, 7, 0, &b));
        OK(argand_stage_ink_color(&ink, 0, 2000000, &c));
        if (i == 0) CHECK(packed(a) == 0xe2d9c9 && packed(b) == packed(a) && packed(c) == packed(a));
        else CHECK(packed(a) != packed(b) && packed(a) != packed(c));
        /* The sampler is the colour function at the rounded index; under
         * reduced motion its clock is zero. */
        ArgandColor color;
        ArgandRgba sampled;
        OK(argand_stage_ink_paint(&ink, (ArgandPaintSample){.elapsed_us = 2000400, .motion = ARGAND_MOTION_FULL}, 6.6, &color));
        OK(argand_color_to_rgba(color, ARGAND_GAMUT_CLIP, &sampled));
        OK(argand_stage_ink_color(&ink, 7, 2000000, &b));
        CHECK(packed(sampled) == packed(b));
        OK(argand_stage_ink_paint(&ink, (ArgandPaintSample){.elapsed_us = 2000400, .motion = ARGAND_MOTION_REDUCED}, 0, &color));
        OK(argand_color_to_rgba(color, ARGAND_GAMUT_CLIP, &sampled));
        CHECK(packed(sampled) == packed(a));
    }
    /* Dim keeps 330 / 1000 of the colour over the base; the pulse keeps
     * 400 + 600 pulse / 1000 of it, the pulse a 1.6 s sine. */
    ArgandStageInk ink;
    ArgandRgba c;
    OK(argand_stage_ink_stock("solid", &ink));
    ink.color = (ArgandRgba){200, 100, 0, 255};
    ink.base = (ArgandRgba){0, 0, 0, 255};
    ink.dim = true;
    OK(argand_stage_ink_color(&ink, 0, 0, &c));
    CHECK(packed(c) == ((uint32_t)(200 * 330 / 1000) << 16 | (uint32_t)(100 * 330 / 1000) << 8));
    CHECK(argand_stage_pulse(0) == 500 && argand_stage_pulse(400000) == 1000 && argand_stage_pulse(1200000) == 0 && argand_stage_pulse(1600000) == 500);
    ink.dim = false;
    ink.pulse = true;
    OK(argand_stage_ink_color(&ink, 0, 1200000, &c));
    CHECK(packed(c) == ((uint32_t)(200 * 400 / 1000) << 16 | (uint32_t)(100 * 400 / 1000) << 8));
    OK(argand_stage_ink_color(&ink, 0, 400000, &c));
    CHECK(packed(c) == 0xc86400);
}

static void palette(void)
{
    /* A palette paint of its own replaces the stock palette. */
    ArgandPatternMaterial pattern = argand_pattern_material_defaults();
    pattern.palette_count = 2;
    pattern.palette[0] = (ArgandRgba){255, 0, 0, 255};
    pattern.palette[1] = (ArgandRgba){0, 0, 255, 255};
    ArgandPaint paint = {.kind = ARGAND_PAINT_SAMPLER, .opacity = 1};
    paint.content.sampler = (ArgandPaintSampler){.sample = argand_pattern_material_palette_paint, .user = &pattern};
    ArgandStageInk stock, own;
    OK(argand_stage_ink_stock("palette", &stock));
    own = stock;
    own.palette = &paint;
    ArgandRgba a, b, expected;
    OK(argand_stage_ink_color(&stock, 3, 0, &a));
    OK(argand_stage_ink_color(&own, 3, 0, &b));
    OK(argand_pattern_material_palette(&pattern, 3 * 37, &expected));
    CHECK(packed(a) != packed(b) && packed(b) == packed(expected));
}

static void refusals(void)
{
    ArgandStageInk stock, ink;
    ArgandRgba c;
    OK(argand_stage_ink_stock("hsv", &stock));
#define REFUSED(change) do { ink = stock; change; CHECK(!argand_stage_ink_valid(&ink)); \
        CHECK(argand_stage_ink_color(&ink, 0, 0, &c) == ARGAND_RESULT_INVALID_ARGUMENT); } while (0)
    REFUSED(ink.hue = (ArgandStageHue)4);
    REFUSED(ink.saturation = 1001);
    REFUSED(ink.brightness = -1);
    REFUSED(ink.hue_speed = 1000001);
    REFUSED(ink.hue_step = -1000001);
#undef REFUSED
    CHECK(argand_stage_ink_color(NULL, 0, 0, &c) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_stage_ink_color(&stock, 0, 0, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandColor color;
    CHECK(argand_stage_ink_paint(&stock, (ArgandPaintSample){0}, 1e300, &color) == ARGAND_RESULT_INVALID_ARGUMENT);
}

static void face(void)
{
    const ArgandDigitsCellFace f = argand_stage_digit_face();
    CHECK(f.columns == 4 && f.rows == 5 && f.gap == 1 && f.cell == argand_stage_digit_cell);
    /* '8' lights every stroke; numbered top, upper left, upper right,
     * middle, lower left, lower right, bottom. */
    static const struct { uint32_t x, y; const char *glyph; uint32_t segment; } eight[] = {
        {1, 0, "\xe2\x96\x84", 0}, {2, 0, "\xe2\x96\x84", 0}, {0, 1, "\xe2\x96\x88", 1}, {3, 1, "\xe2\x96\x88", 2},
        {1, 2, "\xe2\x96\x84", 3}, {0, 3, "\xe2\x96\x88", 4}, {3, 3, "\xe2\x96\x88", 5}, {1, 4, "\xe2\x96\x80", 6}};
    for (size_t i = 0; i < sizeof eight / sizeof *eight; ++i) {
        ArgandDigitsCell cell;
        OK(argand_stage_digit_cell(NULL, '8', eight[i].x, eight[i].y, &cell));
        CHECK(cell.glyph.length == 3 && !memcmp(cell.glyph.utf8, eight[i].glyph, 3) && cell.segment == eight[i].segment);
    }
    /* Every other cell of '8' is empty, '-' is the middle alone, and ':',
     * '.' and a space are blank. */
    size_t lit_eight = 0, lit_minus = 0, lit_blank = 0;
    for (uint32_t y = 0; y < 5; ++y)
        for (uint32_t x = 0; x < 4; ++x) {
            ArgandDigitsCell cell;
            OK(argand_stage_digit_cell(NULL, '8', x, y, &cell));
            lit_eight += cell.glyph.length != 0;
            OK(argand_stage_digit_cell(NULL, '-', x, y, &cell));
            lit_minus += cell.glyph.length != 0;
            CHECK(!cell.glyph.length || (y == 2 && (x == 1 || x == 2) && cell.segment == 3));
            for (const char *c = ":. "; *c; ++c) {
                OK(argand_stage_digit_cell(NULL, *c, x, y, &cell));
                lit_blank += cell.glyph.length != 0;
            }
        }
    CHECK(lit_eight == 10 && lit_minus == 2 && lit_blank == 0);
    CHECK(argand_stage_digit_cell(NULL, '1', 0, 0, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
}

/* ---- the scene fields ---- */

static ArgandResult command(ArgandScene *scene, const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static ArgandMaterialHook c_hook;
static ArgandPaint c_paint;
static ArgandStageInk c_ink;

/* A label inked by a material over the document's paint, or by the C
 * hook as a callback. */
static ArgandScene *label_scene(const char *resources, const char *inking)
{
    ArgandScene *scene;
    if (argand_scene_create(NULL, NULL, &scene) || argand_scene_register_stock(scene)) return NULL;
    const ArgandSceneCallback c = {.name = "c-ink", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = argand_material_hook(&c_hook)};
    char doc[2048];
    snprintf(doc, sizeof doc,
             "[%s{\"op\":\"panel\",\"id\":\"bg\",\"fill\":\"#101319\"},"
             "{\"op\":\"box\",\"id\":\"at\",\"parent\":\"bg\",\"kind\":\"stack\",\"padding\":{\"left\":2,\"top\":1},"
             "\"item\":{\"columns\":{\"min\":30,\"max\":30,\"bounded\":true},\"rows\":{\"min\":5,\"max\":5,\"bounded\":true}}},%s]",
             resources, inking);
    if (argand_scene_register_callback(scene, &c) || command(scene, doc)) {
        fprintf(stderr, "scene refused %s: %s\n", doc, argand_scene_error(scene));
        argand_scene_destroy(scene);
        return NULL;
    }
    return scene;
}

static size_t frames_differ(ArgandScene *a, ArgandScene *b, ArgandTimeUs time)
{
    const ArgandFrame *x, *y;
    if (!a || !b || argand_scene_advance(a, time, ARGAND_MOTION_FULL) || argand_scene_advance(b, time, ARGAND_MOTION_FULL) ||
        argand_scene_render(a, (ArgandCellSize){40, 8}, &x) || argand_scene_render(b, (ArgandCellSize){40, 8}, &y)) return SIZE_MAX;
    size_t n = 0;
    for (int32_t r = 0; r < 8; ++r)
        for (int32_t q = 0; q < 40; ++q) {
            ArgandCellView p, o;
            argand_frame_cell(x, (ArgandCellPoint){q, r}, &p);
            argand_frame_cell(y, (ArgandCellPoint){q, r}, &o);
            if (p.glyph.count != o.glyph.count || (p.glyph.count && memcmp(p.glyph.data, o.glyph.data, p.glyph.count)) ||
                packed(p.style.foreground) != packed(o.style.foreground) || packed(p.style.background) != packed(o.style.background))
                ++n;
        }
    return n;
}

#define LABEL "{\"op\":\"label\",\"id\":\"l\",\"parent\":\"at\",\"text\":\"Argand stage ink\",\"foreground\":\"#71c2bc\"," \
              "\"width\":{\"ambiguous\":1,\"emoji\":2},"

static void scene_fields(void)
{
    /* Each ink by name with options, as a material's ink stepping by glyph,
     * against the C record behind a material hook. */
    static const char *const options[] = {
        "{\"color\":\"#c86400\",\"pulse\":true,\"base\":\"#000000\"}",
        "{\"hueBase\":40,\"hueStep\":23,\"hueSpeed\":90,\"dim\":true}",
        "{\"hueSpeed\":60,\"pattern\":{\"palette\":[\"#ff0000\",\"#00ff00\",\"#0000ff\"],\"wrap\":\"mirror\"}}",
        "{\"saturation\":300,\"brightness\":700}"};
    ArgandPatternMaterial pattern = argand_pattern_material_defaults();
    pattern.palette_count = 3;
    pattern.palette[0] = (ArgandRgba){255, 0, 0, 255};
    pattern.palette[1] = (ArgandRgba){0, 255, 0, 255};
    pattern.palette[2] = (ArgandRgba){0, 0, 255, 255};
    pattern.wrap = ARGAND_PATTERN_WRAP_MIRROR;
    ArgandPaint palette = {.kind = ARGAND_PAINT_SAMPLER, .opacity = 1};
    palette.content.sampler = (ArgandPaintSampler){.sample = argand_pattern_material_palette_paint, .user = &pattern};
    size_t same = 0;
    for (size_t i = 0; i < 4; ++i) {
        ArgandStageInkInfo info;
        OK(argand_stage_ink_info(i, &info));
        OK(argand_stage_ink_stock(info.name, &c_ink));
        if (i == 0) { c_ink.color = (ArgandRgba){200, 100, 0, 255}; c_ink.pulse = true; c_ink.base = (ArgandRgba){0, 0, 0, 255}; }
        if (i == 1) { c_ink.hue_base = 40; c_ink.hue_step = 23; c_ink.hue_speed = 90; c_ink.dim = true; }
        if (i == 2) { c_ink.hue_speed = 60; c_ink.palette = &palette; }
        if (i == 3) { c_ink.saturation = 300; c_ink.brightness = 700; }
        c_paint = (ArgandPaint){.kind = ARGAND_PAINT_SAMPLER, .opacity = 1};
        c_paint.content.sampler = (ArgandPaintSampler){.sample = argand_stage_ink_paint, .user = &c_ink};
        c_hook = (ArgandMaterialHook){.ink = &c_paint, .index_step = 1};
        char resources[1024];
        snprintf(resources, sizeof resources, "{\"op\":\"paint\",\"id\":\"p\",\"stageInk\":\"%s\",\"stageInkOptions\":%s},"
                 "{\"op\":\"material\",\"id\":\"m\",\"ink\":\"p\",\"indexStep\":1},", info.name, options[i]);
        ArgandScene *stock = label_scene(resources, LABEL "\"material\":\"m\"}"), *c = label_scene("", LABEL "\"paintHook\":\"c-ink\"}");
        size_t times_same = 0;
        for (ArgandTimeUs t = 0; t <= 1800000; t += 600000) times_same += frames_differ(stock, c, t) == 0;
        same += times_same == 4;
        argand_scene_destroy(stock);
        argand_scene_destroy(c);
    }
    CHECK(same == 4);

    /* The stage digit face, against the C options. */
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(command(scene, "{\"op\":\"digits\",\"id\":\"d\",\"face\":\"stage\",\"text\":\"12:45\",\"foreground\":\"#e2d9c9\"}"));
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL, &tree));
    const ArgandDigitsOptions o = {.foreground = {0xe2, 0xd9, 0xc9, 255}, .face = ARGAND_DIGITS_CELLS, .text = {"12:45", 5},
                                   .cells = argand_stage_digit_face()};
    OK(argand_digits_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &o, &node));
    OK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, (ArgandCellSize){40, 8}));
    const ArgandFrame *view;
    OK(argand_scene_render(scene, (ArgandCellSize){40, 8}, &view));
    size_t differ = 0, glyphs = 0;
    for (int32_t r = 0; r < 8; ++r)
        for (int32_t q = 0; q < 40; ++q) {
            ArgandCellView p, k;
            argand_frame_cell(view, (ArgandCellPoint){q, r}, &p);
            argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){q, r}, &k);
            glyphs += p.glyph.count && p.glyph.data[0] != ' ';
            if (p.glyph.count != k.glyph.count || (p.glyph.count && memcmp(p.glyph.data, k.glyph.data, p.glyph.count)) ||
                packed(p.style.foreground) != packed(k.style.foreground))
                ++differ;
        }
    CHECK(differ == 0 && glyphs > 20);
    argand_tree_destroy(tree);
    static const char *const bad[] = {
        "{\"op\":\"digits\",\"id\":\"x\",\"face\":\"stage\",\"cells\":{\"columns\":4}}",
        "{\"op\":\"paint\",\"id\":\"q\",\"stageInk\":\"rainbow\"}",
        "{\"op\":\"paint\",\"id\":\"q\",\"stageInkOptions\":{\"hueStep\":3}}",
        "{\"op\":\"paint\",\"id\":\"q\",\"stageInk\":\"hsv\",\"kind\":\"solid\"}",
        "{\"op\":\"paint\",\"id\":\"q\",\"stageInk\":\"hsv\",\"stock\":\"hsl\"}",
        "{\"op\":\"paint\",\"id\":\"q\",\"stageInk\":\"hsv\",\"stageInkOptions\":{\"saturation\":1001}}",
        "{\"op\":\"paint\",\"id\":\"q\",\"stageInk\":\"palette\",\"stageInkOptions\":{\"pattern\":{\"scale\":0}}}",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        if (command(scene, bad[i]) == ARGAND_RESULT_OK) { ++failures; fprintf(stderr, "scene accepted %s\n", bad[i]); }
    argand_scene_destroy(scene);
}

int main(void)
{
    names();
    pinned();
    motion();
    palette();
    refusals();
    face();
    scene_fields();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
