/* The ops of gradient_fill.h: gradient-fill and gradient-text. */
#include "scene_fields.h"

#include <argand/color_reduction.h>
#include <argand/gradient_fill.h>

#include <string.h>

/* A tuple and not a list, so that either number can be an expression. */
static const ArgandSceneField point_items[] = {
    FLD("x", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "Cells to the right of the element's upper left corner."),
    FLD("y", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "Rows below the element's upper left corner."),
};
#define POINT(n, help_) {.name = n, .type = ARGAND_SCENE_TUPLE, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = point_items, .field_count = 2, .min_items = 0, .max_items = 0, .property = 0}
#define STOPS(help_) {.name = "stops", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST | ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = stop_fields, .field_count = COUNT(stop_fields), .min_items = 1, .max_items = ARGAND_GRADIENT_STOPS, .property = 0}

static const ArgandSceneField stop_fields[] = {
    FLD("position", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "Where the stop sits along the gradient, 0 to 1; equal positions make a hard stop."),
    FLD("color", ARGAND_SCENE_COLOR, R, 0, 0, NULL, NULL, "The stop's color."),
    FLD("easing", ARGAND_SCENE_CHOICE, 0, 0, 0, EASINGS, NULL, "How the color moves from this stop to the next."),
};

#define ADDRESS FLD("address", ARGAND_SCENE_CHOICE, 0, 0, 0, "pad repeat reflect", NULL, "Beyond the ends of the line: hold the last color, start again, or run back.")
#define SWEEP \
    STOPS("The colors along the line, in order."), \
    ADDRESS, \
    FLD("shape", ARGAND_SCENE_CHOICE, 0, 0, 0, "linear radial conic diamond", NULL, "Along a line, in circles, around a point, or in diamonds."), \
    POINT("from", "Where the gradient begins, [x, y] in cells from the upper left corner; the center of all shapes but the line."), \
    POINT("to", "Where it ends, [x, y] in cells. Without the two a line runs from left to right, the others from the center to the right edge."), \
    OBJ("interpolation", scene_interpolation_fields, "How colors mix between stops. Without a space it is oklab, or oklch where hue names a direction; without a gamut reduce-chroma."), \
    OBJ("composite", scene_composite_fields, "How the gradient lies over what is beneath. Without a space it is oklab, or oklch where hue names a direction; without a gamut reduce-chroma."), \
    FLD("aspect", ARGAND_SCENE_NUMBER, B, 0, 1e6, NULL, NULL, "The height of a cell over its width; zero is what the terminal says, or 2.")
#define GLYPHS SCENE_GLYPH_SET_LIST("Target cell: the characters that may draw the edges; none is the look of the scene. Shapes, shapes-sextants and glow each stand alone, and shades alone has shapes beside it.")

#define DEPTH FLD("depth", ARGAND_SCENE_CHOICE, 0, 0, 0, "terminal truecolor xterm256 ansi16 mono", NULL, "Target cell: the colors that the characters mix: what the terminal shows, or a palette by name, or none.")

static const ArgandSceneField ground_fields[] = {
    STOPS("The colors along the line, in order."), ADDRESS,
};
static const ArgandSceneField fill_fields[] = {
    SWEEP,
    FLD("target", ARGAND_SCENE_CHOICE, 0, 0, 0, "background foreground both cell", NULL, "The ground of each cell, the characters beneath, both, or finer than a cell with characters of its own."),
    GLYPHS, DEPTH,
    OBJ("background", ground_fields, "Target both: other colors for the ground."),
    FLD("offset", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "Target both: how far the ground is ahead of the characters, in lengths of the gradient."),
};
static const ArgandSceneField under_fields[] = {
    SWEEP,
    FLD("target", ARGAND_SCENE_CHOICE, 0, 0, 0, "background cell", NULL, "The ground of each cell, or finer than a cell with characters of its own."),
    GLYPHS, DEPTH,
};
static const ArgandSceneField text_fields[] = {
    PRP("text", ARGAND_SCENE_STRING, ARGAND_PROPERTY_TEXT, "UTF-8 text."),
    SWEEP,
    OBJ("under", under_fields, "A gradient behind the text, over the whole element."),
    OBJ("width", width_fields, "How wide ambiguous characters and emoji are measured."),
    FLD("wrap", ARGAND_SCENE_CHOICE, 0, 0, 0, "none word cluster group", NULL, "none keeps one line; word wraps at spaces; cluster wraps anywhere; group wraps where two spaces stand, so hints of keys stay whole."),
    FLD("align", ARGAND_SCENE_CHOICE, 0, 0, 0, "start center end", NULL, "Where lines sit: at the start, centered, or at the end."),
    FLD("direction", ARGAND_SCENE_CHOICE, 0, 0, 0, "auto ltr rtl", NULL, "Text direction: auto from the text, left to right, or right to left."),
    FLD("tabStop", ARGAND_SCENE_INTEGER, B, 1, 256, NULL, "4", "Columns between tab stops, 1 to 256."),
    FLD("ellipsis", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "End a cut line with an ellipsis."),
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Beneath the gradient on the letters, where that is translucent; absent is white."),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "A plain color behind the text."),
    LINK_FIELD,
    LETTERS_FIELDS,
};

