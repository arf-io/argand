/* Mixed Materials: the `material` catalogue screen, 160 x 52, drawn
 * entirely by SDK components.
 *
 *   mixed_materials [--time MS] [--dump PATH]
 *
 * Bottom to top, in the example's drawing order: the wave environment
 * with 75 stars (argand_backdrop_render with camera-sky's sky art, in a cell
 * field), four text widgets (mixed text), three donuts in cell, half-block
 * and braille sampling revealing over 1.6 s, the progress meter on a 0.1
 * fill, the braille line plot, then the stock compact prompt, the status
 * line with its one message and the header bar. The widgets draw in the
 * default material, 0x71c2bc. Every look is an option value or a callback
 * carrying the example's formulas.
 */
#include "../camera-sky/camera_sky.h"

#include <argand/prompt_material.h>
#include <argand/component.h>
#include <argand/layout.h>
#include <argand/notification.h>
#include <argand/numeric.h>
#include <argand/paint_mix.h>
#include <argand/paint_view.h>
#include <argand/plot.h>
#include <argand/present.h>
#include <argand/prompt.h>
#include <argand/widgets.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

static ArgandRgba rgb(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }

static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
static const ArgandMountOptions focusable = {.enabled = true, .focusable = true, .hit_testable = true};
static const uint32_t INK = 0x71c2bc;   /* Material 2, the widgets' default. */

typedef struct Screen {
    ArgandTree *tree;
    ArgandNodeId layers;
    ArgandCellSize size;
    Sky *sky;
    ArgandBackdropView view;
    ArgandFrame *backdrop;
    ArgandTimeUs drawn;
    bool ready;
} Screen;

static ArgandResult check(ArgandResult result, const char *what)
{
    if (result != ARGAND_RESULT_OK) fprintf(stderr, "mixed_materials: %s failed (%d)\n", what, (int)result);
    return result;
}

/* ---- Environment ------------------------------------------------------ */

/* The backdrop, drawn by the SDK for the field's clock and copied cell for
 * cell as the bottom layer. */
/* The backdrop frame as a shade: each cell one column and opaque, a space
 * where the backdrop holds no single-column glyph. */
static ArgandResult backdrop_cell(void *user, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)keep;
    Screen *s = user;
    if (!s->ready || s->drawn != sample->now) {
        s->view.time = sample->now;
        if (!camera_sky_render(s->sky, &s->view, s->backdrop)) return ARGAND_RESULT_CALLBACK_FAILED;
        s->drawn = sample->now;
        s->ready = true;
    }
    ArgandCellView view;
    const ArgandResult result = argand_frame_cell(s->backdrop, sample->position, &view);
    if (result != ARGAND_RESULT_OK) return result;
    static ArgandGlyph glyph;
    glyph = view.glyph.count ? argand_glyph_utf8(view.glyph) : (ArgandGlyph){0};
    if (!glyph.length) glyph = argand_glyph_text(" ");
    view.style.foreground.alpha = view.style.background.alpha = 255;
    *out = (ArgandShadeCell){.glyph = {glyph.utf8, glyph.length}, .columns = 1, .style = view.style};
    return ARGAND_RESULT_OK;
}

static ArgandResult environment(Screen *s, ArgandTimeUs now)
{
    /* The atlas environment: style wave, 75 stars, hybrid sampling, the
     * default camera, and the 3D viewport four rows short of the screen. */
    SkyOptions o = {0};
    o.kind = SKY_ENVIRONMENT;
    o.size = s->size;
    o.viewport = (ArgandCellSize){s->size.columns, s->size.rows - 4};
    o.time_us = now;
    o.seed = 2030;
    o.background = 0x111018;
    o.style = camera_sky_style("wave");
    o.sampling = ARGAND_GLYPHS_HYBRID;
    o.stars = 75;
    o.star_far = 150;
    o.camera = o.previous = (ArgandCameraPose){.position = {0, 10, 48}, .yaw = 0, .pitch = -8, .roll = 0};
    o.fov = 65;
    o.near_depth = .15;
    o.far_depth = 500;
    if (!camera_sky_scene(&o, &s->view, &s->sky)) return ARGAND_RESULT_CALLBACK_FAILED;
    ArgandResult r = argand_frame_create(NULL, s->size, &s->backdrop);
    static ArgandShadeViewOptions field;
    field = (ArgandShadeViewOptions){.shade = backdrop_cell, .context = s, .repaint_us = ARGAND_FRAME_US};
    ArgandNodeId node;
    if (r == ARGAND_RESULT_OK) r = argand_shade_view_mount(s->tree, s->layers, plain, &field, &node);
    return r;
}

