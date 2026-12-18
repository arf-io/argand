/* Widget Sheet: 19 widget kinds, mounted from the
 * stock SDK components with the atlas geometry and colors.
 *
 *   widget_sheet <kind> <default|active> [--sampling MODE] [--reveal MS]
 *                [--time MS] [--disabled] [--pulse] [--selected]
 *                [--change MS] [--replay] [--pattern KIND:PALETTE --palettes FILE]
 *                [--plus] [--start DEG] [--sweep DEG] [--border] [--dump PATH]
 *
 * The chart kinds (meter, bars, pie, donut, scatter, line, digits and
 * edge) take the plot options: --sampling cell, half, braille, hybrid
 * or inherit (the solid scene's hybrid); --reveal draws them in over that
 * many milliseconds from time zero, eased by smoothstep; --disabled draws
 * their ink at 0.38; --pulse is the active flag, a breathing fill in
 * the widget ink; --selected the selected fill. --change switches to the
 * active state's value and data at that time without restarting the
 * reveal, and --replay restarts it there. --time sets the clock.
 * --pattern gives the widgets a pattern material (the SDK's integer
 * pattern formula, <argand/pattern_material.h>, a palette from a palettes.json):
 * charts take it dot by dot, the pulse cell by cell. --plus marks scatter
 * points with a plus (mode 1); --start and --sweep turn and cut a
 * pie or donut (startAngle and sweepAngle); --border draws a
 * rounded border with one cell of padding inside it.
 *
 * Each state is an 80 x 24 screen
 * with background 0x101319 and the widget at column 8, row 5. Default
 * states use the 0.3-alpha fill at time zero, active states the 0.7-alpha
 * fill and the active value at 650 ms. Only stock components are mounted.
 * The look comes from their skins: glyph ramps and patterns from
 * <argand/skin.h>, and the SDK's widget looks (<argand/widget_look.h>):
 * the rule's travelling hue, the digits' segment hue, the bars' ink and the
 * pulse fill.
 */
#include <argand/component.h>
#include <argand/controls.h>
#include <argand/layout.h>
#include <argand/numeric.h>
#include <argand/palette.h>
#include <argand/pattern_material.h>
#include <argand/plot.h>
#include <argand/present.h>
#include <argand/widget_look.h>
#include <argand/widgets.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})
#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
static const ArgandMountOptions control = {.enabled = true, .focusable = true, .hit_testable = true};

typedef struct Sheet {
    ArgandTree *tree;
    ArgandNodeId slot;      /* Fill-only panel at the widget rectangle. */
    ArgandNodeId chart;     /* The mounted plot or digits, for a change. */
    ArgandNodeId body;      /* Where a chart mounts: the slot, or inside a border. */
    uint32_t body_columns;
    bool plus;
    double start, sweep;    /* Degrees, clockwise from three o'clock; zero sweep is whole. */
    ArgandRgba fill, ink;
    bool active;            /* The atlas active state: value, data and fill. */
    ArgandGlyphStyle sampling;
    ArgandPlotReveal reveal;
    bool disabled, pulse;
    const ArgandPatternMaterial *pattern;  /* The widgets' pattern material, or NULL. */
    /* The SDK's widget looks (<argand/widget_look.h>) the widgets wear. */
    ArgandRuleHue rule;
    ArgandSegmentHue segments;
    ArgandBarInk bars;
    ArgandPulseFill breath;
} Sheet;

static const ArgandCellPoint origin = {8, 5};  /* The widget's place on the screen. */

/* The pattern material as a paint: charts sample it at each dot's own
 * point (argand_pattern_material_point_paint), the pulse at each cell's corner. */
static ArgandPaint pattern_material;

/* Blend toward a highlight the way the meters brighten with value. */
static ArgandRgba mix(ArgandRgba a, ArgandRgba b, double amount)
{
    return (ArgandRgba){(uint8_t)(a.red + (b.red - a.red) * amount + .5),
                        (uint8_t)(a.green + (b.green - a.green) * amount + .5),
                        (uint8_t)(a.blue + (b.blue - a.blue) * amount + .5), 255};
}

