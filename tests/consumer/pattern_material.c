/* Stock materials and the pattern material (<argand/pattern_material.h>):
 * the 24 names resolve and the scene help lists them in order; every
 * material changes cells while it runs (pattern-solid holds still: it is the
 * flat base), holds its time-zero frame under reduced motion, and a pattern
 * material repeats after its period and spin; pinned frames hold the integer
 * arithmetic to the same cells everywhere; every parameter and pattern
 * member changes the frame, and unknown names and out-of-range values are
 * refused; the field and palette formulas are replaceable and a failing one
 * fails the frame; a copied record draws the same once bound; and the
 * scene's material and paint resources select the same frames as the C
 * calls. */
#include <argand/component.h>
#include <argand/json.h>
#include <argand/layout.h>
#include <argand/pattern_material.h>
#include <argand/scene.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellSize screen = {48, 6};
static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
/* 120 full blocks, three rows of 40: every cell shows the ink it is given. */
static char blocks[121 * 3];
static void make_blocks(void)
{
    for (int i = 0; i < 120; ++i) memcpy(blocks + 3 * i, "\xe2\x96\x88", 3);
    blocks[360] = 0;
}

/* ---- frames as cells ---- */

enum { MAX_CELLS = 48 * 6 };
typedef struct Dump { size_t count; uint32_t cell[MAX_CELLS * 3]; } Dump;

static uint32_t decode(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (b[0] < 0x80) return b[0];
    if ((b[0] & 0xe0) == 0xc0 && g.count >= 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if ((b[0] & 0xf0) == 0xe0 && g.count >= 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return 0xfffd;
}
static uint32_t rgb(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }

static bool dump_frame(const ArgandFrame *frame, Dump *out)
{
    out->count = 0;
    for (int32_t y = 0; y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) {
            ArgandCellView cell;
            if (!frame || argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)) return false;
            out->cell[out->count++] = cell.glyph.count ? decode(cell.glyph) : 32;
            out->cell[out->count++] = rgb(cell.style.foreground);
            out->cell[out->count++] = rgb(cell.style.background);
        }
    return true;
}
static size_t differ(const Dump *a, const Dump *b)
{
    if (a->count != b->count) return SIZE_MAX;
    size_t n = 0;
    for (size_t i = 0; i < a->count; i += 3) n += memcmp(a->cell + i, b->cell + i, 3 * sizeof(uint32_t)) != 0;
    return n;
}
static uint64_t fnv(const Dump *d)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < d->count; i++)
        for (int k = 0; k < 4; k++) { h ^= (d->cell[i] >> (8 * k)) & 255; h *= 1099511628211ull; }
    return h;
}

/* A 40 x 3 label of full blocks at (4, 1) over #101319, its ink painted by
 * a hook, run from zero to `now` in 100 ms ticks as a live tree is. */
static ArgandResult draw(const ArgandPaintHook *hook, ArgandTimeUs now, ArgandMotionPolicy motion, Dump *out)
{
    ArgandTree *tree;
    ArgandNodeId root, place, label;
    ArgandResult r = argand_tree_create(NULL, &tree);
    if (r) return r;
    const ArgandPanelOptions paper = {.fill = {0x10, 0x13, 0x19, 255}};
    const ArgandBoxLayout at = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 4, .top = 1, .right = 0, .bottom = 0},
                                .fallback = {.columns = {.min = 40, .max = 40, .bounded = true}, .rows = {.min = 3, .max = 3, .bounded = true},
                                             .grow_columns = false, .grow_rows = false}};
    const ArgandLabelOptions text = {.text = {blocks, 360},
                                     .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_CLUSTER,
                                               .align = ARGAND_ALIGN_START, .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false,
                                               .color = {.foreground = {0x71, 0xc2, 0xbc, 255}, .background = {0}}}};
    r = argand_panel_mount(tree, (ArgandNodeId){0}, plain, &paper, &root);
    if (!r) r = argand_box_layout_mount(tree, root, plain, &at, &place);
    if (!r) r = argand_label_mount(tree, place, plain, &text, &label);
    if (!r) r = argand_tree_set_paint_hook(tree, label, hook);
    for (ArgandTimeUs t = 0; !r && t < now; t += 100000) {
        r = argand_tree_tick(tree, t, motion);
        if (!r) r = argand_tree_publish(tree, screen);
    }
    if (!r) r = argand_tree_tick(tree, now, motion);
    if (!r) r = argand_tree_publish(tree, screen);
    if (!r && !dump_frame(argand_tree_frame(tree), out)) r = ARGAND_RESULT_INVALID_ARGUMENT;
    argand_tree_destroy(tree);
    return r;
}