/* ---- Widgets ----------------------------------------------------------- */

/* A node of the given size at a screen position, over everything before it. */
static ArgandResult place(Screen *s, int32_t x, int32_t y, uint32_t w, uint32_t h, ArgandNodeId *out)
{
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = (uint32_t)x, .top = (uint32_t)y, .right = 0, .bottom = 0},
                                    .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                    .fallback = {.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = h, .max = h, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    return argand_box_layout_mount(s->tree, s->layers, plain, &layout, out);
}

/* A text widget: each glyph folds the cell it covers and mixes the ink in. */
static ArgandResult text(Screen *s, int32_t x, int32_t y, uint32_t w, uint32_t h, const char *t)
{
    ArgandNodeId slot, node;
    const ArgandMixTextOptions o = {.text = {t, strlen(t)}, .ink = {.color = rgb(INK), .alpha = 1}};
    ArgandResult r = place(s, x, y, w, h, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_mix_text_mount(s->tree, slot, plain, &o, &node);
    return r;
}

/* The example's OKLCH to bytes: its table cosine, 16 chroma bisection
 * steps and the byte nearest in linear light. */
static ArgandResult oklch(double lightness, double chroma, double hue, ArgandRgba *out)
{
    static const ArgandMath table = {.source = ARGAND_MATH_TABLE};
    return argand_color_to_rgba_with((ArgandColor){.space = ARGAND_COLOR_OKLCH, .channel = {lightness, chroma, hue}, .alpha = 1},
                                     (ArgandRgbaConversion){.gamut = ARGAND_GAMUT_REDUCE_CHROMA, .rounding = ARGAND_QUANTIZE_LINEAR, .chroma_steps = 16, .math = &table}, out);
}

/* The charts: a unit domain with both ends on a sample, integer
 * averaging, Bresenham-stepped lines, each lit cell on the flattened cell beneath, a lit cell in
 * cell sampling a full block, revealed by smoothstep. */
static ArgandPlotOptions chart(ArgandPlotKind kind, const ArgandPlotDatum *data, size_t count, ArgandGlyphStyle sampling)
{
    ArgandPlotOptions o = {0};
    o.kind = kind;
    o.data = data;
    o.count = count;
    o.sampling = sampling;
    o.average = ARGAND_AVERAGE_SRGB;
    o.foreground = rgb(INK);
    o.domain = (ArgandPlotBounds){.x = {.min = 0, .max = 1}, .y = {.min = 0, .max = 1}};
    o.sample_centers = true;
    o.ground = (ArgandPlotGround){.kind = ARGAND_PLOT_GROUND_BENEATH};
    o.cell_rule = ARGAND_CELL_RULE_BLOCK;
    o.line_rule = ARGAND_LINE_BRESENHAM;
    o.reveal.easing = ARGAND_SMOOTH;
    return o;
}

/* A donut of weights 5, 2 and 3, slices from three o'clock in
 * stepped OKLCH hues, inner radius 0.74, revealing over 1.6 s. */
static ArgandResult donut(Screen *s, int32_t x, ArgandGlyphStyle sampling)
{
    static ArgandPlotDatum data[3];
    const double weights[] = {5, 2, 3};
    for (size_t i = 0; i < 3; ++i) {
        const ArgandResult r = oklch(.72, .09, (double)((i * 79 + 180) % 360), &data[i].color);
        if (r != ARGAND_RESULT_OK) return r;
        data[i].point = (ArgandPoint){(double)i, weights[i]};
    }
    ArgandPlotOptions o = chart(ARGAND_PLOT_DONUT, data, 3, sampling);
    o.sample_colors = true;
    o.start_degrees = 90;
    o.rim_inset = .5;
    o.hole_ratio = .74;
    o.reveal.duration_us = 1600000;
    ArgandNodeId slot, node;
    ArgandResult r = place(s, x, 9, 42, 20, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_plot_mount(s->tree, slot, plain, &o, &node);
    return r;
}

/* The widget fill: 0x142029 mixed in at the widget's alpha, tinting half
 * blocks and braille beneath. */
static ArgandResult fill_paint(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)user;
    static const ArgandMixOptions tinted = {.ink = ARGAND_MIX_INK_TINTED};
    return argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, rgb(0x142029), .1, &tinted);
}

/* Progress 0.67 in cell sampling: one bar across the top row of a 70 x 3
 * widget on a 0.1 fill, brightened with its value. */