/* A fixed-size region at the slot's upper left, for a one-row meter or a
 * one-column scrollbar inside a larger widget rectangle. */
static ArgandResult region(Sheet *s, uint32_t columns, uint32_t rows, ArgandNodeId *out)
{
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK,
                                    .fallback = {.columns = {.min = columns, .max = columns, .bounded = true}, .rows = {.min = rows, .max = rows, .bounded = true}, .grow_columns = false, .grow_rows = false}};
    return argand_box_layout_mount(s->tree, s->body, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &layout, out);
}

/* The example's OKLCH to bytes: its table cosine, 16 chroma bisection
 * steps and the byte nearest in linear light. */
static ArgandResult oklch(double lightness, double chroma, double hue, ArgandRgba *out)
{
    static const ArgandMath table = {.source = ARGAND_MATH_TABLE};
    return argand_color_to_rgba_with((ArgandColor){.space = ARGAND_COLOR_OKLCH, .channel = {lightness, chroma, hue}, .alpha = 1},
                                     (ArgandRgbaConversion){.gamut = ARGAND_GAMUT_REDUCE_CHROMA, .rounding = ARGAND_QUANTIZE_LINEAR, .chroma_steps = 16, .math = &table}, out);
}

/* The SDK's looks for the sheet's ink: the rule's hue, the segments' hue
 * and the bars' ink as stock, and the active flag's breathing fill of the
 * widget ink over the box, at 0.38 of it when disabled, a pattern material
 * breathing cell by cell. */
static void sheet_looks(Sheet *s)
{
    s->rule = argand_rule_hue_stock();
    s->segments = argand_segment_hue_stock();
    s->bars = argand_bar_ink_stock();
    s->bars.ink = s->ink;
    s->breath = argand_pulse_fill_stock();
    s->breath.color = s->ink;
    s->breath.scale = s->disabled ? .38 : 1;
    s->breath.pattern = s->pattern;
    s->breath.origin = origin;
}

static ArgandResult check(ArgandResult result, const char *what)
{
    if (result != ARGAND_RESULT_OK) fprintf(stderr, "widget_sheet: %s failed (%d)\n", what, (int)result);
    return result;
}

static ArgandControlStyle control_style(const Sheet *s)
{
    ArgandControlStyle style = argand_control_style_default();
    style.normal = style.focused = style.engaged = (ArgandCellStyle){.foreground = s->ink, .background = s->fill};
    /* The button, item and select are a label on a fill, with no marks.
     * The checkbox and radio keep the stock marks, which these share. */
    style.custom_marks = true;
    style.marks.button_open = style.marks.button_close = (ArgandMark){0};
    style.marks.item_off = style.marks.item_on = (ArgandMark){0};
    style.marks.select_closed = style.marks.select_open = (ArgandMark){0};
    return style;
}

static ArgandResult label(Sheet *s, ArgandByteView text)
{
    ArgandLabelOptions options = {.text = text, .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START,
                                     .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4, .ellipsis = false, .color = {.foreground = s->ink, .background = s->fill}}};
    ArgandNodeId node;
    return argand_label_mount(s->tree, s->slot, plain, &options, &node);
}

/* The charts draw on the sample grid over a fixed unit range, with
 * both ends of each axis on a sample, and average mixed dots as integers.
 * Each lit cell starts from the cell beneath; cell sampling draws a lit
 * cell as a full block of its ink. Bars grow, the meter extends, pies
 * sweep and the rest are wiped in from the left. */
