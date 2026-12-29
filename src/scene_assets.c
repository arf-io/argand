/* Asset resources and their consumers: cell art (cells, ANSI, words),
 * TheDraw and outline fonts with their lettering, palette sets, paints,
 * materials, frames for panel meshes, and the cell-art element. Binary
 * resources arrive as base64 strings. */
#include "canvas_internal.h"
#include "cell_blend_internal.h"
#include "scene_fields.h"
#include "scene_image.h"
#include "scene_pattern.h"

#include <argand/canvas.h>
#include <argand/cell_art.h>
#include <argand/content.h>
#include <argand/material.h>
#include <argand/outline_font.h>
#include <argand/palette.h>
#include <argand/pattern_material.h>
#include <argand/stage_look.h>
#include <argand/tdf.h>

#include <stdlib.h>

#define NUM(n, help) FLD(n, ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, help)
#define INT(n, lo, hi, help) FLD(n, ARGAND_SCENE_INTEGER, B, lo, hi, NULL, NULL, help)
#define BOOL(n, help) FLD(n, ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, help)
#define COLOR(n, help) FLD(n, ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, help)
#define CHOICE(n, ch, help) FLD(n, ARGAND_SCENE_CHOICE, 0, 0, 0, ch, NULL, help)
#define STR(n, help) FLD(n, ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, help)
#define SPACES "srgb linear-srgb hsl hsv oklab oklch cmyk"
#define SAMPLINGS ARGAND_SAMPLING_NAMES
#define ART "art tdf-text outline-text"
#define US 86400000000.0

static double num(ArgandSceneArg o, const char *name) { return argand_scene_number(argand_scene_member(o, name)); }
static int64_t integer(ArgandSceneArg o, const char *name) { return argand_scene_integer(argand_scene_member(o, name)); }
static bool flag(ArgandSceneArg o, const char *name) { return argand_scene_bool(argand_scene_member(o, name)); }
static size_t choice(ArgandSceneArg o, const char *name) { return argand_scene_choice(argand_scene_member(o, name)); }

/* Decoded bytes of a base64 field, or NULL with a failure recorded. */
static char *bytes_of(ArgandSceneContext *c, ArgandSceneArg arg, size_t *count)
{
    const ArgandByteView text = argand_scene_text(arg);
    size_t n = 0;
    char *out = NULL;
    if (argand_base64_decode(text, NULL, 0, &n) || !(out = malloc(n ? n : 1)) || argand_base64_decode(text, out, n, &n)) {
        free(out);
        argand_scene_context_fail(c, arg.field ? arg.field->name : NULL, "Invalid base64");
        return NULL;
    }
    *count = n;
    return out;
}

static void art_destroy(void *object) { argand_cell_art_destroy(object); }

/* ---- cell art ---- */

static const ArgandSceneField art_cell_items[] = {
    INT("scalar", 0, 1114111, "Zero is transparent."), COLOR("foreground", NULL), COLOR("background", NULL),
};
static const ArgandSceneField ansi_limit_fields[] = {
    INT("maxColumns", 0, 4294967295.0, NULL), INT("maxRows", 0, 4294967295.0, NULL), INT("maxCells", 0, 9007199254740991.0, NULL),
};
static const ArgandSceneField cell_art_resource_fields[] = {
    OBJ("size", size_fields, "Cells across and down, with cells or words."),
    TUP("cells", art_cell_items, ARGAND_SCENE_LIST, 0, 16777216, "Row-major [scalar, foreground, background]."),
    {.name = "words", .type = ARGAND_SCENE_INTEGER, .flags = ARGAND_SCENE_LIST | B, .minimum = 0, .maximum = 4294967295.0, .choices = NULL, .fallback = NULL,
     .help = "Cell-art command data: three words per cell.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 50331648, .property = 0},
    STR("ansi", "ANSI art: UTF-8 with SGR color."), STR("ansiBase64", "The same, base64."),
    OBJ("limits", ansi_limit_fields, NULL),
};

static ArgandResult op_cell_art_resource(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandCellArt *art = NULL;
    ArgandResult r;
    const ArgandSceneArg limits = argand_scene_get(a, "limits");
    const ArgandAnsiArtOptions ansi = {.max_columns = (uint32_t)integer(limits, "maxColumns"), .max_rows = (uint32_t)integer(limits, "maxRows"),
                                       .max_cells = (uint64_t)integer(limits, "maxCells")};
    const ArgandCellSize size = {(uint32_t)integer(argand_scene_get(a, "size"), "columns"), (uint32_t)integer(argand_scene_get(a, "size"), "rows")};
    if (argand_scene_present(argand_scene_get(a, "ansi"))) r = argand_cell_art_decode_ansi(argand_scene_text(argand_scene_get(a, "ansi")), &ansi, NULL, &art);
    else if (argand_scene_present(argand_scene_get(a, "ansiBase64"))) {
        size_t n;
        char *bytes = bytes_of(c, argand_scene_get(a, "ansiBase64"), &n);
        if (!bytes) return ARGAND_RESULT_INVALID_ARGUMENT;
        r = argand_cell_art_decode_ansi((ArgandByteView){bytes, n}, &ansi, NULL, &art);
        free(bytes);
    } else if (argand_scene_present(argand_scene_get(a, "words"))) {
        const ArgandSceneArg list = argand_scene_get(a, "words");
        const size_t n = argand_scene_items(list);
        if ((uint64_t)size.columns * size.rows * 3 != n) return argand_scene_context_fail(c, "words", "Three words a cell: columns times rows times three required");
        uint32_t *words = malloc((n ? n : 1) * sizeof *words);
        if (!words) return ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; i < n; i++) words[i] = (uint32_t)argand_scene_integer(argand_scene_item(list, i));
        r = argand_cell_art_from_words(words, n, size, NULL, &art);
        free(words);
    } else {
        const ArgandSceneArg list = argand_scene_get(a, "cells");
        if ((uint64_t)size.columns * size.rows != argand_scene_items(list)) return argand_scene_context_fail(c, "cells", "Cell count must be columns times rows");
        r = argand_cell_art_create(NULL, size, &art);
        for (size_t i = 0; !r && i < argand_scene_items(list); i++) {
            const ArgandSceneArg t = argand_scene_item(list, i);
            const ArgandDrawnCell cell = {.scalar = (uint32_t)argand_scene_integer(argand_scene_item(t, 0)), .foreground = argand_scene_color(argand_scene_item(t, 1)),
                                        .background = argand_scene_color(argand_scene_item(t, 2))};
            r = argand_cell_art_set(art, (ArgandCellPoint){(int32_t)(i % size.columns), (int32_t)(i / size.columns)}, cell);
        }
        if (r) { argand_cell_art_destroy(art); art = NULL; }
    }
    if (r) return argand_scene_context_fail(c, NULL, "Cell art rejected");
    return argand_scene_context_provide(c, art, art_destroy);
}

