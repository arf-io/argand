#include "scene_fields.h"
#include "canvas_internal.h"

#include <argand/color_reduction.h>
#include <argand/menu.h>
#include <argand/slider.h>
#include <argand/split.h>
#include <argand/tooltip.h>
#include <argand/tabs.h>
#include <argand/accordion.h>
#include <argand/breadcrumb.h>
#include <argand/pages.h>
#include <argand/toasts.h>
#include <argand/palette_command.h>
#include <argand/notification.h>
#include <argand/stage_look.h>
#include <argand/viewport.h>
#include <argand/window.h>

#include <stdio.h>
#include <stdlib.h>

/* Element ops for the stock components of the core library. Each table
 * mirrors the component's options record field for field; absent fields
 * read as the record's zero value, so a document states only what differs
 * from the stock look. Glyph ramps, patterns, border sets, marks, colors,
 * averaging rules and chart options are data; callbacks are named. */


/* ---- shared records ---- */

const ArgandSceneField style_fields[] = {
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Glyph color."),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Cell background."),
};
const ArgandSceneField insets_fields[] = {
    FLD("left", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL), FLD("top", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
    FLD("right", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL), FLD("bottom", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
};
const ArgandSceneField width_fields[] = {
    FLD("ambiguous", ARGAND_SCENE_INTEGER, B, 1, 2, NULL, "1", "Columns of East Asian ambiguous characters."),
    FLD("emoji", ARGAND_SCENE_INTEGER, B, 1, 2, NULL, "2", "Columns of emoji presentation."),
};
const ArgandSceneField pattern_fields[4] = {
    {.name = "glyphs", .type = ARGAND_SCENE_GLYPH, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Glyphs repeated along the run; none selects the stock glyph.",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    FLD("offset", ARGAND_SCENE_INTEGER, B, -2147483647.0, 2147483647.0, NULL, NULL, "Shift of the first cell."),
    FLD("stepUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "Microseconds per one-cell travel; zero is still."),
    FLD("backward", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Travel toward the start."),
};
const ArgandSceneField ramp_fields[] = {
    FLD("kind", ARGAND_SCENE_CHOICE, 0, 0, 0, "solid eighths-right eighths-up braille-right braille-up shade squares line ascii",
        NULL, "A stock ramp, used when steps are absent."),
    {.name = "steps", .type = ARGAND_SCENE_GLYPH, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Coverage steps from empty to full.", .fields = NULL, .field_count = 0, .min_items = 2,
     .max_items = 0, .property = 0},
};
const ArgandSceneField border_fields[] = {
    FLD("style", ARGAND_SCENE_CHOICE, 0, 0, 0, "square rounded double heavy ascii", NULL, "A stock stroke set; strokes override it."),
    FLD("horizontal", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL), FLD("vertical", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL),
    FLD("topLeft", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL), FLD("topRight", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL),
    FLD("bottomLeft", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL), FLD("bottomRight", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL),
};
const ArgandSceneField extent_fields[] = {
    FLD("min", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("max", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("bounded", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "min == max with bounded fixes the extent."),
};
const ArgandSceneField item_fields[] = {
    OBJ("columns", extent_fields, NULL), OBJ("rows", extent_fields, NULL),
    FLD("growColumns", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("growRows", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
};
#define MARK(n) FLD(n, ARGAND_SCENE_STRING, B, 0, ARGAND_MARK_BYTES, NULL, NULL, NULL)
const ArgandSceneField marks_fields[] = {
    MARK("buttonOpen"), MARK("buttonClose"), MARK("itemOff"), MARK("itemOn"), MARK("checkboxOff"), MARK("checkboxOn"),
    MARK("radioOff"), MARK("radioOn"), MARK("listOff"), MARK("listOn"), MARK("choiceDisabled"), MARK("selectClosed"),
    MARK("selectOpen"),
};
const ArgandSceneField control_style_fields[] = {
    OBJ("normal", style_fields, NULL), OBJ("focused", style_fields, NULL), OBJ("engaged", style_fields, NULL),
    OBJ("width", width_fields, NULL),
    OBJ("marks", marks_fields, "Marks drawn exactly as given (absent ones empty); absent selects the stock marks."),
};
const ArgandSceneField label_style_fields[] = {
    OBJ("width", width_fields, NULL),
    FLD("wrap", ARGAND_SCENE_CHOICE, 0, 0, 0, "none word cluster", NULL, NULL),
    FLD("align", ARGAND_SCENE_CHOICE, 0, 0, 0, "start center end", NULL, NULL),
    FLD("direction", ARGAND_SCENE_CHOICE, 0, 0, 0, "auto ltr rtl", NULL, NULL),
    FLD("tabStop", ARGAND_SCENE_INTEGER, B, 1, 256, NULL, "4", NULL),
    FLD("ellipsis", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
};
const ArgandSceneField title_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL), OBJ("style", label_style_fields, NULL),
};

ArgandCellStyle style_of(ArgandSceneArg o)
{
    return (ArgandCellStyle){.foreground = argand_scene_color(argand_scene_member(o, "foreground")), .background = argand_scene_color(argand_scene_member(o, "background"))};
}

ArgandBoxInsets insets_of(ArgandSceneArg o)
{
    return (ArgandBoxInsets){.left = (uint32_t)argand_scene_integer(argand_scene_member(o, "left")), .top = (uint32_t)argand_scene_integer(argand_scene_member(o, "top")),
                             .right = (uint32_t)argand_scene_integer(argand_scene_member(o, "right")), .bottom = (uint32_t)argand_scene_integer(argand_scene_member(o, "bottom"))};
}

ArgandWidthPolicy width_of(ArgandSceneArg o)
{
    ArgandWidthPolicy w = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO};
    if (argand_scene_present(argand_scene_member(o, "ambiguous"))) w.ambiguous = (ArgandWidthChoice)argand_scene_integer(argand_scene_member(o, "ambiguous"));
    if (argand_scene_present(argand_scene_member(o, "emoji"))) w.emoji = (ArgandWidthChoice)argand_scene_integer(argand_scene_member(o, "emoji"));
    return w;
}

/* A scene list of glyphs, kept for the realization. */
static ArgandResult glyph_list(ArgandSceneContext *c, ArgandSceneArg list, const ArgandGlyph **out, uint32_t *count)
{
    const size_t n = argand_scene_items(list);
    *out = NULL;
    *count = 0;
    if (!n) return ARGAND_RESULT_OK;
    ArgandGlyph *kept;
    const ArgandResult r = argand_scene_context_keep(c, n * sizeof *kept, (void **)&kept);
    if (r) return r;
    for (size_t i = 0; i < n; i++) kept[i] = argand_scene_glyph(argand_scene_item(list, i));
    *out = kept;
    *count = (uint32_t)n;
    return ARGAND_RESULT_OK;
}

ArgandResult pattern_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandGlyphPattern *out)
{
    *out = (ArgandGlyphPattern){.glyphs = NULL, .count = 0,
                                .offset = (int32_t)argand_scene_integer(argand_scene_member(o, "offset")),
                                .step_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(o, "stepUs")),
                                .backward = argand_scene_bool(argand_scene_member(o, "backward"))};
    return glyph_list(c, argand_scene_member(o, "glyphs"), &out->glyphs, &out->count);
}

ArgandResult ramp_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandGlyphRamp *out)
{
    *out = (ArgandGlyphRamp){0};
    const ArgandSceneArg steps = argand_scene_member(o, "steps");
    const size_t n = argand_scene_items(steps);
    if (n) {
        ArgandGlyph *kept;
        const ArgandResult r = argand_scene_context_keep(c, n * sizeof *kept, (void **)&kept);
        if (r) return r;
        for (size_t i = 0; i < n; i++) kept[i] = argand_scene_glyph(argand_scene_item(steps, i));
        *out = (ArgandGlyphRamp){kept, (uint32_t)n};
    } else if (argand_scene_present(argand_scene_member(o, "kind"))) *out = argand_glyph_ramp((ArgandGlyphRampKind)argand_scene_choice(argand_scene_member(o, "kind")));
    return ARGAND_RESULT_OK;
}

ArgandBorderGlyphs border_of(ArgandSceneArg o)
{
    ArgandBorderGlyphs g = {.horizontal = {.utf8 = {0}, .length = 0}, .vertical = {.utf8 = {0}, .length = 0}, .top_left = {.utf8 = {0}, .length = 0}, .top_right = {.utf8 = {0}, .length = 0}, .bottom_left = {.utf8 = {0}, .length = 0}, .bottom_right = {.utf8 = {0}, .length = 0}};
    if (argand_scene_present(argand_scene_member(o, "style"))) g = argand_border_glyphs((ArgandBorderStyle)argand_scene_choice(argand_scene_member(o, "style")));
    static const char *const names[] = {"horizontal", "vertical", "topLeft", "topRight", "bottomLeft", "bottomRight"};
    ArgandGlyph *slots[] = {&g.horizontal, &g.vertical, &g.top_left, &g.top_right, &g.bottom_left, &g.bottom_right};
    for (int i = 0; i < 6; i++)
        if (argand_scene_present(argand_scene_member(o, names[i]))) *slots[i] = argand_scene_glyph(argand_scene_member(o, names[i]));
    return g;
}

ArgandExtentRange extent_of(ArgandSceneArg o)
{
    return (ArgandExtentRange){.min = (uint32_t)argand_scene_integer(argand_scene_member(o, "min")), .max = (uint32_t)argand_scene_integer(argand_scene_member(o, "max")),
                               .bounded = argand_scene_bool(argand_scene_member(o, "bounded"))};
}

ArgandBoxItem box_item_of(ArgandSceneArg o)
{
    return (ArgandBoxItem){.columns = extent_of(argand_scene_member(o, "columns")), .rows = extent_of(argand_scene_member(o, "rows")),
                           .grow_columns = argand_scene_bool(argand_scene_member(o, "growColumns")), .grow_rows = argand_scene_bool(argand_scene_member(o, "growRows"))};
}

ArgandMark mark_of(ArgandSceneArg o)
{
    ArgandMark m = {.utf8 = {0}, .length = 0};
    const ArgandByteView t = argand_scene_text(o);
    if (t.count && t.count < ARGAND_MARK_BYTES) {
        char text[ARGAND_MARK_BYTES + 1];
        memcpy(text, t.data, t.count);
        text[t.count] = 0;
        m = argand_mark_text(text);
    }
    return m;
}

ArgandControlStyle control_style_of(ArgandSceneArg o)
{
    ArgandControlStyle s = argand_control_style_default();
    if (!argand_scene_present(o)) return s;
    if (argand_scene_present(argand_scene_member(o, "normal"))) s.normal = style_of(argand_scene_member(o, "normal"));
    if (argand_scene_present(argand_scene_member(o, "focused"))) s.focused = style_of(argand_scene_member(o, "focused"));
    if (argand_scene_present(argand_scene_member(o, "engaged"))) s.engaged = style_of(argand_scene_member(o, "engaged"));
    if (argand_scene_present(argand_scene_member(o, "width"))) s.width = width_of(argand_scene_member(o, "width"));
    const ArgandSceneArg marks = argand_scene_member(o, "marks");
    if (argand_scene_present(marks)) {
        s.custom_marks = true;
        ArgandMark *slots[] = {&s.marks.button_open, &s.marks.button_close, &s.marks.item_off, &s.marks.item_on,
                               &s.marks.checkbox_off, &s.marks.checkbox_on, &s.marks.radio_off, &s.marks.radio_on,
                               &s.marks.list_off, &s.marks.list_on, &s.marks.choice_disabled, &s.marks.select_closed,
                               &s.marks.select_open};
        for (size_t i = 0; i < sizeof slots / sizeof *slots; i++) *slots[i] = mark_of(argand_scene_member(marks, marks_fields[i].name));
    }
    return s;
}

ArgandLabelStyle label_style_of(ArgandSceneArg o, bool top)
{
    const ArgandSceneArgs *a = o.args;
    ArgandSceneArg (*get)(ArgandSceneArg, const char *) = argand_scene_member;
    ArgandLabelStyle s;
    if (top) {
        s.width = width_of(argand_scene_get(a, "width"));
        s.wrap = (ArgandWrapMode)argand_scene_choice(argand_scene_get(a, "wrap"));
        s.align = (ArgandAlign)argand_scene_choice(argand_scene_get(a, "align"));
        s.direction = (ArgandDirection)argand_scene_choice(argand_scene_get(a, "direction"));
        s.tab_stop = (uint32_t)argand_scene_integer(argand_scene_get(a, "tabStop"));
        s.ellipsis = argand_scene_bool(argand_scene_get(a, "ellipsis"));
        s.color = (ArgandCellStyle){.foreground = argand_scene_color(argand_scene_get(a, "foreground")), .background = argand_scene_color(argand_scene_get(a, "background"))};
    } else {
        s.width = width_of(get(o, "width"));
        s.wrap = (ArgandWrapMode)argand_scene_choice(get(o, "wrap"));
        s.align = (ArgandAlign)argand_scene_choice(get(o, "align"));
        s.direction = (ArgandDirection)argand_scene_choice(get(o, "direction"));
        s.tab_stop = argand_scene_present(get(o, "tabStop")) ? (uint32_t)argand_scene_integer(get(o, "tabStop")) : 4;
        s.ellipsis = argand_scene_bool(get(o, "ellipsis"));
        s.color = (ArgandCellStyle){.foreground = argand_scene_color(get(o, "foreground")), .background = argand_scene_color(get(o, "background"))};
    }
    return s;
}

/* Mount, or update in place when the component has a setter. */
ArgandResult place(ArgandSceneContext *c, ArgandResult mounted, const ArgandNodeId *node)
{
    return mounted ? mounted : argand_scene_context_bind(c, *node);
}

/* Components without a full setter mount again: the old node goes first. */
static ArgandResult replace(ArgandSceneContext *c)
{
    const ArgandNodeId old = argand_scene_context_node(c);
    return old.tree ? argand_tree_remove(argand_scene_context_tree(c), old) : ARGAND_RESULT_OK;
}

ArgandMountOptions mount_of(ArgandSceneContext *c, const ArgandSceneArgs *a, bool interactive)
{
    ArgandMountOptions o = argand_scene_context_mount(c);
    if (!argand_scene_present(argand_scene_get(a, "focusable"))) o.focusable = interactive;
    if (!argand_scene_present(argand_scene_get(a, "hitTestable"))) o.hit_testable = interactive;
    return o;
}

/* ---- panel, label, rule, box ---- */

const ArgandSceneField panel_fields[] = {
    FLD("fill", ARGAND_SCENE_COLOR, ARGAND_SCENE_NULLABLE, 0, 0, NULL, NULL, "Background of the whole panel, over a material's fill. A later material with a fill takes its place, and null takes it off."),
    OBJ("padding", insets_fields, "Cells between the frame and the child."),
    FLD("framed", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Draw a frame."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "ASCII frame strokes."),
    OBJ("border", style_fields, "Frame colors."),
    OBJ("title", title_fields, "Label drawn on the top stroke."),
    OBJ("glyphs", border_fields, "Frame strokes."),
};

static ArgandResult panel_options(const ArgandSceneArgs *a, ArgandPanelOptions *p)
{
    memset(p, 0, sizeof *p);
    p->fill = argand_scene_color(argand_scene_get(a, "fill"));
    p->padding = insets_of(argand_scene_get(a, "padding"));
    p->framed = argand_scene_bool(argand_scene_get(a, "framed"));
    p->ascii = argand_scene_bool(argand_scene_get(a, "ascii"));
    p->border = style_of(argand_scene_get(a, "border"));
    const ArgandSceneArg title = argand_scene_get(a, "title");
    p->title.text = argand_scene_text(argand_scene_member(title, "text"));
    p->title.style = label_style_of(argand_scene_member(title, "style"), false);
    p->glyphs = border_of(argand_scene_get(a, "glyphs"));
    return ARGAND_RESULT_OK;
}

static ArgandResult op_panel(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandPanelOptions p;
    panel_options(a, &p);
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_panel_set(argand_scene_context_tree(c), node, &p);
    ArgandNodeId out;
    return place(c, argand_panel_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &p, &out), &out);
}

static const ArgandSceneField label_fields[] = {
    PRP("text", ARGAND_SCENE_STRING, ARGAND_PROPERTY_TEXT, "UTF-8 text."),
    OBJ("width", width_fields, NULL),
    FLD("wrap", ARGAND_SCENE_CHOICE, 0, 0, 0, "none word cluster", NULL, NULL),
    FLD("align", ARGAND_SCENE_CHOICE, 0, 0, 0, "start center end", NULL, NULL),
    FLD("direction", ARGAND_SCENE_CHOICE, 0, 0, 0, "auto ltr rtl", NULL, NULL),
    FLD("tabStop", ARGAND_SCENE_INTEGER, B, 1, 256, NULL, "4", NULL),
    FLD("ellipsis", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    PRP("foreground", ARGAND_SCENE_COLOR, ARGAND_PROPERTY_FOREGROUND, NULL),
    PRP("background", ARGAND_SCENE_COLOR, ARGAND_PROPERTY_BACKGROUND, NULL),
};

static ArgandResult op_label(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandLabelOptions l = {.text = argand_scene_text(argand_scene_get(a, "text")), .style = label_style_of(argand_scene_get(a, "text"), true)};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_label_set(argand_scene_context_tree(c), node, &l);
    ArgandNodeId out;
    return place(c, argand_label_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &l, &out), &out);
}

static const ArgandSceneField rule_fields[] = {
    FLD("vertical", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
    OBJ("pattern", pattern_fields, "Glyphs repeated along the rule, travelling with a step."),
};

static ArgandResult op_rule(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandRuleOptions r = {.vertical = argand_scene_bool(argand_scene_get(a, "vertical")), .ascii = argand_scene_bool(argand_scene_get(a, "ascii")),
                                 .color = {.foreground = argand_scene_color(argand_scene_get(a, "foreground")), .background = argand_scene_color(argand_scene_get(a, "background"))}};
    const ArgandResult kept = pattern_of(c, argand_scene_get(a, "pattern"), &r.pattern);
    if (kept) return kept;
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_rule_set(argand_scene_context_tree(c), node, r);
    ArgandNodeId out;
    return place(c, argand_rule_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), r, &out), &out);
}

static const ArgandSceneField box_fields[] = {
    FLD("kind", ARGAND_SCENE_CHOICE, 0, 0, 0, "row column stack", NULL, "Children side by side, stacked down, or overlaid."),
    OBJ("padding", insets_fields, NULL),
    FLD("gap", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, "Cells between row or column children."),
    FLD("horizontal", ARGAND_SCENE_CHOICE, 0, 0, 0, "start center end", NULL, NULL),
    FLD("vertical", ARGAND_SCENE_CHOICE, 0, 0, 0, "start center end", NULL, NULL),
    OBJ("item", item_fields, "Sizing of children without an override."),
    {.name = "items", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Sizing overrides by child insertion index.", .fields = item_fields,
     .field_count = sizeof item_fields / sizeof *item_fields, .min_items = 0, .max_items = 256, .property = 0},
    {.name = "offset", .type = ARGAND_SCENE_INTEGER, .flags = ARGAND_SCENE_LIST | B, .minimum = -2147483647.0, .maximum = 2147483647.0, .choices = NULL, .fallback = NULL,
     .help = "[x, y] moving each placed child. Children stay clipped to this box, so it takes a box with room around the child: one no larger than its child hides what moves out.", .fields = NULL, .field_count = 0, .min_items = 2, .max_items = 2, .property = 0},
};

static ArgandResult op_box(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandBoxItem items[256];
    const ArgandSceneArg list = argand_scene_get(a, "items");
    const size_t n = argand_scene_items(list);
    for (size_t i = 0; i < n && i < 256; i++) items[i] = box_item_of(argand_scene_item(list, i));
    const ArgandBoxLayout b = {.kind = (ArgandBoxLayoutKind)argand_scene_choice(argand_scene_get(a, "kind")),
                               .padding = insets_of(argand_scene_get(a, "padding")),
                               .gap = (uint32_t)argand_scene_integer(argand_scene_get(a, "gap")),
                               .horizontal = (ArgandAlign)argand_scene_choice(argand_scene_get(a, "horizontal")),
                               .vertical = (ArgandAlign)argand_scene_choice(argand_scene_get(a, "vertical")),
                               .fallback = box_item_of(argand_scene_get(a, "item")), .items = n ? items : NULL, .item_count = n,
                               .offset = {(int32_t)argand_scene_integer(argand_scene_item(argand_scene_get(a, "offset"), 0)),
                                          (int32_t)argand_scene_integer(argand_scene_item(argand_scene_get(a, "offset"), 1))}};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_box_layout_set(argand_scene_context_tree(c), node, &b);
    ArgandNodeId out;
    return place(c, argand_box_layout_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &b, &out), &out);
}

/* ---- controls ---- */

static const ArgandSceneField button_fields[] = {
    FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    OBJ("style", control_style_fields, "Colors, widths and marks; absent selects the stock palette."),
};
static const ArgandSceneField item_op_fields[] = {
    FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    OBJ("style", control_style_fields, NULL),
    PRP("selected", ARGAND_SCENE_BOOLEAN, ARGAND_PROPERTY_SELECTED, NULL),
};
static const ArgandSceneField checkbox_fields[] = {
    FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    OBJ("style", control_style_fields, NULL),
    PRP("checked", ARGAND_SCENE_BOOLEAN, ARGAND_PROPERTY_CHECKED, NULL),
};

static ArgandResult op_button(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const ArgandByteView label = argand_scene_text(argand_scene_get(a, "label"));
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_button_configure(argand_scene_context_tree(c), node, label, &style);
    ArgandResult r = replace(c);
    ArgandNodeId out = {0};
    if (!r) r = argand_button_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), label, &style, &out);
    return place(c, r, &out);
}