static ArgandPlotOptions plot_options(Sheet *s, ArgandPlotKind kind, const ArgandPlotDatum *data, size_t count)
{
    ArgandPlotOptions options = {0};
    options.kind = kind;
    options.data = data;
    options.count = count;
    options.sampling = s->sampling;
    options.average = ARGAND_AVERAGE_SRGB;
    options.foreground = s->ink;
    options.background = s->fill;
    options.domain = (ArgandPlotBounds){.x = {.min = 0, .max = 1}, .y = {.min = 0, .max = 1}};
    options.sample_centers = true;
    options.ground = (ArgandPlotGround){.kind = ARGAND_PLOT_GROUND_BENEATH, .ink_alpha = s->disabled ? .38 : 0};
    options.cell_rule = ARGAND_CELL_RULE_BLOCK;
    options.reveal = s->reveal;
    if (s->pattern)
        options.sample_paint = (ArgandPlotPaint){.paint = &pattern_material, .origin = {origin.x, origin.y}, .index = 0, .conversion = {0}, .repaint_us = ARGAND_FRAME_US};
    /* Lines step along the major axis with the minor offset rounded half
     * away from the start, which is integer Bresenham. */
    options.line_rule = ARGAND_LINE_BRESENHAM;
    if (kind == ARGAND_PLOT_BARS) {
        /* Whole-sample slots packed from the left, one cell between bars. */
        options.sample_colors = true;
        options.bar_fill = 1;
        options.bar_gap = 2;
        options.bar_snap = true;
        options.reveal.style = ARGAND_PLOT_REVEAL_GROW;
        options.ink = argand_bar_ink(&s->bars);  /* Bars brighten with their level as drawn. */
    } else if (kind == ARGAND_PLOT_PIE || kind == ARGAND_PLOT_DONUT) {
        /* Slices start at three o'clock, half a sample inside the fitted circle. */
        options.sample_colors = true;
        /* The angles count from three o'clock; the slices share the
         * whole turn and the sweep only cuts them off. */
        options.start_degrees = 90 + s->start;
        options.visible_degrees = s->sweep;
        options.rim_inset = .5;
        options.hole_ratio = .6164414002968976;
    }
    return options;
}

/* The stock progress bar, a braille ramp growing right, as the document mounts it. */
static ArgandProgressOptions progress_options(const Sheet *s)
{
    return (ArgandProgressOptions){.value = s->active ? 80 : 35, .maximum = 100,
        .filled = {.foreground = RGB(s->active ? 0x8dcbbdu : 0x7dc6bcu), .background = s->fill},
        .remaining = {.foreground = s->fill, .background = s->fill}, .ramp = argand_glyph_ramp(ARGAND_RAMP_BRAILLE_RIGHT)};
}

/* The meter is a chart: one bar across the top row of the box, extending
 * from the left, one sample column per half cell. The `progress` kind is the
 * stock progress control; this one is the plot that looks like it. */
static ArgandPlotOptions meter_options(Sheet *s, const ArgandPlotDatum *datum)
{
    ArgandPlotOptions options = plot_options(s, ARGAND_PLOT_BARS, datum, 1);
    options.bar_horizontal = true;
    options.bar_gap = 0;
    options.ink = (ArgandPlotInk){0};
    return options;
}

static ArgandDigitsOptions digits_options(const Sheet *s)
{
    return (ArgandDigitsOptions){.value = s->active ? 92 : 67, .foreground = s->ink, .background = s->fill,
        .face = ARGAND_DIGITS_SEGMENTS, .minimum_digits = 2, .sampling = s->sampling,
        .average = ARGAND_AVERAGE_SRGB, .ink = argand_segment_hue_ink(&s->segments), .reveal = s->reveal,
        .ground = {.kind = ARGAND_PLOT_GROUND_BENEATH, .ink_alpha = s->disabled ? .38 : 0},
        .cell_rule = ARGAND_CELL_RULE_BLOCK,
        .sample_paint = {.paint = s->pattern ? &pattern_material : NULL, .origin = {origin.x, origin.y}, .index = 0, .conversion = {0}, .repaint_us = ARGAND_FRAME_US}};
}

/* The datasets of both atlas states. */
typedef struct Dataset { ArgandPlotDatum data[8]; size_t count; ArgandPlotKind kind; ArgandPlotMarker marker; } Dataset;

