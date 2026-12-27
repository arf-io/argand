/* Color on ordinary components without writing a callback: color effects,
 * a material that steps along a label's characters, and blend modes on
 * what a stock component writes. Through the material hook in C and
 * through a scene document. */
#include <argand/cell_blend.h>
#include <argand/layout.h>
#include <argand/material.h>
#include <argand/scene.h>
#include <argand/widgets.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "component color consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandMountOptions display = {.enabled = true, .focusable = false, .hit_testable = false};
static const ArgandCellSize SIZE = {16, 3};

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }
static bool near(ArgandRgba a, ArgandRgba b)
{
    return abs(a.red - b.red) <= 1 && abs(a.green - b.green) <= 1 && abs(a.blue - b.blue) <= 1;
}

static void effects(void)
{
    const ArgandRgba teal = {40, 180, 160, 200};
    ArgandRgba out;
#define ONE(kind_, amount_) argand_rgba_apply_effects(teal, &(ArgandColorEffect){.kind = kind_, .amount = amount_}, 1)
    CHECK(same(argand_rgba_apply_effects(teal, NULL, 0), teal));
    CHECK(same(ONE(ARGAND_EFFECT_INVERT, 1), (ArgandRgba){215, 75, 95, 200}) && same(ONE(ARGAND_EFFECT_INVERT, 0), teal));
    CHECK(same(ONE(ARGAND_EFFECT_OPACITY, .5), (ArgandRgba){40, 180, 160, 100}));
    out = ONE(ARGAND_EFFECT_GRAYSCALE, 1);
    CHECK(out.red == out.green && out.green == out.blue && out.red > 40 && out.red < 180 && out.alpha == 200);
    out = ONE(ARGAND_EFFECT_GRAYSCALE, .5);
    CHECK(out.red > 40 && out.green < 180 && out.green > out.red);
    out = ONE(ARGAND_EFFECT_EXPOSURE, 1);
    CHECK(out.red > 40 && out.green > 180 && out.blue > 160);
    CHECK(same(ONE(ARGAND_EFFECT_EXPOSURE, 0), teal) && ONE(ARGAND_EFFECT_EXPOSURE, -1).green < 180);
    CHECK(same(ONE(ARGAND_EFFECT_CONTRAST, 1), teal) && same(ONE(ARGAND_EFFECT_CONTRAST, 0), (ArgandRgba){128, 128, 128, 200}));
    out = ONE(ARGAND_EFFECT_CONTRAST, 2);
    CHECK(out.red == 0 && out.green == 233 && out.blue == 193);
    CHECK(same(ONE(ARGAND_EFFECT_GAMMA, 1), teal) && ONE(ARGAND_EFFECT_GAMMA, 2).red > 40 && ONE(ARGAND_EFFECT_GAMMA, .5).red < 40);
    CHECK(same(ONE(ARGAND_EFFECT_POSTERIZE, 2), (ArgandRgba){0, 255, 255, 200}));
    CHECK(same(ONE(ARGAND_EFFECT_POSTERIZE, 3), (ArgandRgba){0, 128, 128, 200}));
    CHECK(same(ONE(ARGAND_EFFECT_THRESHOLD, .2), (ArgandRgba){255, 255, 255, 200}) && same(ONE(ARGAND_EFFECT_THRESHOLD, .6), (ArgandRgba){0, 0, 0, 200}));
    out = ONE(ARGAND_EFFECT_HUE, 180);
    CHECK(out.red > out.green && out.alpha == 200);                  /* teal turns toward red */
    CHECK(near(ONE(ARGAND_EFFECT_HUE, 360), teal) && near(ONE(ARGAND_EFFECT_SATURATE, 1), teal));
    out = ONE(ARGAND_EFFECT_SATURATE, 0);
    CHECK(abs(out.red - out.green) <= 2 && abs(out.green - out.blue) <= 2);
    CHECK(same(ONE(ARGAND_EFFECT_BRIGHTNESS, .5), (ArgandRgba){20, 90, 80, 200}) && same(ONE(ARGAND_EFFECT_BRIGHTNESS, 4), (ArgandRgba){160, 255, 255, 200}));
#undef ONE
    /* A list applies in order. */
    const ArgandColorEffect chain[] = {{ARGAND_EFFECT_GRAYSCALE, 1}, {ARGAND_EFFECT_INVERT, 1}, {ARGAND_EFFECT_OPACITY, .25}};
    const ArgandRgba gray = argand_rgba_apply_effects(teal, chain, 1), both = argand_rgba_apply_effects(teal, chain, 3);
    CHECK(both.red == 255 - gray.red && both.alpha == 50);
    /* Out-of-range amounts are invalid, and leave the color alone. */
    const ArgandColorEffect bad[] = {{ARGAND_EFFECT_INVERT, 2}, {ARGAND_EFFECT_GAMMA, 0}, {ARGAND_EFFECT_POSTERIZE, 1}, {ARGAND_EFFECT_CONTRAST, -1},
                                     {ARGAND_EFFECT_OPACITY, NAN}, {(ArgandColorEffectKind)40, 1}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        CHECK(!argand_color_effects_valid(&bad[i], 1) && same(argand_rgba_apply_effects(teal, &bad[i], 1), teal));
    CHECK(argand_color_effects_valid(NULL, 0) && !argand_color_effects_valid(NULL, 1));
    ArgandColorEffectKind kind;
    CHECK(argand_color_effect_parse("posterize", &kind) == ARGAND_RESULT_OK && kind == ARGAND_EFFECT_POSTERIZE);
    CHECK(argand_color_effect_parse("sepia", &kind) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    puts("effects: eleven adjustments, applied in order, validated");
}

/* A backing panel with a label over it, at (2, 1). */
typedef struct Stage { ArgandTree *tree; ArgandNodeId back, stack, label; } Stage;

static Stage stage(ArgandRgba back, ArgandRgba ink, ArgandRgba label_fill)
{
    Stage s;
    ArgandNodeId slot;
    OK(argand_tree_create(NULL, &s.tree));
    OK(argand_panel_mount(s.tree, (ArgandNodeId){0}, display, &(ArgandPanelOptions){.fill = back}, &s.back));
    const ArgandBoxLayout layers = {.kind = ARGAND_BOX_LAYOUT_STACK, .fallback = {.columns = {.min = 16, .max = 16, .bounded = true}, .rows = {.min = 3, .max = 3, .bounded = true}}};
    OK(argand_box_layout_mount(s.tree, s.back, display, &layers, &s.stack));
    const ArgandBoxLayout at = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 2, .top = 1, .right = 0, .bottom = 0},
                                .fallback = {.columns = {.min = 8, .max = 8, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}}};
    OK(argand_box_layout_mount(s.tree, s.stack, display, &at, &slot));
    const ArgandLabelOptions label = {.text = {"ARCHWAYS", 8}, .style = {.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .tab_stop = 4,
                                      .color = {.foreground = ink, .background = label_fill}}};
    OK(argand_label_mount(s.tree, slot, display, &label, &s.label));
    return s;
}

