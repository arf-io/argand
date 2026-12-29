#include "scene_fields.h"
#include "canvas_internal.h"
#include "controls_internal.h"
#include "glass_internal.h"
#include "links_internal.h"

#include <argand/color_reduction.h>
#include <argand/menu.h>
#include <argand/slider.h>
#include <argand/split.h>
#include <argand/tooltip.h>
#include <argand/tabs.h>
#include <argand/accordion.h>
#include <argand/code.h>
#include <argand/markdown.h>
#include <argand/breadcrumb.h>
#include <argand/pages.h>
#include <argand/toasts.h>
#include <argand/form.h>
#include <argand/diff_view.h>
#include <argand/lanes.h>
#include <argand/palette_command.h>
#include <argand/notification.h>
#include <argand/stage_look.h>
#include <argand/table.h>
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
    FLD("wrap", ARGAND_SCENE_CHOICE, 0, 0, 0, "none word cluster group", NULL, NULL),
    FLD("align", ARGAND_SCENE_CHOICE, 0, 0, 0, "start center end", NULL, NULL),
    FLD("direction", ARGAND_SCENE_CHOICE, 0, 0, 0, "auto ltr rtl", NULL, NULL),
    FLD("tabStop", ARGAND_SCENE_INTEGER, B, 1, 256, NULL, "4", NULL),
    FLD("ellipsis", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, INK("text"), NULL),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
};
const ArgandSceneField letters_fields[] = { LETTERS_FIELDS };
const ArgandSceneField title_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL), OBJ_INK("style", label_style_fields, "{}", NULL),
    LINK_FIELD,
    LETTERS_FIELDS,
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

ArgandResult scene_link_of(ArgandSceneContext *c, const char *field, ArgandSceneArg address, ArgandByteView *out)
{
    *out = argand_scene_text(address);
    return !out->count || argand_link_valid(*out) ? ARGAND_RESULT_OK :
        argand_scene_context_fail(c, field, "An address is printable ASCII without spaces; write others in percent form");
}

uint32_t scene_letters_of(const ArgandSceneArgs *a)
{
    return (argand_scene_bool(argand_scene_get(a, "bold")) ? ARGAND_LETTERS_BOLD : 0u) | (argand_scene_bool(argand_scene_get(a, "italic")) ? ARGAND_LETTERS_ITALIC : 0u) |
           (argand_scene_bool(argand_scene_get(a, "underline")) ? ARGAND_LETTERS_UNDERLINE : 0u) | (argand_scene_bool(argand_scene_get(a, "strike")) ? ARGAND_LETTERS_STRIKE : 0u);
}

uint32_t scene_letters_in(ArgandSceneArg o)
{
    return (argand_scene_bool(argand_scene_member(o, "bold")) ? ARGAND_LETTERS_BOLD : 0u) | (argand_scene_bool(argand_scene_member(o, "italic")) ? ARGAND_LETTERS_ITALIC : 0u) |
           (argand_scene_bool(argand_scene_member(o, "underline")) ? ARGAND_LETTERS_UNDERLINE : 0u) | (argand_scene_bool(argand_scene_member(o, "strike")) ? ARGAND_LETTERS_STRIKE : 0u);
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
ArgandResult scene_place(ArgandSceneContext *c, ArgandResult mounted, const ArgandNodeId *node)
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
    OBJ_INK("border", style_fields, "{\"foreground\": \"$line\"}", "Frame colors."),
    OBJ("title", title_fields, "Label drawn on the top stroke."),
    OBJ("glyphs", border_fields, "Frame strokes."),
};

static ArgandResult panel_options(ArgandSceneContext *c, const ArgandSceneArgs *a, ArgandPanelOptions *p)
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
    p->title.letters = scene_letters_in(title);
    return scene_link_of(c, "title", argand_scene_member(title, "link"), &p->title.link);
}

static ArgandResult op_panel(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandPanelOptions p;
    const ArgandResult read = panel_options(c, a, &p);
    if (read) return read;
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_panel_set(argand_scene_context_tree(c), node, &p);
    ArgandNodeId out;
    return scene_place(c, argand_panel_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &p, &out), &out);
}

/* What a panel has, and its glass. A field that a document leaves out is the default for new work: a tint that lies on the picture
 * inside the cells, in oklab. */
static const ArgandSceneField refraction_fields[] = {
    FLD("x", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "Columns to the right."), FLD("y", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "Rows down."),
};
static const ArgandSceneField glass_panel_fields[] = {
    FLD("tint", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "The color of the glass; its alpha is how strong it is."),
    FLD("frost", ARGAND_SCENE_NUMBER, B, 0, ARGAND_GLASS_FROST_MAX, NULL, NULL, "How far what lies beneath is blurred, in columns. Frosted, letters are no longer to be read."),
    OBJ("refraction", refraction_fields, "How far the glass moves what is seen through it, in cells and parts of one. By whole cells letters stay letters."),
    OBJ("composite", scene_composite_fields, "How the tint lies over what is beneath. Left out: the method subcell, in oklab, or oklch where hue names a direction, with reduce-chroma. The method channels keeps every character as it is. The glyphs draw the frost too."),
    FLD("fill", ARGAND_SCENE_COLOR, ARGAND_SCENE_NULLABLE, 0, 0, NULL, NULL, "Laid over the glass, as a panel has it. Seldom needed beside a tint."),
    OBJ("padding", insets_fields, "Cells between the frame and the child."),
    FLD("framed", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Draw a frame."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "ASCII frame strokes."),
    OBJ_INK("border", style_fields, "{\"foreground\": \"$line\"}", "Frame colors."),
    OBJ("title", title_fields, "Label drawn on the top stroke."),
    OBJ("glyphs", border_fields, "Frame strokes."),
};

static ArgandResult op_glass_panel(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandGlassPanelOptions p = {0};
    const ArgandResult read = panel_options(c, a, &p.panel);
    if (read) return read;
    const ArgandSceneArg moved = argand_scene_get(a, "refraction"), over = argand_scene_get(a, "composite");
    p.glass = (ArgandGlass){.tint = argand_scene_color(argand_scene_get(a, "tint")), .frost = argand_scene_number(argand_scene_get(a, "frost")),
                            .refraction = {argand_scene_number(argand_scene_member(moved, "x")), argand_scene_number(argand_scene_member(moved, "y"))}};
    if (argand_scene_present(over)) {
        p.glass.composite = scene_composite_of(over);
        if (!argand_scene_present(argand_scene_member(over, "method"))) p.glass.composite.method = ARGAND_COMPOSITE_METHOD_SUBCELL;
        if (!argand_scene_present(argand_scene_member(over, "space"))) p.glass.composite.space = ARGAND_COLOR_DEFAULT;
        if (!argand_scene_present(argand_scene_member(over, "gamut"))) p.glass.composite.gamut = ARGAND_GAMUT_DEFAULT;
        p.glass.as_given = true;
    }
    if (!argand_glass_valid(&p.glass)) {
        ArgandGlass plain = p.glass;
        plain.composite = (ArgandCompositeOptions){0};
        return argand_glass_valid(&plain) ? argand_scene_context_fail(c, "composite", "The glyphs do not go together, or the method is not subcell")
                                          : argand_scene_context_fail(c, "refraction", "A refraction is a number of cells that a screen could have");
    }
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_glass_panel_set(argand_scene_context_tree(c), node, &p);
    ArgandNodeId out;
    return scene_place(c, argand_glass_panel_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &p, &out), &out);
}

static const ArgandSceneField label_fields[] = {
    PRP("text", ARGAND_SCENE_STRING, ARGAND_PROPERTY_TEXT, "UTF-8 text."),
    OBJ("width", width_fields, NULL),
    FLD("wrap", ARGAND_SCENE_CHOICE, 0, 0, 0, "none word cluster group", NULL, NULL),
    FLD("align", ARGAND_SCENE_CHOICE, 0, 0, 0, "start center end", NULL, NULL),
    FLD("direction", ARGAND_SCENE_CHOICE, 0, 0, 0, "auto ltr rtl", NULL, NULL),
    FLD("tabStop", ARGAND_SCENE_INTEGER, B, 1, 256, NULL, "4", NULL),
    FLD("ellipsis", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    PRP_INK("foreground", INK("text"), ARGAND_PROPERTY_FOREGROUND, NULL),
    PRP("background", ARGAND_SCENE_COLOR, ARGAND_PROPERTY_BACKGROUND, NULL),
    LINK_FIELD,
    LETTERS_FIELDS,
    FLD("keys", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The text is a line of key hints, \"n next   esc back\": each can be clicked, tapped or reached with Tab, and presses its key."),
};

static ArgandResult op_label(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandLabelOptions l = {.text = argand_scene_text(argand_scene_get(a, "text")), .style = label_style_of(argand_scene_get(a, "text"), true),
                            .letters = scene_letters_of(a), .keys = argand_scene_bool(argand_scene_get(a, "keys"))};
    const ArgandResult read = scene_link_of(c, "link", argand_scene_get(a, "link"), &l.link);
    if (read) return read;
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) {
        /* Hints are pressed: they take the pointer and Tab, and a label that has none any more lets them go. */
        ArgandTree *tree = argand_scene_context_tree(c);
        const ArgandMountOptions wanted = mount_of(c, a, l.keys);
        ArgandMountOptions now;
        ArgandResult result = argand_tree_mount_options(tree, node, &now);
        if (!result && (now.focusable != wanted.focusable || now.hit_testable != wanted.hit_testable)) result = argand_tree_set_mount_options(tree, node, wanted);
        return result ? result : argand_label_set(tree, node, &l);
    }
    ArgandNodeId out;
    return scene_place(c, argand_label_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, l.keys), &l, &out), &out);
}