/* A record of this element: read from its arguments, or from an object in them. */
typedef struct From { const ArgandSceneArgs *args; ArgandSceneArg object; } From;

static ArgandSceneArg member(From from, const char *name)
{
    return from.args ? argand_scene_get(from.args, name) : argand_scene_member(from.object, name);
}

static ArgandResult gradient_of(ArgandSceneContext *c, From from, ArgandGradient *out)
{
    const ArgandSceneArg list = member(from, "stops");
    const size_t count = argand_scene_items(list);
    void *memory;
    const ArgandResult result = argand_scene_context_keep(c, count * sizeof(ArgandGradientStop), &memory);
    if (result) return result;
    ArgandGradientStop *stops = memory;
    for (size_t i = 0; i < count; ++i) {
        const ArgandSceneArg stop = argand_scene_item(list, i);
        stops[i] = (ArgandGradientStop){.position = argand_scene_number(argand_scene_member(stop, "position")),
                                        .color = argand_color_from_rgba(argand_scene_color(argand_scene_member(stop, "color"))),
                                        .from_here = (ArgandEasing)argand_scene_choice(argand_scene_member(stop, "easing"))};
    }
    *out = (ArgandGradient){.stops = stops, .count = count, .address = (ArgandPaintAddress)argand_scene_choice(member(from, "address"))};
    return ARGAND_RESULT_OK;
}

static ArgandPoint point_of(ArgandSceneArg list)
{
    if (!argand_scene_present(list)) return (ArgandPoint){0};
    return (ArgandPoint){argand_scene_number(argand_scene_item(list, 0)), argand_scene_number(argand_scene_item(list, 1))};
}

/* The depth by name. A palette by name is the one that color-reduction has under it. */
static ArgandResult terminal_of(ArgandSceneContext *c, ArgandSceneArg depth, const ArgandTerminalColors **out)
{
    enum { TERMINAL, TRUECOLOR, XTERM256, ANSI16, MONO };
    const unsigned named = argand_scene_choice(depth);
    if (named == TERMINAL) return ARGAND_RESULT_OK;
    typedef struct Kept { ArgandTerminalColors colors; ArgandColorReduction palette; } Kept;
    void *memory;
    ArgandResult result = argand_scene_context_keep(c, sizeof(Kept), &memory);
    if (result) return result;
    Kept *kept = memory;
    memset(kept, 0, sizeof *kept);
    kept->colors.depth = named == TRUECOLOR ? ARGAND_DEPTH_TRUECOLOR : named == MONO ? ARGAND_DEPTH_MONO : ARGAND_DEPTH_PALETTE;
    if (kept->colors.depth == ARGAND_DEPTH_PALETTE) {
        if ((result = argand_color_reduction(named == ANSI16 ? "ansi16" : "xterm256", &kept->palette))) return result;
        kept->colors.palette = (ArgandPaletteView){kept->palette.colors, kept->palette.count};
    }
    *out = &kept->colors;
    return ARGAND_RESULT_OK;
}