static ArgandCellView cell(const Stage *s, int32_t x, int32_t y)
{
    ArgandCellView c;
    OK(argand_frame_cell(argand_tree_frame(s->tree), (ArgandCellPoint){x, y}, &c));
    return c;
}

static void show(Stage *s, ArgandMaterialHook *material)
{
    if (material) {
        const ArgandPaintHook hook = argand_material_hook(material);
        OK(argand_tree_set_paint_hook(s->tree, s->label, &hook));
    }
    OK(argand_tree_tick(s->tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(s->tree, SIZE));
}

static const ArgandRgba NIGHT = {20, 30, 60, 255}, PAPER = {240, 240, 240, 255};

static void stepping(void)
{
    /* A hue that turns 30 degrees per index. Without a step every character
     * has one color; with a step of one each has the next hue. */
    ArgandPaint hue = {.kind = ARGAND_PAINT_CHANNELS, .opacity = 1};
    hue.content.channels = (ArgandPaintChannels){.space = ARGAND_COLOR_OKLCH, .per_index = true, .hue_step = 30,
        .channel = {argand_paint_track_constant(.75), argand_paint_track_constant(.14), argand_paint_track_constant(20), argand_paint_track_constant(0)}};
    ArgandMaterialHook material = {.ink = &hue};
    Stage s = stage(NIGHT, PAPER, (ArgandRgba){0});
    show(&s, &material);
    for (int x = 3; x < 10; ++x) CHECK(same(cell(&s, x, 1).style.foreground, cell(&s, 2, 1).style.foreground));
    const ArgandRgba flat = cell(&s, 2, 1).style.foreground;
    material.index_step = 1;
    OK(argand_tree_invalidate(s.tree, s.label, ARGAND_INVALIDATE_PAINT));
    show(&s, NULL);
    CHECK(same(cell(&s, 2, 1).style.foreground, flat));
    for (int x = 2; x < 10; ++x) {
        ArgandRgba expected;
        OK(argand_paint_sample_index_rgba(&hue, (ArgandPaintSample){.x = x - 2, .y = 0, .motion = ARGAND_MOTION_FULL}, x - 2, material.conversion, &expected));
        CHECK(same(cell(&s, x, 1).style.foreground, expected));
        if (x > 2) CHECK(!same(cell(&s, x, 1).style.foreground, cell(&s, x - 1, 1).style.foreground));
    }
    /* The fill paint steps by cell. */
    material = (ArgandMaterialHook){.fill = &hue, .fill_index_step = 2};
    OK(argand_tree_invalidate(s.tree, s.label, ARGAND_INVALIDATE_PAINT));
    show(&s, &material);
    ArgandRgba third;
    OK(argand_paint_sample_index_rgba(&hue, (ArgandPaintSample){.x = 3, .y = 0, .motion = ARGAND_MOTION_FULL}, 6, material.conversion, &third));
    CHECK(same(cell(&s, 5, 1).style.background, third) && !same(cell(&s, 5, 1).style.background, cell(&s, 6, 1).style.background));
    argand_tree_destroy(s.tree);
    puts("stepping: a material's index walks along a label's characters and a fill's cells");
}

static void blending(void)
{
    /* A label with an orange plate over a night panel. */
    const ArgandRgba orange = {250, 150, 40, 255}, ink = {200, 255, 220, 255};
    const ArgandCompositeOptions multiply = {.blend = ARGAND_BLEND_MULTIPLY}, screen = {.blend = ARGAND_BLEND_SCREEN};
    ArgandRgba plain_fill, expected;

    Stage plain = stage(NIGHT, ink, orange);
    show(&plain, NULL);
    plain_fill = cell(&plain, 4, 1).style.background;
    CHECK(same(plain_fill, orange) && same(cell(&plain, 4, 1).style.foreground, ink));
    argand_tree_destroy(plain.tree);

    /* Multiply the plate into the panel; screen the ink over the result. */
    ArgandMaterialHook material = {.fill_composite = &multiply, .ink_composite = &screen};
    Stage s = stage(NIGHT, ink, orange);
    show(&s, &material);
    OK(argand_rgba_composite(NIGHT, orange, &multiply, &expected));
    CHECK(same(cell(&s, 4, 1).style.background, expected) && !same(expected, orange) && expected.red < NIGHT.red + 1);
    ArgandRgba lit;
    OK(argand_rgba_composite(expected, ink, &screen, &lit));
    CHECK(same(cell(&s, 4, 1).style.foreground, lit) && cell(&s, 4, 1).glyph.data[0] == 'C');
    CHECK(same(cell(&s, 0, 0).style.background, NIGHT));            /* outside the label nothing changes */

    /* Only the ink composited: fills are plain source-over. */
    material = (ArgandMaterialHook){.ink_composite = &multiply};
    OK(argand_tree_invalidate(s.tree, s.label, ARGAND_INVALIDATE_PAINT));
    show(&s, &material);
    OK(argand_rgba_composite(orange, ink, &multiply, &expected));
    CHECK(near(cell(&s, 4, 1).style.background, orange) && same(cell(&s, 4, 1).style.foreground, expected));

    /* A fill paint composites over what lies beneath, cell by cell. */
    ArgandPaint wash = {.kind = ARGAND_PAINT_SOLID, .opacity = 1, .content.solid = {.space = ARGAND_COLOR_SRGB, .channel = {1, .5, .5, 0}, .alpha = 1}};
    material = (ArgandMaterialHook){.fill = &wash, .fill_composite = &screen};
    Stage clear = stage(NIGHT, ink, (ArgandRgba){0});
    show(&clear, &material);
    OK(argand_rgba_composite(NIGHT, (ArgandRgba){255, 128, 128, 255}, &screen, &expected));
    CHECK(same(cell(&clear, 4, 1).style.background, expected) && expected.blue > NIGHT.blue && expected.blue < 255);
    argand_tree_destroy(clear.tree);

    /* A plate screened over text: the text beneath shows through the same
     * composite, as its background does, and stays readable. */
    {
        Stage under = stage(NIGHT, ink, (ArgandRgba){0});
        ArgandNodeId plate;
        const ArgandRgba glass = {90, 60, 200, 255};
        OK(argand_panel_mount(under.tree, under.stack, display, &(ArgandPanelOptions){.fill = glass}, &plate));
        ArgandMaterialHook over = {.fill_composite = &screen};
        const ArgandPaintHook hook = argand_material_hook(&over);
        OK(argand_tree_set_paint_hook(under.tree, plate, &hook));
        show(&under, NULL);
        ArgandRgba text;
        OK(argand_rgba_composite(NIGHT, glass, &screen, &expected));
        OK(argand_rgba_composite(ink, glass, &screen, &text));
        CHECK(same(cell(&under, 4, 1).style.background, expected) && cell(&under, 4, 1).glyph.data[0] == 'C');
        CHECK(same(cell(&under, 4, 1).style.foreground, text) && same(cell(&under, 0, 0).style.background, expected));
        /* The same with the plate's color coming from a fill paint. */
        ArgandPaint violet = {.kind = ARGAND_PAINT_SOLID, .opacity = 1, .content.solid = argand_color_from_rgba(glass)};
        OK(argand_panel_set(under.tree, plate, &(ArgandPanelOptions){.fill = {0}}));
        over = (ArgandMaterialHook){.fill = &violet, .fill_composite = &screen};
        const ArgandPaintHook painted = argand_material_hook(&over);
        OK(argand_tree_set_paint_hook(under.tree, plate, &painted));
        show(&under, NULL);
        CHECK(near(cell(&under, 4, 1).style.background, expected) && cell(&under, 4, 1).glyph.data[0] == 'C' &&
              near(cell(&under, 4, 1).style.foreground, text));
        argand_tree_destroy(under.tree);
    }

    /* Dissolve varies by cell: some cells take the plate, some keep the panel. */
    const ArgandCompositeOptions dissolve = {.blend = ARGAND_BLEND_DISSOLVE, .seed = 5};
    material = (ArgandMaterialHook){.fill_composite = &dissolve};
    Stage half = stage(NIGHT, ink, (ArgandRgba){250, 150, 40, 128});
    show(&half, &material);
    unsigned plate = 0, panel = 0;
    for (int x = 2; x < 10; ++x) {
        const ArgandRgba b = cell(&half, x, 1).style.background;
        if (same(b, NIGHT)) ++panel; else ++plate;
    }
    CHECK(plate && panel);
    argand_tree_destroy(half.tree);

    /* A mix rule and a composite together are refused. */
    const ArgandMaterialMix mix = {.fill_alpha = .5};
    material = (ArgandMaterialHook){.fill_composite = &multiply, .mix = &mix};
    const ArgandPaintHook hook = argand_material_hook(&material);
    OK(argand_tree_set_paint_hook(s.tree, s.label, &hook));
    OK(argand_tree_invalidate(s.tree, s.label, ARGAND_INVALIDATE_PAINT));
    CHECK(argand_tree_publish(s.tree, SIZE) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(s.tree);
    puts("blending: blend modes on a stock component's fills, ink and fill paint");
}

/* Blocks beneath, blocks above: with SUBCELL the picture of both, fitted; with the other method the ink replaces the ink. */
static void subcell(void)
{
    enum { LEFT = 2, WIDE = 8 };
    static const char *const halves[] = {"\xe2\x96\x8c\xe2\x96\x8c\xe2\x96\x8c\xe2\x96\x8c", "\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80" "A"};
    /* The ink above is near to gold through the glass, so three quarters of a cell are alike and neither half can draw it. */
    const ArgandRgba gold = {250, 190, 90, 255}, rose = {170, 180, 150, 255}, glass = {60, 160, 220, 128};
    const ArgandCompositeOptions points = {.space = ARGAND_COLOR_OKLAB, .gamut = ARGAND_GAMUT_REDUCE_CHROMA, .method = ARGAND_COMPOSITE_METHOD_SUBCELL,
                                           .glyphs = ARGAND_GLYPH_SET_SEXTANTS};
    ArgandLabelOptions label = {.text = {halves[0], strlen(halves[0])}, .style = {.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .tab_stop = 4, .color = {.foreground = gold}}};
    /* 0: nothing above mixes. 1: the ink and the fill do. 2: the fill is a paint. 3: only the fill does. 4: only the ink. */
    for (int way = 0; way < 5; ++way) {
        Stage s = stage(NIGHT, gold, (ArgandRgba){0});
        OK(argand_label_set(s.tree, s.label, &label));
        ArgandNodeId slot, top;
        const ArgandBoxLayout at = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = LEFT, .top = 1, .right = 0, .bottom = 0},
                                    .fallback = {.columns = {.min = WIDE, .max = WIDE, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}}};
        OK(argand_box_layout_mount(s.tree, s.stack, display, &at, &slot));
        ArgandLabelOptions above = label;
        above.text = (ArgandByteView){halves[1], strlen(halves[1])};
        above.style.color = (ArgandCellStyle){.foreground = rose, .background = way == 2 ? (ArgandRgba){0} : glass};
        OK(argand_label_mount(s.tree, slot, display, &above, &top));
        ArgandPaint pane = {.kind = ARGAND_PAINT_SOLID, .opacity = 1, .content.solid = argand_color_from_rgba(glass)};
        ArgandMaterialHook material = {.fill = way == 2 ? &pane : NULL, .ink_composite = way && way != 3 ? &points : NULL, .fill_composite = way && way != 4 ? &points : NULL};
        const ArgandPaintHook hook = argand_material_hook(&material);
        if (way) OK(argand_tree_set_paint_hook(s.tree, top, &hook));
        OK(argand_tree_tick(s.tree, 0, ARGAND_MOTION_FULL));
        OK(argand_tree_publish(s.tree, SIZE));
        const ArgandOwnerToken owner = argand_node_owner(top);
        for (int32_t x = 0; x < WIDE; ++x) {
            const ArgandShadeCell beneath = {.glyph = {halves[0], x < 4 ? 3 : 0}, .columns = 1, .style = {.foreground = gold, .background = NIGHT}},
                                  fill = {.style = {.background = glass}},
                                  ink = {.glyph = x < 6 ? (ArgandByteView){halves[1], 3} : x == 6 ? (ArgandByteView){"A", 1} : (ArgandByteView){0}, .columns = 1, .style = {.foreground = rose}};
            ArgandCellBlendOptions options = {.cell = {LEFT + x, 1}};
            const ArgandCellView got = cell(&s, LEFT + x, 1);
            if (!way) {
                CHECK(x >= 6 || (got.glyph.count == 3 && !memcmp(got.glyph.data, halves[1], 3)));
                continue;
            }
            if (x == 7 && way != 2) {   /* The words end before it: only a fill paint goes there. */
                CHECK(!got.glyph.count && same(got.style.background, NIGHT));
                continue;
            }
            ArgandShadeCell want;
            options.composite = way != 4 ? points : (ArgandCompositeOptions){.space = ARGAND_COLOR_LINEAR_SRGB};
            OK(argand_cell_blend(&beneath, &fill, &options, &want));
            options.composite = way != 3 ? points : (ArgandCompositeOptions){.space = ARGAND_COLOR_LINEAR_SRGB};
            if (ink.glyph.count) OK(argand_cell_blend(&want, &ink, &options, &want));
            CHECK(same(got.style.background, want.style.background) && got.glyph.count == want.glyph.count);
            CHECK(!want.glyph.count || (!memcmp(got.glyph.data, want.glyph.data, want.glyph.count) && same(got.style.foreground, want.style.foreground)));
            if (ink.glyph.count) CHECK(got.owner == owner);
            if (x < 4 && way != 3) CHECK(memcmp(got.glyph.data, halves[1], 3) && memcmp(got.glyph.data, halves[0], 3));
        }
        argand_tree_destroy(s.tree);
    }
    puts("subcell: a material's fill and ink mixed at the points of a cell");
}