static const ArgandSceneField rule_fields[] = {
    FLD("vertical", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, INK("faint"), NULL),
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
    return scene_place(c, argand_rule_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), r, &out), &out);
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
    return scene_place(c, argand_box_layout_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &b, &out), &out);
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
    return scene_place(c, r, &out);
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
    return scene_place(c, argand_item_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), label, &style,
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
    return scene_place(c, argand_checkbox_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), label,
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
    int64_t selected = argand_scene_integer(argand_scene_get(a, "selected"));
    /* What a person chose goes with its entry; an entry the document names has to be there. */
    if (scene_moved(c, ARGAND_PROPERTY_SELECTED) && selected >= 0 && ((size_t)selected >= n || entries[selected].disabled)) selected = -1;
    const ArgandChoiceOptions o = {.kind = (ArgandChoiceKind)argand_scene_choice(argand_scene_get(a, "kind")), .entries = n ? entries : NULL, .count = n,
                                   .selected = selected < 0 ? ARGAND_CHOICE_NONE : (size_t)selected,
                                   .visible_rows = (uint32_t)argand_scene_integer(argand_scene_get(a, "visibleRows")), .style = &style};
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandNodeId out = node;
    const ArgandResult r = node.tree ? argand_choice_configure(argand_scene_context_tree(c), node, &o) :
        scene_place(c, argand_choice_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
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
        scene_place(c, argand_menu_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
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
        scene_place(c, argand_palette_command_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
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
        scene_place(c, argand_tabs_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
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
            scene_place(c, argand_accordion_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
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
        scene_place(c, argand_breadcrumb_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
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
    return scene_place(c, argand_pages_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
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
    return scene_place(c, argand_toasts_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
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
    return scene_place(c, argand_slider_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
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
            scene_place(c, argand_split_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount, &o, &out), &out);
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
    return scene_place(c, argand_tooltips_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount, &o, &out), &out);
}

static const ArgandSceneField table_column_fields[] = {
    FLD("title", ARGAND_SCENE_STRING, R, 0, 0, NULL, NULL, "Text in the pinned header."),
    FLD("width", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Width in cells. Zero shares the room left over."),
    FLD("unsortable", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Keep this header out of sorting."),
    FLD("align", ARGAND_SCENE_CHOICE, 0, 0, 0, "start center end", NULL, "Where the title and the cells sit. Numbers go at the end."),
    FLD("decimals", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Cells kept after the decimal point, so that points stand under one another. Needs align end."),
    FLD("numeric", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Sort by the numbers in the cells: 9 before 10. Cells without one come last."),
    FLD("kind", ARGAND_SCENE_CHOICE, 0, 0, 0, "text number time bar sparkline state", NULL, "What the cells hold: a number stands at the end and sorts by value, a time is a count of seconds shown as 3:07 or 2:14:09, a bar is a number from minimum to maximum, a sparkline is numbers with spaces between, a state is one of the table's states."),
    FLD("minimum", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "What an empty bar or the lowest column of a sparkline stands for."),
    FLD("maximum", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "What a full bar or the highest column stands for. With both left out a bar goes from 0 to 1, and a sparkline over its own numbers."),
    FLD("ink", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Color of its cells, unless a cell has its own. Leave it out for the row's."),
    FLD("least", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Fewest cells of a column that shares the room left over."),
    FLD("hide", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "When the columns do not fit, the one with the greatest number goes first. Zero always stays."),
};
static const ArgandSceneField table_state_fields[] = {
    FLD("name", ARGAND_SCENE_STRING, R, 0, 0, NULL, NULL, "What the cell says."),
    FLD("mark", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "One glyph before the name. It stands alone where there is no room for both."),
    FLD("ink", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Color of both. Leave it out for the column's."),
};
static const ArgandSceneField table_row_fields[] = {
    {.name="cells", .type=ARGAND_SCENE_STRING, .flags=ARGAND_SCENE_LIST | R, .max_items=UINT32_MAX,
     .help="One text value per column."},
    {.name="links", .type=ARGAND_SCENE_STRING, .flags=ARGAND_SCENE_LIST, .max_items=UINT32_MAX,
     .help="Where each cell leads, one address per column, empty for nowhere. Leave it out for a row without links."},
};
static const ArgandSceneField table_sort_fields[] = {
    FLD("order", ARGAND_SCENE_CHOICE, 0, 0, 0, "unsorted ascending descending", NULL, "Order of the rows."),
    FLD("column", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Zero-based column to sort on."),
};
static const ArgandSceneField table_style_fields[] = {
    OBJ("header", style_fields, "Colors of the pinned row."),
    OBJ("normal", style_fields, "Colors of ordinary rows."),
    OBJ("selected", style_fields, "Colors of the selected row."),
    OBJ("width", width_fields, "How wide ambiguous characters and emoji are."),
};
static const ArgandSceneField table_fields[] = {
    LST("columns", table_column_fields, 1, UINT32_MAX, "Columns in display order."),
    LST("rows", table_row_fields, 0, UINT32_MAX, "All rows, or the currently supplied page when rowCount is set."),
    FLD("rowCount", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Total virtual rows. Omit it for a literal table."),
    FLD("pageStart", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Display index of the first supplied row."),
    CBK("readRow", "table-row", 0, "Registered table-row callback. Requires rowCount and takes the place of rows."),
    CBK("readLinks", "table-row", 0, "Registered table-row callback, called after readRow for the same row and with readRow's own data: where each cell leads, empty for nowhere. Requires readRow."),
    RES("source", "rows", 0, "The rows, from a rows resource. Takes the place of rows, rowCount and the callbacks."),
    FLD("follow", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "With source: when the last row is in view and rows are added, so are they."),
    {.name="selected", .type=ARGAND_SCENE_INTEGER, .flags=B, .minimum=-1, .maximum=UINT32_MAX - 1,
     .help="Selected display row, or -1 for none.", .property=ARGAND_PROPERTY_SELECTED},
    {.name="offset", .type=ARGAND_SCENE_INTEGER, .flags=B, .maximum=UINT32_MAX,
     .help="Requested first row.", .property=ARGAND_PROPERTY_OFFSET},
    OBJ("sort", table_sort_fields, "Initial or requested sort order."),
    OBJ("style", table_style_fields, "Colors and character widths."),
    FLD("preferredRows", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Preferred body height. Zero requests 12 rows."),
    FLD("maxColumns", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Column limit. Zero allows 64 columns."),
    FLD("maxLoadedRows", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Resident row limit. Zero allows 65536 rows."),
    FLD("maxCellBytes", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "UTF-8 bytes per title or cell. Zero allows 1024 bytes."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Mark the sorted heading with ^ and v rather than triangles, and the position with |."),
    FLD("position", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Show at the right edge which part of the rows is in view."),
    FLD("linkForeground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Text of a cell that leads somewhere, outside the selected row. Leave it out for the row's own."),
    OBJ("header", letters_fields, "How the titles' letters look: bold, italic, underline and strike, each true or false."),
    LST("states", table_state_fields, 0, 256, "What the cells of a state column can say, in the order they sort."),
    FLD("selectCells", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Select one cell of a row. Left and Right go to the next column."),
    FLD("selectedColumn", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX - 1, NULL, NULL, "With selectCells: the column of the selected cell."),
    FLD("sideways", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Columns that do not fit keep their width and scroll, with Left, Right and a sideways wheel."),
    FLD("columnOffset", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX - 1, NULL, NULL, "With sideways: how many columns are scrolled off."),
    FLD("pinned", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "With sideways: so many of the first columns stay where they are."),
    FLD("resizable", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Drag the end of a heading to change the width of its column. With selectCells, Shift+Left and Shift+Right do it too."),
    FLD("bare", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "No headings. One column, a source and follow make a list or a log."),
};

static ArgandResult op_table(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg columns = argand_scene_get(a, "columns"), rows = argand_scene_get(a, "rows");
    const ArgandSceneArg row_count = argand_scene_get(a, "rowCount"), callback = argand_scene_get(a, "readRow");
    const ArgandSceneArg leads = argand_scene_get(a, "readLinks");
    const size_t nc = argand_scene_items(columns), nr = argand_scene_items(rows);
    const uint32_t max_columns = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxColumns"));
    const uint32_t max_rows = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxLoadedRows"));
    if (!nc || nc > (max_columns ? max_columns : 64) || nc > SIZE_MAX / sizeof(ArgandTableColumn))
        return argand_scene_context_fail(c, "columns", "Column count outside the table's limit");
    if (nr > (max_rows ? max_rows : 65536) || nr > SIZE_MAX / sizeof(ArgandByteView) / nc)
        return argand_scene_context_fail(c, "rows", "Loaded row count outside the table's limit");
    const ArgandSceneArg named = argand_scene_get(a, "source");
    if (argand_scene_present(named) && (nr || argand_scene_present(row_count) || argand_scene_present(callback)))
        return argand_scene_context_fail(c, "source", "It has the rows: leave out rows, rowCount and readRow");
    if (argand_scene_bool(argand_scene_get(a, "follow")) && !argand_scene_present(named))
        return argand_scene_context_fail(c, "follow", "Only a source grows");
    const bool provider = argand_scene_present(callback), virtual_rows = argand_scene_present(row_count);
    if (provider && (!virtual_rows || nr)) return argand_scene_context_fail(c, "readRow", "Supply rowCount and leave rows empty");
    if (argand_scene_present(leads) && !provider) return argand_scene_context_fail(c, "readLinks", "It reads the links of what readRow reads: name that too");
    ArgandTableColumn *specs;
    ArgandResult r = argand_scene_context_keep(c, nc * sizeof(*specs), (void **)&specs);
    if (r) return r;
    for (size_t i = 0; i < nc; ++i) {
        const ArgandSceneArg column = argand_scene_item(columns, i);
        specs[i] = (ArgandTableColumn){
            .title=argand_scene_text(argand_scene_member(column, "title")),
            .columns=(uint32_t)argand_scene_integer(argand_scene_member(column, "width")),
            .unsortable=argand_scene_bool(argand_scene_member(column, "unsortable")),
            .align=(ArgandAlign)argand_scene_choice(argand_scene_member(column, "align")),
            .decimals=(uint32_t)argand_scene_integer(argand_scene_member(column, "decimals")),
            .numeric=argand_scene_bool(argand_scene_member(column, "numeric")),
            .kind=(ArgandTableKind)argand_scene_choice(argand_scene_member(column, "kind")),
            .minimum=argand_scene_number(argand_scene_member(column, "minimum")),
            .maximum=argand_scene_number(argand_scene_member(column, "maximum")),
            .ink=argand_scene_color(argand_scene_member(column, "ink")),
            .least=(uint32_t)argand_scene_integer(argand_scene_member(column, "least")),
            .hide=(uint32_t)argand_scene_integer(argand_scene_member(column, "hide"))};
        if (specs[i].minimum > specs[i].maximum) return argand_scene_context_fail(c, "columns", "minimum is more than maximum");
        if (specs[i].kind == ARGAND_TABLE_KIND_STATE && !argand_scene_items(argand_scene_get(a, "states")))
            return argand_scene_context_fail(c, "states", "A state column needs to know what its cells can say");
        if (specs[i].decimals && specs[i].align != ARGAND_ALIGN_END)
            return argand_scene_context_fail(c, "columns", "decimals needs align end");
    }
    ArgandByteView *cells = NULL;
    if (nr && (r = argand_scene_context_keep(c, nr * nc * sizeof(*cells), (void **)&cells))) return r;
    ArgandByteView *links = NULL;
    for (size_t i = 0; i < nr; ++i) {
        const ArgandSceneArg to = argand_scene_member(argand_scene_item(rows, i), "links");
        if (!argand_scene_items(to)) continue;
        if (argand_scene_items(to) != nc) return argand_scene_context_fail(c, "rows", "A row's links are one address per column, empty for nowhere");
        if (!links) {
            if ((r = argand_scene_context_keep(c, nr * nc * sizeof(*links), (void **)&links))) return r;
            memset(links, 0, nr * nc * sizeof(*links));
        }
        for (size_t k = 0; k < nc; ++k)
            if ((r = scene_link_of(c, "rows", argand_scene_item(to, k), &links[i * nc + k]))) return r;
    }
    for (size_t i = 0; i < nr; ++i) {
        const ArgandSceneArg row = argand_scene_member(argand_scene_item(rows, i), "cells");
        if (argand_scene_items(row) != nc) return argand_scene_context_fail(c, "rows", "Every row needs one cell per column");
        for (size_t k = 0; k < nc; ++k) cells[i * nc + k] = argand_scene_text(argand_scene_item(row, k));
    }
    ArgandTree *tree = argand_scene_context_tree(c);
    const ArgandNodeId node = argand_scene_context_node(c);
    const ArgandSceneArg selected = argand_scene_get(a, "selected"), offset = argand_scene_get(a, "offset");
    const ArgandSceneArg order = argand_scene_get(a, "sort"), style = argand_scene_get(a, "style");
    ArgandTableView view = {.state={.selected=ARGAND_TABLE_NONE}};
    if (node.tree && (r = argand_table_view(tree, node, &view))) return r;
    if (argand_scene_present(selected)) {
        const int64_t index = argand_scene_integer(selected);
        view.state.selected = index < 0 ? ARGAND_TABLE_NONE : (uint32_t)index;
    }
    if (argand_scene_present(offset)) view.state.first_row = (uint32_t)argand_scene_integer(offset);
    if (argand_scene_present(order)) view.state.sort = (ArgandTableSort){
        (ArgandTableOrder)argand_scene_choice(argand_scene_member(order, "order")),
        (uint32_t)argand_scene_integer(argand_scene_member(order, "column"))};
    const ArgandSceneArg cell = argand_scene_get(a, "selectedColumn"), aside = argand_scene_get(a, "columnOffset");
    static const char *const places[] = {"selectedColumn", "columnOffset"};
    const uint32_t anew = scene_said_anew(c, places, 2);
    if (argand_scene_present(cell) && (anew & 1)) view.state.column = (uint32_t)argand_scene_integer(cell);
    if (argand_scene_present(aside) && (anew & 2)) view.state.first_column = (uint32_t)argand_scene_integer(aside);
    if (view.state.column >= nc) {
        if (argand_scene_present(cell) && (anew & 1)) return argand_scene_context_fail(c, "selectedColumn", "There is no such column");
        view.state.column = 0;
    }
    if (view.state.first_column > nc) view.state.first_column = (uint32_t)nc;
    const ArgandSceneArg states = argand_scene_get(a, "states"), pinned = argand_scene_get(a, "pinned");
    ArgandTableStateMark *marks = NULL;
    if (argand_scene_items(states) && (r = argand_scene_context_keep(c, argand_scene_items(states) * sizeof(*marks), (void **)&marks))) return r;
    for (size_t i = 0; i < argand_scene_items(states); ++i) {
        const ArgandSceneArg state = argand_scene_item(states, i);
        marks[i] = (ArgandTableStateMark){argand_scene_text(argand_scene_member(state, "name")),
                                          argand_scene_text(argand_scene_member(state, "mark")),
                                          argand_scene_color(argand_scene_member(state, "ink"))};
        if (!marks[i].name.count) return argand_scene_context_fail(c, "states", "A state needs a name");
        for (size_t k = 0; k < i; ++k)
            if (argand_bytes_same(marks[k].name, marks[i].name)) return argand_scene_context_fail(c, "states", "Two states have the same name");
    }
    if (argand_scene_integer(pinned) > (int64_t)nc) return argand_scene_context_fail(c, "pinned", "There are fewer columns");
    const ArgandTableStyle colors = {style_of(argand_scene_member(style, "header")), style_of(argand_scene_member(style, "normal")),
        style_of(argand_scene_member(style, "selected")), width_of(argand_scene_member(style, "width"))};
    ArgandTableOptions options = {.columns=specs,.column_count=(uint32_t)nc,.row_count=virtual_rows ?
        (uint32_t)argand_scene_integer(row_count) : (uint32_t)nr,.cells=cells,.links=links,.cell_count=nr * nc,.paged=virtual_rows && !provider,
        .page_start=(uint32_t)argand_scene_integer(argand_scene_get(a, "pageStart")),
        .style=argand_scene_present(style) ? &colors : NULL,
        .states=marks,.state_count=(uint32_t)argand_scene_items(states),
        .select_cells=argand_scene_bool(argand_scene_get(a, "selectCells")),.sideways=argand_scene_bool(argand_scene_get(a, "sideways")),
        .pinned_columns=(uint32_t)argand_scene_integer(pinned),.resizable=argand_scene_bool(argand_scene_get(a, "resizable")),
        .bare=argand_scene_bool(argand_scene_get(a, "bare")),
        .state=argand_scene_present(selected) || argand_scene_present(offset) || argand_scene_present(order) ||
               argand_scene_present(cell) || argand_scene_present(aside) ? &view.state : NULL,
        .preferred_rows=(uint32_t)argand_scene_integer(argand_scene_get(a, "preferredRows")),
        .max_columns=max_columns,.max_loaded_rows=max_rows,.max_cell_bytes=(size_t)argand_scene_integer(argand_scene_get(a, "maxCellBytes")),
        .ascii=argand_scene_bool(argand_scene_get(a, "ascii")),.position=argand_scene_bool(argand_scene_get(a, "position")),
        .link_foreground=argand_scene_color(argand_scene_get(a, "linkForeground")),
        .header_letters=scene_letters_in(argand_scene_get(a, "header")),.follow=argand_scene_bool(argand_scene_get(a, "follow"))};
    uint64_t total = options.row_count;
    if (argand_scene_present(named)) {
        void *rows_object;
        ArgandRowSourceView has;
        if ((r = argand_scene_context_resource(c, named, &rows_object, NULL))) return r;
        options.source = rows_object;
        if ((r = argand_row_source_view(options.source, &has))) return r;
        if (has.columns < nc) return argand_scene_context_fail(c, "source", "Its rows have fewer cells than there are columns");
        total = has.rows;
    }
    /* What a person chose or scrolled to goes with its row; a row the document names has to be there. */
    if (scene_moved(c, ARGAND_PROPERTY_SELECTED) && view.state.selected != ARGAND_TABLE_NONE && view.state.selected >= total)
        view.state.selected = ARGAND_TABLE_NONE;
    if (scene_moved(c, ARGAND_PROPERTY_OFFSET) && view.state.first_row > total) view.state.first_row = (uint32_t)total;
    if (provider) {
        const ArgandSceneCallback *source;
        r = argand_scene_context_instance(c, callback, &source, &options.user);
        if (r) return r;
        options.read_row = (ArgandTableReadRow)source->function;
        if (argand_scene_present(leads)) {
            void *own;      /* It has readRow's. */
            r = argand_scene_context_instance(c, leads, &source, &own);
            if (r) return r;
            options.read_links = (ArgandTableReadRow)source->function;
        }
    }
    if (node.tree) return argand_table_configure(tree, node, &options);
    ArgandNodeId out = {0};
    return scene_place(c, argand_table_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &options, &out), &out);
}

/* ---- lanes over time ---- */

static const ArgandSceneField lane_name_fields[] = {
    FLD("name", ARGAND_SCENE_STRING, R, 0, 0, NULL, NULL, "What stands at its left, and what its marks call it."),
    FLD("ink", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "What its marks are filled with, unless they say otherwise."),
};
static const ArgandSceneField lane_mark_fields[] = {
    FLD("id", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "A name for it, told by its events."),
    FLD("lane", ARGAND_SCENE_STRING, R, 0, 0, NULL, NULL, "The name of its lane."),
    FLD("start", ARGAND_SCENE_NUMBER, R, 0, 0, NULL, NULL, "When it began, in any unit. Seconds with time."),
    FLD("end", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "When it was over. Leave it out for a moment, which is a diamond."),
    FLD("open", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "It still goes on. It has no end then."),
    FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Text in a mark that has room for it, or behind a moment."),
    FLD("ground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Its filling. Leave it out for the lane's."),
    FLD("ink", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Its letters. Leave it out for dark or light, whichever reads."),
    FLD("action", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "What to do when it is clicked: a word of yours that comes with the event."),
};
static const ArgandSceneField lane_style_fields[] = {
    OBJ("axis", style_fields, "Colors of the axis and of the line of detail."),
    OBJ("names", style_fields, "Colors of the names of the lanes."),
    OBJ("normal", style_fields, "Colors of the lanes, and of what stands behind a moment."),
    OBJ("selected", style_fields, "Colors of the selected mark."),
    FLD("mark", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Filling of the marks of a lane without an ink."),
    FLD("cursor", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "The line at the cursor."),
    OBJ("width", width_fields, "How wide ambiguous characters and emoji are."),
};
static const ArgandSceneField lane_fields[] = {
    LST("lanes", lane_name_fields, 0, 1024, "The lanes from top to bottom."),
    LST("marks", lane_mark_fields, 0, 65536, "What stands on them, in any order."),
    RES("source", "rows", ARGAND_SCENE_NULLABLE, "The marks, from a rows resource, in place of marks: the lane's name, start, end, and label. An empty end is a moment, and + goes on. A new name gets a lane of its own."),
    FLD("start", ARGAND_SCENE_NUMBER, ARGAND_SCENE_NULLABLE, 0, 0, NULL, NULL, "Where the view begins. Needs end. Leave out both, or give null, for everything there is."),
    FLD("end", ARGAND_SCENE_NUMBER, ARGAND_SCENE_NULLABLE, 0, 0, NULL, NULL, "Where the view ends."),
    FLD("first", ARGAND_SCENE_NUMBER, ARGAND_SCENE_NULLABLE, 0, 0, NULL, NULL, "With last: what everything reaches over at least."),
    FLD("last", ARGAND_SCENE_NUMBER, ARGAND_SCENE_NULLABLE, 0, 0, NULL, NULL, "With first: what everything reaches over at least."),
    FLD("cursor", ARGAND_SCENE_NUMBER, ARGAND_SCENE_NULLABLE, 0, 0, NULL, NULL, "A line through all lanes at this time. Null takes it away."),
    {.name="selected", .type=ARGAND_SCENE_INTEGER, .flags=B, .minimum=-1, .maximum=UINT32_MAX - 1,
     .help="Selected mark by its place in the list, or by its row in the source, or -1 for none.", .property=ARGAND_PROPERTY_SELECTED},
    FLD("offset", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "How many lines of lanes are scrolled off."),
    FLD("time", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The numbers are seconds, and the axis says 0:42 and 2h 14m."),
    FLD("follow", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "When the end is in view and later marks come, so are they."),
    FLD("axis", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "true", "The line with the times. A drag on it moves the cursor."),
    FLD("detail", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A line at the bottom about the mark under the pointer, or else the selected one."),
    FLD("stack", ARGAND_SCENE_INTEGER, B, 0, 16, NULL, NULL, "Marks that overlap stand under one another, in up to so many lines. Zero lets the later ones cover the earlier."),
    FLD("names", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Width of the names. Zero is as the longest, up to a third of the view."),
    FLD("preferredLines", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Preferred lines of lanes. Zero is all of them, up to 24."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Draw with *, > and | rather than diamonds and triangles."),
    OBJ("style", lane_style_fields, "Colors and character widths."),
};

static ArgandResult op_lanes(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg lanes = argand_scene_get(a, "lanes"), marks = argand_scene_get(a, "marks"), named = argand_scene_get(a, "source");
    const ArgandSceneArg style = argand_scene_get(a, "style"), selected = argand_scene_get(a, "selected"), offset = argand_scene_get(a, "offset");
    const ArgandSceneArg cursor = argand_scene_get(a, "cursor"), start = argand_scene_get(a, "start"), end = argand_scene_get(a, "end");
    const ArgandSceneArg first = argand_scene_get(a, "first"), last = argand_scene_get(a, "last");
    const size_t nl = argand_scene_items(lanes), nm = argand_scene_items(marks);
    if (argand_scene_present(named) && nm) return argand_scene_context_fail(c, "source", "It has the marks: leave out marks");
    if (argand_scene_present(start) != argand_scene_present(end) || (argand_scene_present(end) && !(argand_scene_number(start) < argand_scene_number(end))))
        return argand_scene_context_fail(c, argand_scene_present(end) ? "end" : "start", "The view needs a start and an end after it");
    if (argand_scene_present(first) != argand_scene_present(last) || (argand_scene_present(last) && argand_scene_number(first) > argand_scene_number(last)))
        return argand_scene_context_fail(c, argand_scene_present(last) ? "last" : "first", "Everything needs a first and a last that is not before it");
    ArgandLane *rows = NULL;
    ArgandLaneMark *stand = NULL;
    ArgandResult r = nl ? argand_scene_context_keep(c, nl * sizeof(*rows), (void **)&rows) : ARGAND_RESULT_OK;
    if (!r && nm) r = argand_scene_context_keep(c, nm * sizeof(*stand), (void **)&stand);
    if (r) return r;
    for (size_t i = 0; i < nl; ++i) {
        const ArgandSceneArg lane = argand_scene_item(lanes, i);
        rows[i] = (ArgandLane){argand_scene_text(argand_scene_member(lane, "name")), argand_scene_color(argand_scene_member(lane, "ink"))};
        for (size_t k = 0; k < i; ++k)
            if (argand_bytes_same(rows[k].name, rows[i].name)) return argand_scene_context_fail(c, "lanes", "Two lanes have the same name");
    }
    for (size_t i = 0, lane = 0; i < nm; ++i) {
        const ArgandSceneArg mark = argand_scene_item(marks, i), over = argand_scene_member(mark, "end");
        const ArgandByteView name = argand_scene_text(argand_scene_member(mark, "lane"));
        /* The marks of a lane mostly follow one another. */
        for (size_t k = 0; k < nl && !argand_bytes_same(rows[lane].name, name); ++k) lane = k;
        if (!nl || !argand_bytes_same(rows[lane].name, name)) return argand_scene_context_fail(c, "marks", "A mark names a lane that is not there");
        const double from = argand_scene_number(argand_scene_member(mark, "start"));
        const bool open = argand_scene_bool(argand_scene_member(mark, "open"));
        if (open && argand_scene_present(over)) return argand_scene_context_fail(c, "marks", "A mark that is open has no end yet");
        stand[i] = (ArgandLaneMark){.lane=(uint32_t)lane, .start=from, .end=argand_scene_present(over) ? argand_scene_number(over) : from, .open=open,
                                    .label=argand_scene_text(argand_scene_member(mark, "label")),
                                    .ground=argand_scene_color(argand_scene_member(mark, "ground")), .ink=argand_scene_color(argand_scene_member(mark, "ink"))};
        if (stand[i].end < from) return argand_scene_context_fail(c, "marks", "A mark ends before it starts");
    }
    ArgandTree *tree = argand_scene_context_tree(c);
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandLanesView view = {.state={.selected=ARGAND_LANES_NONE}};
    if (node.tree && (r = argand_lanes_view(tree, node, &view))) return r;
    const uint32_t was = view.state.selected;
    static const char *const places[] = {"start", "end", "cursor", "offset"};
    const uint32_t anew = scene_said_anew(c, places, 4);
    if (anew & 3) {
        view.state.start = argand_scene_present(start) ? argand_scene_number(start) : 0;
        view.state.end = argand_scene_present(end) ? argand_scene_number(end) : 0;
    }
    if (anew & 4) {
        view.state.has_cursor = argand_scene_present(cursor);
        view.state.cursor = argand_scene_present(cursor) ? argand_scene_number(cursor) : 0;
    }
    if (anew & 8) view.state.first_line = argand_scene_present(offset) ? (uint32_t)argand_scene_integer(offset) : 0;
    if (argand_scene_present(selected)) {
        const int64_t index = argand_scene_integer(selected);
        view.state.selected = index < 0 ? ARGAND_LANES_NONE : (uint32_t)index;
    }
    ArgandLanesStyle colors;
    if (argand_scene_present(style))
        colors = (ArgandLanesStyle){style_of(argand_scene_member(style, "axis")), style_of(argand_scene_member(style, "names")),
            style_of(argand_scene_member(style, "normal")), style_of(argand_scene_member(style, "selected")),
            argand_scene_color(argand_scene_member(style, "mark")), argand_scene_color(argand_scene_member(style, "cursor")),
            width_of(argand_scene_member(style, "width"))};
    ArgandLanesOptions options = {.lanes=rows, .lane_count=(uint32_t)nl, .marks=stand, .mark_count=(uint32_t)nm,
        .first=argand_scene_present(first) ? argand_scene_number(first) : 0, .last=argand_scene_present(last) ? argand_scene_number(last) : 0,
        .time=argand_scene_bool(argand_scene_get(a, "time")), .follow=argand_scene_bool(argand_scene_get(a, "follow")),
        .bare=!argand_scene_bool(argand_scene_get(a, "axis")), .detail=argand_scene_bool(argand_scene_get(a, "detail")),
        .stack=(uint32_t)argand_scene_integer(argand_scene_get(a, "stack")), .name_columns=(uint32_t)argand_scene_integer(argand_scene_get(a, "names")),
        .preferred_lines=(uint32_t)argand_scene_integer(argand_scene_get(a, "preferredLines")), .ascii=argand_scene_bool(argand_scene_get(a, "ascii")),
        .style=argand_scene_present(style) ? &colors : NULL};
    if (argand_scene_present(named)) {
        void *source;
        ArgandRowSourceView has;
        if ((r = argand_scene_context_resource(c, named, &source, NULL))) return r;
        options.source = source;
        if ((r = argand_row_source_view(options.source, &has))) return r;
        if (has.columns < 3) return argand_scene_context_fail(c, "source", "Its rows need a lane, a start and an end");
    }
    /* The view keeps what a person made of it, follows, and drops a chosen mark that is gone, all by itself. It is told
     * only what the document says anew, and a mark the document names has to be there. */
    ArgandNodeId out = {0};
    if (!node.tree || anew || view.state.selected != was) options.state = &view.state;
    for (bool again = false;; again = true) {
        r = node.tree ? argand_lanes_configure(tree, node, &options) :
                        argand_lanes_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &options, &out);
        if (r != ARGAND_RESULT_OUT_OF_RANGE || !options.state || view.state.selected == ARGAND_LANES_NONE || again) break;
        if (!scene_moved(c, ARGAND_PROPERTY_SELECTED)) return argand_scene_context_fail(c, "selected", "There is no such mark");
        view.state.selected = ARGAND_LANES_NONE;
    }
    return node.tree ? r : scene_place(c, r, &out);
}

/* ---- differences ---- */

static const ArgandSceneField diff_style_fields[] = {
    OBJ("normal", style_fields, "Colors of the lines that are the same."),
    OBJ("removed", style_fields, "Colors of the lines that went."),
    OBJ("added", style_fields, "Colors of the lines that came."),
    OBJ("removedMark", style_fields, "Colors of what went within a line."),
    OBJ("addedMark", style_fields, "Colors of what came within a line."),
    OBJ("numbers", style_fields, "Colors of the line numbers."),
    OBJ("heading", style_fields, "Colors of the rows that fold something."),
    OBJ("selected", style_fields, "Colors of the selected heading, and of the number of the selected line."),
    OBJ("width", width_fields, "How wide ambiguous characters and emoji are."),
};
static const ArgandSceneField diff_fields[] = {
    FLD("before", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The text as it was."),
    FLD("after", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The text as it is."),
    RES("beforeSource", "rows", ARGAND_SCENE_NULLABLE, "The text as it was, from a rows resource, in place of before: the first cell of every row is a line."),
    RES("afterSource", "rows", ARGAND_SCENE_NULLABLE, "The text as it is, from a rows resource, in place of after."),
    FLD("patch", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Or a patch in place of both, as diff -u and git diff write it."),
    FLD("layout", ARGAND_SCENE_CHOICE, 0, 0, 0, "one-column side-by-side by-width", NULL, "One text below the other, side by side, or side by side where there are 100 columns."),
    FLD("context", ARGAND_SCENE_INTEGER, B, 1, 1000, NULL, "3", "How many lines around a change are shown."),
    FLD("whole", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Show all lines and fold nothing away."),
    FLD("open", ARGAND_SCENE_BOOLEAN, ARGAND_SCENE_NULLABLE, 0, 0, NULL, NULL, "Said anew, it opens or folds everything. Leave it out for what changed open and all else folded."),
    FLD("headings", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A row above every changed part of two texts too. A patch always has them."),
    FLD("numbers", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "true", "Line numbers."),
    {.name="selected", .type=ARGAND_SCENE_INTEGER, .flags=B, .minimum=-1, .maximum=UINT32_MAX - 1,
     .help="Selected line by its place among all lines of the difference, or -1 for none.", .property=ARGAND_PROPERTY_SELECTED},
    FLD("offset", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "How many rows are scrolled off."),
    FLD("firstColumn", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "How many columns of the texts are scrolled off, of both sides together."),
    FLD("tabStop", ARGAND_SCENE_INTEGER, B, 0, 16, NULL, NULL, "Columns between tab stops. Zero is 4."),
    FLD("unchanged", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "What stands after the count of folded lines. Leave it out for \"unchanged lines\"."),
    FLD("unended", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "After a changed last line without a line end. Leave it out for \"no line end\"."),
    FLD("preferredRows", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Preferred rows. Zero is all of them, up to 24."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Draw with >, v and | rather than triangles and a line."),
    OBJ("style", diff_style_fields, "Colors and character widths."),
};

static ArgandResult op_diff(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    static const char *const from[] = {"beforeSource", "afterSource"}, *const instead[] = {"before", "after"};
    const ArgandSceneArg patch = argand_scene_get(a, "patch"), style = argand_scene_get(a, "style"), selected = argand_scene_get(a, "selected");
    const ArgandByteView patched = argand_scene_text(patch);
    ArgandRowSource *sources[2] = {NULL, NULL};
    ArgandResult r;
    for (unsigned i = 0; i < 2; ++i) {
        const ArgandSceneArg named = argand_scene_get(a, from[i]);
        if (patched.count && (argand_scene_present(named) || argand_scene_text(argand_scene_get(a, instead[i])).count))
            return argand_scene_context_fail(c, "patch", "It has both texts: leave out before and after");
        if (!argand_scene_present(named)) continue;
        if (argand_scene_text(argand_scene_get(a, instead[i])).count) return argand_scene_context_fail(c, from[i], "It has the text: leave out the other");
        void *source;
        if ((r = argand_scene_context_resource(c, named, &source, NULL))) return r;
        sources[i] = source;
    }
    ArgandDiffStyle colors;
    if (argand_scene_present(style))
        colors = (ArgandDiffStyle){style_of(argand_scene_member(style, "normal")), style_of(argand_scene_member(style, "removed")),
            style_of(argand_scene_member(style, "added")), style_of(argand_scene_member(style, "removedMark")), style_of(argand_scene_member(style, "addedMark")),
            style_of(argand_scene_member(style, "numbers")), style_of(argand_scene_member(style, "heading")), style_of(argand_scene_member(style, "selected")),
            width_of(argand_scene_member(style, "width"))};
    ArgandDiffViewOptions options = {.before=argand_scene_text(argand_scene_get(a, "before")), .after=argand_scene_text(argand_scene_get(a, "after")),
        .before_source=sources[0], .after_source=sources[1], .patch=patched,
        .compare={.context=(uint32_t)argand_scene_integer(argand_scene_get(a, "context")), .whole=argand_scene_bool(argand_scene_get(a, "whole"))},
        .layout=(ArgandDiffLayout)argand_scene_choice(argand_scene_get(a, "layout")), .headings=argand_scene_bool(argand_scene_get(a, "headings")),
        .bare=!argand_scene_bool(argand_scene_get(a, "numbers")), .ascii=argand_scene_bool(argand_scene_get(a, "ascii")),
        .tab_stop=(uint32_t)argand_scene_integer(argand_scene_get(a, "tabStop")), .preferred_rows=(uint32_t)argand_scene_integer(argand_scene_get(a, "preferredRows")),
        .unchanged=argand_scene_text(argand_scene_get(a, "unchanged")), .unended=argand_scene_text(argand_scene_get(a, "unended")),
        .style=argand_scene_present(style) ? &colors : NULL};
    ArgandTree *tree = argand_scene_context_tree(c);
    ArgandNodeId node = argand_scene_context_node(c), out = {0};
    const bool mounts = !node.tree;
    ArgandDiffShown shown = {.state={ARGAND_DIFF_NONE, ARGAND_DIFF_NONE, 0, 0}};
    if (!mounts && (r = argand_diff_view_shown(tree, node, &shown))) return r;
    const uint32_t was = shown.state.line;
    static const char *const places[] = {"offset", "firstColumn", "open"};
    const uint32_t anew = scene_said_anew(c, places, 3);
    const ArgandSceneArg open = argand_scene_get(a, "open"), offset = argand_scene_get(a, "offset"), aside = argand_scene_get(a, "firstColumn");
    ArgandDiffState state = {ARGAND_DIFF_NONE, was, shown.state.first_row, shown.state.first_column};
    if (argand_scene_present(selected)) state.line = argand_scene_integer(selected) < 0 ? ARGAND_DIFF_NONE : (uint32_t)argand_scene_integer(selected);
    if (anew & 1) state.first_row = argand_scene_present(offset) ? (uint32_t)argand_scene_integer(offset) : 0;
    if (anew & 2) state.first_column = argand_scene_present(aside) ? (uint32_t)argand_scene_integer(aside) : 0;
    /* The view finds again by itself what a person selected and folded. It is told only what the document says anew. */
    const bool chooses = state.line != was;
    if (chooses) options.state = &state;
    r = mounts ? argand_diff_view_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &options, &out) : argand_diff_view_configure(tree, node, &options);
    if (r == ARGAND_RESULT_OUT_OF_RANGE && chooses) {
        if (!scene_moved(c, ARGAND_PROPERTY_SELECTED)) return argand_scene_context_fail(c, "selected", "There is no such line");
        options.state = NULL;
        r = mounts ? argand_diff_view_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &options, &out) : argand_diff_view_configure(tree, node, &options);
    }
    if (r == ARGAND_RESULT_INVALID_ARGUMENT && patched.count) return argand_scene_context_fail(c, "patch", "It cannot be read as a patch");
    if (mounts) {
        r = scene_place(c, r, &out);
        node = out;
    }
    if (!r && anew & 4 && argand_scene_present(open)) r = argand_diff_view_fold(tree, node, ARGAND_DIFF_NONE, !argand_scene_bool(open));
    if (r || !(anew & 3)) return r;
    if ((r = argand_diff_view_shown(tree, node, &shown))) return r;
    shown.state.first_row = state.first_row;
    shown.state.first_column = state.first_column;
    return argand_diff_view_set(tree, node, shown.state);
}

/* ---- code and Markdown ---- */

static const ArgandSceneField code_language_fields[] = {
    FLD("names", ARGAND_SCENE_STRING, R, 0, 0, NULL, NULL, "What it is called, with spaces between: \"c h\"."),
    FLD("keywords", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Words, with spaces between."),
    FLD("types", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Words for types."),
    FLD("constants", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Words for values, such as true."),
    FLD("comments", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "What begins a comment that ends with its line: \"//\"."),
    FLD("commentPairs", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "What opens and closes a comment, in pairs: \"/* */\"."),
    FLD("strings", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "What opens and closes a string of one line, in pairs."),
    FLD("longStrings", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The same for strings over many lines."),
    FLD("rawStrings", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The same, and a backslash in them is only itself."),
    FLD("characters", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Marks around one character."),
    FLD("marks", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Marks that make a name of the word behind them, such as @."),
    FLD("nestedComments", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A comment within a comment ends by itself."),
    FLD("capitalTypes", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A word that begins with a capital is a type."),
    FLD("keys", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A string before a colon is a name."),
    FLD("anyCase", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Words count in any case."),
};
static const ArgandSceneField code_style_fields[] = {
    FLD("plain", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Everything that is nothing else."),
    FLD("comment", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Comments."),
    FLD("keyword", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "The language's own words."),
    FLD("type", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Types."),
    FLD("constant", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Words for values, such as true."),
    FLD("string", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Strings and characters."),
    FLD("number", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Numbers."),
    FLD("name", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Keys, options and other names that a mark makes."),
    FLD("function", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "A word before an opening bracket."),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Behind every line."),
    FLD("numbers", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "The numbers of the lines."),
    OBJ("width", width_fields, "How wide ambiguous characters and emoji are."),
};

static ArgandCodeStyle code_style_of(ArgandSceneArg style)
{
    ArgandCodeStyle out = {.background = argand_scene_color(argand_scene_member(style, "background")), .numbers = argand_scene_color(argand_scene_member(style, "numbers")),
                           .width = width_of(argand_scene_member(style, "width"))};
    for (size_t i = 0; i < ARGAND_CODE_KINDS; ++i) out.foreground[i] = argand_scene_color(argand_scene_member(style, code_style_fields[i].name));
    return out;
}

static ArgandResult code_languages_of(ArgandSceneContext *c, ArgandSceneArg list, const ArgandCodeLanguage **out)
{
    const size_t count = argand_scene_items(list);
    ArgandCodeLanguage *languages = NULL;
    *out = NULL;
    if (!count) return ARGAND_RESULT_OK;
    const ArgandResult r = argand_scene_context_keep(c, count * sizeof *languages, (void **)&languages);
    if (r) return r;
    for (size_t i = 0; i < count; ++i) {
        const ArgandSceneArg own = argand_scene_item(list, i);
#define WORDS(name) argand_scene_text(argand_scene_member(own, name))
#define SAYS(name) argand_scene_bool(argand_scene_member(own, name))
        languages[i] = (ArgandCodeLanguage){
            .names = WORDS("names"), .keywords = WORDS("keywords"), .types = WORDS("types"), .constants = WORDS("constants"), .comments = WORDS("comments"),
            .comment_pairs = WORDS("commentPairs"), .strings = WORDS("strings"), .long_strings = WORDS("longStrings"), .raw_strings = WORDS("rawStrings"),
            .characters = WORDS("characters"), .marks = WORDS("marks"), .nested_comments = SAYS("nestedComments"), .capital_types = SAYS("capitalTypes"),
            .keys = SAYS("keys"), .any_case = SAYS("anyCase")};
#undef WORDS
#undef SAYS
    }
    *out = languages;
    return ARGAND_RESULT_OK;
}

static const ArgandSceneField code_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, R, 0, 0, NULL, NULL, "The lines of the program."),
    FLD("language", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "c, go, python, rust, typescript, json, shell, yaml, toml, sql, another name of one of them, or one of languages. Plain text without it."),
    LST("languages", code_language_fields, 0, UINT32_MAX, "Languages of your own, asked before the stock ones."),
    FLD("wrap", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A line that is too long goes on in the next row. Otherwise it ends in an ellipsis."),
    FLD("numbers", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Number the lines."),
    FLD("firstNumber", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "The first line's number. Zero is 1."),
    FLD("tabStop", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Cells to a tab. Zero is 4."),
    FLD("maxBytes", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "The longest text. Zero allows 1 MiB."),
    OBJ("style", code_style_fields, "Colors. What is left out has the stock color."),
};

static ArgandResult op_code(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg languages = argand_scene_get(a, "languages");
    const ArgandCodeStyle style = code_style_of(argand_scene_get(a, "style"));
    ArgandCodeOptions o = {.text = argand_scene_text(argand_scene_get(a, "text")), .language = argand_scene_text(argand_scene_get(a, "language")),
                           .language_count = argand_scene_items(languages), .style = &style, .wrap = argand_scene_bool(argand_scene_get(a, "wrap")),
                           .numbers = argand_scene_bool(argand_scene_get(a, "numbers")), .first_number = (uint32_t)argand_scene_integer(argand_scene_get(a, "firstNumber")),
                           .tab_stop = (uint32_t)argand_scene_integer(argand_scene_get(a, "tabStop")), .max_bytes = (size_t)argand_scene_integer(argand_scene_get(a, "maxBytes"))};
    const ArgandResult r = code_languages_of(c, languages, &o.languages);
    if (r) return r;
    ArgandCodeLanguage found;
    if (o.language.count && argand_code_language_find(o.languages, o.language_count, o.language, &found) != ARGAND_RESULT_OK)
        return argand_scene_context_fail(c, "language", "No language has this name");
    if (o.text.count > (o.max_bytes ? o.max_bytes : (size_t)1 << 20)) return argand_scene_context_fail(c, "text", "Longer than maxBytes, or than 1 MiB without it");
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_code_configure(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return scene_place(c, argand_code_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

static const ArgandSceneField markdown_style_fields[] = {
    FLD("text", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Text without marks."),
    FLD("marks", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Bullets, numbers, the bar of a quote, rules and the lines of a table."),
    {.name = "headings", .type = ARGAND_SCENE_COLOR, .flags = ARGAND_SCENE_LIST, .max_items = 6, .help = "Up to six colors, from the largest heading down."},
    FLD("strong", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "**Strong** text."),
    FLD("emphasis", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "*Emphasis*."),
    FLD("strike", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "~~Struck~~ text."),
    FLD("link", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Links."),
    FLD("code", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Code in a line of text."),
    FLD("codeBackground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Behind code in a line of text."),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Behind everything. Left out, what is there stays."),
    OBJ("blocks", code_style_fields, "Colors of the blocks of code."),
    OBJ("width", width_fields, "How wide ambiguous characters and emoji are."),
};
static const ArgandSceneField markdown_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, R, 0, 0, NULL, NULL, "Markdown. When it begins with the text that is there, only what is new is read."),
    FLD("open", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "More of it is on its way: what is begun at its end is shown as if it were finished."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Draw - + | in place of bullets, lines and bars."),
    FLD("plain", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Emphasis as colors alone: nothing bold, slanted, underlined or struck."),
    LST("languages", code_language_fields, 0, UINT32_MAX, "Languages of your own for blocks of code, asked before the stock ones."),
    FLD("tabStop", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Cells to a tab in a block of code. Zero is 4."),
    FLD("maxBytes", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "The longest text. Zero allows 1 MiB."),
    FLD("maxDepth", ARGAND_SCENE_INTEGER, B, 0, 64, NULL, NULL, "Quotes and lists within each other; what is deeper stays text. Zero is 16."),
    FLD("maxColumns", ARGAND_SCENE_INTEGER, B, 0, 256, NULL, NULL, "Columns of a table; one with more stays text. Zero is 32."),
    OBJ("style", markdown_style_fields, "Colors. What is left out has the stock color."),
};

static ArgandResult op_markdown(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg languages = argand_scene_get(a, "languages"), given = argand_scene_get(a, "style"), headings = argand_scene_member(given, "headings");
    const ArgandCodeStyle blocks = code_style_of(argand_scene_member(given, "blocks"));
#define COLOR(name) argand_scene_color(argand_scene_member(given, name))
    ArgandMarkdownStyle style = {.text = COLOR("text"), .marks = COLOR("marks"), .strong = COLOR("strong"), .emphasis = COLOR("emphasis"), .strike = COLOR("strike"),
                                 .link = COLOR("link"), .code = COLOR("code"), .code_background = COLOR("codeBackground"), .background = COLOR("background"),
                                 .blocks = &blocks, .width = width_of(argand_scene_member(given, "width"))};
#undef COLOR
    for (size_t i = 0; i < 6 && i < argand_scene_items(headings); ++i) style.heading[i] = argand_scene_color(argand_scene_item(headings, i));
    ArgandMarkdownOptions o = {.text = argand_scene_text(argand_scene_get(a, "text")), .open = argand_scene_bool(argand_scene_get(a, "open")), .style = &style,
                               .language_count = argand_scene_items(languages), .ascii = argand_scene_bool(argand_scene_get(a, "ascii")),
                               .tab_stop = (uint32_t)argand_scene_integer(argand_scene_get(a, "tabStop")), .max_bytes = (size_t)argand_scene_integer(argand_scene_get(a, "maxBytes")),
                               .max_depth = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxDepth")), .max_columns = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxColumns")),
                               .plain = argand_scene_bool(argand_scene_get(a, "plain"))};
    const ArgandResult r = code_languages_of(c, languages, &o.languages);
    if (r) return r;
    if (o.text.count > (o.max_bytes ? o.max_bytes : (size_t)1 << 20)) return argand_scene_context_fail(c, "text", "Longer than maxBytes, or than 1 MiB without it");
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_markdown_configure(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return scene_place(c, argand_markdown_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

/* A form: its fields are data, as a menu's items are. A later command keeps what the fields of the same name and kind
 * hold, so "text" is what a field starts with. */
static const ArgandSceneField form_field_fields[] = {
    FLD("name", ARGAND_SCENE_STRING, R, 0, 0, NULL, NULL, "What the program calls the field, and what the form's events name. Not shown."),
    FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Shown beside the field, or above it where the form is narrow."),
    FLD("hint", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Shown faded in an empty text field."),
    FLD("kind", ARGAND_SCENE_CHOICE, 0, 0, 0, "text secret lines number choice toggle", NULL,
        "One line of text, one shown as dots, several rows, a number, one of the choices, or yes and no."),
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "What a text field starts with."),
    {.name = "choices", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_LIST, .max_items = UINT32_MAX, .help = "The entries of a choice, one at least."},
    FLD("selected", ARGAND_SCENE_INTEGER, B, 0, 4294967294.0, NULL, NULL, "The entry a choice starts with, from zero."),
    FLD("on", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "What a toggle starts with."),
    FLD("required", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A text must not be empty or all blanks; a toggle must be on."),
    FLD("minLength", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The fewest characters of a text, as a person counts them. Zero: any."),
    FLD("maxLength", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most characters of a text. Zero: any."),
    FLD("minimum", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "The least a number may be. Left out: any."),
    FLD("maximum", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "The most a number may be. Left out: any."),
    FLD("whole", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A number without a fraction."),
    FLD("sameAs", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The name of the text field that this one must repeat."),
    FLD("rows", ARGAND_SCENE_INTEGER, B, 0, 1024, NULL, NULL, "Rows shown of a field of several rows. Zero is 4."),
    FLD("step", ARGAND_SCENE_INTEGER, B, 0, 4294967294.0, NULL, NULL, "The step it is on, from zero, in a form with steps."),
    FLD("message", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Said for any stock rule the field fails, in place of the form's sentence."),
};
static const ArgandSceneField form_message_fields[] = {
    FLD("required", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "In place of \"Required\"."),
    FLD("tooShort", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "In place of \"At least {n} characters\"; {n} is the number."),
    FLD("tooLong", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "In place of \"At most {n} characters\"."),
    FLD("notANumber", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "In place of \"A number is required\"."),
    FLD("notWhole", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "In place of \"A whole number is required\"."),
    FLD("tooSmall", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "In place of \"At least {n}\"."),
    FLD("tooLarge", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "In place of \"At most {n}\"."),
    FLD("notTheSame", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "In place of \"Does not match\"."),
    FLD("wrongOne", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "In place of \"One field needs a look\"."),
    FLD("wrongSome", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "In place of \"{n} fields need a look\"."),
};
static const ArgandSceneField form_style_fields[] = {
    OBJ_INK("label", style_fields, "{\"foreground\": \"$text\"}", "Labels and the title of a step."),
    OBJ_INK("placed", style_fields, "{\"foreground\": \"$bright\"}", "The label of the field that has the form's place; it is bold as well."),
    OBJ_INK("field", style_fields, "{\"foreground\": \"$bright\", \"background\": \"$raised\"}", "A field that does not have the form's place."),
    OBJ_INK("focused", style_fields, "{\"foreground\": \"$bright\", \"background\": \"$line\"}", "The field that has it."),
    OBJ_INK("hint", style_fields, "{\"foreground\": \"$dim\"}", "The hint of an empty field, and the line under what is not written on."),
    OBJ_INK("error", style_fields, "{\"foreground\": \"$bad\"}", "A message under a field, its mark, and the line that counts them."),
    OBJ_INK("right", style_fields, "{\"foreground\": \"$good\"}", "The mark of a field that is right, and a toggle that is on."),
    OBJ_INK("button", style_fields, "{\"foreground\": \"$text\", \"background\": \"$raised\"}", "Back, and Next or the button that sends while something is missing."),
    OBJ_INK("ready", style_fields, "{\"foreground\": \"$bright\", \"background\": \"$line\"}", "Next or the button that sends, once nothing is missing; it is bold as well."),
    OBJ_INK("engaged", style_fields, "{\"foreground\": \"$deep\", \"background\": \"$c\"}", "The button that has the form's place, the caret and selected text."),
    FLD("fill", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Behind everything. Left out, what is there stays."),
    OBJ("width", width_fields, "How wide ambiguous characters and emoji are."),
};
static const ArgandSceneField form_fields[] = {
    {.name = "fields", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST | R, .fields = form_field_fields, .field_count = COUNT(form_field_fields),
     .min_items = 1, .max_items = UINT32_MAX, .help = "The fields, in the order Tab goes through them."},
    {.name = "steps", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_LIST, .max_items = UINT32_MAX,
     .help = "The titles of the steps. Left out, the form is one page."},
    FLD("submit", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The word on the button that sends. Left out: Send."),
    FLD("back", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The word on the button to the step before. Left out: Back."),
    FLD("next", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The word on the button to the next step. Left out: Next."),
    OBJ("messages", form_message_fields, "The sentence for each stock rule. What is left out is the stock sentence."),
    OBJ_INK("style", form_style_fields, "{}", "Colors. What is left out has the palette's own."),
    FLD("ascii", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "< > and * in place of the finer marks."),
    FLD("labelsAbove", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Labels above their fields also where the form is wide."),
    FLD("labelColumns", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, "Columns kept for labels beside the fields. Zero: as wide as the widest label."),
    FLD("fieldColumns", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The widest a field gets, however wide the form is. Zero is 60."),
    FLD("maxFields", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "More fields are refused. Zero allows 256."),
    FLD("maxValueBytes", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Bytes of one text; what would make it longer is not taken. Zero allows 4096."),
    FLD("maxChoices", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Entries of one choice. Zero allows 1024."),
};

static ArgandResult op_form(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg list = argand_scene_get(a, "fields"), titles = argand_scene_get(a, "steps");
    const size_t n = argand_scene_items(list), steps = argand_scene_present(titles) ? argand_scene_items(titles) : 0;
    size_t entries = 0;
    for (size_t i = 0; i < n; i++) {
        const ArgandSceneArg choices = argand_scene_member(argand_scene_item(list, i), "choices");
        if (argand_scene_present(choices)) entries += argand_scene_items(choices);
    }
    ArgandFormField *fields = (ArgandFormField *)argand_heap_alloc(&c->scene->allocator, (n ? n : 1) * sizeof *fields);
    ArgandByteView *views = (ArgandByteView *)argand_heap_alloc(&c->scene->allocator, (entries + steps + 1) * sizeof *views);
    if (!fields || !views) {
        argand_heap_free(&c->scene->allocator, fields);
        argand_heap_free(&c->scene->allocator, views);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    ArgandResult r = ARGAND_RESULT_OK;
    size_t made = 0;
    for (size_t i = 0; i < n && !r; i++) {
        const ArgandSceneArg f = argand_scene_item(list, i), choices = argand_scene_member(f, "choices");
        const ArgandSceneArg least = argand_scene_member(f, "minimum"), most = argand_scene_member(f, "maximum");
        const size_t count = argand_scene_present(choices) ? argand_scene_items(choices) : 0;
        fields[i] = (ArgandFormField){
            .name = argand_scene_text(argand_scene_member(f, "name")), .label = argand_scene_text(argand_scene_member(f, "label")),
            .hint = argand_scene_text(argand_scene_member(f, "hint")), .kind = (ArgandFormKind)argand_scene_choice(argand_scene_member(f, "kind")),
            .text = argand_scene_text(argand_scene_member(f, "text")), .choices = count ? views + made : NULL, .choice_count = count,
            .selected = (uint32_t)argand_scene_integer(argand_scene_member(f, "selected")), .on = argand_scene_bool(argand_scene_member(f, "on")),
            .required = argand_scene_bool(argand_scene_member(f, "required")),
            .min_length = (uint32_t)argand_scene_integer(argand_scene_member(f, "minLength")),
            .max_length = (uint32_t)argand_scene_integer(argand_scene_member(f, "maxLength")),
            .has_minimum = argand_scene_present(least), .has_maximum = argand_scene_present(most), .whole = argand_scene_bool(argand_scene_member(f, "whole")),
            .minimum = argand_scene_number(least), .maximum = argand_scene_number(most),
            .rows = (uint32_t)argand_scene_integer(argand_scene_member(f, "rows")), .step = (uint32_t)argand_scene_integer(argand_scene_member(f, "step")),
            .message = argand_scene_text(argand_scene_member(f, "message"))};
        for (size_t k = 0; k < count; k++) views[made++] = argand_scene_text(argand_scene_item(choices, k));
        /* The other field by its name; it may stand before or behind this one. */
        const ArgandByteView same = argand_scene_text(argand_scene_member(f, "sameAs"));
        for (size_t k = 0; same.count && k < n && !fields[i].same_as; k++) {
            const ArgandByteView name = argand_scene_text(argand_scene_member(argand_scene_item(list, k), "name"));
            if (name.count == same.count && !memcmp(name.data, same.data, same.count)) fields[i].same_as = (uint32_t)k + 1;
        }
        if (same.count && !fields[i].same_as) r = argand_scene_context_fail(c, "fields", "sameAs names no field of this form");
    }
    for (size_t i = 0; i < steps; i++) views[made + i] = argand_scene_text(argand_scene_item(titles, i));
    const ArgandSceneArg said = argand_scene_get(a, "messages"), look = argand_scene_get(a, "style");
#define SAID(name) argand_scene_text(argand_scene_member(said, name))
    const ArgandFormMessages messages = {.required = SAID("required"), .too_short = SAID("tooShort"), .too_long = SAID("tooLong"),
                                         .not_a_number = SAID("notANumber"), .not_whole = SAID("notWhole"), .too_small = SAID("tooSmall"),
                                         .too_large = SAID("tooLarge"), .not_the_same = SAID("notTheSame"), .wrong_one = SAID("wrongOne"), .wrong_some = SAID("wrongSome")};
#undef SAID
    ArgandFormStyle style = {.label = style_of(argand_scene_member(look, "label")), .placed = style_of(argand_scene_member(look, "placed")),
                             .right = style_of(argand_scene_member(look, "right")), .ready = style_of(argand_scene_member(look, "ready")), .field = style_of(argand_scene_member(look, "field")),
                             .focused = style_of(argand_scene_member(look, "focused")), .hint = style_of(argand_scene_member(look, "hint")),
                             .error = style_of(argand_scene_member(look, "error")), .button = style_of(argand_scene_member(look, "button")),
                             .engaged = style_of(argand_scene_member(look, "engaged")), .fill = argand_scene_color(argand_scene_member(look, "fill"))};
    if (argand_scene_present(argand_scene_member(look, "width"))) style.width = width_of(argand_scene_member(look, "width"));
    const ArgandFormOptions o = {.fields = fields, .field_count = n, .steps = steps ? views + made : NULL, .step_count = steps,
                                 .submit = argand_scene_text(argand_scene_get(a, "submit")), .back = argand_scene_text(argand_scene_get(a, "back")),
                                 .next = argand_scene_text(argand_scene_get(a, "next")), .messages = &messages, .style = &style,
                                 .ascii = argand_scene_bool(argand_scene_get(a, "ascii")), .labels_above = argand_scene_bool(argand_scene_get(a, "labelsAbove")),
                                 .label_columns = (uint32_t)argand_scene_integer(argand_scene_get(a, "labelColumns")),
                                 .field_columns = (uint32_t)argand_scene_integer(argand_scene_get(a, "fieldColumns")),
                                 .max_fields = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxFields")),
                                 .max_value_bytes = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxValueBytes")),
                                 .max_choices = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxChoices"))};
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandNodeId out = node;
    if (!r) {
        r = node.tree ? argand_form_configure(argand_scene_context_tree(c), node, &o) :
            scene_place(c, argand_form_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
        if (r == ARGAND_RESULT_INVALID_ARGUMENT || r == ARGAND_RESULT_OUT_OF_RANGE)
            r = argand_scene_context_fail(c, "fields", r == ARGAND_RESULT_OUT_OF_RANGE ? "More fields, entries, rows or bytes than the form's limits allow" :
                "A name twice or none, a choice without entries, a text of several lines where one is wanted, a limit above its other, or a step without a field");
    }
    argand_heap_free(&c->scene->allocator, fields);
    argand_heap_free(&c->scene->allocator, views);
    return r;
}

/* What the fields hold and the place are live state, in the order of the fields. A secret is not written: a
 * snapshot is a file, and after a restore the field is as the document made it. */
static ArgandResult save_form(ArgandSceneContext *c, ArgandJsonWriter *w, void *user)
{
    (void)user;
    ArgandTree *tree = argand_scene_context_tree(c);
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandFormState state;
    ArgandResult r = argand_form_state(tree, node, &state);
    if (r) return r;
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "values");
    argand_json_write_begin(w, '[');
    for (uint32_t i = 0; i < state.fields && !r; i++) {
        ArgandFormValue value;
        r = argand_form_get(tree, node, i, &value);
        if (r) break;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "kept");
        argand_json_write_bool(w, value.kind != ARGAND_FORM_SECRET);
        argand_json_write_key(w, "text");
        argand_json_write_string(w, value.kind == ARGAND_FORM_SECRET ? (ArgandByteView){0} : value.text);
        argand_json_write_key(w, "selected");
        argand_json_write_integer(w, value.selected);
        argand_json_write_key(w, "on");
        argand_json_write_bool(w, value.on);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w, "place");
    argand_json_write_integer(w, state.place == ARGAND_FORM_NONE ? -1 : (int64_t)state.place);
    return r ? r : argand_json_write_end(w);
}

static ArgandResult load_form(ArgandSceneContext *c, const ArgandJson *j, uint32_t token, void *user)
{
    (void)user;
    ArgandTree *tree = argand_scene_context_tree(c);
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandFormState state;
    ArgandResult r = argand_form_state(tree, node, &state);
    const uint32_t values = argand_json_field(j, token, "values"), place = argand_json_field(j, token, "place");
    const ArgandJsonToken *list = argand_json_token(j, values), *at = argand_json_token(j, place);
    if (r || !list || list->type != ARGAND_JSON_ARRAY || list->count != state.fields || !at || at->type != ARGAND_JSON_NUMBER)
        return argand_scene_context_fail(c, NULL, "Invalid form state");
    uint32_t index = 0;
    for (uint32_t item = argand_json_first(j, values); item != ARGAND_JSON_NONE && !r; item = argand_json_after(j, values, item), index++) {
        const uint32_t text = argand_json_field(j, item, "text"), selected = argand_json_field(j, item, "selected"), on = argand_json_field(j, item, "on");
        const ArgandJsonToken *t = argand_json_token(j, text), *s = argand_json_token(j, selected), *b = argand_json_token(j, on);
        const ArgandJsonToken *kept = argand_json_token(j, argand_json_field(j, item, "kept"));
        if (!t || t->type != ARGAND_JSON_STRING || !s || s->type != ARGAND_JSON_NUMBER || s->number < 0 || s->number > 4294967294.0 || !b ||
            (b->type != ARGAND_JSON_TRUE && b->type != ARGAND_JSON_FALSE) || !kept || (kept->type != ARGAND_JSON_TRUE && kept->type != ARGAND_JSON_FALSE))
            return argand_scene_context_fail(c, NULL, "Invalid form state");
        if (kept->type == ARGAND_JSON_FALSE) continue;
        char *bytes = (char *)malloc(t->end - t->start + 1);
        size_t count = 0;
        if (!bytes || argand_json_string(j, text, bytes, t->end - t->start + 1, &count)) { free(bytes); return ARGAND_RESULT_ALLOCATION_FAILED; }
        const ArgandFormValue value = {.text = {bytes, count}, .selected = (uint32_t)s->number, .on = b->type == ARGAND_JSON_TRUE};
        r = argand_form_set(tree, node, index, &value);
        free(bytes);
    }
    if (!r && at->number >= -1 && at->number < (double)state.fields) r = argand_form_go(tree, node, at->number < 0 ? ARGAND_FORM_NONE : (uint32_t)at->number);
    return r ? argand_scene_context_fail(c, NULL, "The form rejected its saved state") : r;
}

static const ArgandSceneField cursor_fields[] = {
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, INK("bright"), NULL), FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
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
    return scene_place(c, argand_cursor_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), o, &out), &out);
}

static const ArgandSceneField wait_fields[] = {
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, INK("dim"), NULL), FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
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
    return scene_place(c, argand_wait_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), o, &out), &out);
}

static const ArgandSceneField progress_fields[] = {
    FLD("value", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("maximum", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    OBJ_INK("filled", style_fields, "{\"foreground\": \"$c\", \"background\": \"$raised\"}", NULL),     /* a ground behind the bar too, so that it can be painted alone */
    OBJ_INK("remaining", style_fields, "{\"foreground\": \"$line\", \"background\": \"$raised\"}", NULL),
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
    return scene_place(c, argand_progress_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), o, &out), &out);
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
    return scene_place(c, argand_color_reduction_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &reduction, &out), &out);
}

static const ArgandSceneField scrollbar_fields[] = {
    FLD("content", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("viewport", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("offset", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    OBJ_INK("thumb", style_fields, "{\"foreground\": \"$dim\"}", NULL), OBJ_INK("track", style_fields, "{\"foreground\": \"$line\"}", NULL),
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
    return scene_place(c, argand_scrollbar_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), o, &out), &out);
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
    FLD("easing", ARGAND_SCENE_CHOICE, 0, 0, 0, "linear ease-in ease-out ease-in-out smooth smoother sine step-start step-end cubic-in-out bounce-out spring", NULL, NULL),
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
    PRP_INK("foreground", INK("b"), ARGAND_PROPERTY_FOREGROUND, NULL),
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
    /* Points of a line or a scatter that name no x stand where they are in the list. Some with an x and some without say
     * two things. An edge has two ends, which have no place in a row, so there an absent x is zero, as ever. */
    const ArgandPlotKind kind = (ArgandPlotKind)argand_scene_choice(argand_scene_get(a, "kind"));
    const bool in_a_row = kind == ARGAND_PLOT_LINE || kind == ARGAND_PLOT_SCATTER;
    const bool placed = n && argand_scene_present(argand_scene_member(argand_scene_item(list, 0), "x"));
    for (size_t i = 1; in_a_row && i < n; i++)
        if (argand_scene_present(argand_scene_member(argand_scene_item(list, i), "x")) != placed) {
            char why[96];
            snprintf(why, sizeof why, "Point %zu has %s x, and the ones before it have %s: all of them, or none", i, placed ? "no" : "an", placed ? "one" : "none");
            return argand_scene_context_fail(c, "data", why);
        }
    if (n > 64 && !(data = (ArgandPlotDatum *)argand_heap_alloc(&c->scene->allocator, n * sizeof *data))) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < n; i++) {
        const ArgandSceneArg d = argand_scene_item(list, i);
        data[i] = (ArgandPlotDatum){.point = {argand_scene_number(argand_scene_member(d, "x")), argand_scene_number(argand_scene_member(d, "y"))},
                                    .color = argand_scene_color(argand_scene_member(d, "color"))};
        if (in_a_row && !placed) data[i].point.x = (double)i;
    }
    ArgandPlotOptions o;
    memset(&o, 0, sizeof o);
    o.kind = kind;
    o.data = n ? data : NULL;
    o.count = n;
    o.data_limit = (size_t)argand_scene_integer(argand_scene_get(a, "dataLimit"));
    o.sample_stride = (size_t)argand_scene_integer(argand_scene_get(a, "sampleStride"));
    const ArgandSceneArg domain = argand_scene_get(a, "domain");
    o.domain = (ArgandPlotBounds){.x = {.min = argand_scene_number(argand_scene_member(argand_scene_member(domain, "x"), "min")),
                               .max = argand_scene_number(argand_scene_member(argand_scene_member(domain, "x"), "max"))},
                              .y = {.min = argand_scene_number(argand_scene_member(argand_scene_member(domain, "y"), "min")),
                               .max = argand_scene_number(argand_scene_member(argand_scene_member(domain, "y"), "max"))}};
    /* An axis of which nothing is said is fitted to the data: a span from 0 to 0 shows none of it. */
    const bool round = kind == ARGAND_PLOT_PIE || kind == ARGAND_PLOT_DONUT;
    const ArgandSceneArg auto_x = argand_scene_get(a, "autoX"), auto_y = argand_scene_get(a, "autoY");
    o.auto_x = argand_scene_present(auto_x) ? argand_scene_bool(auto_x) : !round && !argand_scene_present(argand_scene_member(domain, "x"));
    o.auto_y = argand_scene_present(auto_y) ? argand_scene_bool(auto_y) : !round && !argand_scene_present(argand_scene_member(domain, "y"));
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
    else r = scene_place(c, argand_plot_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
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
    PRP_INK("foreground", INK("bright"), ARGAND_PROPERTY_FOREGROUND, NULL),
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
    FLD("fit", ARGAND_SCENE_CHOICE, 0, 0, 0, "keep grow fill", NULL,
        "keep: the digits keep their proportions; segments take the largest size that fits, the other faces their scale or a smaller one, "
        "and what fits in no shape is plain text. grow: the other faces grow too. fill: segments are stretched over the whole space, "
        "other faces are cut off."),
    FLD("across", ARGAND_SCENE_CHOICE, 0, 0, 0, "auto start middle end", NULL,
        "Where the digits stand in the width that is left over. auto: the middle for segments, for grow and for what had to become smaller, else the start."),
    FLD("down", ARGAND_SCENE_CHOICE, 0, 0, 0, "auto start middle end", NULL, "The same in the height that is left over."),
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
    o.fit = (ArgandDigitsFit)argand_scene_choice(argand_scene_get(a, "fit"));
    o.across = (ArgandDigitsPlace)argand_scene_choice(argand_scene_get(a, "across"));
    o.down = (ArgandDigitsPlace)argand_scene_choice(argand_scene_get(a, "down"));
    const ArgandResult paint = scene_sample_paint_of(c, argand_scene_get(a, "samplePaint"), &o.sample_paint);
    if (paint) return paint;
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_digits_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return scene_place(c, argand_digits_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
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
    return scene_place(c, argand_notification_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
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
    return scene_place(c, r ? r : argand_window_workspace_set_max_windows(tree, out, most), &out);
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
        p->title.letters = scene_letters_in(title);
        const ArgandResult read = scene_link_of(c, "panel", argand_scene_member(title, "link"), &p->title.link);
        if (read) return read;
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
    return scene_place(c, r, &out);
}

/* ---- viewport, editor, caller content ---- */

static const ArgandSceneField scroll_fields[] = {
    FLD("columns", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Columns to the right."),
    FLD("rows", ARGAND_SCENE_INTEGER, B, 0, UINT32_MAX, NULL, NULL, "Rows down. More than there are is the end."),
};
static const ArgandSceneField viewport_fields[] = {
    FLD("scrollColumns", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("scrollRows", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    OBJ("requested", scroll_fields, "Scroll offset from the content origin."),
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
    return scene_place(c, argand_viewport_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), o, &out), &out);
}

static const ArgandSceneField editor_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Initial document, used when the element is created."),
    FLD("lines", ARGAND_SCENE_CHOICE, 0, 0, 0, "multiline single-line", NULL, NULL),
    FLD("readOnly", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("private", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The text is never copied or cut to the clipboard. Used when the element is created. A saved scene still holds the text."),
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

const ArgandEditor *scene_editor_of(const Element *e)
{
    return e->memory && e->memory->release == editor_release ? *(ArgandEditor **)e->memory->data : NULL;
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
        if ((r = argand_editor_set_private(*editor, argand_scene_bool(argand_scene_get(a, "private"))))) return r;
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
    return scene_place(c, argand_editor_view_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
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
    return scene_place(c, r, &out);
}


#define EL(name_, help_, fields_, apply_, realizes_) \
    {.name = name_, .help = help_, .kind = ARGAND_SCENE_OP_ELEMENT, .fields = fields_, .field_count = COUNT(fields_), .check = NULL, .apply = apply_, .user = NULL, .flags = 0, .realizes = realizes_, .save = NULL, .load = NULL, .collect = NULL}

ArgandResult scene_register_components(ArgandScene *scene)
{
    const ArgandSceneOp ops[] = {
        EL("panel", "A fill, optional frame and title around at most one child.", panel_fields, op_panel,
           "argand_panel_mount argand_panel_set"),
        EL("glass-panel", "A pane of glass over what lies beneath it: tinted, frosted, moved aside, with an optional frame and title around at most one child.",
           glass_panel_fields, op_glass_panel, "argand_glass_panel_mount argand_glass_panel_set argand_paint_glass argand_surface_glass"),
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
        {.name = "form", .help = "Fields with their rules, each error under its field, the first wrong one brought into view; on one page or in steps. "
                                 "Its events are form-changed, form-submitted, form-refused, form-cancelled and form-stepped.",
         .kind = ARGAND_SCENE_OP_ELEMENT, .fields = form_fields, .field_count = COUNT(form_fields), .check = NULL, .apply = op_form, .user = NULL, .flags = 0,
         .realizes = "argand_form_mount argand_form_configure argand_form_get argand_form_set argand_form_go", .save = save_form, .load = load_form, .collect = NULL},
        EL("code", "The text of a program in color, with or without numbered lines. Put it into a viewport to scroll it.", code_fields, op_code,
           "argand_code_mount argand_code_configure"),
        EL("markdown", "Markdown: headings, lists, quotes, code, tables, links. Put it into a viewport to scroll it. Text may still be arriving.",
           markdown_fields, op_markdown, "argand_markdown_mount argand_markdown_configure"),
        EL("table", "A data table with a pinned header and selectable, sortable rows, supplied together or by index.", table_fields, op_table,
           "argand_table_mount argand_table_configure"),
        EL("lane-view", "Lanes over time: a line for each thing that goes on, with marks for when it did. Zoom with Ctrl and the wheel, drag to go along. "
           "Its events are mark-selected, mark-activated, mark-pointed, lanes-viewed, lanes-cursor and lanes-scrolled.", lane_fields, op_lanes,
           "argand_lanes_mount argand_lanes_configure"),
        EL("diff-view", "What became of a text: two texts or a patch, in one column or side by side, with what changed within a line marked and the rest folded. "
           "Its events are diff-selected, diff-activated, diff-folded, diff-unfolded and diff-scrolled.", diff_fields, op_diff,
           "argand_diff_view_mount argand_diff_view_configure argand_diff_view_set argand_diff_view_fold"),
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