static ArgandResult fill_of(ArgandSceneContext *c, From from, ArgandGradientFill *out)
{
    ArgandGradientFill fill = {.shape = (ArgandGradientShape)argand_scene_choice(member(from, "shape")), .from = point_of(member(from, "from")),
                               .to = point_of(member(from, "to")), .aspect = argand_scene_number(member(from, "aspect"))};
    const ArgandResult result = gradient_of(c, from, &fill.gradient);
    if (result) return result;
    const ArgandSceneArg mix = member(from, "interpolation"), over = member(from, "composite");
    fill.glyphs = scene_glyph_sets_of(member(from, "glyphs"));
    const ArgandResult shown = terminal_of(c, member(from, "depth"), &fill.terminal);
    if (shown) return shown;
    if (argand_scene_present(mix)) {
        fill.interpolation = scene_interpolation_of(mix);
        if (!argand_scene_present(argand_scene_member(mix, "space"))) fill.interpolation.space = ARGAND_COLOR_DEFAULT;
        if (!argand_scene_present(argand_scene_member(mix, "gamut"))) fill.interpolation.gamut = ARGAND_GAMUT_DEFAULT;
        fill.set |= ARGAND_GRADIENT_SET_INTERPOLATION;
    }
    if (argand_scene_present(over)) {
        fill.composite = scene_composite_of(over);
        if (!argand_scene_present(argand_scene_member(over, "space"))) fill.composite.space = ARGAND_COLOR_DEFAULT;
        if (!argand_scene_present(argand_scene_member(over, "gamut"))) fill.composite.gamut = ARGAND_GAMUT_DEFAULT;
        fill.set |= ARGAND_GRADIENT_SET_COMPOSITE;
    }
    *out = fill;
    return ARGAND_RESULT_OK;
}

static ArgandResult op_fill(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandGradientFill fill;
    ArgandGradient ground;
    ArgandResult result = fill_of(c, (From){.args = a}, &fill);
    if (result) return result;
    fill.target = (ArgandGradientTarget)argand_scene_choice(argand_scene_get(a, "target"));
    fill.offset = argand_scene_number(argand_scene_get(a, "offset"));
    const ArgandSceneArg other = argand_scene_get(a, "background");
    if (argand_scene_present(other)) {
        if ((result = gradient_of(c, (From){.object = other}, &ground))) return result;
        fill.background = &ground;
    }
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_gradient_fill_set(argand_scene_context_tree(c), node, &fill);
    ArgandNodeId out;
    return scene_place(c, argand_gradient_fill_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &fill, &out), &out);
}

static ArgandResult op_text(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg text = argand_scene_get(a, "text"), under = argand_scene_get(a, "under");
    ArgandGradientTextOptions o = {.label = {.text = argand_scene_text(text), .style = label_style_of(text, true), .letters = scene_letters_of(a)}};
    ArgandGradientFill ground;
    ArgandResult result = scene_link_of(c, "link", argand_scene_get(a, "link"), &o.label.link);
    if (result || (result = fill_of(c, (From){.args = a}, &o.ink))) return result;
    if (argand_scene_present(under)) {
        if ((result = fill_of(c, (From){.object = under}, &ground))) return result;
        ground.target = argand_scene_choice(argand_scene_member(under, "target")) ? ARGAND_GRADIENT_CELL : ARGAND_GRADIENT_BACKGROUND;
        o.under = &ground;
    }
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_gradient_text_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return scene_place(c, argand_gradient_text_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

ArgandResult scene_register_gradients(ArgandScene *scene)
{
    const ArgandSceneOp ops[] = {
        {.name = "gradient-fill", .help = "A rectangle colored by a gradient: the ground, the characters beneath, or finer than a cell.", .kind = ARGAND_SCENE_OP_ELEMENT,
         .fields = fill_fields, .field_count = COUNT(fill_fields), .apply = op_fill, .realizes = "argand_gradient_fill_mount argand_gradient_fill_set argand_surface_fill_gradient"},
        {.name = "gradient-text", .help = "Text whose letters take a gradient, with another behind them if wanted.", .kind = ARGAND_SCENE_OP_ELEMENT,
         .fields = text_fields, .field_count = COUNT(text_fields), .apply = op_text, .realizes = "argand_gradient_text_mount argand_gradient_text_set"},
    };
    for (size_t i = 0; i < COUNT(ops); ++i) {
        const ArgandResult result = argand_scene_register(scene, &ops[i]);
        if (result) return result;
    }
    return ARGAND_RESULT_OK;
}
