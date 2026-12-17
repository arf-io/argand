/* The catalog widget op, drawn by stock components with the widget-sheet
 * example's looks: its plot, meter, digits and control options, its rule
 * hue, segment hue, bar ink and pulse formulas are compiled from
 * examples/widget-sheet/main.c where they are. */
#include "screen.h"

#define main widget_sheet_main
#include "../../../examples/widget-sheet/main.c"
#undef main

#include <argand/paint_mix.h>

enum { KIND_TEXT, KIND_BOX, KIND_RULE, KIND_BUTTON, KIND_ITEM, KIND_CURSOR, KIND_PROGRESS, KIND_BARS, KIND_PIE, KIND_DONUT,
       KIND_SCATTER, KIND_LINE, KIND_DIGITS, KIND_EDGE, KIND_CHECKBOX, KIND_RADIO, KIND_SELECT, KIND_SCROLLBAR };
static const char *const kinds[] = {"text", "box", "rule", "button", "item", "cursor", "progress", "bars", "pie", "donut",
                                    "scatter", "line", "digits", "edge", "checkbox", "radio", "select", "scrollbar"};

/* What a widget's nodes borrow, kept with its element. */
typedef struct Widget {
    Sheet sheet;
    double start, aspect, ink_alpha;
    ArgandPlotDatum data[128];
    ArgandChoiceEntry entry;
    ArgandRgba screen, fill_color, cursor_ink;
    double fill_alpha, pulse_alpha;
    char text[4096], rule[64];
} Widget;

static size_t kind_of(ArgandSceneArg arg)
{
    if (!argand_scene_present(arg)) return KIND_TEXT;
    const ArgandByteView v = argand_scene_text(arg);
    for (size_t k = 0; k < sizeof kinds / sizeof *kinds; k++)
        if (strlen(kinds[k]) == v.count && !memcmp(kinds[k], v.data, v.count)) return k;
    return KIND_TEXT;
}

static double number(const ArgandSceneArgs *a, const char *name, double fallback)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    return argand_scene_present(v) ? argand_scene_number(v) : fallback;
}

static bool flag(const ArgandSceneArgs *a, const char *name, bool fallback)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    return argand_scene_present(v) ? argand_scene_bool(v) : fallback;
}

static bool text_is(ArgandSceneArg v, const char *s)
{
    const ArgandByteView t = argand_scene_text(v);
    return argand_scene_present(v) && t.count == strlen(s) && !memcmp(t.data, s, t.count);
}

/* The widget fill: the fill color mixed over what is beneath at its
 * alpha, half blocks and braille taking the tint too. */
static ArgandResult fill_paint(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Widget *w = user;
    static const ArgandMixOptions tinted = {.ink = ARGAND_MIX_INK_TINTED};
    return argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, w->fill_color, w->fill_alpha, &tinted);
}

/* The rule's stock hue (<argand/widget_look.h>) under the hook the text
 * blend shares. */
static ArgandResult rule_glyph(void *user, ArgandPaintCell *cell, bool *keep)
{
    Widget *w = user;
    return argand_rule_hue_glyph(&w->sheet.rule, cell, keep);
}

static ArgandResult slot_paint(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    Widget *w = user;
    return w->sheet.pulse ? argand_pulse_fill_paint(&w->sheet.breath, paint, size) : ARGAND_RESULT_OK;
}

/* The cursor: one cell whose background takes the ink at
 * 0.5 + 0.25 sin(t / 10 ms), the table sine in degrees, keeping the cell's
 * glyph and foreground. */
static ArgandResult cursor_blend(void *user, ArgandPaintBlend *cell)
{
    const Widget *w = user;
    const double alpha = .5 + .25 * argand_table_sin((double)cell->now / 10000.0);
    cell->glyph = cell->beneath_glyph;
    cell->style.foreground = cell->beneath.foreground;
    cell->style.background = argand_rgba_mix(cell->beneath.background, w->cursor_ink, alpha, NULL);
    return ARGAND_RESULT_OK;
}