static void filtered(void)
{
    const ArgandRgba orange = {250, 150, 40, 255}, ink = {200, 255, 220, 255};
    const ArgandColorEffect gray[] = {{ARGAND_EFFECT_GRAYSCALE, 1}}, negative[] = {{ARGAND_EFFECT_INVERT, 1}, {ARGAND_EFFECT_BRIGHTNESS, .5}};
    ArgandMaterialHook material = {.ink_effects = gray, .ink_effect_count = 1, .fill_effects = negative, .fill_effect_count = 2};
    Stage s = stage(NIGHT, ink, orange);
    show(&s, &material);
    CHECK(same(cell(&s, 4, 1).style.foreground, argand_rgba_apply_effects(ink, gray, 1)));
    CHECK(same(cell(&s, 4, 1).style.background, argand_rgba_apply_effects(orange, negative, 2)));
    CHECK(same(cell(&s, 0, 0).style.background, NIGHT));
    /* After an ink paint, the effects apply to the sampled ink. */
    ArgandPaint red = {.kind = ARGAND_PAINT_SOLID, .opacity = 1, .content.solid = {.space = ARGAND_COLOR_SRGB, .channel = {1, 0, 0, 0}, .alpha = 1}};
    material = (ArgandMaterialHook){.ink = &red, .ink_effects = negative, .ink_effect_count = 1};
    OK(argand_tree_invalidate(s.tree, s.label, ARGAND_INVALIDATE_PAINT));
    show(&s, &material);
    CHECK(same(cell(&s, 4, 1).style.foreground, (ArgandRgba){0, 255, 255, 255}));
    /* An invalid list fails the frame. */
    const ArgandColorEffect bad[] = {{ARGAND_EFFECT_POSTERIZE, 1}};
    material = (ArgandMaterialHook){.ink_effects = bad, .ink_effect_count = 1};
    const ArgandPaintHook hook = argand_material_hook(&material);
    OK(argand_tree_set_paint_hook(s.tree, s.label, &hook));
    OK(argand_tree_invalidate(s.tree, s.label, ARGAND_INVALIDATE_PAINT));
    CHECK(argand_tree_publish(s.tree, SIZE) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(s.tree);
    puts("filtered: color effects on a stock component's ink and fills");
}

static void focus(void)
{
    /* A hue that turns with time, strongest on row 2: rows further away are
     * darker, grayer and slower. */
    ArgandPaint p = {.kind = ARGAND_PAINT_CHANNELS, .opacity = 1};
    p.content.channels = (ArgandPaintChannels){.space = ARGAND_COLOR_OKLCH,
        .channel = {argand_paint_track_constant(.8), argand_paint_track_constant(.15),
                    {.initial = 0, .rate = 90, .minimum = 0, .maximum = 360, .boundary = ARGAND_PAINT_LOOP}, argand_paint_track_constant(0)}};
    ArgandColor plain, near_row, far_row, same_row, capped;
    const ArgandPaintSample at = {.x = 5, .y = 2, .elapsed_us = 2000000, .motion = ARGAND_MOTION_FULL};
    ArgandPaintSample away = at, further = at, on_band = at;
    away.y = 4;
    further.y = 7;
    OK(argand_paint_sample(&p, at, &plain));
    p.focus = (ArgandPaintFocus){.mode = ARGAND_PATTERN_FOCUS_ROW, .center_y = 2, .speed_falloff = .5, .saturation_falloff = .25, .brightness_falloff = .1};
    OK(argand_paint_sample(&p, at, &same_row));
    OK(argand_paint_sample(&p, away, &near_row));
    OK(argand_paint_sample(&p, further, &far_row));
    /* On the focus the paint is untouched. */
    CHECK(same_row.space == plain.space && same_row.channel[0] == plain.channel[0] && same_row.channel[2] == plain.channel[2]);
    /* Two rows away: lightness 0.9^2, chroma 0.75^2, the clock a quarter as fast. */
    CHECK(fabs(near_row.channel[0] - .8 * .81) < 1e-9 && fabs(near_row.channel[1] - .15 * .5625) < 1e-9);
    CHECK(fabs(near_row.channel[2] - 45) < 1e-6 && fabs(plain.channel[2] - 180) < 1e-6);
    CHECK(far_row.channel[0] < near_row.channel[0] && far_row.channel[1] < near_row.channel[1]);
    /* Reach caps the distance; the other modes measure their own way. */
    p.focus.reach = 2;
    OK(argand_paint_sample(&p, further, &capped));
    CHECK(fabs(capped.channel[0] - near_row.channel[0]) < 1e-12);
    p.focus = (ArgandPaintFocus){.mode = ARGAND_PATTERN_FOCUS_COLUMN, .center_x = 5, .brightness_falloff = .5};
    OK(argand_paint_sample(&p, away, &capped));
    CHECK(fabs(capped.channel[0] - .8) < 1e-12);                   /* same column: no distance */
    p.focus.mode = ARGAND_PATTERN_FOCUS_RADIAL;
    p.focus.center_y = 2;
    OK(argand_paint_sample(&p, away, &capped));
    CHECK(fabs(capped.channel[0] - .8 * pow(.5, 4)) < 1e-9);       /* two rows count as four columns */
    p.focus.mode = ARGAND_PATTERN_FOCUS_DIAGONAL;
    on_band.x = 9;
    on_band.y = 0;                                                 /* four columns right, two rows up */
    OK(argand_paint_sample(&p, on_band, &capped));
    CHECK(fabs(capped.channel[0] - .8) < 1e-12);
    p.focus.saturation_falloff = 1.5;
    CHECK(argand_paint_sample(&p, at, &capped) == ARGAND_RESULT_INVALID_ARGUMENT);
    puts("focus: a paint dims, desaturates and slows with distance from a row, column, point or band");
}

static ArgandCellView scene_cell(ArgandScene *scene, int32_t x, int32_t y)
{
    const ArgandFrame *frame;
    ArgandCellView c;
    OK(argand_scene_render(scene, (ArgandCellSize){12, 2}, &frame));
    OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c));
    return c;
}

