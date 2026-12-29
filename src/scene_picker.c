/* The color picker as scene elements: the whole of it, and its field, wheel, track and swatches alone, which can show one
 * color together. What a person does with it becomes events, and the color chosen becomes the element's own, so the
 * next command, a snapshot and a rule find it there. */
#include "scene_fields.h"
#include "color_picker_internal.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* In the order of ArgandColorPickerWord. */
#define WORD(name_, help_) FLD(name_, ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, help_)
static const ArgandSceneField word_fields[] = {
    WORD("title", "Over a dialog, spaced out: COLOR."),
    WORD("keep", "The way out that keeps the color: enter: keep."),
    WORD("back", "The way out that does not: esc: put back."),
    WORD("now", "Beside the color as it is."),
    WORD("was", "Beside the color before."),
    WORD("notSet", "In place of the color before, where there was none."),
    WORD("hex", "Before the color typed."),
    WORD("alpha", "The alpha's name."),
    WORD("solid", "In place of the alpha's track with opaque: always 1 here."),
    WORD("outside", "Before the color shown for one that no screen shows."),
    WORD("nearest", "Before the nearest color a screen shows; its key is n."),
    WORD("outsideNearest", "Both in one line."),
    WORD("fewer", "With fewColors: this terminal shows fewer colors."),
    WORD("palettes", "The last tab; its first letter is its key."),
    WORD("colorsOf", "Before a palette's name."),
    WORD("take", "After a palette's name: click one to take it."),
    WORD("give", "With give: use this palette. Its key is u."),
    WORD("given", "With give, at the palette in use."),
    WORD("cannotGive", "After the name of a palette of no set in giveSets: cannot be used here."),
    WORD("complement", "Over the color opposite on the wheel."),
    WORD("split", "Over the two beside that one."),
    WORD("triad", "Over the two that share the wheel with it."),
    WORD("neighbors", "Over the two beside it on the wheel."),
    WORD("lighter", "Over the lighter one."),
    WORD("darker", "Over the darker one."),
    WORD("text", "Over the color for text on it."),
    WORD("matches", "Over all that go with it, in one column."),
    WORD("grey", "What is said of a grey, which has no hue to turn."),
    WORD("across", "After the channel that goes across: chroma across."),
    WORD("up", "After the one that goes up: lightness up."),
    WORD("round", "After the one round the wheel: hue round."),
    WORD("outward", "After the one to its edge: chroma outward."),
    WORD("badColor", "Why a color typed is not taken."),
    WORD("badNumber", "After the channel's name: takes a number."),
    WORD("copied", "Before the color copied."),
    WORD("hint", "At the foot: what the keys do."),
    WORD("hintMatches", "The same at the colors that go with it."),
    WORD("hintPalettes", "The same at the list of palettes."),
    WORD("hintSwatches", "The same at a palette's colors."),
};
typedef char every_word_has_a_field[COUNT(word_fields) == ARGAND_COLOR_WORDS ? 1 : -1];
#undef WORD