/* Widget text writes each glyph over what is beneath it:
 * the cell's background is the color the cell read as, the ink is mixed
 * over it at the widget's alpha (0.38 when disabled), and the control's
 * own background fills leave the cell as it was. */
static ArgandResult text_blend(void *user, ArgandPaintBlend *cell)
{
    const Widget *w = user;
    if (cell->fill) {
        cell->glyph = cell->beneath_glyph;
        cell->style = cell->beneath;
        return ARGAND_RESULT_OK;
    }
    const ArgandRgba ink = cell->style.foreground;
    cell->style.background = argand_glyph_flatten(cell->beneath_glyph, cell->beneath, NULL);
    cell->style.foreground = argand_rgba_mix(cell->style.background, ink, w->ink_alpha, NULL);
    return ARGAND_RESULT_OK;
}

/* The scrollbar writes its thumb at the widget's alpha and its track
 * at a quarter, each glyph over what is beneath it as text does. */
static ArgandResult scroll_blend(void *user, ArgandPaintBlend *cell)
{
    const Widget *w = user;
    if (cell->fill) {
        cell->glyph = cell->beneath_glyph;
        cell->style = cell->beneath;
        return ARGAND_RESULT_OK;
    }
    const bool thumb = cell->glyph.count == 3 && !memcmp(cell->glyph.data, "\xe2\x96\x88", 3);
    cell->style.background = argand_glyph_flatten(cell->beneath_glyph, cell->beneath, NULL);
    cell->style.foreground = argand_rgba_mix(cell->style.background, w->sheet.ink, thumb ? w->ink_alpha : .25, NULL);
    return ARGAND_RESULT_OK;
}

/* The pie angle: a 16-step bisection on the table sine, clockwise from three o'clock on a y-down screen, less the start. */
static ArgandResult table_turn(void *user, ArgandPoint offset, double *turn)
{
    const Widget *w = user;
    const double x = offset.x, y = offset.y * w->aspect * .5, ax = fabs(x), ay = fabs(y);
    double lo = 0, hi = 90;
    for (int k = 0; k < 16; k++) {
        const double middle = (lo + hi) * .5;
        if (ax * argand_table_sin(middle) < ay * argand_table_cos(middle)) lo = middle;
        else hi = middle;
    }
    double angle = (lo + hi) * .5;
    if (x < 0) angle = 180 - angle;
    if (y < 0) angle = 360 - angle;
    angle -= w->start;
    angle -= 360 * floor(angle / 360);
    *turn = angle / 360;
    return ARGAND_RESULT_OK;
}

/* The checkbox and radio write their mark and their text from the
 * fifth column; the fourth keeps what is beneath. */
static ArgandResult mark_gap(void *user, ArgandPaintCell *cell, bool *keep)
{
    (void)user;
    if (cell->lead.x == 3 && cell->glyph.count == 1 && cell->glyph.data[0] == ' ') *keep = false;
    return ARGAND_RESULT_OK;
}

static ArgandResult place(ArgandTree *tree, ArgandNodeId parent, int32_t x, int32_t y, uint32_t columns, uint32_t rows, ArgandNodeId *out)
{
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                    .offset = {x, y},
                                    .fallback = {.columns = {.min = columns, .max = columns, .bounded = true},
                                                 .rows = {.min = rows, .max = rows, .bounded = true}}};
    return argand_box_layout_mount(tree, parent, plain, &layout, out);
}