static const ArgandSceneField cell_art_fields[] = {
    {.name = "art", .type = ARGAND_SCENE_RESOURCE, .flags = ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = ART, .fallback = NULL, .help = "Cell art, TheDraw or outline lettering.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "opacity", .type = ARGAND_SCENE_NUMBER, .flags = B, .minimum = 0, .maximum = 1, .choices = NULL, .fallback = "1", .help = "One replaces the cells beneath.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    CHOICE("base", "flatten background", NULL), CHOICE("mix", "encoded linear", NULL),
};

static ArgandResult op_cell_art(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    void *art;
    ArgandResult r = argand_scene_context_resource(c, argand_scene_get(a, "art"), &art, NULL);
    if (r) return r;
    static const ArgandFlatten bases[] = {ARGAND_FLATTEN_COVERAGE, ARGAND_FLATTEN_BACKGROUND};
    static const ArgandMixRounding mixes[] = {ARGAND_MIX_ROUND_NEAREST, ARGAND_MIX_LINEAR_LIGHT};
    const ArgandCellArtOptions o = {.art = argand_cell_art_view(art), .opacity = argand_scene_number(argand_scene_get(a, "opacity")),
                                    .mix = {.rounding = mixes[argand_scene_choice(argand_scene_get(a, "mix"))],
                                            .flatten = bases[argand_scene_choice(argand_scene_get(a, "base"))]}};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_cell_art_update(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return scene_place(c, argand_cell_art_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

/* ---- TheDraw and outline fonts ---- */

static const ArgandSceneField font_fields[] = { {.name = "base64", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "The font file.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0} };

static void tdf_destroy(void *object) { argand_tdf_destroy(object); }
static void outline_destroy(void *object) { argand_outline_font_destroy(object); }

static ArgandResult op_tdf_font(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    size_t n;
    char *bytes = bytes_of(c, argand_scene_get(a, "base64"), &n);
    if (!bytes) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandTdfFontSet *set;
    const ArgandResult r = argand_tdf_decode((ArgandByteView){bytes, n}, NULL, &set);
    free(bytes);
    return r ? argand_scene_context_fail(c, "base64", "TheDraw font rejected") : argand_scene_context_provide(c, set, tdf_destroy);
}

static ArgandResult op_outline_font(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    size_t n;
    char *bytes = bytes_of(c, argand_scene_get(a, "base64"), &n);
    if (!bytes) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandOutlineFont *font;
    const ArgandResult r = argand_outline_font_decode((ArgandByteView){bytes, n}, NULL, &font);
    free(bytes);
    return r ? argand_scene_context_fail(c, "base64", "Outline font rejected") : argand_scene_context_provide(c, font, outline_destroy);
}

static const ArgandSceneField tdf_text_fields[] = {
    {.name = "font", .type = ARGAND_SCENE_RESOURCE, .flags = ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = "tdf-font", .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    STR("text", NULL), INT("fontIndex", 0, 4294967295.0, "Which font of the file."),
    COLOR("ink", "Block and outline glyphs; absent with paper is the unstyled 0xdddddd on black."), COLOR("paper", NULL),
    {.name = "outline", .type = ARGAND_SCENE_INTEGER, .flags = ARGAND_SCENE_LIST | B, .minimum = 0, .maximum = 1114111, .choices = NULL, .fallback = NULL, .help = "Scalars for codes A..R of an outline font.", .fields = NULL, .field_count = 0, .min_items = 18, .max_items = 18, .property = 0},
    INT("extraSpacing", -2147483647.0, 2147483647.0, NULL), INT("spaceColumns", 0, 4294967295.0, NULL),
    BOOL("transparentBlanks", NULL), BOOL("iceColors", NULL),
};

static ArgandResult op_tdf_text(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    void *set;
    ArgandResult r = argand_scene_context_resource(c, argand_scene_get(a, "font"), &set, NULL);
    if (r) return r;
    ArgandTdfOutlineStyle outline;
    const ArgandSceneArg glyphs = argand_scene_get(a, "outline");
    for (size_t i = 0; i < 18; i++) outline.glyphs[i] = (uint32_t)argand_scene_integer(argand_scene_item(glyphs, i));
    const ArgandTdfTextOptions o = {.font = (size_t)argand_scene_integer(argand_scene_get(a, "fontIndex")),
                                    .colors = {.foreground = argand_scene_color(argand_scene_get(a, "ink")), .background = argand_scene_color(argand_scene_get(a, "paper"))},
                                    .outline = argand_scene_items(glyphs) ? &outline : NULL, .extra_spacing = (int32_t)argand_scene_integer(argand_scene_get(a, "extraSpacing")),
                                    .space_columns = (uint32_t)argand_scene_integer(argand_scene_get(a, "spaceColumns")), .transparent_blanks = argand_scene_bool(argand_scene_get(a, "transparentBlanks")),
                                    .ice_colors = argand_scene_bool(argand_scene_get(a, "iceColors"))};
    ArgandCellArt *art;
    r = argand_tdf_render(set, argand_scene_text(argand_scene_get(a, "text")), &o, NULL, &art);
    return r ? argand_scene_context_fail(c, "text", "Lettering rejected") : argand_scene_context_provide(c, art, art_destroy);
}

static const ArgandSceneField outline_text_fields[] = {
    {.name = "font", .type = ARGAND_SCENE_RESOURCE, .flags = ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = "outline-font", .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    STR("text", NULL), NUM("size", "Samples per em."), NUM("x", NULL), NUM("y", NULL), NUM("aspect", NULL),
    COLOR("ink", NULL), NUM("threshold", NULL), BOOL("coverageAlpha", NULL), INT("oversample", 0, 64, NULL),
    BOOL("kerning", NULL), NUM("tracking", NULL),
    OBJ("canvas", size_fields, "Canvas cells; zero columns is the measured advance plus padColumns."),
    INT("padColumns", 0, 65535, NULL), COLOR("background", "The canvas clear color."),
    CHOICE("sampling", SAMPLINGS, "How the canvas becomes cells."),
};

static uint32_t first_scalar(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (!g.count) return ' ';
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}

/* Outline text drawn on a canvas, rendered and read back as opaque art. */
static ArgandResult op_outline_text(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    void *font;
    ArgandResult r = argand_scene_context_resource(c, argand_scene_get(a, "font"), &font, NULL);
    if (r) return r;
    const ArgandByteView text = argand_scene_text(argand_scene_get(a, "text"));
    const ArgandOutlineTextOptions o = {.size = argand_scene_number(argand_scene_get(a, "size")), .x = argand_scene_number(argand_scene_get(a, "x")),
                                        .y = argand_scene_number(argand_scene_get(a, "y")), .aspect = argand_scene_number(argand_scene_get(a, "aspect")),
                                        .ink = {.color = argand_scene_color(argand_scene_get(a, "ink")), .owner = 1, .composite = NULL}, .threshold = argand_scene_number(argand_scene_get(a, "threshold")),
                                        .coverage_alpha = argand_scene_bool(argand_scene_get(a, "coverageAlpha")), .oversample = (uint8_t)argand_scene_integer(argand_scene_get(a, "oversample")),
                                        .kerning = argand_scene_bool(argand_scene_get(a, "kerning")), .tracking = argand_scene_number(argand_scene_get(a, "tracking"))};
    const ArgandSceneArg canvas_size = argand_scene_get(a, "canvas");
    ArgandCellSize size = {(uint32_t)integer(canvas_size, "columns"), (uint32_t)integer(canvas_size, "rows")};
    double width = 0;
    if (!size.columns && (r = argand_outline_text_measure(font, text, &o, &width))) return argand_scene_context_fail(c, "text", "Measure failed");
    if (!size.columns) size.columns = (uint32_t)width + (uint32_t)argand_scene_integer(argand_scene_get(a, "padColumns"));
    ArgandCanvas *canvas = NULL;
    ArgandFrame *frame = NULL;
    ArgandCellArt *art = NULL;
    r = argand_canvas_create(NULL, size, &canvas);
    if (!r) r = argand_canvas_clear(canvas, argand_scene_color(argand_scene_get(a, "background")));
    if (!r) r = argand_outline_text_draw(font, canvas, text, &o, NULL);
    if (!r) r = argand_canvas_render(canvas, argand_scene_glyph_style(argand_scene_get(a, "sampling")), NULL, &frame);
    if (!r) r = argand_cell_art_create(NULL, argand_frame_size(frame), &art);
    const ArgandCellSize cells = frame ? argand_frame_size(frame) : (ArgandCellSize){0, 0};
    for (int32_t y = 0; !r && y < (int32_t)cells.rows; ++y)
        for (int32_t x = 0; !r && x < (int32_t)cells.columns; ++x) {
            ArgandCellView cell;
            r = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell);
            ArgandRgba fg = cell.style.foreground, bg = cell.style.background;
            fg.alpha = bg.alpha = 255;
            if (!r) r = argand_cell_art_set(art, (ArgandCellPoint){x, y}, (ArgandDrawnCell){.scalar = first_scalar(cell.glyph), .foreground = fg, .background = bg});
        }
    argand_frame_destroy(frame);
    argand_canvas_destroy(canvas);
    if (r) { argand_cell_art_destroy(art); return argand_scene_context_fail(c, "text", "Outline lettering failed"); }
    return argand_scene_context_provide(c, art, art_destroy);
}

/* ---- palettes, paints and materials ---- */

static void palette_destroy(void *object) { argand_palette_set_destroy(object); }
static const ArgandSceneField palette_set_fields[] = {
    {.name = "json", .type = ARGAND_SCENE_JSON, .flags = ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "A palettes.json array.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    INT("maxPalettes", 0, 4294967295.0, NULL), INT("maxColors", 0, 4294967295.0, NULL),
};

static ArgandResult op_palette_set(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    uint32_t at;
    const ArgandJson *j = argand_scene_json(argand_scene_get(a, "json"), &at);
    const ArgandPaletteLimits limits = {.max_palettes = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxPalettes")),
                                        .max_colors = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxColors"))};
    ArgandPaletteSet *set;
    if (!j || argand_palette_set_decode_json(argand_json_span(j, at), &limits, NULL, &set))
        return argand_scene_context_fail(c, "json", "Palette set rejected");
    return argand_scene_context_provide(c, set, palette_destroy);
}

static const ArgandSceneField color_value_fields[] = {
    CHOICE("space", SPACES, NULL), {.name = "channels", .type = ARGAND_SCENE_NUMBER, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 4, .property = 0},
    {.name = "alpha", .type = ARGAND_SCENE_NUMBER, .flags = B, .minimum = 0, .maximum = 1, .choices = NULL, .fallback = "1", .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
};
static ArgandColor color_value_of(ArgandSceneArg o)
{
    ArgandColor k = {.space = (ArgandColorSpace)choice(o, "space"), .channel = {0, 0, 0, 0}, .alpha = num(o, "alpha")};
    const ArgandSceneArg ch = argand_scene_member(o, "channels");
    for (size_t i = 0; i < argand_scene_items(ch) && i < 4; i++) k.channel[i] = argand_scene_number(argand_scene_item(ch, i));
    return k;
}
const ArgandSceneField scene_interpolation_fields[4] = {
    CHOICE("space", SPACES, NULL), CHOICE("gamut", "clip reduce-chroma reject", NULL),
    CHOICE("hue", "shorter longer increasing decreasing", NULL), CHOICE("alpha", "premultiplied straight", NULL),
};
ArgandColorInterpolation scene_interpolation_of(ArgandSceneArg o)
{
    return (ArgandColorInterpolation){.space = (ArgandColorSpace)choice(o, "space"), .gamut = (ArgandGamutPolicy)choice(o, "gamut"),
                                      .hue = (ArgandHueInterpolation)choice(o, "hue"), .alpha = (ArgandAlphaInterpolation)choice(o, "alpha")};
}
static const ArgandSceneField tween_fields[] = {
    NUM("from", NULL), NUM("to", NULL), INT("durationUs", 0, US, NULL), INT("delayUs", 0, US, NULL),
    CHOICE("easing", EASINGS, NULL), CHOICE("repeat", "once loop ping-pong", NULL),
};
static const ArgandSceneField paint_field_fields[] = {
    CHOICE("pattern", "linear radial conic wave plasma moire aurora interference chevrons diamond checker uniform", NULL),
    NUM("originX", NULL), NUM("originY", NULL), NUM("scaleX", NULL), NUM("scaleY", NULL), NUM("angleDegrees", NULL),
    CHOICE("rotation", "fixed spin swing", NULL), INT("rotationPeriodUs", 0, US, NULL), NUM("swingDegrees", NULL),
    BOOL("reverseRotation", NULL), NUM("phase", NULL), NUM("waveAmplitude", NULL), OBJ("phaseTrack", tween_fields, NULL),
};
static const ArgandSceneField stop_fields[] = { NUM("position", NULL), OBJ("color", color_value_fields, NULL), CHOICE("easing", EASINGS, NULL) };
static const ArgandSceneField gradient_fields[] = {
    LST("stops", stop_fields, 0, 256, NULL), CHOICE("address", "pad repeat reflect", NULL), OBJ("interpolation", scene_interpolation_fields, NULL),
};
static const ArgandSceneField named_palette_fields[] = {
    {.name = "set", .type = ARGAND_SCENE_RESOURCE, .flags = 0, .minimum = 0, .maximum = 0, .choices = "palette-set", .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}, STR("palette", "The palette id in the set."),
};
static const ArgandSceneField ramp_fields_paint[] = {
    {.name = "colors", .type = ARGAND_SCENE_COLOR, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 4096, .property = 0},
    OBJ("named", named_palette_fields, "Colors from a palette set instead."),
    CHOICE("filter", "linear step", NULL), CHOICE("address", "pad repeat reflect", NULL),
    OBJ("interpolation", scene_interpolation_fields, NULL), CHOICE("easing", EASINGS, NULL),
};
static const ArgandSceneField track_fields[] = {
    NUM("initial", NULL), NUM("step", NULL), NUM("rate", NULL), NUM("minimum", NULL), NUM("maximum", NULL),
    INT("periodUs", 0, US, NULL), CHOICE("boundary", "clamp loop bounce random smooth-random", NULL), CHOICE("easing", EASINGS, NULL),
    INT("seed", 0, 4294967295.0, NULL), CHOICE("trig", "stock table bundled", "Sine easing's cosine source; absent eases with argand_ease."),
};
static const ArgandSceneField channels_fields[] = {
    CHOICE("space", SPACES, NULL), LST("channels", track_fields, 0, 4, NULL), OBJ("alpha", track_fields, "Absent is opaque."),
    BOOL("perIndex", NULL), NUM("hueStep", NULL), LST("stops", color_value_fields, 0, 256, NULL), OBJ("stopPosition", track_fields, NULL),
    NUM("stopSpacing", NULL), {.name = "palette", .type = ARGAND_SCENE_COLOR, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 4096, .property = 0},
};
static const ArgandSceneField key_fields[] = { INT("atUs", 0, US, NULL), NUM("value", NULL), CHOICE("easing", EASINGS, NULL) };
static const ArgandSceneField keyframes_fields[] = {
    LST("keys", key_fields, 0, 4096, NULL), INT("delayUs", 0, US, NULL), CHOICE("repeat", "once loop ping-pong", NULL),
};
#define SHARE(n, help) FLD(n, ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, help)
static const ArgandSceneField paint_focus_fields[] = {
    CHOICE("mode", "none row column radial diagonal", "How a sample's distance from the focus is measured, in cells."),
    NUM("centerX", NULL), NUM("centerY", NULL),
    SHARE("speedFalloff", "Each cell of distance slows the paint's clock by this share."),
    SHARE("saturationFalloff", "Each cell of distance removes this share of chroma."),
    SHARE("brightnessFalloff", "Each cell of distance removes this share of lightness."),
    FLD("reach", ARGAND_SCENE_NUMBER, B, 0, 1000000, NULL, NULL, "Distances beyond this count as this; zero is no limit."),
};
/* The stock materials of <argand/pattern_material.h>, by name, and their parameters. */
#define STOCK_MATERIALS "oklch-hue oklch-breathe oklab hsl hsv rgb linear-rgb cmyk indexed gradient random smooth-random " \
    "pattern-solid pattern-linear pattern-diagonal pattern-wave pattern-rotating-linear pattern-plasma pattern-concentric " \
    "pattern-moire pattern-aurora pattern-interference pattern-chevrons pattern-diamond"
#define Q30 1073741824.0
static const ArgandSceneField stock_origin_items[] = {
    INT("x", -4194304, 4194304, NULL), INT("y", -4194304, 4194304, NULL),
};
/* The pattern members of a pattern material, as stockOptions and the
 * stage background's pattern take them (absent members keep the record's). */
#define PATTERN_FIELDS \
    INT("periodMs", 0, 86400000, "A pattern material's period; zero is stock."), \
    {.name = "palette", .type = ARGAND_SCENE_COLOR, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, \
     .help = "Colors replacing a pattern material's palette or the indexed material's.", .fields = NULL, \
     .field_count = 0, .min_items = 1, .max_items = 0, .property = 0}, \
    COLOR("base", "A pattern material's base color, the color its brightness mixes over."), \
    CHOICE("kind", "solid linear diagonal wave rotating-linear plasma concentric moire aurora interference chevrons diamond", \
           "A pattern material's formula."), \
    CHOICE("focus", "none row column radial diagonal", "How the distance from the focus is measured; each cell of it slows the clock and fades the color."), \
    INT("focusX", -Q30, Q30, "The focus, in 256ths of a cell."), INT("focusY", -Q30, Q30, NULL), \
    INT("saturation", -10000, 10000, "Thousandths of the color's distance from its luma kept."), \
    INT("brightness", 0, 10000, "Thousandths of the color mixed over base."), \
    INT("speedFalloff", 1, 1000, "Thousandths of the clock's speed each cell of distance keeps."), \
    INT("saturationFalloff", 0, 1000, "Thousandths of the saturation each cell of distance keeps."), \
    INT("brightnessFalloff", 0, 1000, "Thousandths of the brightness each cell of distance keeps."), \
    INT("aspect", 0, 100000, "Thousandths of a column a row counts as."), \
    INT("scale", 1, 16777216, "256ths of a cell one turn of the pattern spans."), \
    INT("angle", -360000000, 360000000, "Millidegrees the rotating pattern is turned by."), \
    INT("pivotX", -Q30, Q30, "The rotation's pivot, in 256ths of a cell."), INT("pivotY", -Q30, Q30, NULL), \
    INT("rotationPeriodMs", 1, 86400000, NULL), CHOICE("rotation", "fixed spin swing", NULL), \
    INT("swing", -360000000, 360000000, "Millidegrees a swing reaches."), \
    INT("phase", -Q30, Q30, "1024ths of a turn added to the pattern."), \
    CHOICE("wrap", "loop mirror steps", "How the palette is walked."), BOOL("smooth", "Smoothstep between neighbouring colors."), \
    CHOICE("color", "palette hue-wheel rgb-sine", NULL), INT("hueOffset", -360000, 360000, "Degrees added to the hue wheel."), \
    BOOL("motion", "False holds every clock at zero."), \
    TUP("origin", stock_origin_items, 0, 0, 0, "[x, y] cells the pattern is shifted by."), \
    INT("waveAmplitude", 0, 1000000, "Thousandths of a turn the wave and aurora bend by."), \
    BOOL("reverse", "Run the phase and the spin backward.")
static const ArgandSceneField stock_options_fields[] = {
    INT("seed", 0, 4294967295.0, "Nonzero replaces the seed of every random channel track."),
    PATTERN_FIELDS,
};
const ArgandSceneField scene_pattern_fields[SCENE_PATTERN_FIELDS] = {PATTERN_FIELDS};
#undef PATTERN_FIELDS
#undef Q30
/* The pattern members stockOptions may change, in the field table's order. */
static const char *const stock_pattern_members[] = {
    "kind", "focus", "focusX", "focusY", "saturation", "brightness", "speedFalloff", "saturationFalloff", "brightnessFalloff",
    "aspect", "scale", "angle", "pivotX", "pivotY", "rotationPeriodMs", "rotation", "swing", "phase", "wrap", "smooth", "color",
    "hueOffset", "motion", "origin", "waveAmplitude", "reverse"};

/* The pattern members present in o, over *p (periodMs, palette and base
 * are the caller's). */
void scene_pattern_members(ArgandSceneArg o, ArgandPatternMaterial *p)
{
#define HAS(name) argand_scene_present(argand_scene_member(o, name))
#define SET(name, member, type) if (HAS(name)) p->member = (type)integer(o, name);
#define SET_CHOICE(name, member, type) if (HAS(name)) p->member = (type)choice(o, name);
#define SET_BOOL(name, member) if (HAS(name)) p->member = flag(o, name);
    SET_CHOICE("kind", kind, ArgandPattern) SET_CHOICE("focus", focus, ArgandPatternFocus)
    SET("focusX", focus_x, int32_t) SET("focusY", focus_y, int32_t) SET("saturation", saturation, int32_t)
    SET("brightness", brightness, int32_t) SET("speedFalloff", speed_falloff, int32_t)
    SET("saturationFalloff", saturation_falloff, int32_t) SET("brightnessFalloff", brightness_falloff, int32_t)
    SET("aspect", aspect, int32_t) SET("scale", scale, int32_t) SET("angle", angle, int32_t)
    SET("pivotX", pivot_x, int32_t) SET("pivotY", pivot_y, int32_t) SET("rotationPeriodMs", rotation_period_ms, uint32_t)
    SET_CHOICE("rotation", rotation, ArgandPatternTurn) SET("swing", swing, int32_t) SET("phase", phase, int32_t)
    SET_CHOICE("wrap", wrap, ArgandPatternWrap) SET_BOOL("smooth", smooth) SET_CHOICE("color", color, ArgandPatternColor)
    SET("hueOffset", hue_offset, int32_t) SET_BOOL("motion", motion) SET("waveAmplitude", wave_amplitude, int32_t)
    SET_BOOL("reverse", reverse)
    if (HAS("origin")) {
        p->origin_x = (int32_t)argand_scene_integer(argand_scene_item(argand_scene_member(o, "origin"), 0));
        p->origin_y = (int32_t)argand_scene_integer(argand_scene_item(argand_scene_member(o, "origin"), 1));
    }
#undef HAS
#undef SET
#undef SET_CHOICE
#undef SET_BOOL
}

/* The named stock material with its options, bound in place. The material
 * borrows its palette: *owned is the caller's to free with the material. */
static ArgandResult stock_of(ArgandSceneContext *c, ArgandSceneArg stock, ArgandSceneArg o, ArgandStockMaterial *out, ArgandRgba **owned)
{
    ArgandStockMaterialInfo info;
    if (argand_material_stock_info(argand_scene_choice(stock), &info)) return argand_scene_context_fail(c, "stock", "Unknown stock material");
    const ArgandSceneArg colors = argand_scene_member(o, "palette");
    const size_t n = argand_scene_items(colors);
    ArgandRgba *palette = n ? malloc(n * sizeof *palette) : NULL;
    if (n && !palette) return ARGAND_RESULT_ALLOCATION_FAILED;
    *owned = palette;
    for (size_t i = 0; i < n; i++) palette[i] = argand_scene_color(argand_scene_item(colors, i));
    ArgandMaterialStockOptions options = {.seed = (uint32_t)integer(o, "seed"), .period_ms = (uint32_t)integer(o, "periodMs"),
                                          .palette = {.colors = palette, .count = n}};
    if (argand_scene_present(argand_scene_member(o, "base"))) {
        options.base = argand_scene_color(argand_scene_member(o, "base"));
        options.base.alpha = 255;
    }
    if (argand_material_stock(info.name, &options, out))
        return argand_scene_context_fail(c, "stockOptions", "periodMs and base belong to pattern materials, palette to them and to indexed");
    ArgandPatternMaterial *p = &out->pattern;
    for (size_t i = 0; i < COUNT(stock_pattern_members); i++)
        if (!info.pattern && argand_scene_present(argand_scene_member(o, stock_pattern_members[i])))
            return argand_scene_context_fail(c, "stockOptions", "Pattern members belong to the pattern materials");
    scene_pattern_members(o, p);
    if (info.pattern && !argand_pattern_material_valid(p)) return argand_scene_context_fail(c, "stockOptions", "Pattern option out of range");
    argand_material_stock_bind(out);
    return ARGAND_RESULT_OK;
}

/* The stage ink's members (<argand/stage_look.h>). */
static const ArgandSceneField stage_ink_fields[] = {
    COLOR("color", "solid: the color; absent: #e2d9c9."), INT("hueBase", -1000000, 1000000, "Degrees."),
    INT("hueStep", -1000000, 1000000, "Degrees an index; absent: 17."),
    INT("hueSpeed", -1000000, 1000000, "Thousandths of a degree a millisecond (palette: 1024ths of a turn by 350); absent: 24."),
    INT("saturation", 0, 1000, "Thousandths; absent: 620."), INT("brightness", 0, 1000, "Thousandths; absent: 830."),
    COLOR("base", "What dim and pulse mix from; absent: #101319."), BOOL("dim", "Keep 330 / 1000 of the colour over base."),
    BOOL("pulse", "Keep 400 + 600 pulse / 1000 of it over base, the pulse a 1.6 s sine."),
    OBJ("pattern", scene_pattern_fields, "palette: the pattern material whose palette is walked; absent: the stock pattern material's."),
};

static const ArgandSceneField paint_fields[] = {
    CHOICE("kind", "solid gradient palette channels sampler", NULL), OBJ("field", paint_field_fields, "Gradient and palette geometry."),
    OBJ("solid", color_value_fields, NULL), OBJ("gradient", gradient_fields, NULL), OBJ("palette", ramp_fields_paint, NULL),
    OBJ("channels", channels_fields, NULL), CBK("sampler", "paint-sampler", 0, "A sampler formula: ArgandPaintSampler."),
    {.name = "opacity", .type = ARGAND_SCENE_NUMBER, .flags = B, .minimum = 0, .maximum = 1, .choices = NULL, .fallback = "1", .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}, OBJ("opacityTrack", keyframes_fields, NULL),
    OBJ("focus", paint_focus_fields, "Where the paint is strongest: speed, saturation and brightness fall off with distance from it."),
    CHOICE("stock", STOCK_MATERIALS, "A stock material's ink paint (<argand/pattern_material.h>), in place of kind and its content; opacity, opacityTrack and focus still apply."),
    OBJ("stockOptions", stock_options_fields, "The stock material's parameters and pattern members."),
    {.name = "stageInk", .type = ARGAND_SCENE_CHOICE, .flags = ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = "solid hsv palette oklch",
     .fallback = NULL, .help = "A stage ink (<argand/stage_look.h>) by index and time, in place of kind and its content: a material's "
                               "indexStep walks it along the glyphs.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    OBJ("stageInkOptions", stage_ink_fields, "The stage ink's members; absent ones are the stock's."),
};

/* A paint and every array it points to, as one object. */
typedef struct PaintObject {
    ArgandPaint paint;
    ArgandTween phase;
    ArgandGradientStop *stops;
    ArgandRgba *colors, *palette;
    ArgandColor *channel_stops;
    ArgandPaintTrack alpha;
    ArgandKeyframe *keys;
    ArgandKeyframeTrack opacity;
    void *sampler;
    ArgandStockMaterial stock;
    ArgandRgba *stock_palette;      /* what stock and stage_pattern borrow */
    ArgandStageInk stage;
    ArgandPatternMaterial stage_pattern;
    ArgandRgba *stage_colors;
    ArgandPaint stage_palette;
} PaintObject;

static void paint_destroy(void *object)
{
    PaintObject *p = object;
    free(p->stops); free(p->colors); free(p->palette); free(p->channel_stops); free(p->keys);
    free(p->stock_palette); free(p->stage_colors);
    free(p);
}

static const ArgandMath *trig_of(size_t which)
{
    static const ArgandMath trigs[] = {{.source = ARGAND_MATH_STOCK}, {.source = ARGAND_MATH_TABLE}, {.source = ARGAND_MATH_BUNDLED}};
    return &trigs[which < 3 ? which : 0];
}

static ArgandPaintTrack track_of(ArgandSceneArg o)
{
    return (ArgandPaintTrack){.initial = num(o, "initial"), .step = num(o, "step"), .rate = num(o, "rate"), .minimum = num(o, "minimum"), .maximum = num(o, "maximum"),
                              .period_us = (ArgandTimeUs)integer(o, "periodUs"), .boundary = (ArgandPaintBoundary)choice(o, "boundary"), .easing = (ArgandEasing)choice(o, "easing"),
                              .seed = (uint32_t)integer(o, "seed"), .math = argand_scene_present(argand_scene_member(o, "trig")) ? trig_of(choice(o, "trig")) : NULL};
}

static ArgandResult op_paint(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    PaintObject *p = calloc(1, sizeof *p);
    if (!p) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandPaint *k = &p->paint;
    ArgandResult r = ARGAND_RESULT_OK;
    const ArgandSceneArg stock = argand_scene_get(a, "stock"), stage = argand_scene_get(a, "stageInk"), stage_o = argand_scene_get(a, "stageInkOptions");
    if (argand_scene_present(stage_o) && !argand_scene_present(stage)) { paint_destroy(p); return argand_scene_context_fail(c, "stageInkOptions", "stageInkOptions needs stageInk"); }
    if (argand_scene_present(stage)) {
        static const char *const content[] = {"kind", "field", "solid", "gradient", "palette", "channels", "sampler", "stock", "stockOptions"};
        for (size_t i = 0; !r && i < COUNT(content); i++)
            if (argand_scene_present(argand_scene_get(a, content[i]))) r = argand_scene_context_fail(c, content[i], "A stage ink takes no kind, content or stock of its own");
        ArgandNameInfo info;
        if (!r && (argand_stage_ink_info(argand_scene_choice(stage), &info) || argand_stage_ink_stock(info.name, &p->stage))) r = ARGAND_RESULT_INVALID_ARGUMENT;
        ArgandStageInk *k = &p->stage;
#define HAS(name) argand_scene_present(argand_scene_member(stage_o, name))
        if (!r) {
            if (HAS("color")) k->color = argand_scene_color(argand_scene_member(stage_o, "color"));
            if (HAS("hueBase")) k->hue_base = (int32_t)integer(stage_o, "hueBase");
            if (HAS("hueStep")) k->hue_step = (int32_t)integer(stage_o, "hueStep");
            if (HAS("hueSpeed")) k->hue_speed = (int32_t)integer(stage_o, "hueSpeed");
            if (HAS("saturation")) k->saturation = (int32_t)integer(stage_o, "saturation");
            if (HAS("brightness")) k->brightness = (int32_t)integer(stage_o, "brightness");
            if (HAS("base")) k->base = argand_scene_color(argand_scene_member(stage_o, "base"));
            k->dim = flag(stage_o, "dim");
            k->pulse = flag(stage_o, "pulse");
            if (HAS("pattern")) {
                const ArgandSceneArg pattern = argand_scene_member(stage_o, "pattern"), colors = argand_scene_member(pattern, "palette");
                ArgandPatternMaterial *q = &p->stage_pattern;
                *q = argand_pattern_material_defaults();
                if (argand_scene_present(argand_scene_member(pattern, "periodMs"))) q->period_ms = (uint32_t)integer(pattern, "periodMs");
                if (argand_scene_present(argand_scene_member(pattern, "base"))) q->base = argand_scene_color(argand_scene_member(pattern, "base"));
                const size_t n = argand_scene_items(colors);
                if (argand_scene_present(colors) && n) {
                    if (!(p->stage_colors = malloc(n * sizeof *p->stage_colors))) r = ARGAND_RESULT_ALLOCATION_FAILED;
                    for (size_t i = 0; !r && i < n; i++) p->stage_colors[i] = argand_scene_color(argand_scene_item(colors, i));
                    q->palette = p->stage_colors;
                    q->palette_count = (uint32_t)n;
                }
                scene_pattern_members(pattern, q);
                if (!argand_pattern_material_valid(q)) r = argand_scene_context_fail(c, "stageInkOptions", "Pattern option out of range");
                p->stage_palette = (ArgandPaint){.kind = ARGAND_PAINT_SAMPLER, .opacity = 1};
                p->stage_palette.content.sampler = (ArgandPaintSampler){.sample = argand_pattern_material_palette_paint, .user = q};
                k->palette = &p->stage_palette;
            }
        }
#undef HAS
        if (r) { paint_destroy(p); return r; }
        p->paint = (ArgandPaint){.kind = ARGAND_PAINT_SAMPLER, .opacity = 1};
        p->paint.content.sampler = (ArgandPaintSampler){.sample = argand_stage_ink_paint, .user = k};
    }
    if (argand_scene_present(stock) && !argand_scene_present(stage)) {
        static const char *const content[] = {"kind", "field", "solid", "gradient", "palette", "channels", "sampler"};
        for (size_t i = 0; !r && i < COUNT(content); i++)
            if (argand_scene_present(argand_scene_get(a, content[i]))) r = argand_scene_context_fail(c, content[i], "A stock paint takes no kind or content of its own");
        if (!r) r = stock_of(c, stock, argand_scene_get(a, "stockOptions"), &p->stock, &p->stock_palette);
        if (r) { paint_destroy(p); return r; }
        p->paint = p->stock.ink;
    } else if (argand_scene_present(argand_scene_get(a, "stockOptions"))) {
        paint_destroy(p);
        return argand_scene_context_fail(c, "stockOptions", "stockOptions needs stock");
    }
    const ArgandPaintKind kind = argand_scene_present(stock) || argand_scene_present(stage) ? k->kind : (ArgandPaintKind)argand_scene_choice(argand_scene_get(a, "kind"));
    k->kind = kind;
    k->opacity = argand_scene_number(argand_scene_get(a, "opacity"));
    const ArgandSceneArg focus = argand_scene_get(a, "focus");
    k->focus = (ArgandPaintFocus){.mode = (ArgandPatternFocus)choice(focus, "mode"), .center_x = num(focus, "centerX"), .center_y = num(focus, "centerY"),
                                  .speed_falloff = num(focus, "speedFalloff"), .saturation_falloff = num(focus, "saturationFalloff"),
                                  .brightness_falloff = num(focus, "brightnessFalloff"), .reach = num(focus, "reach")};
    const ArgandSceneArg f = argand_scene_get(a, "field"), pt = argand_scene_member(f, "phaseTrack");
    if (!argand_scene_present(stock) && !argand_scene_present(stage)) {
        p->phase = (ArgandTween){.from = num(pt, "from"), .to = num(pt, "to"), .duration_us = (uint64_t)integer(pt, "durationUs"), .delay_us = (uint64_t)integer(pt, "delayUs"),
                                 .easing = (ArgandEasing)choice(pt, "easing"), .repeat = (ArgandRepeat)choice(pt, "repeat")};
        k->field = (ArgandPaintField){.pattern = (ArgandPaintPattern)choice(f, "pattern"), .origin_x = num(f, "originX"), .origin_y = num(f, "originY"), .scale_x = num(f, "scaleX"),
                                      .scale_y = num(f, "scaleY"), .angle_degrees = num(f, "angleDegrees"), .rotation = (ArgandPatternTurn)choice(f, "rotation"),
                                      .rotation_period_us = (ArgandTimeUs)integer(f, "rotationPeriodUs"), .swing_degrees = num(f, "swingDegrees"), .reverse_rotation = flag(f, "reverseRotation"),
                                      .phase = num(f, "phase"), .wave_amplitude = num(f, "waveAmplitude"), .phase_track = argand_scene_present(pt) ? &p->phase : NULL};
        if (k->kind == ARGAND_PAINT_SOLID) k->content.solid = color_value_of(argand_scene_get(a, "solid"));
        else if (k->kind == ARGAND_PAINT_GRADIENT) {
            const ArgandSceneArg g = argand_scene_get(a, "gradient"), stops = argand_scene_member(g, "stops");
            const size_t n = argand_scene_items(stops);
            if (!(p->stops = calloc(n ? n : 1, sizeof *p->stops))) r = ARGAND_RESULT_ALLOCATION_FAILED;
            for (size_t i = 0; !r && i < n; i++) {
                const ArgandSceneArg s = argand_scene_item(stops, i);
                p->stops[i] = (ArgandGradientStop){.position = num(s, "position"), .color = color_value_of(argand_scene_member(s, "color")), .from_here = (ArgandEasing)choice(s, "easing")};
            }
            k->content.gradient = (ArgandGradient){.stops = p->stops, .count = n, .address = (ArgandPaintAddress)choice(g, "address"), .interpolation = scene_interpolation_of(argand_scene_member(g, "interpolation"))};
        } else if (k->kind == ARGAND_PAINT_PALETTE) {
            const ArgandSceneArg pr = argand_scene_get(a, "palette"), colors = argand_scene_member(pr, "colors"), named = argand_scene_member(pr, "named");
            ArgandPaletteView view = {.colors = NULL, .count = 0};
            if (argand_scene_present(named)) {
                void *set;
                ArgandNamedPalette entry;
                const ArgandByteView id = argand_scene_text(argand_scene_member(named, "palette"));
                if ((r = argand_scene_context_resource(c, argand_scene_member(named, "set"), &set, NULL)) || argand_palette_set_find(set, id, &entry))
                    r = argand_scene_context_fail(c, "palette", "Unknown palette");
                else view = entry.colors;
            } else {
                const size_t n = argand_scene_items(colors);
                if (!(p->colors = calloc(n ? n : 1, sizeof *p->colors))) r = ARGAND_RESULT_ALLOCATION_FAILED;
                for (size_t i = 0; !r && i < n; i++) p->colors[i] = argand_scene_color(argand_scene_item(colors, i));
                view = (ArgandPaletteView){.colors = p->colors, .count = n};
            }
            k->content.palette = (ArgandPaletteRamp){.palette = view, .filter = (ArgandPaletteFilter)choice(pr, "filter"), .address = (ArgandPaintAddress)choice(pr, "address"),
                                                     .interpolation = scene_interpolation_of(argand_scene_member(pr, "interpolation")), .easing = (ArgandEasing)choice(pr, "easing")};
        } else if (k->kind == ARGAND_PAINT_CHANNELS) {
            const ArgandSceneArg ch = argand_scene_get(a, "channels"), list = argand_scene_member(ch, "channels");
            const ArgandSceneArg stops = argand_scene_member(ch, "stops"), pal = argand_scene_member(ch, "palette");
            ArgandPaintChannels *q = &k->content.channels;
            q->space = (ArgandColorSpace)choice(ch, "space");
            for (size_t i = 0; i < argand_scene_items(list) && i < 4; i++) q->channel[i] = track_of(argand_scene_item(list, i));
            if (argand_scene_present(argand_scene_member(ch, "alpha"))) { p->alpha = track_of(argand_scene_member(ch, "alpha")); q->alpha = &p->alpha; }
            q->per_index = flag(ch, "perIndex");
            q->hue_step = num(ch, "hueStep");
            const size_t ns = argand_scene_items(stops), np = argand_scene_items(pal);
            if (ns && !(p->channel_stops = calloc(ns, sizeof *p->channel_stops))) r = ARGAND_RESULT_ALLOCATION_FAILED;
            if (np && !(p->palette = calloc(np, sizeof *p->palette))) r = ARGAND_RESULT_ALLOCATION_FAILED;
            for (size_t i = 0; !r && i < ns; i++) p->channel_stops[i] = color_value_of(argand_scene_item(stops, i));
            for (size_t i = 0; !r && i < np; i++) p->palette[i] = argand_scene_color(argand_scene_item(pal, i));
            q->stops = p->channel_stops;
            q->stop_count = ns;
            q->stop_position = track_of(argand_scene_member(ch, "stopPosition"));
            q->stop_spacing = num(ch, "stopSpacing");
            q->palette = (ArgandPaletteView){.colors = p->palette, .count = np};
        } else if (k->kind == ARGAND_PAINT_SAMPLER) {
            const ArgandSceneCallback *cb;
            void *instance;
            if ((r = argand_scene_context_instance(c, argand_scene_get(a, "sampler"), &cb, &instance))) {}
            else k->content.sampler = (ArgandPaintSampler){.sample = (ArgandResult (*)(void *, ArgandPaintSample, double, ArgandColor *))cb->function, .user = instance};
        }
    }
    const ArgandSceneArg ot = argand_scene_get(a, "opacityTrack"), keys = argand_scene_member(ot, "keys");
    if (!r && argand_scene_present(ot)) {
        const size_t n = argand_scene_items(keys);
        if (!(p->keys = calloc(n ? n : 1, sizeof *p->keys))) r = ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; !r && i < n; i++) {
            const ArgandSceneArg key = argand_scene_item(keys, i);
            p->keys[i] = (ArgandKeyframe){.at_us = (uint64_t)integer(key, "atUs"), .value = num(key, "value"), .easing = (ArgandEasing)choice(key, "easing")};
        }
        p->opacity = (ArgandKeyframeTrack){.keys = p->keys, .count = n, .delay_us = (uint64_t)integer(ot, "delayUs"), .repeat = (ArgandRepeat)choice(ot, "repeat")};
        k->opacity_track = &p->opacity;
    }
    if (r) { paint_destroy(p); return r; }
    return argand_scene_context_provide(c, p, paint_destroy);
}

static const ArgandSceneField conversion_fields[] = {
    CHOICE("gamut", "clip reduce-chroma reject", NULL), CHOICE("rounding", "encoded linear", NULL), INT("chromaSteps", 0, 255, NULL),
    CHOICE("trig", "stock table bundled", NULL),
};
static const ArgandSceneField mix_options_fields[] = {
    CHOICE("ink", "keep tinted all", NULL), CHOICE("erase", "none text all", NULL), CHOICE("rounding", "nearest truncate-permille", NULL),
    OBJ("width", width_fields, NULL),
};
static const ArgandSceneField mix_rule_fields[] = {
    NUM("fillAlpha", NULL), NUM("inkAlpha", NULL), OBJ("fill", mix_options_fields, NULL), OBJ("glyph", mix_options_fields, NULL),
};
static const ArgandSceneField origin_fields[] = { INT("x", -2147483647.0, 2147483647.0, NULL), INT("y", -2147483647.0, 2147483647.0, NULL) };
const ArgandSceneField scene_composite_fields[8] = {
    CHOICE("blend", "normal multiply screen overlay darken lighten color-dodge color-burn hard-light soft-light difference "
           "exclusion hue saturation color luminosity add subtract divide linear-burn linear-light vivid-light pin-light "
           "hard-mix darker-color lighter-color dissolve", "How the color combines with what is beneath."),
    CHOICE("operation", "source-over source destination clear source-in source-out source-atop destination-over "
           "destination-in destination-out destination-atop xor lighter", NULL),
    CHOICE("space", "srgb linear-srgb oklab oklch", "The space surviving contributions mix in."),
    CHOICE("gamut", "clip reduce-chroma reject", NULL), CHOICE("hue", "shorter longer increasing decreasing", NULL),
    INT("seed", 0, 9007199254740991.0, "Dissolve pattern."),
    CHOICE("method", "channels subcell", "What of a cell is mixed. Channels: the ground with the ground and the ink with the ink. Subcell: the picture of the two cells, drawn again with the character that comes closest; it mixes in oklab without a space."),
    SCENE_GLYPH_SET_LIST("Method subcell: the characters that may draw the mix; none is the look of the scene."),
};
uint32_t scene_glyph_sets_of(ArgandSceneArg list)
{
    static const uint32_t sets[] = {ARGAND_GLYPH_SET_QUADRANTS, ARGAND_GLYPH_SET_SEXTANTS, ARGAND_GLYPH_SET_OCTANTS, ARGAND_GLYPH_SET_EIGHTHS,
                                    ARGAND_GLYPH_SET_WEDGES, ARGAND_GLYPH_SET_SHAPES, ARGAND_GLYPH_SET_SHADES, ARGAND_GLYPH_SET_SHAPES_SEXTANTS,
                                    ARGAND_GLYPH_SET_GLOW, ARGAND_GLYPH_SET_HALF_BLOCKS, ARGAND_GLYPH_SET_BRAILLE};
    uint32_t bits = 0;
    for (size_t i = 0; i < argand_scene_items(list); ++i) bits |= sets[argand_scene_choice(argand_scene_item(list, i))];
    return bits;
}
ArgandCompositeOptions scene_composite_of(ArgandSceneArg o)
{
    static const ArgandColorSpace spaces[] = {ARGAND_COLOR_SRGB, ARGAND_COLOR_LINEAR_SRGB, ARGAND_COLOR_OKLAB, ARGAND_COLOR_OKLCH};
    ArgandCompositeOptions out = {.blend = (ArgandBlendMode)choice(o, "blend"), .operation = (ArgandCompositeOperator)choice(o, "operation"),
                                  .space = spaces[choice(o, "space")], .gamut = (ArgandGamutPolicy)choice(o, "gamut"),
                                  .hue = (ArgandHueInterpolation)choice(o, "hue"), .seed = (uint64_t)integer(o, "seed"),
                                  .method = (ArgandCompositeMethod)choice(o, "method"), .glyphs = scene_glyph_sets_of(argand_scene_member(o, "glyphs"))};
    if (out.method == ARGAND_COMPOSITE_METHOD_SUBCELL) {
        if (!argand_scene_present(argand_scene_member(o, "space"))) out.space = ARGAND_COLOR_DEFAULT;
        if (!argand_scene_present(argand_scene_member(o, "gamut"))) out.gamut = ARGAND_GAMUT_DEFAULT;
    }
    return out;
}
static const ArgandSceneField effect_fields[] = {
    CHOICE("kind", "invert opacity grayscale exposure contrast gamma posterize threshold hue saturate brightness",
           "invert, opacity, grayscale and threshold take 0 to 1; exposure is in stops; contrast, gamma, saturate and brightness are 1 when unchanged; posterize is levels per channel; hue is degrees."),
    NUM("amount", NULL),
};
enum { MATERIAL_EFFECTS = 16 };
static const ArgandSceneField material_fields[] = {
    {.name = "ink", .type = ARGAND_SCENE_RESOURCE, .flags = 0, .minimum = 0, .maximum = 0, .choices = "paint", .fallback = NULL, .help = "Recolors every glyph.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "fill", .type = ARGAND_SCENE_RESOURCE, .flags = 0, .minimum = 0, .maximum = 0, .choices = "paint", .fallback = NULL, .help = "Fills beneath the node's output.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    OBJ("origin", origin_fields, "Where the node's (0, 0) lies in the paint's space."), BOOL("centers", NULL),
    NUM("index", NULL), NUM("inkOpacity", NULL), NUM("fillOpacity", NULL), OBJ("conversion", conversion_fields, NULL),
    INT("repaintUs", 0, US, NULL), OBJ("mix", mix_rule_fields, "Write by the encoded-sRGB mix rule."),
    NUM("indexStep", "Steps the ink's index along the node's glyphs, so a hue or palette walks along the characters."),
    NUM("fillIndexStep", "The same for the fill paint, by cell in row order."),
    OBJ("inkComposite", scene_composite_fields, "How every glyph's ink combines with the cell's background."),
    OBJ("fillComposite", scene_composite_fields, "How every fill combines with what is beneath. Not combined with mix."),
    LST("inkEffects", effect_fields, 0, MATERIAL_EFFECTS, "Color effects on every glyph's ink, in order."),
    LST("fillEffects", effect_fields, 0, MATERIAL_EFFECTS, "Color effects on every fill, in order."),
    CHOICE("stock", STOCK_MATERIALS, "A stock material (<argand/pattern_material.h>): its ink paint and conversion. The other fields, when present, then replace the stock's."),
    OBJ("stockOptions", stock_options_fields, "The stock material's parameters and pattern members."),
};

typedef struct MaterialObject {
    ArgandStockMaterial stock;
    ArgandMaterialHook hook;
    ArgandMaterialMix mix;
    ArgandCompositeOptions ink_composite, fill_composite;
    ArgandColorEffect ink_effects[MATERIAL_EFFECTS], fill_effects[MATERIAL_EFFECTS];
    ArgandRgba *palette;            /* what stock borrows */
} MaterialObject;

static void material_destroy(void *object)
{
    MaterialObject *m = object;
    if (m) free(m->palette);
    free(m);
}

static size_t effects_of(ArgandSceneArg list, ArgandColorEffect out[MATERIAL_EFFECTS])
{
    const size_t n = argand_scene_items(list) < MATERIAL_EFFECTS ? argand_scene_items(list) : MATERIAL_EFFECTS;
    for (size_t i = 0; i < n; i++) {
        const ArgandSceneArg e = argand_scene_item(list, i);
        out[i] = (ArgandColorEffect){.kind = (ArgandColorEffectKind)choice(e, "kind"), .amount = num(e, "amount")};
    }
    return n;
}

static ArgandMixOptions mix_options_of(ArgandSceneArg o)
{
    static const ArgandMixRounding roundings[] = {ARGAND_MIX_ROUND_NEAREST, ARGAND_MIX_TRUNCATE_PERMILLE};
    ArgandMixOptions m = {.ink = (ArgandMixInk)choice(o, "ink"), .erase = (ArgandMixErase)choice(o, "erase"), .rules = {.rounding = roundings[choice(o, "rounding")]}};
    if (argand_scene_present(argand_scene_member(o, "width"))) m.width = width_of(argand_scene_member(o, "width"));
    return m;
}

static ArgandResult op_material(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    MaterialObject *m = calloc(1, sizeof *m);
    if (!m) return ARGAND_RESULT_ALLOCATION_FAILED;
    void *object;
    ArgandResult r = ARGAND_RESULT_OK;
    /* A stock material first; the fields present then replace its members. */
    const ArgandSceneArg stock = argand_scene_get(a, "stock");
    if (argand_scene_present(stock)) {
        if ((r = stock_of(c, stock, argand_scene_get(a, "stockOptions"), &m->stock, &m->palette))) { material_destroy(m); return r; }
        m->hook = m->stock.hook;
    } else if (argand_scene_present(argand_scene_get(a, "stockOptions"))) {
        free(m);
        return argand_scene_context_fail(c, "stockOptions", "stockOptions needs stock");
    }
    if (argand_scene_present(argand_scene_get(a, "ink")) && !(r = argand_scene_context_resource(c, argand_scene_get(a, "ink"), &object, NULL)))
        m->hook.ink = &((const PaintObject *)object)->paint;
    if (!r && argand_scene_present(argand_scene_get(a, "fill")) && !(r = argand_scene_context_resource(c, argand_scene_get(a, "fill"), &object, NULL)))
        m->hook.fill = &((const PaintObject *)object)->paint;
    const ArgandSceneArg origin = argand_scene_get(a, "origin"), conv = argand_scene_get(a, "conversion"), mix = argand_scene_get(a, "mix");
    m->hook.origin = (ArgandCellPoint){(int32_t)integer(origin, "x"), (int32_t)integer(origin, "y")};
    m->hook.centers = argand_scene_bool(argand_scene_get(a, "centers"));
    m->hook.index = argand_scene_number(argand_scene_get(a, "index"));
    m->hook.ink_opacity = argand_scene_number(argand_scene_get(a, "inkOpacity"));
    m->hook.fill_opacity = argand_scene_number(argand_scene_get(a, "fillOpacity"));
    if (!argand_scene_present(stock) || argand_scene_present(conv))
        m->hook.conversion = (ArgandRgbaConversion){.gamut = (ArgandGamutPolicy)choice(conv, "gamut"), .rounding = (ArgandQuantize)choice(conv, "rounding"),
                                                    .chroma_steps = (uint8_t)integer(conv, "chromaSteps"),
                                                    .math = argand_scene_present(argand_scene_member(conv, "trig")) ? trig_of(choice(conv, "trig")) : NULL};
    m->hook.repaint_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "repaintUs"));
    if (argand_scene_present(mix)) {
        m->mix = (ArgandMaterialMix){.fill_alpha = num(mix, "fillAlpha"), .ink_alpha = num(mix, "inkAlpha"), .fill = mix_options_of(argand_scene_member(mix, "fill")),
                             .glyph = mix_options_of(argand_scene_member(mix, "glyph"))};
        m->hook.mix = &m->mix;
    }
    m->hook.index_step = argand_scene_number(argand_scene_get(a, "indexStep"));
    m->hook.fill_index_step = argand_scene_number(argand_scene_get(a, "fillIndexStep"));
    if (argand_scene_present(argand_scene_get(a, "inkComposite"))) {
        m->ink_composite = scene_composite_of(argand_scene_get(a, "inkComposite"));
        m->hook.ink_composite = &m->ink_composite;
    }
    if (argand_scene_present(argand_scene_get(a, "fillComposite"))) {
        m->fill_composite = scene_composite_of(argand_scene_get(a, "fillComposite"));
        m->hook.fill_composite = &m->fill_composite;
    }
    m->hook.ink_effect_count = effects_of(argand_scene_get(a, "inkEffects"), m->ink_effects);
    m->hook.fill_effect_count = effects_of(argand_scene_get(a, "fillEffects"), m->fill_effects);
    m->hook.ink_effects = m->ink_effects;
    m->hook.fill_effects = m->fill_effects;
    if (!r && m->hook.mix && (m->hook.ink_composite || m->hook.fill_composite))
        r = argand_scene_context_fail(c, "mix", "A material takes mix or a composite, not both");
    /* Channels draws no characters, and some sets do not go together. */
    if (!r && !argand_cell_composite_valid(m->hook.ink_composite))
        r = argand_scene_context_fail(c, "inkComposite", "The glyphs do not go together, or the method is not subcell");
    if (!r && !argand_cell_composite_valid(m->hook.fill_composite))
        r = argand_scene_context_fail(c, "fillComposite", "The glyphs do not go together, or the method is not subcell");
    if (!r && !argand_color_effects_valid(m->ink_effects, m->hook.ink_effect_count))
        r = argand_scene_context_fail(c, "inkEffects", "An effect amount is outside its range");
    if (!r && !argand_color_effects_valid(m->fill_effects, m->hook.fill_effect_count))
        r = argand_scene_context_fail(c, "fillEffects", "An effect amount is outside its range");
    if (r) { material_destroy(m); return r; }
    return argand_scene_context_provide(c, m, material_destroy);
}

/* Shared by plots and digits: a ground rule and a sample paint. */
const ArgandSceneField scene_ground_fields[3] = {
    CHOICE("kind", "fill beneath", "Fill the ground, or let what lies beneath show."), NUM("inkAlpha", NULL),
    OBJ("mix", mix_options_fields, NULL),
};
const ArgandSceneField scene_sample_paint_fields[5] = {
    {.name = "paint", .type = ARGAND_SCENE_RESOURCE, .flags = 0, .minimum = 0, .maximum = 0, .choices = "paint", .fallback = NULL, .help = "Colors every lit sample.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "origin", .type = ARGAND_SCENE_NUMBER, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "[x, y] of the node's (0, 0) in the paint's space.", .fields = NULL, .field_count = 0, .min_items = 2, .max_items = 2, .property = 0},
    NUM("index", NULL), OBJ("conversion", conversion_fields, NULL), INT("repaintUs", 0, US, NULL),
};

ArgandPlotGround scene_ground_of(ArgandSceneArg o)
{
    return (ArgandPlotGround){.kind = (ArgandPlotGroundKind)choice(o, "kind"), .ink_alpha = num(o, "inkAlpha"), .mix = mix_options_of(argand_scene_member(o, "mix"))};
}

ArgandResult scene_sample_paint_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandPlotPaint *out)
{
    memset(out, 0, sizeof *out);
    if (!argand_scene_present(o)) return ARGAND_RESULT_OK;
    void *object;
    if (argand_scene_present(argand_scene_member(o, "paint"))) {
        const ArgandResult r = argand_scene_context_resource(c, argand_scene_member(o, "paint"), &object, NULL);
        if (r) return r;
        out->paint = &((const PaintObject *)object)->paint;
    }
    const ArgandSceneArg origin = argand_scene_member(o, "origin"), conv = argand_scene_member(o, "conversion");
    out->origin = (ArgandPoint){argand_scene_number(argand_scene_item(origin, 0)), argand_scene_number(argand_scene_item(origin, 1))};
    out->index = num(o, "index");
    out->conversion = (ArgandRgbaConversion){.gamut = (ArgandGamutPolicy)choice(conv, "gamut"), .rounding = (ArgandQuantize)choice(conv, "rounding"),
                                             .chroma_steps = (uint8_t)integer(conv, "chromaSteps"),
                                             .math = argand_scene_present(argand_scene_member(conv, "trig")) ? trig_of(choice(conv, "trig")) : NULL};
    out->repaint_us = (ArgandTimeUs)integer(o, "repaintUs");
    return ARGAND_RESULT_OK;
}

ArgandResult scene_paint_of(ArgandSceneContext *c, ArgandSceneArg arg, const ArgandPaint **out)
{
    *out = NULL;
    if (!argand_scene_present(arg)) return ARGAND_RESULT_OK;
    void *object;
    const ArgandResult r = argand_scene_context_resource(c, arg, &object, NULL);
    if (!r) *out = &((const PaintObject *)object)->paint;
    return r;
}

/* The hook a material element field installs: a private copy of the
 * record, which the hook writes while its node paints. */
ArgandResult scene_material_hook(ArgandSceneContext *c, ArgandSceneArg arg, ArgandPaintHook *out)
{
    void *object;
    ArgandResult r = argand_scene_context_resource(c, arg, &object, NULL);
    ArgandMaterialHook *copy;
    if (!r) r = argand_scene_context_keep(c, sizeof *copy, (void **)&copy);
    if (r) return r;
    *copy = ((const MaterialObject *)object)->hook;
    copy->painting = NULL;
    *out = argand_material_hook(copy);
    return ARGAND_RESULT_OK;
}

/* ---- frames, for panel mesh sources ---- */

static void frame_destroy(void *object) { argand_frame_destroy(object); }
static const ArgandSceneField frame_fields[] = {
    OBJ("size", size_fields, NULL),
    TUP("cells", art_cell_items, ARGAND_SCENE_LIST | ARGAND_SCENE_REQUIRED, 0, 16777216, "Row-major [scalar, foreground, background]; 0 is empty."),
};

static ArgandResult op_frame(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandCellSize size = {(uint32_t)integer(argand_scene_get(a, "size"), "columns"), (uint32_t)integer(argand_scene_get(a, "size"), "rows")};
    const ArgandSceneArg list = argand_scene_get(a, "cells");
    const size_t n = argand_scene_items(list);
    if ((uint64_t)size.columns * size.rows != n) return argand_scene_context_fail(c, "cells", "Cell count must be columns times rows");
    ArgandPlacedGlyph *cells = calloc(n ? n : 1, sizeof *cells);
    char *glyphs = calloc(n ? n * 4 : 1, 1);
    if (!cells || !glyphs) { free(cells); free(glyphs); return ARGAND_RESULT_ALLOCATION_FAILED; }
    for (size_t i = 0; i < n; i++) {
        const ArgandSceneArg t = argand_scene_item(list, i);
        const uint32_t s = (uint32_t)argand_scene_integer(argand_scene_item(t, 0));
        char *g = glyphs + i * 4;
        size_t k = 0;
        if (s >= 0x10000) { g[k++] = (char)(0xf0 | s >> 18); g[k++] = (char)(0x80 | ((s >> 12) & 63)); g[k++] = (char)(0x80 | ((s >> 6) & 63)); g[k++] = (char)(0x80 | (s & 63)); }
        else if (s >= 0x800) { g[k++] = (char)(0xe0 | s >> 12); g[k++] = (char)(0x80 | ((s >> 6) & 63)); g[k++] = (char)(0x80 | (s & 63)); }
        else if (s >= 0x80) { g[k++] = (char)(0xc0 | s >> 6); g[k++] = (char)(0x80 | (s & 63)); }
        else if (s) g[k++] = (char)s;
        cells[i] = (ArgandPlacedGlyph){.position = {(int32_t)(i % size.columns), (int32_t)(i / size.columns)}, .glyph = {g, k}, .columns = (uint8_t)(k ? 1 : 0),
                                       .style = {.foreground = k ? argand_scene_color(argand_scene_item(t, 1)) : (ArgandRgba){0, 0, 0, 0}, .background = argand_scene_color(argand_scene_item(t, 2))}, .owner = 0};
    }
    ArgandFrame *frame;
    const ArgandResult r = argand_frame_from_cells(NULL, size, cells, n, &frame);
    free(cells);
    free(glyphs);
    return r ? argand_scene_context_fail(c, "cells", "Frame rejected") : argand_scene_context_provide(c, frame, frame_destroy);
}

#define RES_OP(name_, help_, fields_, apply_, realizes_) \
    {.name = name_, .help = help_, .kind = ARGAND_SCENE_OP_RESOURCE, .fields = fields_, .field_count = COUNT(fields_), .check = NULL, .apply = apply_, .user = NULL, .flags = 0, .realizes = realizes_, .save = NULL, .load = NULL, .collect = NULL}

ArgandResult scene_register_assets(ArgandScene *scene)
{
    const ArgandSceneOp ops[] = {
        RES_OP("art", "Cell art from cells, command words or ANSI text.", cell_art_resource_fields, op_cell_art_resource,
               "argand_cell_art_create argand_cell_art_decode_ansi argand_cell_art_from_words"),
        RES_OP("tdf-font", "A TheDraw font file.", font_fields, op_tdf_font, "argand_tdf_decode"),
        RES_OP("tdf-text", "TheDraw lettering as cell art.", tdf_text_fields, op_tdf_text, "argand_tdf_render"),
        RES_OP("outline-font", "A TrueType or OpenType CFF font file.", font_fields, op_outline_font, "argand_outline_font_decode"),
        RES_OP("outline-text", "Outline lettering drawn on a canvas and read back as cell art.", outline_text_fields, op_outline_text,
               "argand_outline_text_draw argand_canvas_render"),
        RES_OP("palette-set", "Named palettes in the palettes.json format.", palette_set_fields, op_palette_set,
               "argand_palette_set_decode_json"),
        RES_OP("paint", "A paint: solid, gradient, palette ramp, channel tracks, a sampler formula or a stock material's ink.", paint_fields, op_paint, NULL),
        RES_OP("material", "A material: paints that color a node, with mixing rules, or one of the 24 stock materials by name (elements name it in material).",
               material_fields, op_material, "argand_material_hook argand_material_stock"),
        RES_OP("frame", "A frame of cells, a panel mesh source.", frame_fields, op_frame, "argand_frame_from_cells"),
        {.name = "cell-art", .help = "Cell art drawn over what lies beneath.", .kind = ARGAND_SCENE_OP_ELEMENT, .fields = cell_art_fields, .field_count = COUNT(cell_art_fields), .check = NULL,
         .apply = op_cell_art, .user = NULL, .flags = 0, .realizes = "argand_cell_art_mount argand_cell_art_update", .save = NULL, .load = NULL, .collect = NULL},
    };
    for (size_t i = 0; i < COUNT(ops); i++) {
        const ArgandResult r = argand_scene_register(scene, &ops[i]);
        if (r) return r;
    }
    const ArgandResult r = scene_register_image(scene);
    return r ? r : scene_register_image_view(scene);
}