#define NAMES(n, words, help_) {.name = n, .type = ARGAND_SCENE_CHOICE, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = words, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 16, .property = 0}
#define SPACES "srgb linear-srgb hsl hsv oklab oklch cmyk"
#define STYLES "finest cell half-block quadrant sextant octant wedge braille shapes"
#define CHANNELS "lightness chroma hue saturation value red green blue a b cyan magenta yellow black alpha"
/* The roles the picker draws with. */
#define ROLE(name_, help_) FLD(name_, ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, help_)
static const ArgandSceneField role_fields[] = {
    ROLE("ink", "Under what is typed, the words on the tab in use, and the page that a wheel's edge runs into."), ROLE("deep", "Under the tabs, the color typed and the edges of a picture."), ROLE("raised", "What a dialog lies on."),
    ROLE("line", "Buttons, the mark in the list and its bar."), ROLE("dim", "Hints and labels."), ROLE("text", "Names and values."), ROLE("bright", "What has the keys."),
    ROLE("b", "The dialog's frame toward its far corner."), ROLE("c", "The tab in use, the letters that are keys, and the marks."), ROLE("warn", "A color that no screen shows, and what is refused."),
};
static const ArgandPageRole role_of_field[] = {ARGAND_PAGE_INK, ARGAND_PAGE_DEEP, ARGAND_PAGE_RAISED, ARGAND_PAGE_LINE, ARGAND_PAGE_DIM, ARGAND_PAGE_TEXT, ARGAND_PAGE_BRIGHT, ARGAND_PAGE_B, ARGAND_PAGE_C, ARGAND_PAGE_WARN};
typedef char every_role_has_a_field[COUNT(role_fields) == COUNT(role_of_field) ? 1 : -1];
#undef ROLE
static const ArgandSceneField own_palette_fields[] = {
    FLD("name", ARGAND_SCENE_STRING, R, 0, 0, NULL, NULL, "What the list calls it."),
    {.name = "colors", .type = ARGAND_SCENE_COLOR, .flags = ARGAND_SCENE_LIST | R, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Its colors, in their order.", .fields = NULL, .field_count = 0,
     .min_items = 1, .max_items = 256, .property = 0},
    FLD("ground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "What its page lies on; shown after the colors."),
    FLD("ink", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "What is written on that."),
};
#define COLOR_FIELD FLD("color", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, "\"#60aaf3\"", "The color. What a person chooses takes its place.")
#define SPACE_FIELD FLD("space", ARGAND_SCENE_CHOICE, 0, 0, 0, SPACES, NULL, "The color space it works in. Absent: the one the color is written in, or OKLCH for digits.")
#define STYLE_FIELD FLD("glyphs", ARGAND_SCENE_CHOICE, 0, 0, 0, STYLES, NULL, "What its pictures are drawn with. A tree with a glyph style of its own has that.")
#define PAGE_FIELD FLD("page", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The palette the picker itself is drawn in: a page palette by name, or a shipped one by id. Absent: velvet."), \
    OBJ("colors", role_fields, "The picker's own colors by role, over those of page.")
#define WITH_FIELD FLD("with", ARGAND_SCENE_ELEMENT, 0, 0, 0, NULL, NULL, "Another picker, or piece of one, whose color this shows and changes: the color is kept there, and the events are its.")
#define GAMUT_FIELD FLD("gamut", ARGAND_SCENE_CHOICE, 0, 0, 0, "clip reduce-chroma", NULL, "What a color outside sRGB is shown as: clipped, or with its chroma reduced until a screen shows it.")
#define SETS_FIELD NAMES("paletteSets", "own pages shipped", "Which palettes are offered: your own, the page palettes and the shipped ones. Absent or empty: all.")
#define OWN_FIELD LST("palettes", own_palette_fields, 0, 64, "Palettes of your own, before the others.")

static const ArgandSceneField picker_fields[] = {
    COLOR_FIELD, SPACE_FIELD, WITH_FIELD, GAMUT_FIELD, STYLE_FIELD, PAGE_FIELD,
    FLD("form", ARGAND_SCENE_CHOICE, 0, 0, 0, "sheet wheel column strip", NULL, "All of it in two columns, the same with hue round a wheel, one column for the side of a page, or a row for each channel."),
    NAMES("parts", "spaces compare field tracks alpha entry matches palettes hints", "What it has, of a sheet, a wheel or a column. Absent or empty: everything."),
    NAMES("spaces", SPACES, "The color spaces offered. Absent or empty: all seven."),
    SETS_FIELD, OWN_FIELD,
    FLD("give", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A palette can be given to the program: u or a click raises palette-given."),
    FLD("given", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The palette in use, which the list marks, by the name palette-given has."),
    NAMES("giveSets", "own pages shipped", "Which sets can be given. Absent or empty: all."),
    FLD("dialog", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "It stands over a page: a frame, a title, Enter to keep the color and Escape to put it back."),
    FLD("opaque", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The color has no alpha."),
    FLD("fewColors", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The screen shows fewer colors than the picker, which says so."),
    FLD("title", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "What the color is for, beside the first word of a dialog."),
    OBJ("words", word_fields, "Your own words in place of the stock ones. A word can have shorter forms after line breaks: the first that fits is written."),
};
static const ArgandSceneField field_fields[] = { COLOR_FIELD, SPACE_FIELD, WITH_FIELD, GAMUT_FIELD, STYLE_FIELD, PAGE_FIELD };
static const ArgandSceneField track_fields[] = {
    COLOR_FIELD, SPACE_FIELD, WITH_FIELD, GAMUT_FIELD, STYLE_FIELD, PAGE_FIELD,
    FLD("channel", ARGAND_SCENE_CHOICE, R, 0, 0, CHANNELS, NULL, "The channel it sets, one that the color space has, or alpha."),
};
static const ArgandSceneField swatch_fields[] = {
    COLOR_FIELD, SPACE_FIELD, WITH_FIELD, GAMUT_FIELD, PAGE_FIELD, SETS_FIELD, OWN_FIELD,
    FLD("palette", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The palette whose colors stand here: one of your own or a page palette by name, or a shipped one by id. Absent: the first."),
};

static const struct { const char *op; ArgandColorPickerForm form; } kinds[] = {
    {"color-picker", ARGAND_COLOR_PICKER_SHEET}, {"color-field", ARGAND_COLOR_PICKER_FIELD_ONLY}, {"color-wheel", ARGAND_COLOR_PICKER_WHEEL_ONLY},
    {"color-track", ARGAND_COLOR_PICKER_TRACK_ONLY}, {"color-swatches", ARGAND_COLOR_PICKER_SWATCHES_ONLY}};

static bool is_picker(const Element *e)
{
    for (size_t i = 0; i < COUNT(kinds); ++i) if (!strcmp(e->op, kinds[i].op)) return true;
    return false;
}

/* The element that keeps the color of this one: itself, or the one it names. */
static Element *keeper_of(const Model *m, const Element *e)
{
    const uint32_t with = argand_json_field(e->args, 0, "with");
    if (with == ARGAND_JSON_NONE || argand_json_token(e->args, with)->type != ARGAND_JSON_STRING) return scene_element(m, e->id);
    return scene_element_at(m, e->args, with);
}

/* Every other element that shows the keeper's color has it too. */
static ArgandResult share(ArgandTree *tree, const Model *m, const Element *keeper, ArgandColor color)
{
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; i < m->element_count && !r; ++i) {
        const Element *e = m->elements[i];
        ArgandColor now;
        if (e != keeper && is_picker(e) && keeper_of(m, e) == keeper && e->node.tree && !e->fresh && !argand_color_picker_view_get(tree, e->node, &now)) r = argand_picker_view_take(tree, e->node, color);
    }
    return r;
}

/* With the space and the channels it is written in, where it is; *digits says it is written as #rrggbb or a number. */
static ArgandColor color_of_arg(ArgandSceneArg arg, bool *digits)
{
    uint32_t at;
    const ArgandJson *j = argand_scene_json(arg, &at);
    const uint32_t space = j ? argand_json_field(j, at, "space") : ARGAND_JSON_NONE, channels = j ? argand_json_field(j, at, "channels") : ARGAND_JSON_NONE,
                   alpha = j ? argand_json_field(j, at, "alpha") : ARGAND_JSON_NONE;
    char name[16];
    ArgandColor color = {.alpha = 1};
    *digits = space == ARGAND_JSON_NONE || channels == ARGAND_JSON_NONE || argand_json_string(j, space, name, sizeof name, NULL) || argand_color_space_parse(name, &color.space);
    if (*digits) return argand_color_from_rgba(argand_scene_color(arg));
    uint32_t item = argand_json_first(j, channels);
    for (uint32_t k = 0; k < argand_color_channel_count(color.space) && item != ARGAND_JSON_NONE; ++k, item = argand_json_after(j, channels, item)) color.channel[k] = argand_json_token(j, item)->number;
    if (alpha != ARGAND_JSON_NONE) color.alpha = argand_json_token(j, alpha)->number;
    return color;
}

static uint32_t bits_of(ArgandSceneArg list)
{
    uint32_t bits = 0;
    for (size_t i = 0; i < argand_scene_items(list); ++i) bits |= 1u << argand_scene_choice(argand_scene_item(list, i));
    return bits;
}

static char *copy_text(ArgandSceneContext *c, ArgandSceneArg arg, ArgandResult *r)
{
    void *out = NULL;
    if (!argand_scene_present(arg) || *r) return NULL;
    const ArgandByteView text = argand_scene_text(arg);
    if (!(*r = argand_scene_context_keep(c, text.count + 1, &out)) && text.count) memcpy(out, text.data, text.count);
    return out;
}

/* The palettes it offers, and the index a name has among them. */
typedef struct Offered { const ArgandNamedPalette *own; size_t count; uint32_t sets; } Offered;

static ArgandResult offer(ArgandSceneContext *c, const ArgandSceneArgs *a, Offered *out)
{
    const ArgandSceneArg list = argand_scene_get(a, "palettes");
    out->count = argand_scene_items(list);
    out->sets = bits_of(argand_scene_get(a, "paletteSets"));
    if (!out->count) return ARGAND_RESULT_OK;
    void *own, *memory;
    size_t colors = 0;
    for (size_t i = 0; i < out->count; ++i) colors += argand_scene_items(argand_scene_member(argand_scene_item(list, i), "colors"));
    ArgandResult r = argand_scene_context_keep(c, out->count * sizeof(ArgandNamedPalette), &own);
    if (r || (r = argand_scene_context_keep(c, colors * sizeof(ArgandRgba), &memory))) return r;
    ArgandNamedPalette *palettes = own;
    ArgandRgba *at = memory;
    for (size_t i = 0; i < out->count; ++i) {
        const ArgandSceneArg one = argand_scene_item(list, i), given = argand_scene_member(one, "colors"), ground = argand_scene_member(one, "ground"), ink = argand_scene_member(one, "ink");
        const size_t n = argand_scene_items(given);
        palettes[i].name = argand_scene_text(argand_scene_member(one, "name"));
        if (!palettes[i].name.count) return argand_scene_context_fail(c, "palettes", "A palette needs a name");
        for (size_t k = 0; k < i; ++k)
            if (palettes[k].name.count == palettes[i].name.count && !memcmp(palettes[k].name.data, palettes[i].name.data, palettes[i].name.count)) return argand_scene_context_fail(c, "palettes", "Two palettes have one name");
        palettes[i].colors = (ArgandPaletteView){at, n};
        for (size_t k = 0; k < n; ++k) *at++ = argand_scene_color(argand_scene_item(given, k));
        if (argand_scene_present(ground)) palettes[i].background = argand_scene_color(ground);
        if (argand_scene_present(ink)) palettes[i].ink = argand_scene_color(ink);
    }
    out->own = palettes;
    return ARGAND_RESULT_OK;
}

static bool index_of(const Offered *o, ArgandByteView name, size_t *out)
{
    const uint32_t sets = o->sets ? o->sets : 7;
    size_t first = 0, k;
    char text[64];
    if (sets & ARGAND_COLOR_PICKER_OWN) {
        for (k = 0; k < o->count; ++k) if (o->own[k].name.count == name.count && !memcmp(o->own[k].name.data, name.data, name.count)) { *out = k; return true; }
        first = o->count;
    }
    if (!name.count || name.count >= sizeof text) return false;
    memcpy(text, name.data, name.count);
    text[name.count] = 0;
    if (sets & ARGAND_COLOR_PICKER_PAGES) {
        if (!argand_page_palette_find(text, &k)) { *out = first + k; return true; }
        first += argand_page_palette_count();
    }
    if (!(sets & ARGAND_COLOR_PICKER_SHIPPED) || argand_shipped_palette_find(name, &k)) return false;
    *out = first + k;
    return true;
}

typedef struct PickerMemory { bool set; ArgandColor applied; } PickerMemory;

static ArgandResult op_picker(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    const ArgandColorPickerForm only = *(const ArgandColorPickerForm *)user;
    ArgandTree *tree = argand_scene_context_tree(c);
    ArgandColorPickerOptions o = {.form = only != ARGAND_COLOR_PICKER_SHEET ? only : (ArgandColorPickerForm)argand_scene_choice(argand_scene_get(a, "form"))};
    Offered offered = {0};
    PickerMemory *memory;
    void *place_of;
    ArgandResult r = argand_scene_context_memory(c, sizeof *memory, NULL, &place_of);
    if (!r) r = offer(c, a, &offered);
    if (r) return r;
    memory = place_of;

    /* The color: its own, or that of the element it goes with. */
    const ArgandSceneArg with = argand_scene_get(a, "with"), color_arg = argand_scene_get(a, "color"), space_arg = argand_scene_get(a, "space");
    const Element *keeper = NULL;
    bool digits;
    ArgandColor color = color_of_arg(color_arg, &digits);
    const ArgandColor written = color;
    if (argand_scene_present(with)) {
        keeper = keeper_of(c->model, c->element);
        digits = false;
        if (argand_json_field(c->element->args, 0, "color") != ARGAND_JSON_NONE) return argand_scene_context_fail(c, "color", "The color is kept by the element named in with");
        if (keeper == scene_element(c->model, c->element->id)) return argand_scene_context_fail(c, "with", "An element does not go with itself");
        if (keeper && (!is_picker(keeper) || argand_json_field(keeper->args, 0, "with") != ARGAND_JSON_NONE)) return argand_scene_context_fail(c, "with", "A color picker, or a piece of one, that keeps its own color required");
        /* One that is not there yet hands its color over when it is. */
        if (keeper && (!keeper->node.tree || keeper->fresh || argand_color_picker_view_get(tree, keeper->node, &color))) keeper = NULL;
    }
    if (digits) (void)argand_picker_to(&color, ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP);
    if (argand_scene_present(space_arg)) {
        const uint32_t space = (uint32_t)argand_scene_choice(space_arg);
        o.spaces = 1u << space;
        if (!argand_picker_to(&color, (ArgandColorSpace)space, (ArgandGamutPolicy)argand_scene_choice(argand_scene_get(a, "gamut")))) return argand_scene_context_fail(c, "color", "The color has no place in that space");
    }

    o.parts = bits_of(argand_scene_get(a, "parts"));
    if (argand_scene_items(argand_scene_get(a, "spaces"))) {
        const uint32_t spaces = bits_of(argand_scene_get(a, "spaces"));
        if (o.spaces & ~spaces) return argand_scene_context_fail(c, "space", "Not one of the spaces offered");
        /* It opens in its own and offers the others. */
        o.spaces = spaces;
    } else if (only == ARGAND_COLOR_PICKER_SHEET) o.spaces = 0;
    const ArgandSceneArg glyphs = argand_scene_get(a, "glyphs"), page = argand_scene_get(a, "page"), channel = argand_scene_get(a, "channel");
    if (argand_scene_present(glyphs)) {
        static const ArgandGlyphStyle styles[] = {ARGAND_GLYPHS_FINEST, ARGAND_GLYPHS_CELL, ARGAND_GLYPHS_HALF_BLOCK, ARGAND_GLYPHS_QUADRANT, ARGAND_GLYPHS_SEXTANT, ARGAND_GLYPHS_OCTANT, ARGAND_GLYPHS_WEDGE, ARGAND_GLYPHS_BRAILLE, ARGAND_GLYPHS_SHAPES};
        o.glyphs = styles[argand_scene_choice(glyphs)];
    }
    ArgandPagePalette drawn;
    if ((r = argand_page_palette_get(0, &drawn)) || (argand_scene_present(page) && (r = scene_page_palette(c, "page", page, &drawn)))) return r;
    for (size_t k = 0; k < COUNT(role_fields); ++k) {
        const ArgandSceneArg role = argand_scene_member(argand_scene_get(a, "colors"), role_fields[k].name);
        if (argand_scene_present(role)) drawn.roles[role_of_field[k]] = argand_scene_color(role);
    }
    o.page = &drawn;
    if (argand_scene_present(channel)) {
        static const char *const names[] = {"lightness", "chroma", "hue", "saturation", "value", "red", "green", "blue", "a", "b", "cyan", "magenta", "yellow", "black"};
        const size_t which = argand_scene_choice(channel);
        ArgandColorChannel of;
        uint32_t k = 0;
        if (which >= COUNT(names)) k = ARGAND_COLOR_PICKER_ALPHA_CHANNEL;
        else {
            while (k < argand_color_channel_count(color.space) && (argand_color_channel(color.space, k, &of) || strcmp(of.name, names[which]))) ++k;
            if (k == argand_color_channel_count(color.space)) return argand_scene_context_fail(c, "channel", "The color space has no such channel");
            o.spaces = 1u << color.space;
        }
        o.channel = k;
    }
    o.palette_sets = offered.sets;
    o.palettes = offered.own;
    o.palette_count = offered.count;
    const ArgandSceneArg palette = argand_scene_get(a, "palette"), given = argand_scene_get(a, "given");
    if (argand_scene_present(palette) && !index_of(&offered, argand_scene_text(palette), &o.palette)) return argand_scene_context_fail(c, "palette", "None of the palettes offered has that name");
    if (argand_scene_text(given).count) {
        if (!index_of(&offered, argand_scene_text(given), &o.given)) return argand_scene_context_fail(c, "given", "None of the palettes offered has that name");
        ++o.given;
    }
    o.give = argand_scene_bool(argand_scene_get(a, "give"));
    o.give_sets = bits_of(argand_scene_get(a, "giveSets"));
    o.gamut = (ArgandGamutPolicy)argand_scene_choice(argand_scene_get(a, "gamut"));
    o.dialog = argand_scene_bool(argand_scene_get(a, "dialog"));
    o.opaque = argand_scene_bool(argand_scene_get(a, "opaque"));
    o.few_colors = argand_scene_bool(argand_scene_get(a, "fewColors"));
    o.title = copy_text(c, argand_scene_get(a, "title"), &r);
    const ArgandSceneArg words = argand_scene_get(a, "words");
    const char *told[ARGAND_COLOR_WORDS] = {0};
    for (size_t k = 0; k < ARGAND_COLOR_WORDS; ++k) told[k] = copy_text(c, argand_scene_member(words, word_fields[k].name), &r);
    if (r) return r;
    o.words = told;

    /* A color that is written once and chosen since stays the one chosen; one that comes from a value follows it. */
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandNodeId out = node;
    const bool new_color = !memory->set || !argand_picker_same(memory->applied, written) || memory->applied.alpha != written.alpha;
    if (!node.tree) r = scene_place(c, argand_color_picker_view_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &o, color, &out), &out);
    else if (!(r = argand_color_picker_view_configure(tree, node, &o))) {
        if (keeper) r = argand_picker_view_take(tree, node, color);
        else if (new_color && !argand_scene_present(with)) r = argand_color_picker_view_set(tree, node, digits ? written : color);
    }
    if (r == ARGAND_RESULT_INVALID_ARGUMENT) return argand_scene_context_fail(c, NULL, "The color picker refused its options");
    if (r) return r;
    *memory = (PickerMemory){true, written};
    if (argand_scene_present(with)) return ARGAND_RESULT_OK;
    ArgandColor now;
    if ((r = argand_color_picker_view_get(tree, out, &now))) return r;
    return share(tree, c->model, scene_element(c->model, c->element->id), now);
}

/* ---- what a person does ---------------------------------------------- */

static void write_color(ArgandJsonWriter *w, ArgandColor color)
{
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "space"); argand_json_write_text(w, argand_color_space_name(color.space));
    argand_json_write_key(w, "channels");
    argand_json_write_begin(w, '[');
    for (uint32_t k = 0; k < argand_color_channel_count(color.space); ++k) argand_json_write_number(w, color.channel[k]);
    argand_json_write_end(w);
    argand_json_write_key(w, "alpha"); argand_json_write_number(w, color.alpha);
    argand_json_write_end(w);
}

static ArgandResult raise(ArgandScene *s, Model *m, const char *from, const char *what, double value, ArgandJsonWriter *w)
{
    ArgandJson *payload = NULL;
    ArgandResult r = argand_json_writer_status(w);
    if (!r) r = argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_writer_view(w), &s->options.json, &payload, NULL);
    char *path = r ? NULL : scene_built(s, "%s/%s", from, what);
    if (!r && !path) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r) r = scene_intent_emit(s, m, path, value, payload, 0);
    scene_text_free(s, path);
    argand_json_destroy(payload);
    argand_json_writer_reset(w);
    return r;
}

/* The name a palette is asked for by: its own, a page palette's, or a shipped one's id. */
static ArgandResult raise_given(ArgandScene *s, Model *m, const Element *e, const char *from, uint32_t index, ArgandJsonWriter *w)
{
    uint32_t left = index, sets = 0;
    const ArgandJson *j = e ? e->args : NULL;
    const uint32_t own = j ? argand_json_field(j, 0, "palettes") : ARGAND_JSON_NONE, list = j ? argand_json_field(j, 0, "paletteSets") : ARGAND_JSON_NONE;
    static const char *const names[] = {"own", "pages", "shipped"};
    for (uint32_t at = list == ARGAND_JSON_NONE ? list : argand_json_first(j, list); at != ARGAND_JSON_NONE; at = argand_json_after(j, list, at))
        for (int k = 0; k < 3; ++k) if (argand_json_string_equal(j, at, names[k])) sets |= 1u << k;
    if (!sets) sets = 7;
    argand_json_write_begin(w, '{');
    const uint32_t mine = own == ARGAND_JSON_NONE || !(sets & ARGAND_COLOR_PICKER_OWN) ? 0 : argand_json_token(j, own)->count;
    ArgandPagePalette page;
    ArgandNamedPalette shipped;
    if (left < mine) {
        uint32_t at = argand_json_first(j, own);
        while (left--) at = argand_json_after(j, own, at);
        argand_json_write_key(w, "text"); argand_json_write_raw(w, argand_json_span(j, argand_json_field(j, at, "name")));
    } else if (left -= mine, sets & ARGAND_COLOR_PICKER_PAGES && !argand_page_palette_get(left, &page)) {
        argand_json_write_key(w, "text"); argand_json_write_text(w, page.name);
    } else if (!argand_shipped_palette_get(left - (sets & ARGAND_COLOR_PICKER_PAGES ? (uint32_t)argand_page_palette_count() : 0), &shipped)) {
        argand_json_write_key(w, "text"); argand_json_write_string(w, shipped.id);
    }
    argand_json_write_end(w);
    return raise(s, m, from, "palette-given", index, w);
}

ArgandResult scene_color_events(ArgandScene *s, Model *m, const Element *owner, const char *from, const ArgandColorPickerEvent *event)
{
    char text[ARGAND_COLOR_TEXT_BYTES], digits[16];
    const Element *keeper = owner && is_picker(owner) ? keeper_of(m, owner) : NULL;
    const uint32_t gamut = keeper ? argand_json_field(keeper->args, 0, "gamut") : ARGAND_JSON_NONE;
    const bool reduce = gamut != ARGAND_JSON_NONE && argand_json_string_equal(keeper->args, gamut, "reduce-chroma");
    const ArgandRgba shown = argand_picker_shown(event->color, reduce ? ARGAND_GAMUT_REDUCE_CHROMA : ARGAND_GAMUT_CLIP);
    const uint32_t value = (uint32_t)shown.red << 16 | (uint32_t)shown.green << 8 | shown.blue;
    const uint8_t alpha = (uint8_t)(event->color.alpha * 255 + 0.5);
    char *path = keeper ? scene_built(s, "/element/%s", keeper->id) : scene_built(s, "%s", from);
    if (!path) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandJsonWriter *w;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w);
    if (r) { scene_text_free(s, path); return r; }
    if (keeper && event->changes & ARGAND_COLOR_PICKER_CHANGED) {
        /* The color is the keeper's field from now on, in the space the keeper works in; one that a value gives stays the
         * value's, and is shown until the value changes. */
        ArgandColor color = event->color, now;
        const bool live = keeper->node.tree && !argand_color_picker_view_get(s->tree, keeper->node, &now);
        if (live && keeper != owner && argand_json_field(keeper->args, 0, "space") != ARGAND_JSON_NONE) (void)argand_picker_to(&color, now.space, ARGAND_GAMUT_CLIP);
        const uint32_t written = argand_json_field(keeper->args, 0, "color");
        if (written != ARGAND_JSON_NONE && argand_json_token(keeper->args, written)->type == ARGAND_JSON_OBJECT && argand_json_field(keeper->args, written, "expression") != ARGAND_JSON_NONE) {
            if (live) r = argand_picker_view_take(s->tree, keeper->node, color);
            if (!r) r = share(s->tree, m, keeper, color);
        } else {
            if (live) r = argand_picker_view_take(s->tree, keeper->node, color);
            argand_json_write_begin(w, '{');
            argand_json_write_key(w, "op"); argand_json_write_text(w, keeper->op);
            argand_json_write_key(w, "id"); argand_json_write_text(w, keeper->id);
            argand_json_write_key(w, "color"); write_color(w, color);
            argand_json_write_end(w);
            if (!r) r = argand_json_writer_status(w);
            if (!r) r = scene_run_text(s, m, argand_json_writer_view(w), path);
            argand_json_writer_reset(w);
        }
    }
    static const struct { uint32_t change; const char *what; } told[] = {
        {ARGAND_COLOR_PICKER_CHANGED, "color-changed"}, {ARGAND_COLOR_PICKER_KEPT, "color-kept"}, {ARGAND_COLOR_PICKER_LEFT, "color-left"}, {ARGAND_COLOR_PICKER_COPIED, "color-copied"}};
    if (!r) r = argand_color_format(event->color, text, sizeof text, NULL);
    snprintf(digits, sizeof digits, alpha == 255 ? "#%06x" : "#%06x%02x", (unsigned)value, (unsigned)alpha);
    for (size_t i = 0; i < COUNT(told) && !r; ++i) {
        if (!(event->changes & told[i].change)) continue;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "text"); argand_json_write_text(w, told[i].change == ARGAND_COLOR_PICKER_COPIED ? event->text : digits);
        argand_json_write_key(w, "words"); argand_json_write_text(w, text);
        argand_json_write_key(w, "color"); write_color(w, event->color);
        argand_json_write_end(w);
        r = raise(s, m, path, told[i].what, value, w);
    }
    if (!r && event->changes & ARGAND_COLOR_PICKER_GIVEN) r = raise_given(s, m, owner, path, event->palette, w);
    argand_json_writer_destroy(w);
    scene_text_free(s, path);
    return r;
}