static ArgandResult dataset(const Sheet *s, const char *kind, Dataset *out)
{
    const bool a = s->active;
    const double series[] = {.15, .8, .35, .65};
    *out = (Dataset){.count = 4};
    if (!strcmp(kind, "meter")) {
        /* The meter brightens with its value, not with the reveal. */
        const double value = a ? .8 : .35;
        out->data[0] = (ArgandPlotDatum){.point = {0, value}, .color = mix(s->ink, RGB(0xe4e8bfu), value * .3)};
        out->count = 1;
        out->kind = ARGAND_PLOT_BARS;
    } else if (!strcmp(kind, "bars") || !strcmp(kind, "line")) {
        /* The active state reverses the series. */
        for (size_t i = 0; i < 4; ++i)
            out->data[i] = (ArgandPlotDatum){.point = {(double)i / 3, series[a ? 3 - i : i]}, .color = s->ink};
        out->kind = !strcmp(kind, "bars") ? ARGAND_PLOT_BARS : ARGAND_PLOT_LINE;
    } else if (!strcmp(kind, "pie") || !strcmp(kind, "donut")) {
        /* Slice hues step around OKLCH. The active state reverses the weights. */
        const double weights[] = {3, 5, 2, 4};
        for (size_t i = 0; i < 4; ++i) {
            ArgandRgba color;
            const ArgandResult result = oklch(.72, .09, (double)((i * 79 + 180) % 360), &color);
            if (result != ARGAND_RESULT_OK) return result;
            out->data[i] = (ArgandPlotDatum){.point = {(double)i, weights[a ? 3 - i : i]}, .color = color};
        }
        out->kind = !strcmp(kind, "pie") ? ARGAND_PLOT_PIE : ARGAND_PLOT_DONUT;
    } else if (!strcmp(kind, "scatter")) {
        /* Pairs of x and y. The active state reverses the whole list. */
        const double points[] = {.1, .3, .4, .8, .7, .2, .9, .7};
        for (size_t i = 0; i < 4; ++i)
            out->data[i] = (ArgandPlotDatum){.point = {points[a ? 7 - 2 * i : 2 * i], points[a ? 6 - 2 * i : 2 * i + 1]}, .color = s->ink};
        out->kind = ARGAND_PLOT_SCATTER;
        out->marker = s->plus ? ARGAND_PLOT_MARK_PLUS : ARGAND_PLOT_MARK_POINT;
    } else if (!strcmp(kind, "edge")) {
        /* The edge joins (.15, .8) and (.35, .65) with y growing downward. */
        out->data[0] = (ArgandPlotDatum){.point = {.15, 1 - .8}, .color = s->ink};
        out->data[1] = (ArgandPlotDatum){.point = {.35, 1 - .65}, .color = s->ink};
        out->count = 2;
        out->kind = ARGAND_PLOT_EDGES;
    } else return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    return ARGAND_RESULT_OK;
}

static bool chart_kind(const char *kind)
{
    static const char *const charts[] = {"progress", "meter", "bars", "pie", "donut", "scatter", "line", "digits", "edge"};
    for (size_t i = 0; i < sizeof(charts) / sizeof(*charts); ++i)
        if (!strcmp(kind, charts[i])) return true;
    return false;
}

/* Replace a mounted chart's value and data, keeping or restarting its reveal. */
static ArgandResult chart_change(Sheet *s, const char *kind, bool replay, ArgandTimeUs now)
{
    s->active = true;
    if (replay) s->reveal.start_us = now;
    if (!strcmp(kind, "digits")) {
        const ArgandDigitsOptions options = digits_options(s);
        return argand_digits_set(s->tree, s->chart, &options);
    }
    if (!strcmp(kind, "progress")) return argand_progress_set(s->tree, s->chart, progress_options(s));
    Dataset d;
    const ArgandResult result = dataset(s, kind, &d);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandPlotOptions options = !strcmp(kind, "meter") ? meter_options(s, d.data) :
                            plot_options(s, d.kind, d.data, d.count);
    options.marker = d.marker;
    return argand_plot_set(s->tree, s->chart, &options);
}

/* KIND:PALETTE, as the SDK's stock pattern materials are made: a 3 s
 * period, full brightness and saturation, the palette's colors and
 * background. */