static ArgandResult op_item(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const ArgandByteView label = argand_scene_text(argand_scene_get(a, "label"));
    const bool selected = argand_scene_bool(argand_scene_get(a, "selected"));
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) {
        ArgandResult r = argand_item_configure(argand_scene_context_tree(c), node, label, &style);
        return r ? r : argand_item_set(argand_scene_context_tree(c), node, selected);
    }
    ArgandNodeId out = {0};
    return place(c, argand_item_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), label, &style,
                                      selected, &out), &out);
}

static ArgandResult op_checkbox(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const ArgandByteView label = argand_scene_text(argand_scene_get(a, "label"));
    const bool checked = argand_scene_bool(argand_scene_get(a, "checked"));
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) {
        ArgandResult r = argand_checkbox_configure(argand_scene_context_tree(c), node, label, &style);
        return r ? r : argand_checkbox_set(argand_scene_context_tree(c), node, checked);
    }
    ArgandNodeId out = {0};
    return place(c, argand_checkbox_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), label,
                                          &style, checked, &out), &out);
}

static const ArgandSceneField entry_fields[] = {
    FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    FLD("disabled", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
};
static const ArgandSceneField choice_fields[] = {
    FLD("kind", ARGAND_SCENE_CHOICE, 0, 0, 0, "list radio select", NULL, NULL),
    {.name = "entries", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = entry_fields, .field_count = 2, .min_items = 0, .max_items = 4096, .property = 0},
    {.name = "selected", .type = ARGAND_SCENE_INTEGER, .flags = B, .minimum = -1, .maximum = 4095, .choices = NULL, .fallback = "0", .help = "Selected entry, or -1 for none.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = ARGAND_PROPERTY_SELECTED},
    FLD("visibleRows", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, "Zero shows all available rows."),
    OBJ("style", control_style_fields, NULL),
};

static ArgandResult op_choice(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg list = argand_scene_get(a, "entries");
    const size_t n = argand_scene_items(list);
    ArgandChoiceEntry stack[64], *entries = stack;
    if (n > 64 && !(entries = (ArgandChoiceEntry *)argand_heap_alloc(&c->scene->allocator, n * sizeof *entries)))
        return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < n; i++) {
        const ArgandSceneArg e = argand_scene_item(list, i);
        entries[i] = (ArgandChoiceEntry){.label = argand_scene_text(argand_scene_member(e, "label")), .disabled = argand_scene_bool(argand_scene_member(e, "disabled"))};
    }
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const int64_t selected = argand_scene_integer(argand_scene_get(a, "selected"));
    const ArgandChoiceOptions o = {.kind = (ArgandChoiceKind)argand_scene_choice(argand_scene_get(a, "kind")), .entries = n ? entries : NULL, .count = n,
                                   .selected = selected < 0 ? ARGAND_CHOICE_NONE : (size_t)selected,
                                   .visible_rows = (uint32_t)argand_scene_integer(argand_scene_get(a, "visibleRows")), .style = &style};
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandNodeId out = node;
    const ArgandResult r = node.tree ? argand_choice_configure(argand_scene_context_tree(c), node, &o) :
        place(c, argand_choice_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
    if (entries != stack) argand_heap_free(&c->scene->allocator, entries);
    return r;
}

#define MENU_ITEM_FIELDS \
    FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "What the bar name or row says."), \
    FLD("shortcut", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Keys shown at the right of the row; the program reads them itself."), \
    FLD("id", ARGAND_SCENE_INTEGER, B, 0, 9007199254740991.0, NULL, NULL, "The number menu-chosen carries when it is chosen."), \
    FLD("separator", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A line between groups instead of an item; never on the bar."), \
    FLD("disabled", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Shown, never chosen and never opened."), \
    FLD("checked", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Drawn with the checkbox's mark.")
#define MENU_ITEMS(fields_, help_) \
    {.name = "items", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, \
     .help = help_, .fields = fields_, .field_count = COUNT(fields_), .min_items = 0, .max_items = 4096, .property = 0}
static const ArgandSceneField menu_item3_fields[] = {MENU_ITEM_FIELDS};
static const ArgandSceneField menu_item2_fields[] = {MENU_ITEM_FIELDS, MENU_ITEMS(menu_item3_fields, "Its own list, beside its row.")};
static const ArgandSceneField menu_item1_fields[] = {MENU_ITEM_FIELDS, MENU_ITEMS(menu_item2_fields, "Its own list, beside its row.")};
static const ArgandSceneField menu_item0_fields[] = {MENU_ITEM_FIELDS, MENU_ITEMS(menu_item1_fields, "Its own list, beside its row.")};
static const ArgandSceneField menu_fields[] = {
    MENU_ITEMS(menu_item0_fields, "The names on the bar; each one's items are its list, and an item's items its own list, four deep."),
    FLD("hideBar", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "No bar row: the menu opens only at the pointer, from the program."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Frame the lists with ASCII rather than light lines."),
    OBJ("style", control_style_fields, "Colors of the bar and rows: normal, engaged for the highlighted one; marks and width as for controls."),
};

static size_t menu_count(ArgandSceneArg list)
{
    size_t n = 0;
    for (size_t i = 0; argand_scene_present(list) && i < argand_scene_items(list); i++)
        n += 1 + menu_count(argand_scene_member(argand_scene_item(list, i), "items"));
    return n;
}

static void menu_flatten(ArgandSceneArg list, uint32_t depth, ArgandMenuItem *out, size_t *n)
{
    for (size_t i = 0; argand_scene_present(list) && i < argand_scene_items(list); i++) {
        const ArgandSceneArg e = argand_scene_item(list, i);
        out[(*n)++] = (ArgandMenuItem){.label = argand_scene_text(argand_scene_member(e, "label")),
                                   .shortcut = argand_scene_text(argand_scene_member(e, "shortcut")), .depth = depth,
                                   .id = (uint64_t)argand_scene_integer(argand_scene_member(e, "id")),
                                   .flags = (argand_scene_bool(argand_scene_member(e, "separator")) ? ARGAND_MENU_SEPARATOR : 0u) |
                                            (argand_scene_bool(argand_scene_member(e, "disabled")) ? ARGAND_MENU_DISABLED : 0u) |
                                            (argand_scene_bool(argand_scene_member(e, "checked")) ? ARGAND_MENU_CHECKED : 0u)};
        menu_flatten(argand_scene_member(e, "items"), depth + 1, out, n);
    }
}

static ArgandResult op_menu(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg list = argand_scene_get(a, "items");
    const size_t n = menu_count(list);
    ArgandMenuItem stack[64], *items = stack;
    if (n > 64 && !(items = (ArgandMenuItem *)argand_heap_alloc(&c->scene->allocator, n * sizeof *items)))
        return ARGAND_RESULT_ALLOCATION_FAILED;
    size_t made = 0;
    menu_flatten(list, 0, items, &made);
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const ArgandMenuOptions o = {.items = n ? items : NULL, .count = n, .hide_bar = argand_scene_bool(argand_scene_get(a, "hideBar")),
                                 .ascii = argand_scene_bool(argand_scene_get(a, "ascii")), .style = &style};
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandNodeId out = node;
    const ArgandResult r = node.tree ? argand_menu_configure(argand_scene_context_tree(c), node, &o) :
        place(c, argand_menu_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
    if (items != stack) argand_heap_free(&c->scene->allocator, items);
    return r;
}

static const ArgandSceneField palette_command_fields[] = {
    MENU_ITEMS(menu_item0_fields, "The commands, as a menu's items: each item without items of its own is a command, named by its path."),
    FLD("query", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "What is typed, on one line; absent keeps what a person typed."),
    FLD("placeholder", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Drawn faded while the query is empty."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "ASCII rather than the stock glyphs."),
    OBJ("style", control_style_fields, "Colors: normal, focused for the highlighted command, engaged for the characters matched."),
};

static ArgandResult op_palette_command(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg list = argand_scene_get(a, "items");
    const size_t n = menu_count(list);
    ArgandMenuItem stack[64], *items = stack;
    if (n > 64 && !(items = (ArgandMenuItem *)argand_heap_alloc(&c->scene->allocator, n * sizeof *items)))
        return ARGAND_RESULT_ALLOCATION_FAILED;
    size_t made = 0;
    menu_flatten(list, 0, items, &made);
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const ArgandPaletteCommandOptions o = {.items = n ? items : NULL, .count = n,
                                           .placeholder = argand_scene_text(argand_scene_get(a, "placeholder")),
                                           .ascii = argand_scene_bool(argand_scene_get(a, "ascii")), .style = &style};
    ArgandTree *tree = argand_scene_context_tree(c);
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandNodeId out = node;
    ArgandResult r = node.tree ? argand_palette_command_configure(tree, node, &o) :
        place(c, argand_palette_command_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
    const ArgandSceneArg query = argand_scene_get(a, "query");
    if (r == ARGAND_RESULT_OK && argand_scene_present(query)) {
        r = argand_palette_command_set_query(tree, out, argand_scene_text(query));
        if (r != ARGAND_RESULT_OK) r = argand_scene_context_fail(c, "query", "not one line of UTF-8");
    }
    if (items != stack) argand_heap_free(&c->scene->allocator, items);
    return r;
}

static const ArgandSceneField tabs_fields[] = {
    {.name = "names", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "One name per page; the pages are the element's children, in the same order.", .fields = NULL, .field_count = 0},
    FLD("selected", ARGAND_SCENE_INTEGER, B, 0, 4095, NULL, "0", "The page shown first, counted from zero."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "End a row that does not fit with > and frame its list with ASCII."),
    OBJ("style", control_style_fields, "Colors of the names: normal, engaged for the selected one, focused when the tabs hold focus."),
};

static ArgandResult op_tabs(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg list = argand_scene_get(a, "names");
    const size_t n = argand_scene_present(list) ? argand_scene_items(list) : 0;
    ArgandByteView stack[32], *names = stack;
    if (n > 32 && !(names = (ArgandByteView *)argand_heap_alloc(&c->scene->allocator, n * sizeof *names)))
        return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < n; i++) names[i] = argand_scene_text(argand_scene_item(list, i));
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const int64_t selected = argand_scene_integer(argand_scene_get(a, "selected"));
    const ArgandTabsOptions o = {.names = n ? names : NULL, .count = n, .selected = (size_t)selected,
                                 .ascii = argand_scene_bool(argand_scene_get(a, "ascii")), .style = &style};
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandNodeId out = node;
    const ArgandResult r = node.tree ? argand_tabs_configure(argand_scene_context_tree(c), node, &o) :
        place(c, argand_tabs_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
    if (names != stack) argand_heap_free(&c->scene->allocator, names);
    return r;
}

static const ArgandSceneField accordion_fields[] = {
    {.name = "titles", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "One title per section; the bodies are the element's children, in the same order.", .fields = NULL, .field_count = 0},
    {.name = "open", .type = ARGAND_SCENE_INTEGER, .flags = ARGAND_SCENE_LIST | B, .minimum = 0, .maximum = 2147483647.0, .choices = NULL, .fallback = NULL,
     .help = "The sections open, counted from zero.", .fields = NULL, .field_count = 0},
    FLD("single", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "At most one section open: opening one closes the one that was."),
    FLD("fill", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The open bodies share the rows below the titles; otherwise each takes the rows it asks for."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Mark sections with v and > in place of the triangles."),
    OBJ("style", control_style_fields, "Colors of the titles: normal, and focused for the current title while the accordion holds focus."),
};

static ArgandResult op_accordion(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg list = argand_scene_get(a, "titles"), open = argand_scene_get(a, "open");
    const size_t n = argand_scene_present(list) ? argand_scene_items(list) : 0;
    ArgandByteView stack[32], *titles = stack;
    bool flags_stack[32], *flags = flags_stack;
    if (n > 32) {
        titles = (ArgandByteView *)argand_heap_alloc(&c->scene->allocator, n * sizeof *titles);
        flags = (bool *)argand_heap_alloc(&c->scene->allocator, n * sizeof *flags);
    }
    ArgandResult r = ARGAND_RESULT_OK;
    if (!titles || !flags) r = ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; !r && i < n; i++) {
        titles[i] = argand_scene_text(argand_scene_item(list, i));
        flags[i] = false;
    }
    const size_t m = argand_scene_present(open) ? argand_scene_items(open) : 0;
    size_t opened = 0;
    const bool single = argand_scene_bool(argand_scene_get(a, "single"));
    for (size_t i = 0; !r && i < m; i++) {
        const int64_t at = argand_scene_integer(argand_scene_item(open, i));
        if (at < 0 || (uint64_t)at >= n) r = argand_scene_context_fail(c, "open", "An open section is one of the titles, counted from zero");
        else if (!flags[at]) {
            flags[at] = true;
            if (++opened > 1 && single) r = argand_scene_context_fail(c, "open", "With single, one section at most is open");
        }
    }
    if (!r) {
        const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
        const ArgandAccordionOptions o = {.titles = n ? titles : NULL, .count = n, .open = n ? flags : NULL, .single = single,
                                          .fill = argand_scene_bool(argand_scene_get(a, "fill")),
                                          .ascii = argand_scene_bool(argand_scene_get(a, "ascii")), .style = &style};
        const ArgandNodeId node = argand_scene_context_node(c);
        ArgandNodeId out = node;
        r = node.tree ? argand_accordion_configure(argand_scene_context_tree(c), node, &o) :
            place(c, argand_accordion_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
    }
    if (titles && titles != stack) argand_heap_free(&c->scene->allocator, titles);
    if (flags && flags != flags_stack) argand_heap_free(&c->scene->allocator, flags);
    return r;
}

static const ArgandSceneField breadcrumb_fields[] = {
    {.name = "parts", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "The path, first to last; the last is where the person is.", .fields = NULL, .field_count = 0},
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Join the parts with > and fold them into ... in ASCII."),
    OBJ("style", control_style_fields, "Colors of the parts: normal, engaged for the last one and the open list, focused for the part the keys are on."),
};

static ArgandResult op_breadcrumb(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg list = argand_scene_get(a, "parts");
    const size_t n = argand_scene_present(list) ? argand_scene_items(list) : 0;
    ArgandByteView stack[32], *parts = stack;
    if (n > 32 && !(parts = (ArgandByteView *)argand_heap_alloc(&c->scene->allocator, n * sizeof *parts)))
        return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < n; i++) parts[i] = argand_scene_text(argand_scene_item(list, i));
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const ArgandBreadcrumbOptions o = {.parts = n ? parts : NULL, .count = n,
                                       .ascii = argand_scene_bool(argand_scene_get(a, "ascii")), .style = &style};
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandNodeId out = node;
    const ArgandResult r = node.tree ? argand_breadcrumb_configure(argand_scene_context_tree(c), node, &o) :
        place(c, argand_breadcrumb_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
    if (parts != stack) argand_heap_free(&c->scene->allocator, parts);
    return r;
}

/* A JSON number is exact up to 2^53 - 1, the most a count or a page can be in a document. */
static const ArgandSceneField pages_fields[] = {
    FLD("count", ARGAND_SCENE_INTEGER, B, 0, 9007199254740991.0, NULL, NULL, "The number of pages; none draws an empty row."),
    FLD("current", ARGAND_SCENE_INTEGER, B, 0, 9007199254740991.0, NULL, NULL,
        "The page shown, counted from zero; past the last is the last. Absent keeps the page a person turned to."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "< > and ... in place of the guillemets and the ellipsis."),
    OBJ("style", control_style_fields, "Colors: normal for the numbers, engaged for the page shown, focused for it while the pages hold focus."),
};

static size_t size_of(int64_t value)
{
    return value < 0 ? 0 : (uint64_t)value > SIZE_MAX ? SIZE_MAX : (size_t)value;
}

static ArgandResult op_pages(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const ArgandSceneArg current = argand_scene_get(a, "current");
    ArgandPagesOptions o = {.count = size_of(argand_scene_integer(argand_scene_get(a, "count"))),
                            .current = size_of(argand_scene_integer(current)),
                            .ascii = argand_scene_bool(argand_scene_get(a, "ascii")), .style = &style};
    ArgandTree *tree = argand_scene_context_tree(c);
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) {
        ArgandPagesState now;
        if (!argand_scene_present(current) && argand_pages_get(tree, node, &now) == ARGAND_RESULT_OK) o.current = now.current;
        return argand_pages_configure(tree, node, &o);
    }
    ArgandNodeId out;
    return place(c, argand_pages_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
}

static const ArgandSceneField toasts_fields[] = {
    FLD("corner", ARGAND_SCENE_CHOICE, 0, 0, 0, "bottom-end bottom-start bottom-center top-end top-start top-center", NULL,
        "Where the cards stack, the newest nearest it."),
    FLD("shown", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most cards shown at once; zero or absent: 3. Older cards wait."),
    FLD("gap", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "Rows between two cards."),
    FLD("margin", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "Cells between the cards and the edges."),
};

static ArgandResult op_toasts(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandToastsOptions o = {.corner = (ArgandToastsCorner)argand_scene_choice(argand_scene_get(a, "corner")),
                                   .shown = (uint32_t)argand_scene_integer(argand_scene_get(a, "shown")),
                                   .gap = (uint32_t)argand_scene_integer(argand_scene_get(a, "gap")),
                                   .margin = (uint32_t)argand_scene_integer(argand_scene_get(a, "margin"))};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_toasts_configure(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return place(c, argand_toasts_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

static const ArgandSceneField slider_fields[] = {
    FLD("minimum", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "The low end; with the maximum, zero for both is 0 to 1."),
    FLD("maximum", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "The high end, above the minimum."),
    FLD("step", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "Values are the minimum and whole steps from it; zero takes any value."),
    FLD("page", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "What PageUp and PageDown move; zero is a tenth of the range, at least a step."),
    FLD("value", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "The value, or a range's low end."),
    FLD("high", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "A range's high end."),
    FLD("range", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Two thumbs, value and high, that never cross."),
    FLD("vertical", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Upright, with the minimum at the bottom."),
    FLD("showValue", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The value, or the range, after the track."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Draw with - = O (upright | # O) in place of lines and a disc."),
    OBJ("style", control_style_fields, "Colors: normal for the track (dimmed) and the value, engaged's background for the filled part and thumbs, focused for the thumb the keys move."),
};

static ArgandResult op_slider(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const ArgandSliderOptions o = {.minimum = argand_scene_number(argand_scene_get(a, "minimum")),
                                   .maximum = argand_scene_number(argand_scene_get(a, "maximum")),
                                   .step = argand_scene_number(argand_scene_get(a, "step")),
                                   .page = argand_scene_number(argand_scene_get(a, "page")),
                                   .value = argand_scene_number(argand_scene_get(a, "value")),
                                   .high = argand_scene_number(argand_scene_get(a, "high")),
                                   .range = argand_scene_bool(argand_scene_get(a, "range")),
                                   .vertical = argand_scene_bool(argand_scene_get(a, "vertical")),
                                   .show_value = argand_scene_bool(argand_scene_get(a, "showValue")),
                                   .ascii = argand_scene_bool(argand_scene_get(a, "ascii")), .style = &style};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_slider_configure(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return place(c, argand_slider_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
}

static const ArgandSceneField split_fields[] = {
    {.name = "shares", .type = ARGAND_SCENE_NUMBER, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "Each part's share of the room, in the order of the children, above zero; a part without one has 1.", .fields = NULL, .field_count = 0},
    {.name = "least", .type = ARGAND_SCENE_INTEGER, .flags = ARGAND_SCENE_LIST | B, .minimum = 0, .maximum = 4294967295.0, .choices = NULL, .fallback = NULL,
     .help = "Each part's least size in cells along the split; a part without one has 1.", .fields = NULL, .field_count = 0},
    FLD("stacked", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Parts one above another, with edges across; otherwise side by side."),
    FLD("doublePress", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, "400", "Milliseconds within which a second press on an edge puts it back."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Draw the edges with | and - in place of lines."),
    OBJ("style", control_style_fields, "Colors: normal for the edges (dimmed), engaged's background for an edge being dragged, focused for the edge the keys move."),
};

static ArgandResult op_split(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg shared = argand_scene_get(a, "shares"), least_list = argand_scene_get(a, "least");
    const size_t ns = argand_scene_present(shared) ? argand_scene_items(shared) : 0;
    const size_t nl = argand_scene_present(least_list) ? argand_scene_items(least_list) : 0;
    const size_t n = ns > nl ? ns : nl;
    double share_stack[32], *shares = share_stack;
    uint32_t least_stack[32], *least = least_stack;
    if (n > 32) {
        shares = (double *)argand_heap_alloc(&c->scene->allocator, n * sizeof *shares);
        least = (uint32_t *)argand_heap_alloc(&c->scene->allocator, n * sizeof *least);
    }
    ArgandResult r = shares && least ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; !r && i < n; i++) {
        shares[i] = i < ns ? argand_scene_number(argand_scene_item(shared, i)) : 1;
        least[i] = i < nl ? (uint32_t)argand_scene_integer(argand_scene_item(least_list, i)) : 1;
    }
    if (!r) {
        const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
        const ArgandSplitOptions o = {.shares = n ? shares : NULL, .least = n ? least : NULL, .count = n,
                                      .double_press_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "doublePress")) * 1000,
                                      .stacked = argand_scene_bool(argand_scene_get(a, "stacked")),
                                      .ascii = argand_scene_bool(argand_scene_get(a, "ascii")), .style = &style};
        const ArgandNodeId node = argand_scene_context_node(c);
        ArgandNodeId out = node;
        /* The edges take the pointer; the keys that move them come only to a split made focusable. */
        ArgandMountOptions mount = mount_of(c, a, true);
        if (!argand_scene_present(argand_scene_get(a, "focusable"))) mount.focusable = false;
        r = node.tree ? argand_split_configure(argand_scene_context_tree(c), node, &o) :
            place(c, argand_split_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount, &o, &out), &out);
    }
    if (shares && shares != share_stack) argand_heap_free(&c->scene->allocator, shares);
    if (least && least != least_stack) argand_heap_free(&c->scene->allocator, least);
    return r;
}

static const ArgandSceneField tooltip_fields[] = {
    FLD("delay", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, "500", "Milliseconds the pointer rests on an element before its tip shows."),
    FLD("width", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, "40", "The most columns of a tip's text before it wraps."),
    FLD("below", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Tips below their elements when they fit there; otherwise above."),
    OBJ("style", control_style_fields, "Colors: focused for the tips."),
};

static ArgandResult op_tooltip(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const ArgandTooltipOptions o = {.delay_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "delay")) * 1000,
                                    .width = (uint32_t)argand_scene_integer(argand_scene_get(a, "width")),
                                    .below = argand_scene_bool(argand_scene_get(a, "below")), .style = &style};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_tooltips_configure(argand_scene_context_tree(c), node, &o);
    /* The host sees the pointer over all it covers, and never takes the focus. */
    ArgandMountOptions mount = mount_of(c, a, false);
    if (!argand_scene_present(argand_scene_get(a, "hitTestable"))) mount.hit_testable = true;
    ArgandNodeId out;
    return place(c, argand_tooltips_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount, &o, &out), &out);
}

static const ArgandSceneField cursor_fields[] = {
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL), FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
    FLD("phaseUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "Blink half period; zero is steady."),
    FLD("visible", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "true", NULL),
    FLD("glyph", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, "Empty selects a full block."),
};

static ArgandResult op_cursor(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandCursorOptions o = {.style = {.foreground = argand_scene_color(argand_scene_get(a, "foreground")), .background = argand_scene_color(argand_scene_get(a, "background"))},
                                   .phase_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "phaseUs")), .visible = argand_scene_bool(argand_scene_get(a, "visible")),
                                   .glyph = argand_scene_glyph(argand_scene_get(a, "glyph"))};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_cursor_set(argand_scene_context_tree(c), node, o);
    ArgandNodeId out;
    return place(c, argand_cursor_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), o, &out), &out);
}

static const ArgandSceneField wait_fields[] = {
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL), FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
    FLD("phaseUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "Time per frame; zero is steady."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    {.name = "frames", .type = ARGAND_SCENE_GLYPH, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Frames in order; none selects the stock spinner.", .fields = NULL, .field_count = 0, .min_items = 0,
     .max_items = 0, .property = 0},
    FLD("sequence", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Frames as one cluster each, any number; takes precedence over frames."),
    FLD("ink", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "With a positive inkAlpha, the frame's ink mixed over the cell beneath."),
    FLD("inkAlpha", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, NULL),
};

static ArgandResult op_wait(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandWaitOptions o = {.style = {.foreground = argand_scene_color(argand_scene_get(a, "foreground")), .background = argand_scene_color(argand_scene_get(a, "background"))},
                           .phase_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "phaseUs")),
                           .ascii = argand_scene_bool(argand_scene_get(a, "ascii")),
                           .sequence = argand_scene_text(argand_scene_get(a, "sequence")), .ink = argand_scene_color(argand_scene_get(a, "ink")),
                           .ink_alpha = argand_scene_number(argand_scene_get(a, "inkAlpha"))};
    const ArgandResult kept = glyph_list(c, argand_scene_get(a, "frames"), &o.frames.glyphs, &o.frames.count);
    if (kept) return kept;
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_wait_set(argand_scene_context_tree(c), node, o);
    ArgandNodeId out;
    return place(c, argand_wait_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), o, &out), &out);
}

static const ArgandSceneField progress_fields[] = {
    FLD("value", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("maximum", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    OBJ("filled", style_fields, NULL), OBJ("remaining", style_fields, NULL),
    FLD("vertical", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("reversed", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    OBJ("ramp", ramp_fields, "How the boundary cell resolves."),
};

static ArgandResult op_progress(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandProgressOptions o = {.value = (uint32_t)argand_scene_integer(argand_scene_get(a, "value")), .maximum = (uint32_t)argand_scene_integer(argand_scene_get(a, "maximum")),
                                     .filled = style_of(argand_scene_get(a, "filled")), .remaining = style_of(argand_scene_get(a, "remaining")),
                                     .vertical = argand_scene_bool(argand_scene_get(a, "vertical")), .reversed = argand_scene_bool(argand_scene_get(a, "reversed")),
                                     .ascii = argand_scene_bool(argand_scene_get(a, "ascii"))};
    const ArgandResult kept = ramp_of(c, argand_scene_get(a, "ramp"), &o.ramp);
    if (kept) return kept;
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_progress_set(argand_scene_context_tree(c), node, o);
    ArgandNodeId out;
    return place(c, argand_progress_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), o, &out), &out);
}

/* A colour reduction node (<argand/color_reduction.h>): while it exists,
 * every frame of the scene is reduced to its palette. */
static const ArgandSceneField color_reduction_fields[] = {
    FLD("reduction", ARGAND_SCENE_CHOICE, ARGAND_SCENE_NULLABLE, 0, 0, "ansi16 xterm256", NULL,
        "A stock palette: ansi16 (the 16 VGA colours) or xterm256 (the cube and the greys before the VGA colours, so a tie takes "
        "the cube). Absent with no colors: ansi16."),
    {.name = "colors", .type = ARGAND_SCENE_COLOR, .flags = ARGAND_SCENE_LIST | ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "A palette of 1 to 256 colours, searched in order (the earliest wins a tie), in place of reduction (set the other to null to switch).", .fields = NULL,
     .field_count = 0, .min_items = 1, .max_items = ARGAND_COLOR_REDUCTION_COLORS, .property = 0},
};

static ArgandResult op_color_reduction(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg name = argand_scene_get(a, "reduction"), colors = argand_scene_get(a, "colors");
    if (argand_scene_present(name) && argand_scene_present(colors))
        return argand_scene_context_fail(c, "colors", "A reduction takes a stock reduction or colors, not both");
    ArgandColorReduction reduction;
    ArgandResult r;
    if (argand_scene_present(colors)) {
        ArgandRgba palette[ARGAND_COLOR_REDUCTION_COLORS];
        const size_t n = argand_scene_items(colors);
        for (size_t i = 0; i < n && i < ARGAND_COLOR_REDUCTION_COLORS; i++) palette[i] = argand_scene_color(argand_scene_item(colors, i));
        r = argand_color_reduction_palette((ArgandPaletteView){.colors = palette, .count = n}, &reduction);
    } else {
        ArgandColorReductionInfo info;
        r = argand_color_reduction_info(argand_scene_present(name) ? argand_scene_choice(name) : 0, &info);
        if (!r) r = argand_color_reduction(info.name, &reduction);
    }
    if (r) return argand_scene_context_fail(c, "reduction", "Invalid colour reduction");
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_color_reduction_set(argand_scene_context_tree(c), node, &reduction);
    ArgandNodeId out;
    return place(c, argand_color_reduction_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &reduction, &out), &out);
}

static const ArgandSceneField scrollbar_fields[] = {
    FLD("content", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("viewport", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("offset", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    OBJ("thumb", style_fields, NULL), OBJ("track", style_fields, NULL),
    FLD("vertical", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("thumbGlyph", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL), FLD("trackGlyph", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL),
    FLD("focusedThumbGlyph", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL),
    FLD("focusedTrackGlyph", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL),
};

static ArgandResult op_scrollbar(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandScrollBarOptions o = {.content = (uint32_t)argand_scene_integer(argand_scene_get(a, "content")),
                                      .viewport = (uint32_t)argand_scene_integer(argand_scene_get(a, "viewport")),
                                      .offset = (uint32_t)argand_scene_integer(argand_scene_get(a, "offset")),
                                      .thumb = style_of(argand_scene_get(a, "thumb")), .track = style_of(argand_scene_get(a, "track")),
                                      .vertical = argand_scene_bool(argand_scene_get(a, "vertical")), .ascii = argand_scene_bool(argand_scene_get(a, "ascii")),
                                      .thumb_glyph = argand_scene_glyph(argand_scene_get(a, "thumbGlyph")), .track_glyph = argand_scene_glyph(argand_scene_get(a, "trackGlyph")),
                                      .focused_thumb_glyph = argand_scene_glyph(argand_scene_get(a, "focusedThumbGlyph")),
                                      .focused_track_glyph = argand_scene_glyph(argand_scene_get(a, "focusedTrackGlyph"))};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_scrollbar_set(argand_scene_context_tree(c), node, o);
    ArgandNodeId out;
    return place(c, argand_scrollbar_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), o, &out), &out);
}

/* ---- plot and digits ---- */

static const ArgandSceneField datum_fields[] = {
    FLD("x", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL), FLD("y", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
    FLD("color", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Used with sampleColors."),
};
static const ArgandSceneField domain_fields[] = {
    FLD("min", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL), FLD("max", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
};
static const ArgandSceneField bounds_fields[] = { OBJ("x", domain_fields, NULL), OBJ("y", domain_fields, NULL) };
const ArgandSceneField size_fields[] = {
    FLD("columns", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL), FLD("rows", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
};
static const ArgandSceneField reveal_fields[] = {
    FLD("startUs", ARGAND_SCENE_INTEGER, B, 0, (double)SCENE_LAST_US, NULL, NULL, NULL),
    FLD("durationUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("easing", ARGAND_SCENE_CHOICE, 0, 0, 0, "linear ease-in ease-out ease-in-out smooth smoother sine step-start step-end cubic-in-out bounce-out", NULL, NULL),
    FLD("style", ARGAND_SCENE_CHOICE, 0, 0, 0, "wipe grow", NULL, NULL),
};
static const ArgandSceneField plot_fields[] = {
    FLD("kind", ARGAND_SCENE_CHOICE, 0, 0, 0, "bars pie donut scatter line edges", NULL, NULL),
    {.name = "data", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Samples: bars and pies read y, edges take endpoint pairs.",
     .fields = datum_fields, .field_count = 3, .min_items = 0, .max_items = 65536, .property = 0},
    FLD("dataLimit", ARGAND_SCENE_INTEGER, B, 0, 65536, NULL, NULL, NULL),
    FLD("sampleStride", ARGAND_SCENE_INTEGER, B, 0, 65536, NULL, NULL, NULL),
    OBJ("domain", bounds_fields, NULL),
    FLD("autoX", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("autoY", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("baseline", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
    FLD("holeRatio", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, NULL),
    FLD("cellAspect", ARGAND_SCENE_NUMBER, B, 0, 16, NULL, NULL, NULL),
    FLD("equalUnits", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("sampleColors", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("sampling", ARGAND_SCENE_CHOICE, 0, 0, 0, ARGAND_SAMPLING_NAMES, NULL, NULL),
    OBJ("preferred", size_fields, NULL),
    PRP("foreground", ARGAND_SCENE_COLOR, ARGAND_PROPERTY_FOREGROUND, NULL),
    PRP("background", ARGAND_SCENE_COLOR, ARGAND_PROPERTY_BACKGROUND, NULL),
    OBJ("reveal", reveal_fields, NULL),
    FLD("barFill", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, NULL),
    FLD("barGap", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
    FLD("barSnap", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("startDegrees", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
    FLD("sweepDegrees", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
    FLD("visibleDegrees", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
    FLD("counterclockwise", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("rimInset", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
    FLD("sampleCenters", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("marker", ARGAND_SCENE_CHOICE, 0, 0, 0, "point plus", NULL, NULL),
    FLD("average", ARGAND_SCENE_CHOICE, 0, 0, 0, "linear srgb srgb-floor oklab oklch hsl last", NULL, NULL),
    FLD("barHorizontal", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Bars run left to right."),
    FLD("radius", ARGAND_SCENE_NUMBER, B, 0, 1e9, NULL, NULL, "Outer radius in sample columns; zero fits the box."),
    {.name = "center", .type = ARGAND_SCENE_NUMBER, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "[x, y] circle center in cells, with a radius.", .fields = NULL, .field_count = 0, .min_items = 2, .max_items = 2, .property = 0},
    {.name = "turn", .type = ARGAND_SCENE_CALLBACK, .flags = 0, .minimum = 0, .maximum = 0, .choices = "plot-turn", .fallback = NULL, .help = "Slice turn at an offset: ArgandResult (*)(void *, ArgandPoint, double *).", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    FLD("lineRule", ARGAND_SCENE_CHOICE, 0, 0, 0, "rounded bresenham cut-bresenham", NULL, NULL),
    OBJ("ground", scene_ground_fields, NULL),
    FLD("cellRule", ARGAND_SCENE_CHOICE, 0, 0, 0, "mean block", NULL, NULL),
    {.name = "ink", .type = ARGAND_SCENE_CALLBACK, .flags = 0, .minimum = 0, .maximum = 0, .choices = "plot-ink", .fallback = NULL, .help = "Per-sample ink: ArgandResult (*)(void *, const ArgandPlotInkAt *, ArgandRgba *).", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    FLD("inkRepaintUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    OBJ("samplePaint", scene_sample_paint_fields, NULL),
};

static ArgandResult op_plot(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg list = argand_scene_get(a, "data");
    const size_t n = argand_scene_items(list);
    ArgandPlotDatum stack[64], *data = stack;
    ArgandResult r = ARGAND_RESULT_OK;
    if (n % 2 && (ArgandPlotKind)argand_scene_choice(argand_scene_get(a, "kind")) == ARGAND_PLOT_EDGES)
        return argand_scene_context_fail(c, "data", "Edges take two points each, and the number of points is odd");
    if (n > 64 && !(data = (ArgandPlotDatum *)argand_heap_alloc(&c->scene->allocator, n * sizeof *data))) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < n; i++) {
        const ArgandSceneArg d = argand_scene_item(list, i);
        data[i] = (ArgandPlotDatum){.point = {argand_scene_number(argand_scene_member(d, "x")), argand_scene_number(argand_scene_member(d, "y"))},
                                    .color = argand_scene_color(argand_scene_member(d, "color"))};
    }
    ArgandPlotOptions o;
    memset(&o, 0, sizeof o);
    o.kind = (ArgandPlotKind)argand_scene_choice(argand_scene_get(a, "kind"));
    o.data = n ? data : NULL;
    o.count = n;
    o.data_limit = (size_t)argand_scene_integer(argand_scene_get(a, "dataLimit"));
    o.sample_stride = (size_t)argand_scene_integer(argand_scene_get(a, "sampleStride"));
    const ArgandSceneArg domain = argand_scene_get(a, "domain");
    o.domain = (ArgandPlotBounds){.x = {.min = argand_scene_number(argand_scene_member(argand_scene_member(domain, "x"), "min")),
                               .max = argand_scene_number(argand_scene_member(argand_scene_member(domain, "x"), "max"))},
                              .y = {.min = argand_scene_number(argand_scene_member(argand_scene_member(domain, "y"), "min")),
                               .max = argand_scene_number(argand_scene_member(argand_scene_member(domain, "y"), "max"))}};
    o.auto_x = argand_scene_bool(argand_scene_get(a, "autoX"));
    o.auto_y = argand_scene_bool(argand_scene_get(a, "autoY"));
    o.baseline = argand_scene_number(argand_scene_get(a, "baseline"));
    o.hole_ratio = argand_scene_number(argand_scene_get(a, "holeRatio"));
    o.cell_aspect = argand_scene_number(argand_scene_get(a, "cellAspect"));
    o.equal_units = argand_scene_bool(argand_scene_get(a, "equalUnits"));
    o.sample_colors = argand_scene_bool(argand_scene_get(a, "sampleColors"));
    o.ascii = argand_scene_bool(argand_scene_get(a, "ascii"));
    o.sampling = argand_scene_glyph_style(argand_scene_get(a, "sampling"));
    const ArgandSceneArg preferred = argand_scene_get(a, "preferred");
    o.preferred = (ArgandCellSize){(uint32_t)argand_scene_integer(argand_scene_member(preferred, "columns")),
                                   (uint32_t)argand_scene_integer(argand_scene_member(preferred, "rows"))};
    o.foreground = argand_scene_color(argand_scene_get(a, "foreground"));
    o.background = argand_scene_color(argand_scene_get(a, "background"));
    const ArgandSceneArg reveal = argand_scene_get(a, "reveal");
    o.reveal = (ArgandPlotReveal){.start_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(reveal, "startUs")),
                                  .duration_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(reveal, "durationUs")),
                                  .easing = (ArgandEasing)argand_scene_choice(argand_scene_member(reveal, "easing")),
                                  .style = (ArgandPlotRevealStyle)argand_scene_choice(argand_scene_member(reveal, "style"))};
    o.bar_fill = argand_scene_number(argand_scene_get(a, "barFill"));
    o.bar_gap = (uint32_t)argand_scene_integer(argand_scene_get(a, "barGap"));
    o.bar_snap = argand_scene_bool(argand_scene_get(a, "barSnap"));
    o.start_degrees = argand_scene_number(argand_scene_get(a, "startDegrees"));
    o.sweep_degrees = argand_scene_number(argand_scene_get(a, "sweepDegrees"));
    o.visible_degrees = argand_scene_number(argand_scene_get(a, "visibleDegrees"));
    o.counterclockwise = argand_scene_bool(argand_scene_get(a, "counterclockwise"));
    o.rim_inset = argand_scene_number(argand_scene_get(a, "rimInset"));
    o.sample_centers = argand_scene_bool(argand_scene_get(a, "sampleCenters"));
    o.marker = (ArgandPlotMarker)argand_scene_choice(argand_scene_get(a, "marker"));
    o.average = (ArgandSampleAverage)argand_scene_choice(argand_scene_get(a, "average"));
    o.bar_horizontal = argand_scene_bool(argand_scene_get(a, "barHorizontal"));
    o.radius = argand_scene_number(argand_scene_get(a, "radius"));
    o.center = (ArgandPoint){argand_scene_number(argand_scene_item(argand_scene_get(a, "center"), 0)), argand_scene_number(argand_scene_item(argand_scene_get(a, "center"), 1))};
    const ArgandSceneCallback *cb;
    void *user_of = NULL;
    if (argand_scene_present(argand_scene_get(a, "turn"))) {
        r = argand_scene_context_instance(c, argand_scene_get(a, "turn"), &cb, &user_of);
        if (!r) {
            o.turn = (ArgandResult (*)(void *, ArgandPoint, double *))cb->function;
            o.turn_user = user_of;
        }
    }
    o.line_rule = (ArgandLineRule)argand_scene_choice(argand_scene_get(a, "lineRule"));
    o.ground = scene_ground_of(argand_scene_get(a, "ground"));
    o.cell_rule = (ArgandCellRule)argand_scene_choice(argand_scene_get(a, "cellRule"));
    if (!r && argand_scene_present(argand_scene_get(a, "ink"))) {
        r = argand_scene_context_instance(c, argand_scene_get(a, "ink"), &cb, &user_of);
        if (!r) o.ink = (ArgandPlotInk){.color = (ArgandResult (*)(void *, const ArgandPlotInkAt *, ArgandRgba *))cb->function, .user = user_of,
                                   .repaint_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "inkRepaintUs"))};
    }
    if (!r) r = scene_sample_paint_of(c, argand_scene_get(a, "samplePaint"), &o.sample_paint);
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandNodeId out = node;
    if (r) {}
    else if (node.tree) r = argand_plot_set(argand_scene_context_tree(c), node, &o);
    else r = place(c, argand_plot_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
    if (data != stack) argand_heap_free(&c->scene->allocator, data);
    return r;
}

static const ArgandSceneField digit_cells_fields[] = {
    FLD("columns", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL), FLD("rows", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
    FLD("gap", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
    FLD("cell", ARGAND_SCENE_CALLBACK, 0, 0, 0, "digits-cell", NULL, "ArgandResult (*)(void *, char, uint32_t x, uint32_t y, ArgandDigitsCell *)."),
};
static const ArgandSceneField digits_fields[] = {
    PRP("value", ARGAND_SCENE_INTEGER, ARGAND_PROPERTY_VALUE, "Signed fixed-point value."),
    FLD("fractionalDigits", ARGAND_SCENE_INTEGER, B, 0, 18, NULL, NULL, NULL),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    PRP("foreground", ARGAND_SCENE_COLOR, ARGAND_PROPERTY_FOREGROUND, NULL),
    PRP("background", ARGAND_SCENE_COLOR, ARGAND_PROPERTY_BACKGROUND, NULL),
    FLD("face", ARGAND_SCENE_CHOICE, 0, 0, 0, "strokes segments blocks cells stage", NULL,
        "stage: the stage digit face (argand_stage_digit_face), a cells face of 4 x 5 cells whose segments run top, upper left, "
        "upper right, middle, lower left, lower right, bottom; it takes no cells field."),
    FLD("minimumDigits", ARGAND_SCENE_INTEGER, B, 0, 19, NULL, NULL, NULL),
    FLD("glyph", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, "Strokes face cell glyph."),
    FLD("stroke", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, "Segments face thickness in samples."),
    FLD("sampling", ARGAND_SCENE_CHOICE, 0, 0, 0, ARGAND_SAMPLING_NAMES, NULL, NULL),
    FLD("average", ARGAND_SCENE_CHOICE, 0, 0, 0, "linear srgb srgb-floor oklab oklch hsl last", NULL, NULL),
    FLD("ink", ARGAND_SCENE_CALLBACK, 0, 0, 0, "digits-ink", NULL, "A registered segment ink."),
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Nonempty replaces the value."),
    FLD("scale", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, "Strokes and blocks faces: cells per face cell."),
    FLD("lowGlyph", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, "Blocks face lower-half stroke."),
    FLD("highGlyph", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, "Blocks face upper-half stroke."),
    OBJ("cells", digit_cells_fields, "Cells face: a formula draws each face cell."),
    OBJ("reveal", reveal_fields, NULL), OBJ("ground", scene_ground_fields, NULL),
    FLD("cellRule", ARGAND_SCENE_CHOICE, 0, 0, 0, "mean block", NULL, NULL),
    OBJ("samplePaint", scene_sample_paint_fields, NULL),
};

static ArgandResult op_digits(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandDigitsOptions o;
    memset(&o, 0, sizeof o);
    o.value = argand_scene_integer(argand_scene_get(a, "value"));
    o.fractional_digits = (uint8_t)argand_scene_integer(argand_scene_get(a, "fractionalDigits"));
    o.ascii = argand_scene_bool(argand_scene_get(a, "ascii"));
    o.foreground = argand_scene_color(argand_scene_get(a, "foreground"));
    o.background = argand_scene_color(argand_scene_get(a, "background"));
    const bool stage_face = argand_scene_choice(argand_scene_get(a, "face")) == 4;
    o.face = stage_face ? ARGAND_DIGITS_CELLS : (ArgandDigitsFace)argand_scene_choice(argand_scene_get(a, "face"));
    o.minimum_digits = (uint8_t)argand_scene_integer(argand_scene_get(a, "minimumDigits"));
    o.glyph = argand_scene_glyph(argand_scene_get(a, "glyph"));
    o.stroke = (uint32_t)argand_scene_integer(argand_scene_get(a, "stroke"));
    o.sampling = argand_scene_glyph_style(argand_scene_get(a, "sampling"));
    o.average = (ArgandSampleAverage)argand_scene_choice(argand_scene_get(a, "average"));
    const ArgandSceneArg ink_arg = argand_scene_get(a, "ink");
    if (argand_scene_present(ink_arg)) {
        const ArgandSceneCallback *ink;
        void *instance;
        const ArgandResult r = argand_scene_context_instance(c, ink_arg, &ink, &instance);
        if (r) return r;
        o.ink = ink->ink;
        if (ink->make) o.ink.user = instance;
    }
    o.text = argand_scene_text(argand_scene_get(a, "text"));
    o.scale = (uint32_t)argand_scene_integer(argand_scene_get(a, "scale"));
    o.low_glyph = argand_scene_glyph(argand_scene_get(a, "lowGlyph"));
    o.high_glyph = argand_scene_glyph(argand_scene_get(a, "highGlyph"));
    const ArgandSceneArg cells = argand_scene_get(a, "cells");
    o.cells = (ArgandDigitsCellFace){.columns = (uint32_t)argand_scene_integer(argand_scene_member(cells, "columns")),
                                     .rows = (uint32_t)argand_scene_integer(argand_scene_member(cells, "rows")),
                                     .gap = (uint32_t)argand_scene_integer(argand_scene_member(cells, "gap")), .cell = NULL, .user = NULL};
    const ArgandSceneCallback *cell_cb;
    const ArgandSceneArg cell_arg = argand_scene_member(cells, "cell");
    if (argand_scene_present(cell_arg)) {
        const ArgandResult r = argand_scene_context_instance(c, cell_arg, &cell_cb, &o.cells.user);
        if (r) return r;
        o.cells.cell = (ArgandResult (*)(void *, char, uint32_t, uint32_t, ArgandDigitsCell *))cell_cb->function;
    }
    if (stage_face) {
        if (argand_scene_present(cells)) return argand_scene_context_fail(c, "cells", "The stage face takes no cells field");
        o.cells = argand_stage_digit_face();
    }
    const ArgandSceneArg reveal = argand_scene_get(a, "reveal");
    o.reveal = (ArgandPlotReveal){.start_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(reveal, "startUs")),
                                  .duration_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(reveal, "durationUs")),
                                  .easing = (ArgandEasing)argand_scene_choice(argand_scene_member(reveal, "easing")),
                                  .style = (ArgandPlotRevealStyle)argand_scene_choice(argand_scene_member(reveal, "style"))};
    o.ground = scene_ground_of(argand_scene_get(a, "ground"));
    o.cell_rule = (ArgandCellRule)argand_scene_choice(argand_scene_get(a, "cellRule"));
    const ArgandResult paint = scene_sample_paint_of(c, argand_scene_get(a, "samplePaint"), &o.sample_paint);
    if (paint) return paint;
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_digits_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return place(c, argand_digits_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

/* ---- notification and windows ---- */

static const ArgandSceneField action_fields[] = {
    FLD("id", ARGAND_SCENE_INTEGER, ARGAND_SCENE_REQUIRED | B, 1, 9007199254740991.0, NULL, NULL, NULL),
    FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    FLD("disabled", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
};
static const ArgandSceneField notification_fields[] = {
    FLD("notification", ARGAND_SCENE_INTEGER, ARGAND_SCENE_REQUIRED | B, 1, 9007199254740991.0, NULL, NULL, "Application identity."),
    FLD("title", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL), FLD("message", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    FLD("dismissLabel", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    {.name = "actions", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = action_fields, .field_count = 3, .min_items = 0, .max_items = 4294967295u, .property = 0},
    FLD("expiresAt", ARGAND_SCENE_INTEGER, B, 0, (double)SCENE_LAST_US, NULL, NULL, "Absolute tree time; zero is persistent."),
    FLD("lasts", ARGAND_SCENE_INTEGER, B, 0, (double)SCENE_LAST_US, NULL, NULL,
        "Microseconds the card lasts from when its fields are given; nonzero sets expiresAt."),
    FLD("columns", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
    FLD("messageRows", ARGAND_SCENE_INTEGER, B, 0, 2147483647.0, NULL, NULL, NULL),
    FLD("maxActions", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most actions it takes; zero or absent: 8."),
    OBJ("style", control_style_fields, NULL),
    FLD("dismissible", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("dismissOnAction", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
};

static ArgandResult op_notification(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandNotificationOptions o = argand_notification_options_default();
    const ArgandSceneArg list = argand_scene_get(a, "actions");
    const size_t n = argand_scene_items(list);
    o.max_actions = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxActions"));
    if (n > (o.max_actions ? o.max_actions : ARGAND_NOTIFICATION_MAX_ACTIONS)) {
        char past[120];
        snprintf(past, sizeof past, "%zu actions: at most %u (maxActions)", n, o.max_actions ? o.max_actions : (uint32_t)ARGAND_NOTIFICATION_MAX_ACTIONS);
        return argand_scene_context_fail(c, "actions", past);
    }
    ArgandNotificationAction *actions = NULL;
    if (n) {
        const ArgandResult kept = argand_scene_context_keep(c, n * sizeof *actions, (void **)&actions);
        if (kept) return kept;
    }
    for (size_t i = 0; i < n; i++) {
        const ArgandSceneArg e = argand_scene_item(list, i);
        actions[i] = (ArgandNotificationAction){.id = (uint64_t)argand_scene_integer(argand_scene_member(e, "id")),
                                                .label = argand_scene_text(argand_scene_member(e, "label")), .disabled = argand_scene_bool(argand_scene_member(e, "disabled"))};
    }
    o.id = (uint64_t)argand_scene_integer(argand_scene_get(a, "notification"));
    if (argand_scene_present(argand_scene_get(a, "title"))) o.title = argand_scene_text(argand_scene_get(a, "title"));
    if (argand_scene_present(argand_scene_get(a, "message"))) o.message = argand_scene_text(argand_scene_get(a, "message"));
    if (argand_scene_present(argand_scene_get(a, "dismissLabel"))) o.dismiss_label = argand_scene_text(argand_scene_get(a, "dismissLabel"));
    o.actions = n ? actions : NULL;
    o.action_count = n;
    if (argand_scene_present(argand_scene_get(a, "expiresAt"))) o.expires_at = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "expiresAt"));
    const ArgandTimeUs lasts = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "lasts"));
    if (lasts) {
        const ArgandTimeUs given = argand_scene_context_authored_time(c);
        o.expires_at = given > UINT64_MAX - lasts ? UINT64_MAX : given + lasts;
    }
    if (argand_scene_present(argand_scene_get(a, "columns"))) o.columns = (uint32_t)argand_scene_integer(argand_scene_get(a, "columns"));
    if (argand_scene_present(argand_scene_get(a, "messageRows"))) o.message_rows = (uint32_t)argand_scene_integer(argand_scene_get(a, "messageRows"));
    if (argand_scene_present(argand_scene_get(a, "style"))) o.style = control_style_of(argand_scene_get(a, "style"));
    if (argand_scene_present(argand_scene_get(a, "dismissible"))) o.dismissible = argand_scene_bool(argand_scene_get(a, "dismissible"));
    if (argand_scene_present(argand_scene_get(a, "dismissOnAction"))) o.dismiss_on_action = argand_scene_bool(argand_scene_get(a, "dismissOnAction"));
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_notification_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return place(c, argand_notification_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
}

static const ArgandSceneField workspace_fields[] = {
    OBJ("preferred", size_fields, NULL),
    FLD("maxWindows", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most windows it holds; zero or absent: 64."),
};

static ArgandResult op_workspace(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg preferred = argand_scene_get(a, "preferred");
    const ArgandCellSize size = {(uint32_t)argand_scene_integer(argand_scene_member(preferred, "columns")),
                                 (uint32_t)argand_scene_integer(argand_scene_member(preferred, "rows"))};
    const uint32_t most = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxWindows"));
    ArgandTree *tree = argand_scene_context_tree(c);
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) {
        const ArgandResult r = argand_window_workspace_set_max_windows(tree, node, most);
        if (r == ARGAND_RESULT_OUT_OF_RANGE) return argand_scene_context_fail(c, "maxWindows", "The workspace holds more windows than that");
        return r ? r : argand_window_workspace_set(tree, node, size);
    }
    ArgandNodeId out = {0};
    const ArgandResult r = argand_window_workspace_mount(tree, argand_scene_context_parent(c), mount_of(c, a, false), size, &out);
    return place(c, r ? r : argand_window_workspace_set_max_windows(tree, out, most), &out);
}

const ArgandSceneField rect_fields[] = {
    FLD("x", ARGAND_SCENE_INTEGER, B, -2147483647.0, 2147483647.0, NULL, NULL, NULL),
    FLD("y", ARGAND_SCENE_INTEGER, B, -2147483647.0, 2147483647.0, NULL, NULL, NULL),
    FLD("columns", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("rows", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
};
static const ArgandSceneField window_fields[] = {
    OBJ("floating", rect_fields, "Workspace-local rectangle."),
    FLD("mode", ARGAND_SCENE_CHOICE, 0, 0, 0, "normal minimized maximized", NULL, NULL),
    FLD("dock", ARGAND_SCENE_CHOICE, 0, 0, 0, "float left right top bottom", NULL, NULL),
    FLD("dockExtent", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
    OBJ("panel", panel_fields, "The window's frame, as a panel."),
    FLD("draggable", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("resizable", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
};

static ArgandResult op_window(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandWindowOptions o = argand_window_options_default();
    const ArgandSceneArg f = argand_scene_get(a, "floating");
    o.placement.floating = (ArgandCellRect){{(int32_t)argand_scene_integer(argand_scene_member(f, "x")), (int32_t)argand_scene_integer(argand_scene_member(f, "y"))},
                                            {(uint32_t)argand_scene_integer(argand_scene_member(f, "columns")),
                                             (uint32_t)argand_scene_integer(argand_scene_member(f, "rows"))}};
    o.placement.mode = (ArgandWindowMode)argand_scene_choice(argand_scene_get(a, "mode"));
    o.placement.dock = (ArgandWindowDock)argand_scene_choice(argand_scene_get(a, "dock"));
    o.placement.dock_extent = (uint32_t)argand_scene_integer(argand_scene_get(a, "dockExtent"));
    const ArgandSceneArg panel = argand_scene_get(a, "panel");
    if (argand_scene_present(panel)) {
        ArgandPanelOptions *p = &o.panel;
        memset(p, 0, sizeof *p);
        p->fill = argand_scene_color(argand_scene_member(panel, "fill"));
        p->padding = insets_of(argand_scene_member(panel, "padding"));
        p->framed = argand_scene_bool(argand_scene_member(panel, "framed"));
        p->ascii = argand_scene_bool(argand_scene_member(panel, "ascii"));
        p->border = style_of(argand_scene_member(panel, "border"));
        const ArgandSceneArg title = argand_scene_member(panel, "title");
        p->title.text = argand_scene_text(argand_scene_member(title, "text"));
        p->title.style = label_style_of(argand_scene_member(title, "style"), false);
        p->glyphs = border_of(argand_scene_member(panel, "glyphs"));
    }
    if (argand_scene_present(argand_scene_get(a, "draggable"))) o.draggable = argand_scene_bool(argand_scene_get(a, "draggable"));
    if (argand_scene_present(argand_scene_get(a, "resizable"))) o.resizable = argand_scene_bool(argand_scene_get(a, "resizable"));
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) {
        ArgandResult r = argand_window_set(argand_scene_context_tree(c), node, o.placement);
        if (!r) r = argand_window_set_behavior(argand_scene_context_tree(c), node, o.draggable, o.resizable);
        return r ? r : argand_window_set_panel(argand_scene_context_tree(c), node, &o.panel);
    }
    ArgandNodeId out;
    const ArgandResult r = argand_window_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out);
    if (r == ARGAND_RESULT_OUT_OF_RANGE) return argand_scene_context_fail(c, "parent", "The workspace holds its most windows (the workspace's maxWindows)");
    return place(c, r, &out);
}

/* ---- viewport, editor, caller content ---- */

static const ArgandSceneField viewport_fields[] = {
    FLD("scrollColumns", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("scrollRows", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    OBJ("requested", size_fields, "Scroll offset from the content origin."),
};

static ArgandResult op_viewport(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg requested = argand_scene_get(a, "requested");
    const ArgandViewportOptions o = {.scroll_columns = argand_scene_bool(argand_scene_get(a, "scrollColumns")), .scroll_rows = argand_scene_bool(argand_scene_get(a, "scrollRows")),
                                     .requested = {(uint32_t)argand_scene_integer(argand_scene_member(requested, "columns")),
                                  (uint32_t)argand_scene_integer(argand_scene_member(requested, "rows"))}};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_viewport_set(argand_scene_context_tree(c), node, o);
    ArgandNodeId out;
    return place(c, argand_viewport_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), o, &out), &out);
}

static const ArgandSceneField editor_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Initial document, used when the element is created."),
    FLD("lines", ARGAND_SCENE_CHOICE, 0, 0, 0, "multiline single-line", NULL, NULL),
    FLD("readOnly", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("wrap", ARGAND_SCENE_CHOICE, 0, 0, 0, "none word cluster", NULL, NULL),
    FLD("followCaret", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "true", NULL),
    FLD("showCaret", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "true", NULL),
    FLD("submitOnEnter", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("scrollKeys", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    OBJ("style", control_style_fields, NULL),
    LST("keys", scene_binding_fields, 0, 4096, "Editor key bindings. Absent selects the conventional map (argand_editor_stock_keys); an empty list enables none."),
};

static void editor_release(void *memory)
{
    argand_editor_destroy(*(ArgandEditor **)memory);
}

/* The element owns its editor: the document survives later realizations. */
static ArgandResult op_editor(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandEditor **editor;
    ArgandResult r = argand_scene_context_memory(c, sizeof *editor, editor_release, (void **)&editor);
    if (r) return r;
    if (!*editor) {
        const ArgandEditorOptions options = {.lines = (ArgandEditorLineMode)argand_scene_choice(argand_scene_get(a, "lines")),
                                             .read_only = argand_scene_bool(argand_scene_get(a, "readOnly"))};
        if ((r = argand_editor_create(argand_allocator_arg(&c->scene->allocator), argand_scene_text(argand_scene_get(a, "text")), &options, editor)))
            return argand_scene_context_fail(c, "text", "Editor rejected its document");
        if (argand_editor_set_undo_limit(*editor, ARGAND_SCENE_UNDO_RECORDS))
            return argand_scene_context_fail(c, "text", "Editor could not keep an undo history");
    }
    const ArgandControlStyle style = control_style_of(argand_scene_get(a, "style"));
    const ArgandEditorKeyMap *keys;
    if ((r = scene_keys_of(c, argand_scene_get(a, "keys"), &keys))) return r;
    const ArgandEditorViewOptions o = {.editor = *editor, .keys = keys, .style = &style, .wrap = (ArgandWrapMode)argand_scene_choice(argand_scene_get(a, "wrap")),
                                       .follow_caret = argand_scene_bool(argand_scene_get(a, "followCaret")), .show_caret = argand_scene_bool(argand_scene_get(a, "showCaret")),
                                       .submit_on_enter = argand_scene_bool(argand_scene_get(a, "submitOnEnter")), .scroll_keys = argand_scene_bool(argand_scene_get(a, "scrollKeys"))};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_editor_view_configure(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out = {0};
    return place(c, argand_editor_view_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
}

/* The edited document and its selection are live state. Undo history is
 * not kept: a restored editor starts a fresh history. */
static ArgandResult save_editor(ArgandSceneContext *c, ArgandJsonWriter *w, void *user)
{
    (void)user;
    ArgandEditor **editor;
    ArgandResult r = argand_scene_context_memory(c, sizeof *editor, editor_release, (void **)&editor);
    if (r || !*editor) return r ? r : ARGAND_RESULT_WRONG_PHASE;
    const ArgandEditorSelection sel = argand_editor_selection(*editor);
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "text");
    argand_json_write_string(w, argand_text_bytes(argand_editor_text(*editor)));
    argand_json_write_key(w, "anchor");
    argand_json_write_begin(w, '[');
    argand_json_write_integer(w, (int64_t)sel.anchor.offset);
    argand_json_write_integer(w, sel.anchor.affinity);
    argand_json_write_end(w);
    argand_json_write_key(w, "active");
    argand_json_write_begin(w, '[');
    argand_json_write_integer(w, (int64_t)sel.active.offset);
    argand_json_write_integer(w, sel.active.affinity);
    argand_json_write_end(w);
    return argand_json_write_end(w);
}

static bool caret_of(const ArgandJson *j, uint32_t at, ArgandCaret *out)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (!t || t->type != ARGAND_JSON_ARRAY || t->count != 2) return false;
    const ArgandJsonToken *o = argand_json_token(j, at + 1), *f = argand_json_token(j, o->next);
    if (o->type != ARGAND_JSON_NUMBER || f->type != ARGAND_JSON_NUMBER || o->number < 0 || o->number > 1e15 ||
        o->number != (double)(size_t)o->number || (f->number != 0 && f->number != 1)) return false;
    *out = (ArgandCaret){.offset = (size_t)o->number, .affinity = f->number ? ARGAND_CARET_TRAILING : ARGAND_CARET_LEADING};
    return true;
}

static ArgandResult load_editor(ArgandSceneContext *c, const ArgandJson *j, uint32_t token, void *user)
{
    (void)user;
    ArgandEditor **editor;
    ArgandResult r = argand_scene_context_memory(c, sizeof *editor, editor_release, (void **)&editor);
    if (r || !*editor) return r ? r : ARGAND_RESULT_WRONG_PHASE;
    const uint32_t text = argand_json_field(j, token, "text");
    ArgandEditorSelection sel;
    if (!argand_json_token(j, text) || argand_json_token(j, text)->type != ARGAND_JSON_STRING ||
        !caret_of(j, argand_json_field(j, token, "anchor"), &sel.anchor) || !caret_of(j, argand_json_field(j, token, "active"), &sel.active))
        return argand_scene_context_fail(c, NULL, "Invalid editor state");
    const ArgandJsonToken *t = argand_json_token(j, text);
    char *bytes = (char *)malloc(t->end - t->start + 1);
    size_t n = 0;
    if (!bytes || argand_json_string(j, text, bytes, t->end - t->start + 1, &n)) { free(bytes); return ARGAND_RESULT_ALLOCATION_FAILED; }
    const ArgandByteView now = argand_text_bytes(argand_editor_text(*editor));
    r = argand_editor_replace(*editor, (ArgandByteSpan){0, now.count}, (ArgandByteView){bytes, n}, sel);
    free(bytes);
    if (!r) r = argand_scene_forget_undo(*editor);
    if (!r) r = argand_tree_invalidate(argand_scene_context_tree(c), argand_scene_context_node(c), ARGAND_INVALIDATE_LAYOUT);
    return r ? argand_scene_context_fail(c, NULL, "Editor rejected its saved state") : r;
}

/* Caller-drawn content: a registered FUNCTION callback with signature
 * "panel-content" is an ArgandPanelContentProvider *(*)(void *user, const char
 * *element) that returns a provider record the scene copies. */
static const ArgandSceneField content_fields[] = {
    FLD("provider", ARGAND_SCENE_CALLBACK, ARGAND_SCENE_REQUIRED, 0, 0, "panel-content", NULL,
        "A registered panel-content function returning the provider."),
};
typedef const ArgandPanelContentProvider *(*ContentFactory)(void *user, const char *element);

static ArgandResult op_content(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneCallback *cb = argand_scene_context_callback(c, argand_scene_get(a, "provider"));
    if (!cb || cb->kind != ARGAND_SCENE_CALLBACK_FUNCTION) return argand_scene_context_fail(c, "provider", "Unknown provider");
    const ArgandPanelContentProvider *provider = ((ContentFactory)cb->function)(cb->user, argand_scene_context_element(c));
    if (!provider) return argand_scene_context_fail(c, "provider", "Provider factory returned nothing");
    const ArgandNodeId node = argand_scene_context_node(c);
    /* A provider of another shape is a genuinely different node. */
    if (node.tree && !argand_panel_content_set(argand_scene_context_tree(c), node, provider)) return ARGAND_RESULT_OK;
    ArgandResult r = replace(c);
    ArgandNodeId out = {0};
    if (!r) r = argand_panel_content_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), provider, &out);
    return place(c, r, &out);
}


#define EL(name_, help_, fields_, apply_, realizes_) \
    {.name = name_, .help = help_, .kind = ARGAND_SCENE_OP_ELEMENT, .fields = fields_, .field_count = COUNT(fields_), .check = NULL, .apply = apply_, .user = NULL, .flags = 0, .realizes = realizes_, .save = NULL, .load = NULL, .collect = NULL}

ArgandResult scene_register_components(ArgandScene *scene)
{
    const ArgandSceneOp ops[] = {
        EL("panel", "A fill, optional frame and title around at most one child.", panel_fields, op_panel,
           "argand_panel_mount argand_panel_set"),
        EL("label", "Text.", label_fields, op_label, "argand_label_mount argand_label_set"),
        EL("rule", "A line of glyphs, optionally a travelling pattern.", rule_fields, op_rule, "argand_rule_mount argand_rule_set"),
        EL("box", "A row, column or stack layout of children.", box_fields, op_box, "argand_box_layout_mount argand_box_layout_set"),
        EL("button", "A pressable label.", button_fields, op_button, "argand_button_mount argand_button_configure"),
        EL("item", "A selectable label.", item_op_fields, op_item, "argand_item_mount argand_item_configure argand_item_set"),
        EL("checkbox", "A checkable label.", checkbox_fields, op_checkbox, "argand_checkbox_mount argand_checkbox_configure argand_checkbox_set"),
        EL("choice", "A list, radio group or select.", choice_fields, op_choice, "argand_choice_mount argand_choice_configure"),
        EL("menu", "A bar of names over its children, with dropdowns, menus in menus and a menu at the pointer.", menu_fields, op_menu,
           "argand_menu_mount argand_menu_configure"),
        EL("tabs", "A row of names over its children, showing the child that belongs to the selected name.", tabs_fields, op_tabs,
           "argand_tabs_mount argand_tabs_configure"),
        EL("slider", "One value, or a range between two, dragged, stepped or typed.", slider_fields, op_slider,
           "argand_slider_mount argand_slider_configure"),
        EL("split", "Parts side by side or stacked, with edges that drag, step and go back on a double press.", split_fields, op_split,
           "argand_split_mount argand_split_configure"),
        EL("tooltip", "Over a part of a screen: the tips of the elements in it, shown when the pointer rests on one.", tooltip_fields,
           op_tooltip, "argand_tooltips_mount argand_tooltips_configure argand_tooltip_set"),
        EL("accordion", "Titles on rows of their own, each opening its section's body, the child in the same place, below it.",
           accordion_fields, op_accordion, "argand_accordion_mount argand_accordion_configure"),
        EL("breadcrumb", "A path along the top row over its children, the parts that do not fit folded into an ellipsis that lists them.",
           breadcrumb_fields, op_breadcrumb, "argand_breadcrumb_mount argand_breadcrumb_configure"),
        EL("pages", "Page numbers along one row, the first and the last kept and an ellipsis for the pages left out when they do not fit.",
           pages_fields, op_pages, "argand_pages_mount argand_pages_configure argand_pages_get"),
        EL("toasts", "Notification cards stacked in a corner over its children, the newest nearest the corner; its notification children are the cards.",
           toasts_fields, op_toasts, "argand_toasts_mount argand_toasts_configure"),
        EL("palette-command", "Everything a program can do, found by typing: a query over a menu's items, the best matches first; choosing one is menu-chosen.",
           palette_command_fields, op_palette_command,
           "argand_palette_command_mount argand_palette_command_configure argand_palette_command_set_query"),
        EL("cursor", "A blinking caret cell.", cursor_fields, op_cursor, "argand_cursor_mount argand_cursor_set"),
        EL("wait", "A spinner.", wait_fields, op_wait, "argand_wait_mount argand_wait_set"),
        EL("progress", "A bar filled to value of maximum.", progress_fields, op_progress, "argand_progress_mount argand_progress_set"),
        EL("scrollbar", "A scroll position indicator.", scrollbar_fields, op_scrollbar, "argand_scrollbar_mount argand_scrollbar_set"),
        EL("color-reduction", "Reduces every frame to a 16-colour, 256-colour or given palette while it exists; takes no cells.",
           color_reduction_fields, op_color_reduction, "argand_color_reduction_mount argand_color_reduction_set"),
        EL("plot", "Bars, pie, donut, scatter, line or edges on a sampled grid.", plot_fields, op_plot, "argand_plot_mount argand_plot_set"),
        EL("digits", "A large fixed-point number.", digits_fields, op_digits, "argand_digits_mount argand_digits_set"),
        EL("notification", "A card with title, message and actions.", notification_fields, op_notification,
           "argand_notification_mount argand_notification_set"),
        EL("workspace", "A container of windows.", workspace_fields, op_workspace, "argand_window_workspace_mount argand_window_workspace_set"),
        EL("window", "A movable, dockable framed window inside a workspace.", window_fields, op_window,
           "argand_window_mount argand_window_set argand_window_set_panel argand_window_set_behavior"),
        EL("viewport", "A clipped, scrollable view of one child.", viewport_fields, op_viewport, "argand_viewport_mount argand_viewport_set"),
        {.name = "editor", .help = "An editable text document and its view; the element owns the document, which snapshots keep.",
         .kind = ARGAND_SCENE_OP_ELEMENT, .fields = editor_fields, .field_count = COUNT(editor_fields), .check = NULL, .apply = op_editor, .user = NULL, .flags = 0,
         .realizes = "argand_editor_create argand_editor_view_mount argand_editor_view_configure", .save = save_editor, .load = load_editor, .collect = NULL},
        EL("content", "Caller-drawn content from a registered provider.", content_fields, op_content, "argand_panel_content_mount argand_panel_content_set"),
    };
    for (size_t i = 0; i < COUNT(ops); i++) {
        const ArgandResult r = argand_scene_register(scene, &ops[i]);
        if (r) return r;
    }
    return ARGAND_RESULT_OK;
}