ArgandResult scene_register_pickers(ArgandScene *scene)
{
#define EL(at, help_, fields_) {.name = kinds[at].op, .help = help_, .kind = ARGAND_SCENE_OP_ELEMENT, .fields = fields_, .field_count = COUNT(fields_), .check = NULL, .apply = op_picker, \
                                .user = (void *)(uintptr_t)&kinds[at].form, .flags = 0, .realizes = "argand_color_picker_view_mount argand_color_picker_view_configure argand_color_picker_view_set", .save = NULL, .load = NULL, .collect = NULL}
    const ArgandSceneOp ops[] = {
        EL(0, "A color picker: one color in seven color spaces, typed, dragged, or taken from a palette or from the colors that go with it.", picker_fields),
        EL(1, "The field of a color picker alone: two channels of the color, over all of its cells.", field_fields),
        EL(2, "The wheel of a color picker alone: hue round it, and chroma or saturation to its edge.", field_fields),
        EL(3, "One track of a color picker alone: a channel of the color, or its alpha.", track_fields),
        EL(4, "The colors of one palette to take one from.", swatch_fields),
    };
#undef EL
    for (size_t i = 0; i < COUNT(ops); ++i) {
        const ArgandResult r = argand_scene_register(scene, &ops[i]);
        if (r) return r;
    }
    return ARGAND_RESULT_OK;
}