static int load_pattern(const char *spec, const char *palettes, ArgandPatternMaterial *out)
{
    static const char *const kinds[] = {"solid", "linear", "diagonal", "wave", "rotating-linear", "plasma",
                                        "concentric", "moire", "aurora", "interference", "chevrons", "diamond"};
    const char *colon = strchr(spec, ':');
    if (!colon || !palettes) return 0;
    *out = argand_pattern_material_defaults();
    uint32_t kind = 12;
    for (uint32_t k = 0; k < 12; ++k)
        if (strlen(kinds[k]) == (size_t)(colon - spec) && !strncmp(spec, kinds[k], (size_t)(colon - spec))) kind = k;
    out->kind = (ArgandPattern)(kind < 12 ? kind : 0);
    out->period_ms = 3000;
    out->brightness = out->saturation = 1000;
    FILE *file = fopen(palettes, "rb");
    static char text[1 << 20];
    const size_t length = file ? fread(text, 1, sizeof text, file) : 0;
    if (file) fclose(file);
    ArgandPaletteSet *set = NULL;
    ArgandNamedPalette palette;
    int ok = kind < 12 && argand_palette_set_decode_json((ArgandByteView){text, length}, NULL, NULL, &set) == ARGAND_RESULT_OK &&
             argand_palette_set_find(set, (ArgandByteView){colon + 1, strlen(colon + 1)}, &palette) == ARGAND_RESULT_OK;
    if (ok) {
        /* The set is destroyed below; the material borrows a copy. */
        static ArgandRgba colors[256];
        out->palette_count = (uint32_t)(palette.colors.count > 256 ? 256 : palette.colors.count);
        for (uint32_t i = 0; i < out->palette_count; ++i) colors[i] = palette.colors.colors[i];
        out->palette = colors;
        out->base = palette.background;
    }
    argand_palette_set_destroy(set);
    return ok;
}

