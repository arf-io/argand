/* Material paint: tracks, channel colors, stops, indexed palettes, caller
 * samplers and the material paint hook on a stock component.
 *   argand_material --track < rows
 * reads "initial rate min max step period_us boundary easing seed time_us
 * index trig" rows (trig 1: the table cosine for sine easing) and prints each value's bits,
 * for comparison with another implementation of the same track. */
#include <argand/controls.h>
#include <argand/editor.h>
#include <argand/material.h>
#include <argand/cell_art.h>
#include <argand/numeric.h>
#include <argand/layout.h>
#include <argand/skin.h>
#include <argand/widgets.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static uint32_t rgb(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

static double track(ArgandPaintTrack t, ArgandTimeUs us, double index)
{
    double v;
    CHECK(argand_paint_track_sample(&t, us, index, &v) == ARGAND_RESULT_OK);
    return v;
}

static double half_sine(void *user, double degrees) { (void)user; return argand_table_sin(degrees) / 2; }
static double angle_of(void *user, double angle) { (void)user; return angle; }

/* Math sources: the table cosine gives the table sine easing and
 * the one OKLCH color the stock cosine rounds differently. A member wins
 * over the source, a missing one falls back to it, and a radian record
 * sees its angles converted. */
static void trig(void)
{
    static const ArgandMath table = {.source = ARGAND_MATH_TABLE};
    const ArgandMath bundled = {.source = ARGAND_MATH_BUNDLED}, halved = {.source = ARGAND_MATH_TABLE, .sine = half_sine};
    CHECK(argand_math_sin(&table, 30) == argand_table_sin(30) && argand_math_cos(NULL, 0) == 1);
    CHECK(argand_math_sin(&bundled, 90) == argand_sin(90 * 0.017453292519943295769));
    CHECK(argand_math_sin(&halved, 90) == .5 && argand_math_cos(&halved, 30) == argand_table_cos(30));
    const ArgandMath radians = {.unit = ARGAND_ANGLE_RADIANS, .sine = angle_of};
    CHECK(argand_math_sin(&radians, 180) == 180 * 3.14159265358979323846 / 180);
    const ArgandMath broken = {.source = (ArgandMathSource)7};
    CHECK(!argand_math_valid(&broken) && isnan(argand_math_cos(&broken, 0)) && argand_math_valid(NULL));
    ArgandPaintTrack eased = {.rate = 1, .maximum = 1, .easing = ARGAND_SINE, .math = &table};
    double v;
    CHECK(argand_paint_track_sample(&eased, 300000, 0, &v) == ARGAND_RESULT_OK && v == .5 - .5 * argand_table_cos(.3 * 180));
    eased.math = &broken;
    CHECK(argand_paint_track_sample(&eased, 300000, 0, &v) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandColor color = {.space = ARGAND_COLOR_OKLCH, .channel = {0.7601480013388371, 0.20097916605342014, 75.97924395955144, 0}, .alpha = 1};
    ArgandRgba out;
    CHECK(argand_color_to_rgba_with(color, (ArgandRgbaConversion){.gamut = ARGAND_GAMUT_REDUCE_CHROMA, .rounding = ARGAND_QUANTIZE_LINEAR, .chroma_steps = 16, .math = &table},
                                    &out) == ARGAND_RESULT_OK && rgb(out) == 0xeaa100);
    CHECK(argand_color_to_rgba_with(color, (ArgandRgbaConversion){.gamut = ARGAND_GAMUT_REDUCE_CHROMA, .rounding = ARGAND_QUANTIZE_LINEAR, .chroma_steps = 16, .math = NULL},
                                    &out) == ARGAND_RESULT_OK && rgb(out) == 0xeaa000);
    CHECK(argand_color_to_rgba_with(color, (ArgandRgbaConversion){.gamut = ARGAND_GAMUT_REDUCE_CHROMA, .rounding = ARGAND_QUANTIZE_LINEAR, .chroma_steps = 16, .math = &broken},
                                    &out) == ARGAND_RESULT_INVALID_ARGUMENT);
}

static void tracks(void)
{
    CHECK(track(argand_paint_track_constant(.3), 123456, 7) == .3);
    const ArgandPaintTrack ramp = {.initial = 0, .rate = 1, .minimum = 0, .maximum = 1, .period_us = 1000000};
    CHECK(track(ramp, 250000, 0) == .25 && track(ramp, 3000000, 0) == 1);                 /* clamp */
    ArgandPaintTrack loop = ramp;
    loop.boundary = ARGAND_PAINT_LOOP;
    CHECK(fabs(track(loop, 1250000, 0) - .25) < 1e-12);
    ArgandPaintTrack bounce = ramp;
    bounce.boundary = ARGAND_PAINT_BOUNCE;
    CHECK(fabs(track(bounce, 1250000, 0) - .75) < 1e-12);
    ArgandPaintTrack hue = {.initial = 190, .rate = 36, .minimum = 0, .maximum = 360, .boundary = ARGAND_PAINT_LOOP,
                            .step = 10};
    CHECK(fabs(track(hue, 1000000, 2) - 246) < 1e-9);                                   /* step * index */
    ArgandPaintTrack random = {.rate = 4, .maximum = 1, .boundary = ARGAND_PAINT_RANDOM, .seed = 9};
    const double a = track(random, 100000, 0), b = track(random, 200000, 0), c = track(random, 300000, 0);
    CHECK(a == b && a != c && a >= 0 && a < 1);                                         /* held per unit */
    random.boundary = ARGAND_PAINT_SMOOTH_RANDOM;
    CHECK(track(random, 0, 0) == a && track(random, 250000, 0) == c);
    ArgandPaintTrack eased = ramp;
    eased.easing = ARGAND_EASE_IN;
    CHECK(track(eased, 500000, 0) == .25);
    ArgandPaintTrack bad = ramp;
    bad.boundary = (ArgandPaintBoundary)9;
    double v = 42;
    CHECK(argand_paint_track_sample(&bad, 0, 0, &v) == ARGAND_RESULT_INVALID_ARGUMENT && v == 42);
    bad = ramp;
    bad.rate = NAN;
    CHECK(argand_paint_track_sample(&bad, 0, 0, &v) == ARGAND_RESULT_INVALID_ARGUMENT && v == 42);
    CHECK(argand_paint_track_sample(&ramp, 0, INFINITY, &v) == ARGAND_RESULT_INVALID_ARGUMENT);
}

static ArgandRgba sample(const ArgandPaint *paint, ArgandTimeUs us, double index)
{
    ArgandRgba out;
    CHECK(argand_paint_sample_index_rgba(paint, (ArgandPaintSample){.x = 0, .y = 0, .elapsed_us = us, .motion = ARGAND_MOTION_FULL}, index,
                                         (ArgandRgbaConversion){.gamut = ARGAND_GAMUT_REDUCE_CHROMA, .rounding = ARGAND_QUANTIZE_ENCODED, .chroma_steps = 0, .math = NULL}, &out) ==
          ARGAND_RESULT_OK);
    return out;
}

static ArgandResult checker_color(void *user, ArgandPaintSample s, double index, ArgandColor *out)
{
    (void)user;
    const bool on = ((int)floor(s.x) + (int)floor(s.y) + (int)index) & 1;
    *out = (ArgandColor){.space = ARGAND_COLOR_SRGB, .channel = {on, on, on, 0}, .alpha = 1};
    return ARGAND_RESULT_OK;
}

static ArgandResult failing(void *user, ArgandPaintSample s, double index, ArgandColor *out)
{
    (void)user; (void)s; (void)index;
    *out = (ArgandColor){.space = ARGAND_COLOR_SRGB, .channel = {2, 0, 0, 0}, .alpha = 1};  /* out of domain */
    return ARGAND_RESULT_OK;
}

static void channels(void)
{
    /* Material 2 of the examples: OKLCH .76 / .08 / 190. */
    ArgandPaint paint = {.kind = ARGAND_PAINT_CHANNELS, .opacity = 1};
    paint.content.channels.space = ARGAND_COLOR_OKLCH;
    paint.content.channels.channel[0] = argand_paint_track_constant(.76);
    paint.content.channels.channel[1] = argand_paint_track_constant(.08);
    paint.content.channels.channel[2] = argand_paint_track_constant(190);
    CHECK(rgb(sample(&paint, 0, 0)) == 0x71c2bc);
    /* hue_step only applies per index. */
    paint.content.channels.hue_step = 90;
    CHECK(rgb(sample(&paint, 0, 1)) == 0x71c2bc);
    paint.content.channels.per_index = true;
    CHECK(rgb(sample(&paint, 0, 1)) != 0x71c2bc);

    /* Two stops on a loop: the position's fraction runs once around. */
    const ArgandColor stops[] = {{.space = ARGAND_COLOR_SRGB, .channel = {1, 0, 0, 0}, .alpha = 1}, {.space = ARGAND_COLOR_SRGB, .channel = {0, 0, 1, 0}, .alpha = 1}};
    ArgandPaint ramp = {.kind = ARGAND_PAINT_CHANNELS, .opacity = 1};
    ramp.content.channels.space = ARGAND_COLOR_SRGB;
    ramp.content.channels.stops = stops;
    ramp.content.channels.stop_count = 2;
    ramp.content.channels.stop_position = (ArgandPaintTrack){.rate = 1, .maximum = 1, .boundary = ARGAND_PAINT_LOOP};
    CHECK(rgb(sample(&ramp, 0, 0)) == 0xff0000 && rgb(sample(&ramp, 500000, 0)) == 0x0000ff);
    CHECK(rgb(sample(&ramp, 250000, 0)) == 0x800080);

    /* Indexed colors by the first channel, wrapped. */
    const ArgandRgba colors[] = {{1, 2, 3, 255}, {4, 5, 6, 255}, {7, 8, 9, 255}};
    ArgandPaint indexed = {.kind = ARGAND_PAINT_CHANNELS, .opacity = 1};
    indexed.content.channels.space = ARGAND_COLOR_SRGB;
    indexed.content.channels.palette = (ArgandPaletteView){.colors = colors, .count = 3};
    indexed.content.channels.channel[0] = (ArgandPaintTrack){.initial = 0, .rate = 1, .minimum = -100, .maximum = 100,
                                                             .period_us = 100000};
    CHECK(rgb(sample(&indexed, 0, 0)) == 0x010203 && rgb(sample(&indexed, 100000, 0)) == 0x040506 &&
          rgb(sample(&indexed, 400000, 0)) == 0x040506);
    indexed.content.channels.palette.colors = NULL;
    ArgandColor untouched = {0};
    CHECK(argand_paint_sample(&indexed, (ArgandPaintSample){.x = 0, .y = 0, .elapsed_us = 0, .motion = ARGAND_MOTION_FULL}, &untouched) == ARGAND_RESULT_INVALID_ARGUMENT);

    /* Reduced motion samples at time zero. */
    ArgandRgba still;
    CHECK(argand_paint_sample_rgba(&ramp, (ArgandPaintSample){.x = 0, .y = 0, .elapsed_us = 250000, .motion = ARGAND_MOTION_REDUCED}, ARGAND_GAMUT_CLIP, &still) ==
          ARGAND_RESULT_OK && rgb(still) == 0xff0000);

    ArgandPaint caller = {.kind = ARGAND_PAINT_SAMPLER, .opacity = 1, .content.sampler = {.sample = checker_color, .user = NULL}};
    ArgandRgba cell;
    CHECK(argand_paint_sample_index_rgba(&caller, (ArgandPaintSample){.x = 1, .y = 0, .elapsed_us = 0, .motion = ARGAND_MOTION_FULL}, 0, (ArgandRgbaConversion){0}, &cell) ==
          ARGAND_RESULT_OK && rgb(cell) == 0xffffff);
    CHECK(argand_paint_sample_index_rgba(&caller, (ArgandPaintSample){.x = 1, .y = 0, .elapsed_us = 0, .motion = ARGAND_MOTION_FULL}, 1, (ArgandRgbaConversion){0}, &cell) ==
          ARGAND_RESULT_OK && rgb(cell) == 0);
    caller.content.sampler.sample = failing;
    CHECK(argand_paint_sample_rgba(&caller, (ArgandPaintSample){.x = 0, .y = 0, .elapsed_us = 0, .motion = ARGAND_MOTION_FULL}, ARGAND_GAMUT_CLIP, &cell) ==
          ARGAND_RESULT_CALLBACK_FAILED);
}

/* A material hook on a stock rule recolors each glyph from the paint at
 * its absolute cell; a failing paint fails the frame. */
static void hook(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    ArgandNodeId root, rule;
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 3, .top = 2, .right = 0, .bottom = 0}, .gap = 0, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                    .fallback = {.columns = {.min = 6, .max = 6, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}, .items = NULL, .item_count = 0};
    CHECK(argand_box_layout_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &layout, &root) == ARGAND_RESULT_OK);
    const ArgandRuleOptions options = {.color = {.foreground = {255, 255, 255, 255}, .background = {0, 0, 0, 255}}};
    CHECK(argand_rule_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, options, &rule) == ARGAND_RESULT_OK);
    ArgandPaint caller = {.kind = ARGAND_PAINT_SAMPLER, .opacity = 1, .content.sampler = {.sample = checker_color, .user = NULL}};
    ArgandMaterialHook material = {.ink = &caller, .origin = {3, 2}};
    const ArgandPaintHook paint_hook = argand_material_hook(&material);
    CHECK(paint_hook.glyph && !paint_hook.before && paint_hook.repaint_us == ARGAND_FRAME_US);
    CHECK(argand_tree_set_paint_hook(tree, rule, &paint_hook) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){12, 4}) == ARGAND_RESULT_OK);
    for (int x = 3; x < 9; ++x) {
        ArgandCellView cell;
        CHECK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, 2}, &cell) == ARGAND_RESULT_OK);
        CHECK(cell.glyph.count && rgb(cell.style.foreground) == ((x + 2) & 1 ? 0xffffffu : 0));
    }
    caller.content.sampler.sample = failing;
    CHECK(argand_tree_invalidate(tree, rule, ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){12, 4}) == ARGAND_RESULT_CALLBACK_FAILED);
    argand_tree_destroy(tree);
}

