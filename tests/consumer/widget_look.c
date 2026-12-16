/* Widget looks (<argand/widget_look.h>): every name resolves; the rule
 * hue, segment hue and bar ink give the colours their formulas say and
 * move with column, segment and time; the pulse fill breathes and a zero
 * scale leaves the node alone; parameters change the result and bad
 * records fail; and the stock scene callbacks (marked stock in help) draw
 * the C frames, take parameters and refuse bad ones. */
#include <argand/layout.h>
#include <argand/scene.h>
#include <argand/widget_look.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandMountOptions plain = {.enabled = true};
static uint32_t packed(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

static void names(void)
{
    static const char *const expected[] = {"rule-hue", "segment-hue", "bar-ink", "pulse-fill"};
    CHECK(argand_widget_look_count() == 4);
    for (size_t i = 0; i < 4; ++i) {
        ArgandWidgetLookInfo info;
        size_t index = 9;
        OK(argand_widget_look_info(i, &info));
        CHECK(!strcmp(info.name, expected[i]) && info.description[0]);
        OK(argand_widget_look_find(info.name, &index));
        CHECK(index == i);
    }
    size_t index;
    ArgandWidgetLookInfo info;
    CHECK(argand_widget_look_info(4, &info) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_widget_look_find("glow", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
}

static ArgandRgba oklch(double l, double c, double h, ArgandRgbaConversion conversion)
{
    ArgandRgba out = {0};
    argand_color_to_rgba_with((ArgandColor){.space = ARGAND_COLOR_OKLCH, .channel = {l, c, h}, .alpha = 1}, conversion, &out);
    return out;
}

static void formulas(void)
{
    /* The rule: hue = column * 7 + now / 20 ms, mod 360. */
    ArgandRuleHue rule = argand_rule_hue_stock();
    ArgandPaintCell cell = {.lead = {5, 0}, .now = 1230000};
    bool keep = true;
    OK(argand_rule_hue_glyph(&rule, &cell, &keep));
    CHECK(keep && packed(cell.style.foreground) == packed(oklch(.70, .065, (5 * 7 + 61) % 360, rule.conversion)));
    const uint32_t first = packed(cell.style.foreground);
    cell.now = 0;
    OK(argand_rule_hue_glyph(&rule, &cell, &keep));
    CHECK(packed(cell.style.foreground) != first);
    rule.column_step = 3601;
    CHECK(argand_rule_hue_glyph(&rule, &cell, &keep) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* The segments: hue = segment * 47 + slot * 90 + now / 20 ms. */
    ArgandSegmentHue seg = argand_segment_hue_stock();
    ArgandRgba c;
    OK(argand_segment_hue_color(&seg, (ArgandDigitsSegment){.slot = 1, .segment = 3, .now = 400000}, &c));
    CHECK(packed(c) == packed(oklch(.78, .11, (3 * 47 + 90 + 20) % 360, seg.conversion)));
    seg.segment_step = -47;
    OK(argand_segment_hue_color(&seg, (ArgandDigitsSegment){.slot = 0, .segment = 3, .now = 0}, &c));
    CHECK(packed(c) == packed(oklch(.78, .11, 360 - 141, seg.conversion)));
    seg.chroma = .5;
    CHECK(argand_segment_hue_color(&seg, (ArgandDigitsSegment){0}, &c) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* The bar: the ink toward #e3e1cb by 0.3 of its level. */
    ArgandBarInk bar = argand_bar_ink_stock();
    OK(argand_bar_ink_color(&bar, &(ArgandPlotInkAt){.point = {0, 0}}, &c));
    CHECK(packed(c) == 0x71c2bc);
    OK(argand_bar_ink_color(&bar, &(ArgandPlotInkAt){.point = {0, 1}}, &c));
    CHECK(c.red == (uint8_t)(0x71 + (0xe3 - 0x71) * .3 + .5) && c.blue == (uint8_t)(0xbc + (0xcb - 0xbc) * .3 + .5));
    /* A level far past 1 either way takes each channel to its end, never past it: white above, black below. */
    OK(argand_bar_ink_color(&bar, &(ArgandPlotInkAt){.point = {0, 1e6}}, &c));
    CHECK(packed(c) == 0xffffff);
    OK(argand_bar_ink_color(&bar, &(ArgandPlotInkAt){.point = {0, 1e9}}, &c));
    CHECK(packed(c) == 0xffffff);
    OK(argand_bar_ink_color(&bar, &(ArgandPlotInkAt){.point = {0, -1e6}}, &c));
    CHECK(packed(c) == 0x000000);
    bar.share = 2;
    CHECK(argand_bar_ink_color(&bar, &(ArgandPlotInkAt){0}, &c) == ARGAND_RESULT_INVALID_ARGUMENT);
}

/* A 20 x 3 panel of #142029 under a pulse fill, published at a time. */
static uint32_t pulsed(const ArgandPulseFill *pulse, ArgandTimeUs now, int32_t x)
{
    ArgandTree *tree;
    ArgandNodeId node;
    uint32_t out = 0xffffffff;
    if (argand_tree_create(NULL, &tree)) return out;
    const ArgandPanelOptions fill = {.fill = {0x14, 0x20, 0x29, 255}};
    const ArgandPaintHook hook = argand_pulse_fill_hook(pulse);
    ArgandCellView cell;
    if (!argand_panel_mount(tree, (ArgandNodeId){0}, plain, &fill, &node) && !argand_tree_set_paint_hook(tree, node, &hook) &&
        !argand_tree_tick(tree, now, ARGAND_MOTION_FULL) && !argand_tree_publish(tree, (ArgandCellSize){20, 3}) &&
        !argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, 1}, &cell))
        out = packed(cell.style.background);
    argand_tree_destroy(tree);
    return out;
}

static void pulse(void)
{
    ArgandPulseFill p = argand_pulse_fill_stock();
    const uint32_t a = pulsed(&p, 0, 4), b = pulsed(&p, 250000, 4), c = pulsed(&p, 750000, 4);
    CHECK(a != 0x142029 && b != a && c != b && a != 0xffffffff);
    p.scale = 0;
    CHECK(pulsed(&p, 250000, 4) == 0x142029);
    /* A pattern breathes cell by cell. */
    ArgandPatternMaterial m = argand_pattern_material_defaults();
    m.brightness = 1000;
    p = argand_pulse_fill_stock();
    p.pattern = &m;
    CHECK(pulsed(&p, 250000, 2) != pulsed(&p, 250000, 15));
    p.base = .9;
    CHECK(pulsed(&p, 250000, 2) == 0xffffffff);   /* base + amplitude above 1 fails the frame */
}

/* ---- the scene ---- */

static ArgandResult command(ArgandScene *scene, const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static ArgandRuleHue c_rule;
static ArgandSegmentHue c_segments;
static ArgandBarInk c_bar;
static ArgandPulseFill c_pulse;

/* The element under the stock callback and under the C record registered
 * as a callback of its own, compared over a second. */
static size_t compare(const char *stock, const char *own)
{
    ArgandScene *a, *b;
    size_t differ = 0;
    if (argand_scene_create(NULL, NULL, &a) || argand_scene_register_stock(a) || argand_scene_create(NULL, NULL, &b) || argand_scene_register_stock(b))
        return SIZE_MAX;
    const ArgandSceneCallback mine[] = {
        {.name = "c-rule", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = argand_rule_hue_hook(&c_rule)},
        {.name = "c-segments", .kind = ARGAND_SCENE_CALLBACK_DIGITS_INK, .ink = argand_segment_hue_ink(&c_segments)},
        {.name = "c-bar", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))argand_bar_ink_color, .user = &c_bar, .signature = "plot-ink"},
        {.name = "c-pulse", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = argand_pulse_fill_hook(&c_pulse)}};
    for (size_t i = 0; i < 4; ++i) if (argand_scene_register_callback(b, &mine[i])) return SIZE_MAX;
    if (command(a, stock) || command(b, own)) {
        fprintf(stderr, "refused: %s / %s\n", argand_scene_error(a), argand_scene_error(b));
        differ = SIZE_MAX;
    }
    for (ArgandTimeUs t = 0; differ != SIZE_MAX && t <= 1000000; t += 250000) {
        const ArgandFrame *x, *y;
        if (argand_scene_advance(a, t, ARGAND_MOTION_FULL) || argand_scene_advance(b, t, ARGAND_MOTION_FULL) ||
            argand_scene_render(a, (ArgandCellSize){40, 12}, &x) || argand_scene_render(b, (ArgandCellSize){40, 12}, &y)) { differ = SIZE_MAX; break; }
        for (int32_t r = 0; r < 12; ++r)
            for (int32_t q = 0; q < 40; ++q) {
                ArgandCellView p, o;
                argand_frame_cell(x, (ArgandCellPoint){q, r}, &p);
                argand_frame_cell(y, (ArgandCellPoint){q, r}, &o);
                if (p.glyph.count != o.glyph.count || packed(p.style.foreground) != packed(o.style.foreground) ||
                    packed(p.style.background) != packed(o.style.background)) ++differ;
            }
    }
    argand_scene_destroy(a);
    argand_scene_destroy(b);
    return differ;
}

#define RULE(hook) "{\"op\":\"rule\",\"id\":\"r\",\"foreground\":\"#71c2bc\",\"pattern\":{\"glyphs\":[\"\\u2500\",\"\\u00b7\"],\"stepUs\":150000},\"paintHook\":" hook "}"
#define DIGITS(ink) "{\"op\":\"digits\",\"id\":\"d\",\"value\":67,\"face\":\"segments\",\"sampling\":\"braille\",\"foreground\":\"#71c2bc\",\"ink\":" ink "}"
#define BARS(ink) "{\"op\":\"plot\",\"id\":\"p\",\"kind\":\"bars\",\"sampleColors\":true,\"foreground\":\"#71c2bc\",\"domain\":{\"x\":{\"min\":0,\"max\":1},\"y\":{\"min\":0,\"max\":1}}," \
                  "\"data\":[{\"x\":0,\"y\":0.3},{\"x\":0.5,\"y\":0.9},{\"x\":1,\"y\":0.6}],\"reveal\":{\"durationUs\":800000},\"ink\":" ink "}"
#define PANEL(hook) "{\"op\":\"panel\",\"id\":\"q\",\"fill\":\"#142029\",\"paintHook\":" hook "}"

static void scene(void)
{
    c_rule = argand_rule_hue_stock();
    c_segments = argand_segment_hue_stock();
    c_bar = argand_bar_ink_stock();
    c_pulse = argand_pulse_fill_stock();
    CHECK(compare(RULE("\"rule-hue\""), RULE("\"c-rule\"")) == 0);
    CHECK(compare(DIGITS("\"segment-hue\""), DIGITS("\"c-segments\"")) == 0);
    CHECK(compare(BARS("\"bar-ink\""), BARS("\"c-bar\"")) == 0);
    CHECK(compare(PANEL("\"pulse-fill\""), PANEL("\"c-pulse\"")) == 0);
    /* Parameters reach the record. */
    c_rule.column_step = 30; c_rule.chroma = .1;
    CHECK(compare(RULE("{\"callback\":\"rule-hue\",\"params\":{\"columnStep\":30,\"chroma\":0.1}}"), RULE("\"c-rule\"")) == 0);
    CHECK(compare(RULE("\"rule-hue\""), RULE("\"c-rule\"")) > 0);
    c_segments.slot_step = 10; c_segments.lightness = .6;
    CHECK(compare(DIGITS("{\"callback\":\"segment-hue\",\"params\":{\"slotStep\":10,\"lightness\":0.6}}"), DIGITS("\"c-segments\"")) == 0);
    c_bar.toward = (ArgandRgba){255, 0, 0, 255}; c_bar.share = 1;
    CHECK(compare(BARS("{\"callback\":\"bar-ink\",\"params\":{\"toward\":16711680,\"share\":1}}"), BARS("\"c-bar\"")) == 0);
    /* A colour param may be written as every scene colour is. */
    CHECK(compare(BARS("{\"callback\":\"bar-ink\",\"params\":{\"toward\":\"#FF0000\",\"share\":1}}"), BARS("\"c-bar\"")) == 0);
    c_pulse.color = (ArgandRgba){255, 200, 0, 255}; c_pulse.period_us = 400000;
    CHECK(compare(PANEL("{\"callback\":\"pulse-fill\",\"params\":{\"color\":16762880,\"periodUs\":400000}}"), PANEL("\"c-pulse\"")) == 0);

    ArgandScene *s;
    OK(argand_scene_create(NULL, NULL, &s));
    OK(argand_scene_register_stock(s));
    static const char *const bad[] = {
        RULE("{\"callback\":\"rule-hue\",\"params\":{\"columnStep\":4000}}"),
        RULE("{\"callback\":\"rule-hue\",\"params\":{\"chroma\":\"wide\"}}"),
        DIGITS("{\"callback\":\"segment-hue\",\"params\":{\"stepUs\":0}}"),
        BARS("{\"callback\":\"bar-ink\",\"params\":{\"share\":1.5}}"),
        BARS("{\"callback\":\"bar-ink\",\"params\":{\"ink\":\"#12345\"}}"),
        BARS("{\"callback\":\"bar-ink\",\"params\":{\"ink\":\"teal\"}}"),
        PANEL("{\"callback\":\"pulse-fill\",\"params\":{\"base\":0.9,\"amplitude\":0.2}}"),
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        if (command(s, bad[i]) == ARGAND_RESULT_OK) { ++failures; fprintf(stderr, "scene accepted %s\n", bad[i]); }
    /* Help lists them as stock; a host registering the name again owns it. */
    ArgandJsonWriter *w;
    OK(argand_json_writer_create(NULL, 0, &w));
    OK(argand_scene_help(s, w));
    ArgandByteView help = argand_json_writer_view(w);
    char *text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    for (const char *const *name = (const char *const[]){"\"rule-hue\"", "\"segment-hue\"", "\"bar-ink\"", "\"pulse-fill\"", "\"caret-breathe\"", NULL};
         *name; ++name) {
        const char *at = strstr(text, *name);
        const char *end = at ? strchr(at, '}') : NULL;
        const char *stock = at ? strstr(at, "\"stock\":true") : NULL;
        CHECK(at && stock && stock < end);
    }
    free(text);
    const ArgandSceneCallback own = {.name = "rule-hue", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = argand_rule_hue_hook(&c_rule)};
    OK(argand_scene_register_callback(s, &own));
    OK(argand_scene_help(s, w));
    help = argand_json_writer_view(w);
    text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    const char *at = strstr(text, "\"rule-hue\"");
    CHECK(at && (!strstr(at, "\"stock\":true") || strstr(at, "\"stock\":true") > strchr(at, '}')));
    free(text);
    argand_json_writer_destroy(w);
    argand_scene_destroy(s);
}

int main(void)
{
    names();
    formulas();
    pulse();
    scene();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