static ArgandResult widget_realize(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    Widget *w;
    ArgandResult r = argand_scene_context_memory(c, sizeof *w, NULL, (void **)&w);
    if (r) return r;
    ArgandTree *tree = argand_scene_context_tree(c);
    const ArgandNodeId old = argand_scene_context_node(c);
    if (old.tree && (r = argand_tree_remove(tree, old))) return r;
    const size_t kind = kind_of(argand_scene_get(a, "kind"));
    const int32_t x = (int32_t)number(a, "x", 0), y = (int32_t)number(a, "y", 0);
    const uint32_t columns = (uint32_t)number(a, "width", 20), rows = (uint32_t)number(a, "height", 3);
    const bool selected = flag(a, "selected", false), enabled = flag(a, "old.enabled", true);
    const double minimum = number(a, "min", 0), maximum = number(a, "max", 1), raw = number(a, "value", 0);
    double value = (raw - minimum) / (maximum - minimum);
    value = value < 0 ? 0 : value > 1 ? 1 : value;
    const uint32_t pad = (uint32_t)number(a, "padding", 0);
    const ArgandSceneArg border_arg = argand_scene_get(a, "border");
    const bool bordered = argand_scene_present(border_arg) && !text_is(border_arg, "none");
    const uint32_t inset = pad + (bordered ? 1 : 0);
    memset(&w->sheet, 0, sizeof w->sheet);
    Sheet *s = &w->sheet;
    s->tree = tree;
    /* The ink: the widget's material slot. */
    uint32_t ink;
    double ink_alpha;
    if ((r = screen_material_static(c, (int)number(a, "old.material", 2), "material", &ink, &ink_alpha))) return r;
    if (ink_alpha != 1) return argand_scene_context_fail(c, "material", "a translucent widget material is not drawn by the catalog vocabulary so far");
    s->ink = RGB(ink);
    s->disabled = !enabled;
    s->pulse = flag(a, "active", false);
    s->active = false;
    s->sweep = number(a, "sweepAngle", 360);
    s->start = number(a, "startAngle", 0);
    s->plus = ((int)number(a, "mode", 0) & 1) != 0;
    const ArgandSceneArg sampling = argand_scene_get(a, "sampling");
    char inherited[16];
    catalog_text(catalog_record(c, "old.environment"), "sampling", inherited, sizeof inherited, "hybrid");
    const char *mode = argand_scene_present(sampling) && !text_is(sampling, "inherit") ? NULL : inherited;
    if (mode ? !strcmp(mode, "cell") : text_is(sampling, "cell")) s->sampling = ARGAND_GLYPHS_CELL;
    else if (mode ? !strcmp(mode, "half") : text_is(sampling, "half")) s->sampling = ARGAND_GLYPHS_HALF_BLOCK;
    else if (mode ? !strcmp(mode, "braille") : text_is(sampling, "braille")) s->sampling = ARGAND_GLYPHS_BRAILLE;
    else s->sampling = ARGAND_GLYPHS_HYBRID;
    s->reveal = (ArgandPlotReveal){.start_us = (ArgandTimeUs)number(a, "old.atUs", 0), .duration_us = (ArgandTimeUs)(number(a, "revealMs", 0) * 1000),
                                   .easing = ARGAND_SMOOTH};
    uint32_t screen = 0x111018;
    catalog_color(catalog_record(c, "old.environment"), "background", &screen);
    w->screen = RGB(screen);
    w->fill_color = RGB(selected ? 0x304844u : 0x142029u);
    w->fill_alpha = number(a, "alpha", .25);
    /* Components that write their own background take the fill as the
     * screen shows it over the solid environment. */
    s->fill = argand_rgba_mix(w->screen, w->fill_color, w->fill_alpha, NULL);
    w->cursor_ink = s->ink;

    ArgandNodeId at;
    if ((r = place(tree, argand_scene_context_parent(c), x, y, columns, rows, &at))) return r;
    const ArgandBoxLayout whole = {.kind = ARGAND_BOX_LAYOUT_STACK,
                                   .fallback = {.columns = {.min = columns, .max = columns, .bounded = true}, .rows = {.min = rows, .max = rows, .bounded = true}}};
    const ArgandPaintHook fill = {.before = fill_paint, .after = slot_paint, .user = w, .repaint_us = s->pulse ? 20000 : 0};
    if ((r = argand_box_layout_mount(tree, at, plain, &whole, &s->slot)) || (r = argand_tree_set_paint_hook(tree, s->slot, &fill))) return r;
    s->body = s->slot;
    s->body_columns = columns;
    if (bordered) {
        static const ArgandBorderStyle styles[] = {ARGAND_BORDER_ROUNDED, ARGAND_BORDER_SQUARE, ARGAND_BORDER_DOUBLE, ARGAND_BORDER_HEAVY};
        const ArgandByteView b = argand_scene_text(border_arg);
        const ArgandBorderStyle style = styles[b.count == 6 && !memcmp(b.data, "square", 6) ? 1 : b.count == 6 && !memcmp(b.data, "double", 6) ? 2 :
                                               b.count == 5 && !memcmp(b.data, "heavy", 5) ? 3 : 0];
        const ArgandMixFrameOptions frame = {.glyphs = argand_border_glyphs(style), .ink = {.color = s->ink, .alpha = s->disabled ? .38 : 1}};
        ArgandNodeId node;
        if ((r = argand_mix_frame_mount(tree, s->slot, plain, &frame, &node))) return r;
    }
    if (inset) {
        if (columns <= 2 * inset || rows <= 2 * inset) return argand_scene_context_bind(c, at);
        const ArgandBoxLayout inner = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = inset, .top = inset, .right = inset, .bottom = inset},
                                       .fallback = {.columns = {.min = columns - 2 * inset, .max = columns - 2 * inset, .bounded = true},
                                                    .rows = {.min = rows - 2 * inset, .max = rows - 2 * inset, .bounded = true}}};
        if ((r = argand_box_layout_mount(tree, s->slot, plain, &inner, &s->body))) return r;
        s->body_columns = columns - 2 * inset;
    }
    const uint32_t body_rows = rows - 2 * inset;
    const ArgandByteView text = argand_scene_text(argand_scene_get(a, "text"));
    const size_t n = text.count < sizeof w->text ? text.count : sizeof w->text - 1;
    memcpy(w->text, text.data, n);
    w->text[n] = 0;
    const ArgandByteView label_text = {w->text, n};
    const ArgandControlStyle style = control_style(s);
    const ArgandPaintHook text_hook = {.blend = text_blend, .user = w};
    w->ink_alpha = enabled ? 1 : .38;
    w->start = s->start;
    w->aspect = 2;
    ArgandNodeId node;
    sheet_looks(s);
    switch (kind) {
    case KIND_TEXT: {
        const ArgandLabelOptions o = {.text = label_text, .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE,
                                      .align = ARGAND_ALIGN_START, .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false,
                                      .color = {.foreground = s->ink, .background = s->fill}}};
        if (!(r = argand_label_mount(tree, s->body, plain, &o, &node))) r = argand_tree_set_paint_hook(tree, node, &text_hook);
        break;
    }
    case KIND_BOX: break;
    case KIND_RULE: {
        /* The rule steps through six glyphs every 150 ms, starting mode glyphs on. */
        static const char *const glyphs[] = {"─", "·", "_", "‾", "-", "━"};
        const int shift = (int)number(a, "mode", 0) % 6;
        w->rule[0] = 0;
        for (int k = 0; k < 6; k++) strcat(w->rule, glyphs[(k + shift) % 6]);
        ArgandGlyph strokes[6];  /* The rule copies them when it is mounted. */
        ArgandRuleOptions rule = {.color = {.foreground = s->ink, .background = s->fill}};
        /* Each glyph is written over what is beneath it. */
        const ArgandPaintHook hue = {.glyph = rule_glyph, .blend = text_blend, .user = w, .repaint_us = ARGAND_FRAME_US};
        if (!(r = argand_glyph_pattern(w->rule, 150000, strokes, 6, &rule.pattern)) &&
            !(r = argand_rule_mount(tree, s->body, plain, rule, &node)))
            r = argand_tree_set_paint_hook(tree, node, &hue);
        break;
    }
    case KIND_BUTTON:
        if (!(r = argand_button_mount(tree, s->body, control, label_text, &style, &node))) r = argand_tree_set_paint_hook(tree, node, &text_hook);
        break;
    case KIND_ITEM:
        if (!(r = argand_item_mount(tree, s->body, control, label_text, &style, selected, &node))) r = argand_tree_set_paint_hook(tree, node, &text_hook);
        break;
    case KIND_CHECKBOX: {
        const ArgandPaintHook gap = {.glyph = mark_gap, .blend = text_blend, .user = w};
        if (!(r = argand_checkbox_mount(tree, s->body, control, label_text, &style, selected, &node))) r = argand_tree_set_paint_hook(tree, node, &gap);
        break;
    }
    case KIND_RADIO: case KIND_SELECT: {
        const bool radio = kind == KIND_RADIO;
        w->entry = (ArgandChoiceEntry){.label = label_text, .disabled = false};
        const ArgandChoiceOptions o = {.kind = radio ? ARGAND_CHOICE_RADIO : ARGAND_CHOICE_SELECT, .entries = &w->entry, .count = 1,
                                       .selected = radio && !selected ? ARGAND_CHOICE_NONE : 0, .visible_rows = 0, .style = &style};
        const ArgandPaintHook gap = {.glyph = radio ? mark_gap : NULL, .blend = text_blend, .user = w};
        if (!(r = argand_choice_mount(tree, s->body, control, &o, &node))) r = argand_tree_set_paint_hook(tree, node, &gap);
        break;
    }
    case KIND_CURSOR: {
        const ArgandCursorOptions o = {.style = {.foreground = s->fill, .background = s->fill}, .visible = true, .glyph = argand_glyph_text("▀")};
        const ArgandPaintHook blend = {.blend = cursor_blend, .user = w, .repaint_us = 10000};
        ArgandNodeId cell;
        if (!(r = region(s, 1, 1, &cell)) && !(r = argand_cursor_mount(tree, cell, plain, o, &node))) r = argand_tree_set_paint_hook(tree, node, &blend);
        break;
    }
    case KIND_SCROLLBAR: {
        /* A one-cell thumb at row value * (rows - 1); the track is the ink at a quarter. */
        const ArgandScrollBarOptions o = {.content = 100 * body_rows, .viewport = 100, .offset = (uint32_t)(value * (100.0 * body_rows - 100) + .5),
                                          .thumb = {.foreground = s->ink, .background = s->fill},
                                          .track = {.foreground = argand_rgba_mix(s->fill, s->ink, .25, NULL), .background = s->fill}, .vertical = true};
        ArgandNodeId column;
        if (!(r = region(s, 1, body_rows, &column))) {
            const ArgandPaintHook blend = {.blend = scroll_blend, .user = w};
            if (!(r = argand_scrollbar_mount(tree, column, plain, o, &node))) r = argand_tree_set_paint_hook(tree, node, &blend);
        }
        break;
    }
    case KIND_DIGITS: {
        ArgandDigitsOptions o = digits_options(s);
        o.value = (int64_t)(raw < 0 ? -raw : raw) % 100;
        r = argand_digits_mount(tree, s->body, plain, &o, &s->chart);
        break;
    }
    case KIND_PROGRESS: {
        ArgandNodeId row;
        w->data[0] = (ArgandPlotDatum){.point = {0, value}, .color = mix(s->ink, RGB(0xe4e8bfu), value * .3)};
        const ArgandPlotOptions o = meter_options(s, w->data);
        if (!(r = region(s, s->body_columns, 1, &row))) r = argand_plot_mount(tree, row, plain, &o, &s->chart);
        break;
    }
    default: {
        /* The chart kinds: the widget's data as the plot's points. */
        const ArgandSceneArg data = argand_scene_get(a, "data");
        const size_t count = argand_scene_items(data);
        size_t points = 0;
        ArgandPlotKind plot = ARGAND_PLOT_LINE;
        if (kind == KIND_BARS || kind == KIND_LINE) {
            for (size_t i = 0; i < count; i++)
                w->data[points++] = (ArgandPlotDatum){.point = {count > 1 ? (double)i / (double)(count - 1) : 0, argand_scene_number(argand_scene_item(data, i))}, .color = s->ink};
            plot = kind == KIND_BARS ? ARGAND_PLOT_BARS : ARGAND_PLOT_LINE;
        } else if (kind == KIND_PIE || kind == KIND_DONUT) {
            for (size_t i = 0; i < count; i++) {
                const double weight = argand_scene_number(argand_scene_item(data, i));
                ArgandRgba color;
                if ((r = oklch(.72, .09, (double)((i * 79 + 180) % 360), &color))) return r;
                if (weight > 0) w->data[points++] = (ArgandPlotDatum){.point = {(double)i, weight}, .color = color};
            }
            plot = kind == KIND_PIE ? ARGAND_PLOT_PIE : ARGAND_PLOT_DONUT;
        } else if (kind == KIND_SCATTER) {
            for (size_t i = 0; i + 1 < count; i += 2)
                w->data[points++] = (ArgandPlotDatum){.point = {argand_scene_number(argand_scene_item(data, i)), argand_scene_number(argand_scene_item(data, i + 1))}, .color = s->ink};
            plot = ARGAND_PLOT_SCATTER;
        } else {
            /* Edges run downward from the top: y is 1 - v. With no points, the diagonal. */
            for (size_t i = 0; i + 1 < count; i += 2)
                w->data[points++] = (ArgandPlotDatum){.point = {argand_scene_number(argand_scene_item(data, i)), 1 - argand_scene_number(argand_scene_item(data, i + 1))}, .color = s->ink};
            if (!points) {
                w->data[points++] = (ArgandPlotDatum){.point = {0, 1}, .color = s->ink};
                w->data[points++] = (ArgandPlotDatum){.point = {1, 0}, .color = s->ink};
            }
            plot = ARGAND_PLOT_EDGES;
        }
        ArgandPlotOptions o = plot_options(s, plot, w->data, points);
        o.marker = s->plus ? ARGAND_PLOT_MARK_PLUS : ARGAND_PLOT_MARK_POINT;
        if (kind == KIND_DONUT) o.hole_ratio = number(a, "innerRadius", .6164414002968976);
        if (kind == KIND_PIE || kind == KIND_DONUT) {
            o.turn = table_turn;
            o.turn_user = w;
            o.start_degrees = 0;
        }
        r = argand_plot_mount(tree, s->body, plain, &o, &s->chart);
        break;
    }
    }
    return r ? r : argand_scene_context_bind(c, at);
}