/* A material paints the text of stock components on a running tree: the
 * hook samples each glyph as the tree draws it and repaints on its
 * cadence, so the ink moves without remounting anything. */
static ArgandRgba ink_at(const ArgandTree *tree, int x, int y)
{
    ArgandCellView cell;
    CHECK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK && cell.glyph.count);
    return cell.style.foreground;
}

static void running(void)
{
    ArgandPaint paint = {.kind = ARGAND_PAINT_CHANNELS, .opacity = 1};
    paint.content.channels.space = ARGAND_COLOR_OKLCH;
    paint.content.channels.channel[0] = argand_paint_track_constant(.75);
    paint.content.channels.channel[1] = argand_paint_track_constant(.1);
    paint.content.channels.channel[2] = (ArgandPaintTrack){.rate = 360, .maximum = 360, .boundary = ARGAND_PAINT_LOOP};
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    ArgandNodeId root, label, button, panel, view, inner;
    const ArgandBoxLayout column = {.kind = ARGAND_BOX_LAYOUT_COLUMN};
    CHECK(argand_box_layout_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &column, &root) == ARGAND_RESULT_OK);
    const ArgandLabelOptions text = {.text = {"Text", 4}, .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
                                               .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false, .color = {.foreground = {9, 9, 9, 255}, .background = {0, 0, 0, 255}}}};
    CHECK(argand_label_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &text, &label) == ARGAND_RESULT_OK);
    const ArgandControlStyle style = argand_control_style_default();
    CHECK(argand_button_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, (ArgandByteView){"Go", 2}, &style, &button) ==
          ARGAND_RESULT_OK);
    ArgandPanelOptions framed = {.framed = true};
    framed.title = text;
    CHECK(argand_panel_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &framed, &panel) == ARGAND_RESULT_OK);
    ArgandEditor *editor;
    CHECK(argand_editor_create(NULL, (ArgandByteView){"edit", 4}, NULL, &editor) == ARGAND_RESULT_OK);
    const ArgandEditorViewOptions editing = {.editor = editor};
    CHECK(argand_editor_view_mount(tree, panel, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &editing, &view) == ARGAND_RESULT_OK);
    (void)inner;
    ArgandMaterialHook material = {.ink = &paint, .repaint_us = 50000};
    const ArgandPaintHook hook = argand_material_hook(&material);
    const ArgandNodeId nodes[] = {label, button, panel, view};
    for (int i = 0; i < 4; ++i) CHECK(argand_tree_set_paint_hook(tree, nodes[i], &hook) == ARGAND_RESULT_OK);
    ArgandRgba expected[2];
    for (int step = 0; step < 2; ++step) {
        const ArgandTimeUs now = step ? 250000 : 0;
        CHECK(argand_tree_tick(tree, now, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree, (ArgandCellSize){12, 8}) == ARGAND_RESULT_OK);
        CHECK(argand_material_sample(&material, &paint, (ArgandCellPoint){0, 0}, now, ARGAND_MOTION_FULL, &expected[step]) ==
              ARGAND_RESULT_OK);
        ArgandNodeGeometry g;
        for (int i = 0; i < 4; ++i) {
            CHECK(argand_tree_geometry(tree, nodes[i], &g) == ARGAND_RESULT_OK);
            /* The first glyph of each node: the label, the button's text,
             * the panel frame or title, the editor's text. */
            bool found = false;
            for (int32_t y = g.bounds.origin.y; y < g.bounds.origin.y + (int32_t)g.bounds.size.rows && !found; ++y)
                for (int32_t x = g.bounds.origin.x; x < g.bounds.origin.x + (int32_t)g.bounds.size.columns && !found; ++x) {
                    ArgandCellView cell;
                    CHECK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK);
                    if (!cell.glyph.count || cell.glyph.data[0] == ' ') continue;
                    found = true;
                    CHECK(rgb(ink_at(tree, x, y)) == rgb(expected[step]));
                }
            CHECK(found);
        }
    }
    CHECK(rgb(expected[0]) != rgb(expected[1]));
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
}