static ArgandResult progress(Screen *s)
{
    static ArgandPlotDatum datum;
    static const ArgandPaintHook fill = {.after = fill_paint};
    const double value = .67;
    datum = (ArgandPlotDatum){.point = {0, value}, .color = argand_rgba_mix(rgb(INK), rgb(0xe4e8bf), value * .3, NULL)};
    ArgandPlotOptions o = chart(ARGAND_PLOT_BARS, &datum, 1, ARGAND_GLYPHS_CELL);
    o.sample_colors = true;
    o.bar_fill = 1;
    o.bar_snap = true;
    o.bar_horizontal = true;
    o.reveal.style = ARGAND_PLOT_REVEAL_GROW;
    const ArgandBoxLayout row = {.kind = ARGAND_BOX_LAYOUT_STACK, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                 .fallback = {.columns = {.min = 70, .max = 70, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    ArgandNodeId slot, box, node;
    ArgandResult r = place(s, 6, 33, 70, 3, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(s->tree, slot, plain, &row, &box);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_paint_hook(s->tree, box, &fill);
    if (r == ARGAND_RESULT_OK) r = argand_plot_mount(s->tree, box, plain, &o, &node);
    return r;
}

/* Eighty samples of the recipe's wave as a braille line, 62 x 7. */
static ArgandResult line(Screen *s)
{
    static const double wave[] = {
        0.5, 0.597521668198242, 0.6863320162203617, 0.7584978801770694, 0.8075728983691847, 0.829173345579338,
        0.8213697181898045, 0.7848590909941283, 0.7229028495818799, 0.6410353604771639, 0.5465696026597562,
        0.44794392093272806, 0.3539682537126988, 0.27303716746928863, 0.2123799951035159, 0.17741506117051797,
        0.17126567908417256, 0.1944811548318483, 0.24498771910652406, 0.3182737709427796, 0.40779288559435445,
        0.5055485871598354, 0.6028086499594147, 0.6908851222481058, 0.7619103950702204, 0.8095399923356639,
        0.8295193039736197, 0.8200636375788786, 0.7820176396691325, 0.7187798459271205, 0.6359991001297797,
        0.541069959757331, 0.4424721621964167, 0.349013155054144, 0.269041353094131, 0.20970039920934885,
        0.1762910440780579, 0.17179764589268354, 0.19662158653065698, 0.24854541730671897, 0.3229309370598564,
        0.4131335088492851, 0.5110956055829751, 0.6080665649154386, 0.6953842598533836, 0.7652488607620349,
        0.8114195709165544, 0.8297720982868129, 0.8186670662612617, 0.7790964542771683, 0.7145949872518486,
        0.6309243891331026, 0.5355587052588165, 0.4370166681465181, 0.34410074448850614, 0.2651108370181894,
        0.20710287891810347, 0.17525854832305787, 0.17242240444469104, 0.19884779156890908, 0.2521742085653469,
        0.3276381654231786, 0.418498691626914, 0.5166394869762477, 0.6132939265105655, 0.6998281570074684,
        0.7685123333773447, 0.8132111027038049, 0.8299316570470808, 0.8171803990856985, 0.7760963607168985,
        0.7103494567295788, 0.6258126622461313, 0.5300373973459498, 0.4315789811997696, 0.33923241088803185,
        0.26124673050539915, 0.20458816861950552, 0.17431786582018594, 0.17313977810393832};
    enum { COUNT = sizeof(wave) / sizeof(*wave) };
    static ArgandPlotDatum data[COUNT];
    for (size_t i = 0; i < COUNT; ++i) data[i] = (ArgandPlotDatum){.point = {(double)i / (COUNT - 1), wave[i]}, .color = rgb(INK)};
    const ArgandPlotOptions o = chart(ARGAND_PLOT_LINE, data, COUNT, ARGAND_GLYPHS_BRAILLE);
    ArgandNodeId slot, node;
    ArgandResult r = place(s, 84, 32, 62, 7, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_plot_mount(s->tree, slot, plain, &o, &node);
    return r;
}

/* ---- Chrome ------------------------------------------------------------
 * The Workbench chrome as the weather catalog draws it
 * (examples/weather-catalog/chrome.c), repeated here as data. */

static ArgandResult header_paint(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Screen *s = user;
    static const ArgandMixOptions tinted = {.ink = ARGAND_MIX_INK_TINTED};
    ArgandResult r = argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, rgb(0x0b1118), .9, &tinted);
    const char *title = s->size.columns < 60 ? "ARGAND | F1 help" : "ARGAND | F1 Help | F6 Reader";
    for (int32_t i = 0; r == ARGAND_RESULT_OK && title[i] && i + 1 < (int32_t)size.columns - 1; ++i)
        r = argand_paint_mix_glyph(paint, (ArgandCellPoint){i + 1, 0}, (ArgandByteView){&title[i], 1}, rgb(0xbcc3bb), 1, NULL);
    return r;
}

static ArgandResult header(Screen *s)
{
    static ArgandPaintHook hook;
    hook = (ArgandPaintHook){.after = header_paint, .user = s};
    ArgandNodeId slot, bar;
    const uint32_t w = s->size.columns;
    const ArgandBoxLayout row = {.kind = ARGAND_BOX_LAYOUT_STACK, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                 .fallback = {.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    ArgandResult r = place(s, 0, 0, w, 1, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(s->tree, slot, plain, &row, &bar);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_paint_hook(s->tree, bar, &hook);
    return r;
}

/* The compact prompt; its caret breathes 0xaaa0a2 into the cell with the
 * SDK's argand_caret_breathe. */
static ArgandResult prompt(Screen *s, ArgandEditor *editor)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.editor = editor;
    o.flow = ARGAND_PROMPT_MARQUEE;
    o.insets = (ArgandBoxInsets){.left = 2, .top = 0, .right = 1, .bottom = 0};
    o.fill = (ArgandTint){.color = rgb(0x0b121b), .alpha = .22};
    o.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o.text = (ArgandTint){.color = rgb(0xe4dacc), .alpha = 1};
    o.selection = (ArgandTint){.color = rgb(0x43637f), .alpha = .8};
    o.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_TINT, .color = rgb(0xaaa0a2), .style = argand_caret_breathe};
    o.min_rows = 1;
    o.max_rows = 8 < s->size.rows - 5 ? 8 : s->size.rows - 5;
    static ArgandPromptLabel chevron;   /* The prompt copies it; set_prompt may read it again. */
    chevron = (ArgandPromptLabel){.text = TEXT(">"), .anchor = ARGAND_PROMPT_TOP_LEFT,
                                  .max_columns = 1, .ink = {.color = rgb(0xbbd7c5), .alpha = 1}, .above = true};
    o.labels = &chevron;
    o.label_count = 1;
    o.repaint_us = ARGAND_FRAME_US;
    ArgandNodeId slot, node;
    const uint32_t w = s->size.columns;
    const ArgandBoxLayout band = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 0, .top = 0, .right = 0, .bottom = 2}, .horizontal = ARGAND_ALIGN_START,
                                  .vertical = ARGAND_ALIGN_END, .fallback = {.columns = {.min = w, .max = w, .bounded = true}, .rows = {.min = 0, .max = 0, .bounded = false}, .grow_columns = false, .grow_rows = false}};
    ArgandResult r = argand_box_layout_mount(s->tree, s->layers, plain, &band, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_prompt_mount(s->tree, slot, focusable, &o, &node);
    if (r == ARGAND_RESULT_OK) r = argand_tree_tick(s->tree, 0, ARGAND_MOTION_FULL);
    if (r == ARGAND_RESULT_OK) r = argand_tree_publish(s->tree, s->size);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_focus(s->tree, node);
    return r;
}

/* The fallback status line: the bottom row from column 1, unframed and
 * unfilled, in material 2, carrying the recipe's one message. */
static ArgandResult status_line(Screen *s, const char *message)
{
    const uint32_t w = s->size.columns - 2;
    ArgandStatusAreaOptions o = {0};
    o.fill = (ArgandTint){.color = rgb(0x122028), .alpha = 0};
    o.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o.border = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
    o.border_ink = (ArgandTint){.color = rgb(INK), .alpha = .7};
    o.layout = ARGAND_STATUS_ORDERED;
    o.speed_x = 8;
    o.speed_y = 1;
    o.fade_us = 500000;
    o.gap_us = 300000;
    o.text = (ArgandTint){.color = rgb(INK), .alpha = 1};
    o.action_border = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
    o.action = (ArgandStatusActionStyle){.fill = {.color = rgb(0x27433d), .alpha = .78}, .border = {.color = rgb(INK), .alpha = .9}, .label = {.color = rgb(INK), .alpha = 1}};
    o.action_used = (ArgandStatusActionStyle){.fill = {.color = rgb(0x17262b), .alpha = .78}, .border = {.color = rgb(INK), .alpha = .4}, .label = {.color = rgb(INK), .alpha = .45}};
    ArgandNodeId slot, area;
    ArgandResult r = place(s, 1, (int32_t)s->size.rows - 1, w, 1, &slot);
    if (r == ARGAND_RESULT_OK) r = argand_status_area_mount(s->tree, slot, focusable, &o, &area);
    if (r == ARGAND_RESULT_OK) r = argand_tree_tick(s->tree, 0, ARGAND_MOTION_FULL);
    if (r == ARGAND_RESULT_OK) r = argand_tree_publish(s->tree, s->size);
    const ArgandStatusMessage m = {.text = {message, strlen(message)}, .mode = ARGAND_STATUS_HORIZONTAL};
    if (r == ARGAND_RESULT_OK) r = argand_status_post(s->tree, area, &m, NULL);
    return r;
}

/* ---- Output ------------------------------------------------------------- */

static uint32_t decode(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return 0xfffd;
}

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static int dump(const ArgandFrame *frame, ArgandCellSize size, const char *path)
{
    FILE *out = fopen(path, "w");
    int ok = out != NULL;
    for (int32_t y = 0; ok && y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; ok && x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            ok = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
            const ArgandRgba f = cell.style.foreground, b = cell.style.background;
            if (ok) fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, cell.glyph.count ? decode(cell.glyph) : 32,
                            ((unsigned)f.red << 16) | ((unsigned)f.green << 8) | f.blue,
                            ((unsigned)b.red << 16) | ((unsigned)b.green << 8) | b.blue);
        }
    if (out && fclose(out)) ok = 0;
    return ok;
}

int main(int argc, char **argv)
{
    ArgandTimeUs now = 0;
    const char *path = NULL;
    for (int i = 1; i < argc; i += 2) {
        if (i + 1 >= argc) goto usage;
        if (!strcmp(argv[i], "--time")) now = strtoull(argv[i + 1], NULL, 10) * 1000;
        else if (!strcmp(argv[i], "--dump")) path = argv[i + 1];
        else goto usage;
    }
    Screen s = {.size = {160, 52}};
    ArgandEditor *editor = NULL;
    ArgandNodeId root;
    const ArgandPanelOptions screen = {.fill = rgb(0x111018)};
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                   .fallback = {.columns = {.min = 160, .max = 160, .bounded = true}, .rows = {.min = 52, .max = 52, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    if (check(argand_tree_create(NULL, &s.tree), "tree") ||
        check(argand_editor_create(NULL, (ArgandByteView){0}, NULL, &editor), "editor") ||
        check(argand_panel_mount(s.tree, (ArgandNodeId){0}, plain, &screen, &root), "screen") ||
        check(argand_box_layout_mount(s.tree, root, plain, &stack, &s.layers), "layers") ||
        check(environment(&s, now), "environment") ||
        check(text(&s, 6, 4, 140, 2, "MIXED MATERIALS / a renderer may not silently restyle its neighbours"), "title") ||
        check(donut(&s, 6, ARGAND_GLYPHS_CELL), "cell donut") ||
        check(text(&s, 6, 6, 42, 2, "CELL / independently selected"), "cell label") ||
        check(donut(&s, 56, ARGAND_GLYPHS_HALF_BLOCK), "half donut") ||
        check(text(&s, 56, 6, 42, 2, "HALF / independently selected"), "half label") ||
        check(donut(&s, 106, ARGAND_GLYPHS_BRAILLE), "braille donut") ||
        check(text(&s, 106, 6, 42, 2, "BRAILLE / independently selected"), "braille label") ||
        check(progress(&s), "progress") ||
        check(line(&s), "line") ||
        check(prompt(&s, editor), "prompt") ||
        check(status_line(&s, "Cell blocks + half blocks + eight-dot curves. Color, opacity, and reveal do not "
                              "choose the glyph family"), "status") ||
        check(header(&s), "header") ||
        check(argand_tree_tick(s.tree, now, ARGAND_MOTION_FULL), "tick") ||
        check(argand_tree_publish(s.tree, s.size), "publish")) return 1;
    const ArgandFrame *frame = argand_tree_frame(s.tree);
    int ok;
    if (path) ok = dump(frame, s.size, path);
    else {
        ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = false,
                                                          .utf8 = true, .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                                                          .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
                                         .matte = rgb(0x111018), .write = file_write, .write_context = stdout};
        const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
        ok = argand_frame_present(&sink, frame, NULL, now) == ARGAND_RESULT_OK;
        fputs("\x1b[0m\n", stdout);
    }
    argand_tree_destroy(s.tree);
    argand_editor_destroy(editor);
    argand_frame_destroy(s.backdrop);
    camera_sky_free(s.sky);
    return ok ? 0 : 1;
usage:
    fputs("usage: mixed_materials [--time MS] [--dump PATH]\n", stderr);
    return 2;
}