static void documents(void)
{
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    const char *doc =
        "[{\"op\":\"paint\",\"id\":\"hue\",\"kind\":\"channels\",\"channels\":{\"space\":\"oklch\",\"perIndex\":true,\"hueStep\":30,"
        "\"channels\":[{\"initial\":0.75,\"minimum\":0.75,\"maximum\":0.75},{\"initial\":0.14,\"minimum\":0.14,\"maximum\":0.14},"
        "{\"initial\":20,\"minimum\":20,\"maximum\":20},{}]}},"
        "{\"op\":\"material\",\"id\":\"rainbow\",\"ink\":\"hue\",\"indexStep\":1,\"fillComposite\":{\"blend\":\"multiply\"},"
        "\"inkEffects\":[{\"kind\":\"brightness\",\"amount\":0.5}]},"
        "{\"op\":\"panel\",\"id\":\"back\",\"fill\":\"#fa9628\"},"
        "{\"op\":\"label\",\"id\":\"word\",\"parent\":\"back\",\"text\":\"ARCHWAYS\",\"foreground\":\"#ffffff\",\"material\":\"rainbow\"}]";
    if (argand_scene_command(scene, (ArgandByteView){doc, strlen(doc)}) != ARGAND_RESULT_OK) {
        fprintf(stderr, "scene refused: %s\n", argand_scene_error(scene));
        exit(EXIT_FAILURE);
    }
    OK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL));
    ArgandRgba previous = {0};
    for (int x = 0; x < 8; ++x) {
        const ArgandCellView c = scene_cell(scene, x, 0);
        CHECK(c.glyph.count == 1 && c.glyph.data[0] == "ARCHWAYS"[x]);
        CHECK(!same(c.style.foreground, previous));
        previous = c.style.foreground;
        CHECK(c.style.foreground.red <= 128 && c.style.foreground.green <= 128 && c.style.foreground.blue <= 128);
    }
    argand_scene_destroy(scene);

    /* A mix and a composite, or an effect out of range, are refused by name. */
    static const char *const refused[][2] = {
        {"{\"op\":\"material\",\"id\":\"m\",\"mix\":{\"fillAlpha\":0.5},\"inkComposite\":{\"blend\":\"screen\"}}", "mix"},
        {"{\"op\":\"material\",\"id\":\"m\",\"inkComposite\":{\"glyphs\":[\"sextants\"]}}", "inkComposite"},
        {"{\"op\":\"material\",\"id\":\"m\",\"fillComposite\":{\"method\":\"subcell\",\"glyphs\":[\"shapes\",\"glow\"]}}", "fillComposite"},
        {"{\"op\":\"material\",\"id\":\"m\",\"inkEffects\":[{\"kind\":\"gamma\",\"amount\":0}]}", "inkEffects"},
        {"{\"op\":\"material\",\"id\":\"m\",\"fillEffects\":[{\"kind\":\"sepia\",\"amount\":1}]}", "kind"},
    };
    for (size_t i = 0; i < sizeof refused / sizeof *refused; ++i) {
        OK(argand_scene_create(NULL, NULL, &scene));
        OK(argand_scene_register_stock(scene));
        CHECK(argand_scene_command(scene, (ArgandByteView){refused[i][0], strlen(refused[i][0])}) != ARGAND_RESULT_OK);
        CHECK(strstr(argand_scene_error(scene), refused[i][1]));
        argand_scene_destroy(scene);
    }
    puts("documents: stepping, effects and blending as material fields");
}

int main(void)
{
    effects();
    stepping();
    blending();
    subcell();
    filtered();
    focus();
    documents();
    return 0;
}