/* A mix rule writes a node's translucent fill and its text by the encoded
 * rule: the fill mixes at its exact coverage and tints a half block
 * beneath; text folds the half block's ink into its background. */
static void mixing(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    ArgandNodeId root, art, panel, label;
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK};
    CHECK(argand_box_layout_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &stack, &root) == ARGAND_RESULT_OK);
    const ArgandDrawnCell cells[3] = {{.scalar = 0x2580, .foreground = {200, 100, 50, 255}, .background = {10, 20, 30, 255}},
                                    {.scalar = 0x2580, .foreground = {200, 100, 50, 255}, .background = {10, 20, 30, 255}},
                                    {.scalar = 'q', .foreground = {90, 90, 90, 255}, .background = {40, 40, 40, 255}}};
    const ArgandCellArtOptions under = {.art = {.cells = cells, .size = {3, 1}}, .opacity = 1, .mix = {.rounding = ARGAND_MIX_ROUND_NEAREST, .flatten = ARGAND_FLATTEN_COVERAGE}};
    CHECK(argand_cell_art_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &under, &art) == ARGAND_RESULT_OK);
    const ArgandPanelOptions fill = {.fill = {100, 150, 200, 255}};
    const ArgandBoxLayout sized = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 0, .top = 0, .right = 0, .bottom = 0}, .gap = 0, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                   .fallback = {.columns = {.min = 3, .max = 3, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}, .items = NULL, .item_count = 0};
    ArgandNodeId box;
    CHECK(argand_box_layout_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &sized, &box) == ARGAND_RESULT_OK);
    CHECK(argand_panel_mount(tree, box, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &fill, &panel) == ARGAND_RESULT_OK);
    const ArgandLabelOptions text = {.text = {"T", 1}, .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
                                            .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false, .color = {.foreground = {250, 250, 250, 255}, .background = {0, 0, 0, 0}}}};
    CHECK(argand_label_mount(tree, panel, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &text, &label) == ARGAND_RESULT_OK);
    const ArgandMaterialMix fill_rule = {.fill_alpha = .3, .fill = {.ink = ARGAND_MIX_INK_TINTED}}, text_rule = {0};
    ArgandMaterialHook fill_hook = {.mix = &fill_rule}, text_hook = {.mix = &text_rule};
    const ArgandPaintHook a = argand_material_hook(&fill_hook), b = argand_material_hook(&text_hook);
    CHECK(argand_tree_set_paint_hook(tree, panel, &a) == ARGAND_RESULT_OK && argand_tree_set_paint_hook(tree, label, &b) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && argand_tree_publish(tree, (ArgandCellSize){3, 1}) == ARGAND_RESULT_OK);
    const ArgandRgba tint = {100, 150, 200, 255};
    const ArgandRgba bg = argand_rgba_mix((ArgandRgba){10, 20, 30, 255}, tint, .3, NULL), ink = argand_rgba_mix((ArgandRgba){200, 100, 50, 255}, tint, .3, NULL);
    ArgandCellView cell;
    CHECK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){1, 0}, &cell) == ARGAND_RESULT_OK);  /* tinted half block */
    CHECK(rgb(cell.style.background) == rgb(bg) && rgb(cell.style.foreground) == rgb(ink));
    CHECK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){2, 0}, &cell) == ARGAND_RESULT_OK);  /* 'q' keeps its ink */
    CHECK(rgb(cell.style.foreground) == 0x5a5a5a && rgb(cell.style.background) == rgb(argand_rgba_mix((ArgandRgba){40, 40, 40, 255}, tint, .3, NULL)));
    CHECK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){0, 0}, &cell) == ARGAND_RESULT_OK);  /* text folds the half */
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == 'T' && rgb(cell.style.foreground) == 0xfafafa);
    CHECK(rgb(cell.style.background) == rgb(argand_rgba_mix(bg, ink, .5, NULL)));
    ArgandMaterialMix broken = {.fill = {.ink = (ArgandMixInk)9}};
    fill_hook.mix = &broken;
    CHECK(argand_tree_invalidate(tree, panel, ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){3, 1}) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

static int dump_tracks(void)
{
    double initial, rate, minimum, maximum, step, index;
    unsigned long long period, time;
    int boundary, easing, trig;
    unsigned seed;
    while (scanf("%lf %lf %lf %lf %lf %llu %d %d %u %llu %lf %d", &initial, &rate, &minimum, &maximum, &step,
                 &period, &boundary, &easing, &seed, &time, &index, &trig) == 12) {
        static const ArgandMath table = {.source = ARGAND_MATH_TABLE};
        const ArgandPaintTrack t = {.initial = initial, .step = step, .rate = rate, .minimum = minimum, .maximum = maximum, .period_us = period, .boundary = (ArgandPaintBoundary)boundary,
                                    .easing = (ArgandEasing)easing, .seed = seed, .math = trig ? &table : NULL};
        double v;
        if (argand_paint_track_sample(&t, time, index, &v) != ARGAND_RESULT_OK) { puts("error"); continue; }
        uint64_t bits;
        memcpy(&bits, &v, sizeof bits);
        printf("%016llx\n", (unsigned long long)bits);
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--track")) return dump_tracks();
    tracks();
    trig();
    channels();
    hook();
    running();
    mixing();
    return 0;
}