static ArgandResult draw_stock(ArgandStockMaterial *m, ArgandTimeUs now, ArgandMotionPolicy motion, Dump *out)
{
    m->hook.origin = (ArgandCellPoint){4, 1};
    const ArgandPaintHook hook = argand_material_stock_hook(m);
    return draw(&hook, now, motion, out);
}

static ArgandResult draw_named(const char *name, const ArgandMaterialStockOptions *options, ArgandTimeUs now, Dump *out)
{
    ArgandStockMaterial m;
    const ArgandResult r = argand_material_stock(name, options, &m);
    return r ? r : draw_stock(&m, now, ARGAND_MOTION_FULL, out);
}

static Dump a, b, c;

/* ---- names ---- */

static void names(void)
{
    CHECK(argand_material_stock_count() == 24);
    size_t patterns = 0;
    for (size_t i = 0; i < argand_material_stock_count(); ++i) {
        ArgandStockMaterialInfo info;
        size_t found = 99;
        ArgandStockMaterial m;
        OK(argand_material_stock_info(i, &info));
        CHECK(info.name && info.description && info.description[0]);
        OK(argand_material_stock_find(info.name, &found));
        CHECK(found == i);
        OK(argand_material_stock(info.name, NULL, &m));
        CHECK(m.hook.ink == &m.ink);
        CHECK(info.pattern == (m.ink.kind == ARGAND_PAINT_SAMPLER));
        CHECK(info.pattern == (i >= 12));
        patterns += info.pattern;
        if (info.pattern) {
            CHECK(m.ink.content.sampler.user == &m.pattern);
            CHECK(argand_pattern_material_valid(&m.pattern));
            CHECK(m.pattern.kind == (ArgandPattern)(i - 12));
        }
    }
    ArgandStockMaterialInfo info;
    size_t index;
    ArgandStockMaterial m;
    memset(&m, 0x5a, sizeof m);
    const ArgandStockMaterial before = m;
    CHECK(argand_material_stock_info(24, &info) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_material_stock_find("no-such-material", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_material_stock("no-such-material", NULL, &m) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_material_stock(NULL, NULL, &m) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!memcmp(&m, &before, sizeof m));
    printf("pattern material: %zu stock materials resolve by name (%zu patterns), and unknown names are refused\n",
           argand_material_stock_count(), patterns);
}

/* ---- motion ---- */

static void motion(void)
{
    size_t moving = 0, held = 0, repeating = 0;
    for (size_t i = 0; i < argand_material_stock_count(); ++i) {
        ArgandStockMaterialInfo info;
        ArgandStockMaterial m;
        OK(argand_material_stock_info(i, &info));
        OK(argand_material_stock(info.name, NULL, &m));
        OK(draw_stock(&m, 0, ARGAND_MOTION_FULL, &a));
        OK(draw_stock(&m, 700000, ARGAND_MOTION_FULL, &b));
        /* The random hues travel their whole range in three minutes. */
        if (!differ(&a, &b) && strstr(info.name, "random")) OK(draw_stock(&m, 190000000, ARGAND_MOTION_FULL, &b));
        const bool solid = !strcmp(info.name, "pattern-solid");
        if (solid) CHECK(differ(&a, &b) == 0);
        else if (differ(&a, &b)) ++moving;
        else fprintf(stderr, "%s does not move\n", info.name);
        /* Reduced motion draws the time-zero frame at any time. */
        OK(draw_stock(&m, 2500000, ARGAND_MOTION_REDUCED, &c));
        if (!differ(&a, &c)) ++held;
        else fprintf(stderr, "%s moves under reduced motion\n", info.name);
        if (info.pattern) {
            /* A pattern repeats once its 3 s period and 18 s spin both turn. */
            OK(draw_stock(&m, 1300000, ARGAND_MOTION_FULL, &b));
            OK(draw_stock(&m, 1300000 + 18000000, ARGAND_MOTION_FULL, &c));
            if (!differ(&b, &c)) ++repeating;
            /* With motion off it holds its time-zero frame. */
            m.pattern.motion = false;
            OK(draw_stock(&m, 1300000, ARGAND_MOTION_FULL, &c));
            CHECK(differ(&a, &c) == 0);
        }
    }
    CHECK(moving == 23 && held == 24 && repeating == 12);
    printf("pattern material: %zu of 23 moving materials change cells, %zu of 24 hold still under reduced motion, "
           "%zu of 12 patterns repeat after period and spin and hold with motion off\n", moving, held, repeating);
}

/* ---- pinned frames ---- */

static void pinned(void)
{
    static const struct { const char *name; ArgandTimeUs at; uint64_t hash; } pins[] = {
        {"oklch-hue", 1250000, 0xed228f22d5f31fd3ull}, {"random", 2050000, 0x2c7aa319556dab23ull}, {"pattern-plasma", 1250000, 0x86da85ace53a2813ull},
        {"pattern-rotating-linear", 4100000, 0xc646fb94bef87868ull}, {"pattern-aurora", 350000, 0x40986c36a66d6c8dull}, {"pattern-diamond", 9900000, 0xad762112e38da895ull},
    };
    size_t held = 0;
    for (size_t i = 0; i < sizeof pins / sizeof *pins; ++i) {
        OK(draw_named(pins[i].name, NULL, pins[i].at, &a));
        if (fnv(&a) == pins[i].hash) ++held;
        else fprintf(stderr, "pin %s at %llu: 0x%016llxull\n", pins[i].name, (unsigned long long)pins[i].at, (unsigned long long)fnv(&a));
    }
    CHECK(held == sizeof pins / sizeof *pins);
    printf("pattern material: %zu of %zu pinned frames hold\n", held, sizeof pins / sizeof *pins);
}

/* ---- parameters ---- */

typedef void (*Change)(ArgandStockMaterial *m);
static void kind_wave(ArgandStockMaterial *m) { m->pattern.kind = ARGAND_PATTERN_WAVE; }
static void focus_row(ArgandStockMaterial *m) { m->pattern.focus = ARGAND_PATTERN_FOCUS_ROW; m->pattern.focus_y = 512; }
static void saturation(ArgandStockMaterial *m) { m->pattern.saturation = 300; }
static void brightness(ArgandStockMaterial *m) { m->pattern.brightness = 500; }
static void scale(ArgandStockMaterial *m) { m->pattern.scale = 1024; }
static void aspect(ArgandStockMaterial *m) { m->pattern.aspect = 700; }
static void wrap(ArgandStockMaterial *m) { m->pattern.wrap = ARGAND_PATTERN_WRAP_STEPS; }
static void hue_wheel(ArgandStockMaterial *m) { m->pattern.color = ARGAND_PATTERN_COLOR_HUE_WHEEL; }
static void rgb_sine(ArgandStockMaterial *m) { m->pattern.color = ARGAND_PATTERN_COLOR_RGB_SINE; }
static void reverse(ArgandStockMaterial *m) { m->pattern.reverse = true; }
static void origin(ArgandStockMaterial *m) { m->pattern.origin_x = 7; }
static void phase(ArgandStockMaterial *m) { m->pattern.phase = 300; }
static void sharp(ArgandStockMaterial *m) { m->pattern.smooth = false; }
static void ink_effect(ArgandStockMaterial *m)
{
    static const ArgandColorEffect invert = {.kind = ARGAND_EFFECT_INVERT, .amount = 1};
    m->hook.ink_effects = &invert;
    m->hook.ink_effect_count = 1;
}
static void hue_step(ArgandStockMaterial *m) { m->ink.content.channels.per_index = true; m->ink.content.channels.hue_step = 9; m->hook.index_step = 1; }

static void parameters(void)
{
    size_t changed = 0, total = 0;
    /* The options record. */
    static const ArgandRgba neon[] = {{255, 0, 0, 255}, {0, 255, 0, 255}, {0, 0, 255, 255}};
    const struct { const char *name; ArgandMaterialStockOptions options; } options[] = {
        {"random", {.seed = 99}}, {"smooth-random", {.seed = 4}}, {"pattern-linear", {.period_ms = 700}},
        {"pattern-wave", {.palette = {neon, 3}}}, {"indexed", {.palette = {neon, 3}}},
        {"pattern-solid", {.base = {200, 40, 40, 255}}},
    };
    for (size_t i = 0; i < sizeof options / sizeof *options; ++i, ++total) {
        OK(draw_named(options[i].name, NULL, 1250000, &a));
        OK(draw_named(options[i].name, &options[i].options, 1250000, &b));
        if (differ(&a, &b)) ++changed; else fprintf(stderr, "option %zu does not change %s\n", i, options[i].name);
    }
    /* The record's members. */
    const struct { const char *name; Change change; } members[] = {
        {"pattern-plasma", kind_wave}, {"pattern-plasma", focus_row}, {"pattern-plasma", saturation}, {"pattern-plasma", brightness},
        {"pattern-linear", scale}, {"pattern-diagonal", aspect}, {"pattern-linear", wrap}, {"pattern-linear", hue_wheel},
        {"pattern-linear", rgb_sine}, {"pattern-wave", reverse}, {"pattern-linear", origin}, {"pattern-linear", phase},
        {"pattern-linear", sharp}, {"oklch-hue", ink_effect}, {"hsl", hue_step},
    };
    for (size_t i = 0; i < sizeof members / sizeof *members; ++i, ++total) {
        ArgandStockMaterial m;
        OK(argand_material_stock(members[i].name, NULL, &m));
        OK(draw_stock(&m, 1250000, ARGAND_MOTION_FULL, &a));
        members[i].change(&m);
        OK(draw_stock(&m, 1250000, ARGAND_MOTION_FULL, &b));
        if (differ(&a, &b)) ++changed; else fprintf(stderr, "member %zu does not change %s\n", i, members[i].name);
    }
    CHECK(changed == total);
    /* Refusals. */
    ArgandRgba many[33];
    for (size_t i = 0; i < 33; ++i) many[i] = neon[i % 3];
    ArgandStockMaterial m;
    /* Palettes longer than the 32 and 8 a stock material once copied: it borrows them. */
    OK(argand_material_stock("pattern-plasma", &(ArgandMaterialStockOptions){.palette = {many, 33}}, &m));
    CHECK(m.pattern.palette == many && m.pattern.palette_count == 33);
    OK(argand_material_stock("indexed", &(ArgandMaterialStockOptions){.palette = {many, 9}}, &m));
    CHECK(m.ink.content.channels.palette.colors == many && m.ink.content.channels.palette.count == 9);
    ArgandStockMaterial copy = m;
    argand_material_stock_bind(&copy);
    CHECK(copy.ink.content.channels.palette.colors == many);
    size_t refused = 0, tried = 0;
    const struct { const char *name; ArgandMaterialStockOptions options; } bad[] = {
        {"hsl", {.palette = {neon, 3}}},
        {"hsl", {.period_ms = 500}}, {"rgb", {.base = {1, 2, 3, 255}}}, {"pattern-plasma", {.period_ms = 86400001}},
        {"pattern-plasma", {.palette = {NULL, 3}}},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i, ++tried)
        refused += argand_material_stock(bad[i].name, &bad[i].options, &m) == ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandPatternMaterial p = argand_pattern_material_defaults();
    CHECK(argand_pattern_material_valid(&p));
    const ArgandPatternMaterial good = p;
#define REFUSE(statement) do { p = good; statement; ++tried; refused += !argand_pattern_material_valid(&p); } while (0)
    REFUSE(p.period_ms = 0); REFUSE(p.rotation_period_ms = 0); REFUSE(p.palette_count = 0); REFUSE(p.palette = NULL);
    REFUSE(p.scale = 0); REFUSE(p.speed_falloff = 0); REFUSE(p.speed_falloff = 1001); REFUSE(p.kind = (ArgandPattern)12);
    REFUSE(p.rotation = (ArgandPatternTurn)3); REFUSE(p.focus = (ArgandPatternFocus)5); REFUSE(p.wrap = (ArgandPatternWrap)3);
    REFUSE(p.color = (ArgandPatternColor)3); REFUSE(p.saturation_falloff = 1001); REFUSE(p.brightness = -1); REFUSE(p.aspect = -1);
#undef REFUSE
    CHECK(refused == tried);
    /* An invalid record fails the frame rather than drawing it. */
    OK(argand_material_stock("pattern-plasma", NULL, &m));
    m.pattern.period_ms = 0;
    CHECK(draw_stock(&m, 500000, ARGAND_MOTION_FULL, &a) != ARGAND_RESULT_OK);
    ArgandRgba out;
    CHECK(argand_pattern_material_field(&m.pattern, 0, 0, 0, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    printf("pattern material: %zu of %zu parameters and members change the frame; %zu of %zu out-of-range values are "
           "refused, and an invalid record fails the frame\n", changed, total, refused, tried);
}

/* ---- replaceable formulas ---- */

static ArgandResult flat_field(void *user, const ArgandPatternMaterial *m, uint64_t time_us, int32_t x, int32_t y, ArgandRgba *out)
{
    (void)user; (void)m; (void)time_us; (void)y;
    *out = x < 20 * 256 ? (ArgandRgba){250, 10, 10, 255} : (ArgandRgba){10, 250, 10, 255};
    return ARGAND_RESULT_OK;
}
static ArgandResult grey_palette(void *user, const ArgandPatternMaterial *m, int64_t phase, ArgandRgba *out)
{
    (void)user; (void)m;
    const uint8_t v = (uint8_t)(phase & 255);
    *out = (ArgandRgba){v, v, v, 255};
    return ARGAND_RESULT_OK;
}
static ArgandResult failing(void *user, const ArgandPatternMaterial *m, int64_t phase, ArgandRgba *out)
{
    (void)user; (void)m; (void)phase; (void)out;
    return ARGAND_RESULT_CALLBACK_FAILED;
}
/* The stock palette, called from a hook that brightens it. */
static ArgandResult brighter(void *user, const ArgandPatternMaterial *m, int64_t phase, ArgandRgba *out)
{
    (void)user;
    ArgandRgba c;
    const ArgandResult r = argand_pattern_material_palette(m, phase, &c);
    *out = (ArgandRgba){(uint8_t)(c.red / 2 + 128), (uint8_t)(c.green / 2 + 128), (uint8_t)(c.blue / 2 + 128), 255};
    return r;
}

static void formulas(void)
{
    ArgandStockMaterial m;
    size_t replaced = 0;
    OK(argand_material_stock("pattern-plasma", NULL, &m));
    OK(draw_stock(&m, 900000, ARGAND_MOTION_FULL, &a));
    m.pattern.field = (ArgandPatternFieldHook){.color = flat_field};
    OK(draw_stock(&m, 900000, ARGAND_MOTION_FULL, &b));
    /* Cell (4 + 2, 1) is column 6 of the field, cell (30, 2) column 30. */
    CHECK(b.cell[(1 * 48 + 6) * 3 + 1] == 0xfa0a0a && b.cell[(2 * 48 + 30) * 3 + 1] == 0x0afa0a);
    replaced += differ(&a, &b) > 0;
    m.pattern.field = (ArgandPatternFieldHook){0};
    m.pattern.palette_hook = (ArgandPatternPaletteHook){.color = grey_palette};
    OK(draw_stock(&m, 900000, ARGAND_MOTION_FULL, &b));
    replaced += differ(&a, &b) > 0;
    m.pattern.palette_hook = (ArgandPatternPaletteHook){.color = brighter};
    OK(draw_stock(&m, 900000, ARGAND_MOTION_FULL, &b));
    replaced += differ(&a, &b) > 0;
    m.pattern.palette_hook = (ArgandPatternPaletteHook){.color = failing};
    CHECK(draw_stock(&m, 900000, ARGAND_MOTION_FULL, &b) != ARGAND_RESULT_OK);
    /* The ink itself: any paint in place of the stock one. */
    OK(argand_material_stock("pattern-plasma", NULL, &m));
    m.ink = (ArgandPaint){.kind = ARGAND_PAINT_SOLID, .opacity = 1};
    m.ink.content.solid = argand_color_from_rgba((ArgandRgba){9, 99, 199, 255});
    OK(draw_stock(&m, 900000, ARGAND_MOTION_FULL, &b));
    CHECK(b.cell[(1 * 48 + 6) * 3 + 1] == 0x0963c7);
    replaced += differ(&a, &b) > 0;
    /* The palette as a paint, at an index. */
    OK(argand_material_stock("pattern-linear", NULL, &m));
    ArgandColor color;
    ArgandRgba direct;
    OK(argand_pattern_material_palette_paint(&m.pattern, (ArgandPaintSample){0}, 300.4, &color));
    OK(argand_pattern_material_palette(&m.pattern, 300, &direct));
    ArgandRgba via;
    OK(argand_color_to_rgba(color, ARGAND_GAMUT_CLIP, &via));
    CHECK(via.red == direct.red && via.green == direct.green && via.blue == direct.blue);
    CHECK(replaced == 4);
    printf("pattern material: the field, the palette (from scratch or over the stock one) and the ink are replaceable "
           "(%zu of 4), and a failing formula fails the frame\n", replaced);
}

/* ---- copies ---- */

static void copies(void)
{
    size_t same = 0;
    const char *const names[] = {"pattern-moire", "gradient", "indexed", "oklch-breathe"};
    for (size_t i = 0; i < 4; ++i) {
        ArgandStockMaterial *first = malloc(sizeof *first), copy;
        OK(argand_material_stock(names[i], NULL, first));
        OK(draw_stock(first, 1700000, ARGAND_MOTION_FULL, &a));
        copy = *first;
        memset(first, 0x7f, sizeof *first);   /* the original is gone */
        free(first);
        OK(draw_stock(&copy, 1700000, ARGAND_MOTION_FULL, &b));  /* draw_stock binds */
        same += differ(&a, &b) == 0;
    }
    CHECK(same == 4);
    printf("pattern material: %zu of 4 copied records draw the original's frame once bound, the original freed\n", same);
}

/* ---- the scene ---- */

static ArgandResult command(ArgandScene *scene, const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static ArgandStockMaterial callback_material;

static ArgandScene *scene_of(const char *resources, const char *element_material)
{
    ArgandScene *scene;
    if (argand_scene_create(NULL, NULL, &scene) || argand_scene_register_stock(scene)) return NULL;
    const ArgandSceneCallback c = {.name = "c-stock", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK,
                                   .paint = argand_material_stock_hook(&callback_material)};
    char doc[2048];
    snprintf(doc, sizeof doc,
             "[%s{\"op\":\"panel\",\"id\":\"bg\",\"fill\":\"#101319\"},"
             "{\"op\":\"box\",\"id\":\"at\",\"parent\":\"bg\",\"kind\":\"stack\",\"padding\":{\"left\":4,\"top\":1},"
             "\"item\":{\"columns\":{\"min\":40,\"max\":40,\"bounded\":true},\"rows\":{\"min\":3,\"max\":3,\"bounded\":true}}},"
             "{\"op\":\"label\",\"id\":\"l\",\"parent\":\"at\",\"text\":\"%s\",\"foreground\":\"#71c2bc\",\"wrap\":\"cluster\","
             "\"width\":{\"ambiguous\":1,\"emoji\":2},%s}]",
             resources, blocks, element_material);
    if (argand_scene_register_callback(scene, &c) || command(scene, doc)) {
        fprintf(stderr, "scene refused %s: %s\n", doc, argand_scene_error(scene));
        argand_scene_destroy(scene);
        return NULL;
    }
    return scene;
}

static ArgandResult scene_dump(ArgandScene *scene, ArgandTimeUs time, Dump *out)
{
    const ArgandFrame *view;
    for (ArgandTimeUs t = 0; t < time; t += 100000) {
        ArgandResult r = argand_scene_advance(scene, t, ARGAND_MOTION_FULL);
        if (!r) r = argand_scene_render(scene, screen, &view);
        if (r) return r;
    }
    if (!scene || argand_scene_advance(scene, time, ARGAND_MOTION_FULL) || argand_scene_render(scene, screen, &view)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return dump_frame(view, out) ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

/* The same label through the stock route and through the C call. */
static size_t compare(const char *resources, const ArgandStockMaterial *c_material, ArgandTimeUs time)
{
    callback_material = *c_material;
    callback_material.hook.origin = (ArgandCellPoint){4, 1};
    ArgandScene *stock = scene_of(resources, "\"material\":\"m\""), *c = scene_of("", "\"paintHook\":\"c-stock\"");
    size_t n = SIZE_MAX;
    if (stock && c && !scene_dump(stock, time, &a) && !scene_dump(c, time, &b)) n = differ(&a, &b);
    argand_scene_destroy(stock);
    argand_scene_destroy(c);
    return n;
}

static void scene_fields(void)
{
    size_t frames = 0, expected = 0;
    const ArgandTimeUs times[] = {0, 1250000};
    char resources[1024];
    for (size_t i = 0; i < argand_material_stock_count(); ++i) {
        ArgandStockMaterialInfo info;
        ArgandStockMaterial m;
        OK(argand_material_stock_info(i, &info));
        OK(argand_material_stock(info.name, NULL, &m));
        snprintf(resources, sizeof resources, "{\"op\":\"material\",\"id\":\"m\",\"stock\":\"%s\",\"origin\":{\"x\":4,\"y\":1}},", info.name);
        for (size_t t = 0; t < 2; ++t, ++expected) {
            const size_t n = compare(resources, &m, times[t]);
            if (!n) ++frames; else fprintf(stderr, "scene %s at %llu: %zu cells differ\n", info.name, (unsigned long long)times[t], n);
        }
    }
    /* Options and members as fields. */
    ArgandStockMaterial m;
    static const ArgandRgba three[] = {{255, 0, 0, 255}, {0, 255, 0, 255}, {0, 0, 255, 255}};
    const ArgandMaterialStockOptions options = {.period_ms = 900, .palette = {three, 3}};
    OK(argand_material_stock("pattern-plasma", &options, &m));
    m.pattern.kind = ARGAND_PATTERN_WAVE;
    m.pattern.focus = ARGAND_PATTERN_FOCUS_RADIAL;
    m.pattern.reverse = true;
    m.pattern.origin_x = 3;
    m.pattern.origin_y = -2;
    ++expected;
    frames += compare("{\"op\":\"material\",\"id\":\"m\",\"stock\":\"pattern-plasma\",\"origin\":{\"x\":4,\"y\":1},"
                      "\"stockOptions\":{\"periodMs\":900,\"palette\":[\"#ff0000\",\"#00ff00\",\"#0000ff\"],\"kind\":\"wave\","
                      "\"focus\":\"radial\",\"reverse\":true,\"origin\":[3,-2]}},", &m, 1700000) == 0;
    OK(argand_material_stock("random", &(ArgandMaterialStockOptions){.seed = 77}, &m));
    ++expected;
    frames += compare("{\"op\":\"material\",\"id\":\"m\",\"stock\":\"random\",\"origin\":{\"x\":4,\"y\":1},\"stockOptions\":{\"seed\":77}},",
                      &m, 2600000) == 0;
    /* A stock paint as the ink of a plain material, with the stock conversion given. */
    OK(argand_material_stock("oklch-breathe", NULL, &m));
    ++expected;
    frames += compare("{\"op\":\"paint\",\"id\":\"p\",\"stock\":\"oklch-breathe\"},"
                      "{\"op\":\"material\",\"id\":\"m\",\"ink\":\"p\",\"origin\":{\"x\":4,\"y\":1},"
                      "\"conversion\":{\"gamut\":\"reduce-chroma\",\"rounding\":\"linear\",\"chromaSteps\":16,\"trig\":\"table\"}},", &m, 800000) == 0;
    /* A field present replaces the stock's member. */
    OK(argand_material_stock("oklch-hue", NULL, &m));
    m.hook.conversion = (ArgandRgbaConversion){0};
    ++expected;
    frames += compare("{\"op\":\"material\",\"id\":\"m\",\"stock\":\"oklch-hue\",\"origin\":{\"x\":4,\"y\":1},\"conversion\":{}},", &m, 800000) == 0;
    CHECK(frames == expected);
    /* Refusals. */
    const char *bad[] = {
        "{\"op\":\"material\",\"id\":\"m\",\"stock\":\"no-such\"}",
        "{\"op\":\"material\",\"id\":\"m\",\"stockOptions\":{\"seed\":3}}",
        "{\"op\":\"material\",\"id\":\"m\",\"stock\":\"hsl\",\"stockOptions\":{\"kind\":\"wave\"}}",
        "{\"op\":\"material\",\"id\":\"m\",\"stock\":\"hsl\",\"stockOptions\":{\"periodMs\":500}}",
        "{\"op\":\"material\",\"id\":\"m\",\"stock\":\"oklab\",\"stockOptions\":{\"palette\":[\"#ff0000\"]}}",
        "{\"op\":\"material\",\"id\":\"m\",\"stock\":\"pattern-wave\",\"stockOptions\":{\"scale\":0}}",
        "{\"op\":\"material\",\"id\":\"m\",\"stock\":\"pattern-wave\",\"stockOptions\":{\"speedFalloff\":2000}}",
        "{\"op\":\"material\",\"id\":\"m\",\"stock\":\"pattern-wave\",\"stockOptions\":{\"kind\":\"spiral\"}}",
        "{\"op\":\"paint\",\"id\":\"p\",\"stock\":\"gradient\",\"kind\":\"solid\"}",
        "{\"op\":\"paint\",\"id\":\"p\",\"stockOptions\":{\"seed\":1}}",
    };
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    size_t refused = 0;
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        if (command(scene, bad[i]) != ARGAND_RESULT_OK) ++refused;
        else fprintf(stderr, "scene accepted %s\n", bad[i]);
    CHECK(refused == sizeof bad / sizeof *bad);
    /* The help lists every stock material, in the SDK's order, on both resources. */
    ArgandJsonWriter *writer;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_help(scene, writer));
    const ArgandByteView help = argand_json_writer_view(writer);
    char *text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    size_t lists = 0, listed = 0;
    for (const char *at = strstr(text, "\"oklch-hue\",\"oklch-breathe\""); at; at = strstr(at + 1, "\"oklch-hue\",\"oklch-breathe\"")) {
        const char *choices = at;
        size_t n = 0;
        for (size_t i = 0; i < argand_material_stock_count(); ++i) {
            ArgandStockMaterialInfo info;
            OK(argand_material_stock_info(i, &info));
            const size_t k = strlen(info.name);
            if (choices[0] == '"' && !strncmp(choices + 1, info.name, k) && choices[k + 1] == '"') ++n;
            choices += k + 2 + (choices[k + 2] == ',');
        }
        ++lists;
        listed = n;
        CHECK(n == 24);
    }
    CHECK(lists == 2);
    free(text);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    printf("pattern material: the material and paint resources' stock fields draw the C calls' frames (%zu of %zu), refuse "
           "%zu of %zu bad documents, and help lists all %zu materials in order on %zu resources\n", frames, expected, refused,
           sizeof bad / sizeof *bad, listed, lists);
}

int main(void)
{
    make_blocks();
    names();
    motion();
    pinned();
    parameters();
    formulas();
    copies();
    scene_fields();
    if (failures) fprintf(stderr, "pattern material: %d failures\n", failures);
    return failures != 0;
}