static ArgandResult build(Sheet *s, const char *kind)
{
    const bool a = s->active;
    const double value = a ? .8 : .35;
    ArgandNodeId node;
    if (!strcmp(kind, "text")) return label(s, a ? TEXT("Text active") : TEXT("Text"));
    if (!strcmp(kind, "box")) return ARGAND_RESULT_OK;  /* The slot panel is the box. */
    if (!strcmp(kind, "rule")) {
        ArgandGlyph strokes[6];  /* The rule copies them when it is mounted. */
        ArgandRuleOptions rule = {.color = {.foreground = s->ink, .background = s->fill}};
        const ArgandPaintHook hue = argand_rule_hue_hook(&s->rule);  /* A hue travelling along the rule. */
        ArgandResult result = argand_glyph_pattern("─·_‾-━", 150000, strokes, 6, &rule.pattern);
        if (result == ARGAND_RESULT_OK) result = argand_rule_mount(s->tree, s->slot, plain, rule, &node);
        if (result == ARGAND_RESULT_OK) result = argand_tree_set_paint_hook(s->tree, node, &hue);
        return result;
    }
    if (!strcmp(kind, "button")) {
        const ArgandControlStyle style = control_style(s);
        return argand_button_mount(s->tree, s->slot, control, a ? TEXT("Button active") : TEXT("Button"),
                                   &style, &node);
    }
    if (!strcmp(kind, "item")) {
        const ArgandControlStyle style = control_style(s);
        return argand_item_mount(s->tree, s->slot, control, a ? TEXT("Item active") : TEXT("Item"),
                                 &style, a, &node);
    }
    if (!strcmp(kind, "checkbox")) {
        const ArgandControlStyle style = control_style(s);
        return argand_checkbox_mount(s->tree, s->slot, control,
                                     a ? TEXT("Checkbox active") : TEXT("Checkbox"), &style, a, &node);
    }
    if (!strcmp(kind, "radio") || !strcmp(kind, "select")) {
        const bool radio = !strcmp(kind, "radio");
        const ArgandControlStyle style = control_style(s);
        const ArgandChoiceEntry entry = {.label = radio ? (a ? TEXT("Radio active") : TEXT("Radio")) :
                                             (a ? TEXT("Select active") : TEXT("Select")), .disabled = false};
        /* The radio is unselected until active. A select always shows its entry. */
        const ArgandChoiceOptions options = {.kind = radio ? ARGAND_CHOICE_RADIO : ARGAND_CHOICE_SELECT, .entries = &entry, .count = 1,
                                             .selected = radio && !a ? ARGAND_CHOICE_NONE : 0, .visible_rows = 0, .style = &style};
        return argand_choice_mount(s->tree, s->slot, control, &options, &node);
    }
    if (!strcmp(kind, "cursor")) {
        /* A lower-half cursor: the upper half takes the slot fill. */
        const ArgandCursorOptions options = {.style = {.foreground = s->fill, .background = RGB(a ? 0x5c9c98u : 0x416d6du)}, .visible = true,
                                             .glyph = argand_glyph_text("▀")};
        return argand_cursor_mount(s->tree, s->slot, plain, options, &node);
    }
    if (!strcmp(kind, "progress")) {
        ArgandNodeId row;
        const ArgandResult result = region(s, s->body_columns, 1, &row);
        const ArgandProgressOptions options = progress_options(s);
        return result != ARGAND_RESULT_OK ? result : argand_progress_mount(s->tree, row, plain, options, &s->chart);
    }
    if (!strcmp(kind, "meter")) {
        Dataset d;
        ArgandNodeId row;
        ArgandResult result = dataset(s, kind, &d);
        if (result == ARGAND_RESULT_OK) result = region(s, s->body_columns, 1, &row);
        const ArgandPlotOptions options = meter_options(s, d.data);
        return result != ARGAND_RESULT_OK ? result : argand_plot_mount(s->tree, row, plain, &options, &s->chart);
    }
    if (!strcmp(kind, "scrollbar")) {
        const ArgandScrollBarOptions options = {.content = 1200, .viewport = 100,
            .offset = (uint32_t)(value * 1100 + .5), .thumb = {.foreground = s->ink, .background = s->fill},
            .track = {.foreground = RGB(a ? 0x395b58u : 0x294246u), .background = s->fill}, .vertical = true};
        ArgandNodeId column;
        const ArgandResult result = region(s, 1, 12, &column);
        return result != ARGAND_RESULT_OK ? result : argand_scrollbar_mount(s->tree, column, plain, options, &node);
    }
    if (!strcmp(kind, "digits")) {
        /* Two seven-segment digits that fill the box, each segment its own hue. */
        const ArgandDigitsOptions options = digits_options(s);
        return argand_digits_mount(s->tree, s->body, plain, &options, &s->chart);
    }
    if (chart_kind(kind)) {
        Dataset d;
        const ArgandResult result = dataset(s, kind, &d);
        if (result != ARGAND_RESULT_OK) return result;
        ArgandPlotOptions options = plot_options(s, d.kind, d.data, d.count);
        options.marker = d.marker;
        return argand_plot_mount(s->tree, s->body, plain, &options, &s->chart);
    }
    fprintf(stderr, "widget_sheet: unknown kind %s\n", kind);
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

typedef struct Geometry { const char *kind; uint32_t columns, rows; } Geometry;
static const Geometry geometry[] = {
    {"text", 60, 3}, {"box", 60, 10}, {"rule", 60, 3}, {"button", 60, 3}, {"item", 60, 3},
    {"cursor", 2, 2}, {"progress", 60, 10}, {"meter", 60, 10}, {"bars", 60, 10}, {"pie", 28, 12}, {"donut", 28, 12},
    {"scatter", 60, 10}, {"line", 60, 10}, {"digits", 30, 10}, {"edge", 60, 10},
    {"checkbox", 60, 3}, {"radio", 60, 3}, {"select", 60, 3}, {"scrollbar", 2, 12},
};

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
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ?
        ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

/* The border: rounded strokes in the widget ink over the fill, at the
 * widget's alpha, with one cell of padding inside, so the chart is inset
 * by two cells on every side. */
static ArgandResult border(Sheet *s, const Geometry *g)
{
    const ArgandBoxItem whole = {.columns = {.min = g->columns, .max = g->columns, .bounded = true}, .rows = {.min = g->rows, .max = g->rows, .bounded = true}, .grow_columns = false, .grow_rows = false};
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                   .fallback = whole};
    const ArgandBoxLayout inset = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 2, .top = 2, .right = 2, .bottom = 2}, .horizontal = ARGAND_ALIGN_START,
                                   .vertical = ARGAND_ALIGN_START,
                                   .fallback = {.columns = {.min = g->columns - 4, .max = g->columns - 4, .bounded = true}, .rows = {.min = g->rows - 4, .max = g->rows - 4, .bounded = true},
                                                .grow_columns = false, .grow_rows = false}};
    const ArgandMixFrameOptions frame = {.glyphs = argand_border_glyphs(ARGAND_BORDER_ROUNDED),
                                         .ink = {.color = s->ink, .alpha = s->disabled ? .38 : 1}};
    ArgandNodeId layers, node;
    ArgandResult r = argand_box_layout_mount(s->tree, s->slot, plain, &stack, &layers);
    if (r == ARGAND_RESULT_OK) r = argand_mix_frame_mount(s->tree, layers, plain, &frame, &node);
    if (r == ARGAND_RESULT_OK) r = argand_box_layout_mount(s->tree, layers, plain, &inset, &s->body);
    s->body_columns = g->columns - 4;
    return r;
}