static ArgandResult integer_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double low, double high)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    if (!argand_scene_present(v)) return ARGAND_RESULT_OK;
    const double x = argand_scene_number(v);
    return x >= low && x <= high && x == floor(x) ? ARGAND_RESULT_OK : argand_scene_context_fail(c, name, "Invalid integer parameter");
}

static ArgandResult number_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double low, double high)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    if (!argand_scene_present(v)) return ARGAND_RESULT_OK;
    const double x = argand_scene_number(v);
    return x >= low && x <= high ? ARGAND_RESULT_OK : argand_scene_context_fail(c, name, "Invalid numeric parameter");
}

/* planWidget's rules, and what the vocabulary does not draw yet. */
static ArgandResult widget_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = integer_in(c, a, "id", 1, 65535);
    if (!r) r = integer_in(c, a, "x", -2147483648.0, 2147483647.0);
    if (!r) r = integer_in(c, a, "y", -2147483648.0, 2147483647.0);
    if (!r) r = integer_in(c, a, "width", 1, 2147483647.0);
    if (!r) r = integer_in(c, a, "height", 1, 2147483647.0);
    if (!r) r = integer_in(c, a, "padding", 0, 8);
    if (!r) r = number_in(c, a, "alpha", 0, 1);
    if (!r) r = integer_in(c, a, "material", 0, 15);
    if (!r) r = integer_in(c, a, "mode", 0, 15);
    if (!r) r = number_in(c, a, "value", -1000000, 1000000);
    if (!r) r = number_in(c, a, "min", -1000000, 1000000);
    if (!r) r = number_in(c, a, "max", -1000000, 1000000);
    if (!r) r = number_in(c, a, "innerRadius", 0, .98);
    if (!r) r = number_in(c, a, "startAngle", -36000, 36000);
    if (!r) r = number_in(c, a, "sweepAngle", 0, 360);
    if (!r) r = number_in(c, a, "revealMs", 0, 60000);
    const ArgandSceneArg data = argand_scene_get(a, "data");
    if (!r && argand_scene_present(data)) {
        if (argand_scene_items(data) > 128) r = argand_scene_context_fail(c, "data", "Widget data capacity");
        for (size_t i = 0; !r && i < argand_scene_items(data); i++) {
            const double v = argand_scene_number(argand_scene_item(data, i));
            if (!(v >= -1000000 && v <= 1000000)) r = argand_scene_context_fail(c, "data", "Widget data range");
        }
    }
    return r;
}

/* A widget keeps its creation time for its reveal; replay restarts it. */
static ArgandResult widget_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    char id[64];
    catalog_record_id("widget", argand_scene_number(argand_scene_get(a, "id")), id);
    const ArgandJson *record = catalog_record(c, id);
    if (!record) return ARGAND_RESULT_OK;
    const double lo = catalog_number(record, "min", 0), hi = catalog_number(record, "max", 1);
    if (!(hi > lo)) return argand_scene_context_fail(c, "max", "Widget max must exceed min");
    char kind[16];
    catalog_text(record, "kind", kind, sizeof kind, "text");
    const bool plot = strcmp(kind, "progress") == 0 || !strcmp(kind, "bars") || !strcmp(kind, "pie") || !strcmp(kind, "donut") ||
                      !strcmp(kind, "scatter") || !strcmp(kind, "line") || !strcmp(kind, "digits") || !strcmp(kind, "edge");
    const bool circular = !strcmp(kind, "pie") || !strcmp(kind, "donut");
    if (!plot && (argand_scene_present(argand_scene_get(a, "sampling")) || argand_scene_present(argand_scene_get(a, "revealMs")) ||
                  argand_scene_present(argand_scene_get(a, "replay"))))
        return argand_scene_context_fail(c, NULL, "Plot sampling/reveal settings require a geometric widget");
    if (!circular && (argand_scene_present(argand_scene_get(a, "cellAspect")) || argand_scene_present(argand_scene_get(a, "startAngle")) ||
                      argand_scene_present(argand_scene_get(a, "sweepAngle"))))
        return argand_scene_context_fail(c, NULL, "Circular shape settings require pie/donut");
    if (strcmp(kind, "donut") && argand_scene_present(argand_scene_get(a, "innerRadius")))
        return argand_scene_context_fail(c, "innerRadius", "innerRadius requires donut");
    if (!strcmp(kind, "edge")) {
        /* data is x, y, x, y ...; an edge takes two points. */
        const uint32_t data = argand_json_field(record, 0, "data");
        if (data != ARGAND_JSON_NONE && argand_json_token(record, data)->count % 4)
            return argand_scene_context_fail(c, "data", "An edge takes two points, so four numbers (x, y, x, y), and some are left over");
    }
    const bool replay = argand_scene_bool(argand_scene_get(a, "replay"));
    if (catalog_number(record, "old.atUs", -1) >= 0 && !replay) return ARGAND_RESULT_OK;
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"catalog.widget\",\"id\":\"%s\",\"old.atUs\":%lld}", id, (long long)argand_scene_context_time(c));
    const ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r;
}

ArgandResult catalog_register_core(ArgandScene *scene)
{
    const CatalogOp widget = {
        .name = "widget",
        .supported = "id kind x y width height padding alpha border material enabled selected active text value min max data mode "
                     "sampling innerRadius startAngle sweepAngle revealMs replay",
        .drives = "argand_label_mount argand_rule_mount argand_button_mount argand_item_mount argand_checkbox_mount argand_choice_mount argand_cursor_mount "
                  "argand_scrollbar_mount argand_plot_mount argand_digits_mount argand_mix_frame_mount argand_paint_mix_fill; widget-sheet looks",
        .check = widget_check, .apply = widget_apply, .realize = widget_realize, .layer = "content"};
    return catalog_implement(scene, &widget);
}