static int usage(void)
{
    fputs("usage: widget_sheet <kind> <default|active> [--sampling cell|half|braille|hybrid|inherit]\n"
          "                    [--reveal MS] [--time MS] [--disabled] [--pulse] [--selected]\n"
          "                    [--change MS] [--replay] [--pattern KIND:PALETTE --palettes FILE]\n"
          "                    [--plus] [--start DEG] [--sweep DEG] [--border] [--dump PATH]\n",
          stderr);
    return 2;
}

int main(int argc, char **argv)
{
    if (argc < 3) return usage();
    const Geometry *g = NULL;
    for (size_t i = 0; i < sizeof(geometry) / sizeof(*geometry); ++i)
        if (!strcmp(argv[1], geometry[i].kind)) g = &geometry[i];
    if (!g || (strcmp(argv[2], "default") && strcmp(argv[2], "active"))) {
        fputs("widget_sheet: unknown kind or state\n", stderr);
        return 2;
    }
    Sheet s = {0};
    s.active = !strcmp(argv[2], "active");
    s.sampling = ARGAND_GLYPHS_BRAILLE;
    s.reveal.easing = ARGAND_SMOOTH;
    bool selected = s.active, replay = false, change = false, bordered = false;
    ArgandTimeUs now = s.active ? 650000 : 0, change_at = 0;
    const char *dump = NULL, *pattern = NULL, *palettes = NULL;
    for (int i = 3; i < argc; ++i) {
        const char *arg = argv[i], *next = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(arg, "--disabled")) s.disabled = true;
        else if (!strcmp(arg, "--pulse")) s.pulse = true;
        else if (!strcmp(arg, "--selected")) selected = true;
        else if (!strcmp(arg, "--replay")) replay = true;
        else if (!strcmp(arg, "--plus")) s.plus = true;
        else if (!strcmp(arg, "--border")) bordered = true;
        else if (!next) return usage();
        else if (!strcmp(arg, "--dump")) dump = argv[++i];
        else if (!strcmp(arg, "--pattern")) pattern = argv[++i];
        else if (!strcmp(arg, "--start")) s.start = atof(argv[++i]);
        else if (!strcmp(arg, "--sweep")) s.sweep = atof(argv[++i]);
        else if (!strcmp(arg, "--palettes")) palettes = argv[++i];
        else if (!strcmp(arg, "--time")) now = strtoull(argv[++i], NULL, 10) * 1000;
        else if (!strcmp(arg, "--reveal")) s.reveal.duration_us = strtoull(argv[++i], NULL, 10) * 1000;
        else if (!strcmp(arg, "--change")) { change = true; change_at = strtoull(argv[++i], NULL, 10) * 1000; }
        else if (!strcmp(arg, "--sampling")) {
            /* The mode names; an inherited mode is the scene's hybrid, which
             * draws geometry as braille. */
            static const char *const names[] = {"cell", "half", "braille", "hybrid", "inherit"};
            static const ArgandGlyphStyle modes[] = {ARGAND_GLYPHS_CELL, ARGAND_GLYPHS_HALF_BLOCK, ARGAND_GLYPHS_BRAILLE,
                                                       ARGAND_GLYPHS_HYBRID, ARGAND_GLYPHS_HYBRID};
            size_t k = 0;
            while (k < 5 && strcmp(argv[i + 1], names[k])) ++k;
            if (k == 5) return usage();
            s.sampling = modes[k];
            ++i;
        } else return usage();
    }
    if (change && (!chart_kind(g->kind) || s.active || change_at > now)) return usage();
    if (bordered && (!chart_kind(g->kind) || g->columns < 5 || g->rows < 5)) return usage();
    static ArgandPatternMaterial material;
    if (pattern) {
        if (!chart_kind(g->kind) || !load_pattern(pattern, palettes, &material)) return usage();
        s.pattern = &material;
        pattern_material = (ArgandPaint){.kind = ARGAND_PAINT_SAMPLER, .content.sampler = {.sample = argand_pattern_material_point_paint, .user = &material},
                                         .opacity = 1};
    }
    /* The widget fill: 0x142029, or 0x304844 when selected, mixed over the
     * screen at the state's alpha. */
    s.fill = argand_rgba_mix(RGB(0x101319u), RGB(selected ? 0x304844u : 0x142029u), s.active ? .7 : .3, NULL);
    s.ink = RGB(0x71c2bcu);
    const ArgandCellSize screen = {80, 24};
    ArgandNodeId root, place;
    const ArgandPanelOptions background = {.fill = RGB(0x101319u)};
    const ArgandBoxItem item = {.columns = {.min = g->columns, .max = g->columns, .bounded = true}, .rows = {.min = g->rows, .max = g->rows, .bounded = true}, .grow_columns = false, .grow_rows = false};
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 8, .top = 5, .right = 0, .bottom = 0},
                                    .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START, .fallback = item};
    const ArgandPanelOptions slot = {.fill = s.fill};
    sheet_looks(&s);
    const ArgandPaintHook pulse = argand_pulse_fill_hook(&s.breath);
    if (check(argand_tree_create(NULL, &s.tree), "tree") ||
        check(argand_panel_mount(s.tree, (ArgandNodeId){0}, plain, &background, &root), "background") ||
        check(argand_box_layout_mount(s.tree, root, plain, &layout, &place), "layout") ||
        check(argand_panel_mount(s.tree, place, plain, &slot, &s.slot), "slot") ||
        (s.pulse && check(argand_tree_set_paint_hook(s.tree, s.slot, &pulse), "pulse")) ||
        (s.body = s.slot, s.body_columns = g->columns, bordered && check(border(&s, g), "border")) ||
        check(build(&s, g->kind), g->kind) ||
        (change && (check(argand_tree_tick(s.tree, change_at, ARGAND_MOTION_FULL), "tick") ||
                    check(chart_change(&s, g->kind, replay, change_at), "change"))) ||
        check(argand_tree_tick(s.tree, now, ARGAND_MOTION_FULL), "tick") ||
        check(argand_tree_publish(s.tree, screen), "publish")) return 1;
    const ArgandFrame *frame = argand_tree_frame(s.tree);
    int ok = 1;
    if (dump) {
        FILE *out = fopen(dump, "w");
        ok = out != NULL;
        for (int32_t y = 0; ok && y < (int32_t)screen.rows; ++y)
            for (int32_t x = 0; ok && x < (int32_t)screen.columns; ++x) {
                ArgandCellView cell;
                ok = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
                const ArgandRgba f = cell.style.foreground, b = cell.style.background;
                if (ok) fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, cell.glyph.count ? decode(cell.glyph) : 32,
                                ((unsigned)f.red << 16) | ((unsigned)f.green << 8) | f.blue,
                                ((unsigned)b.red << 16) | ((unsigned)b.green << 8) | b.blue);
            }
        if (out && fclose(out)) ok = 0;
    } else {
        ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = false,
                                                          .utf8 = true, .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                                                          .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
                                         .matte = RGB(0x101319u), .write = file_write, .write_context = stdout};
        const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
        ok = argand_frame_present(&sink, frame, NULL, 0) == ARGAND_RESULT_OK;
    }
    argand_tree_destroy(s.tree);
    return ok ? 0 : 1;
}
