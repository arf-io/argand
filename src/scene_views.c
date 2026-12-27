/* Element and resource ops for the core library's paint views, cell art,
 * mixed layers, prompts, status areas, modal layers, window chrome and
 * particle views. As in scene_stock.c, each table mirrors its options
 * record; absent fields read as the record's zero value. Formulas are
 * named callbacks: a "formula" field names a provider that fills a
 * record's callbacks and their context, and data fields fill the rest. */
#include "canvas_internal.h"
#include "scene_fields.h"

#include <argand/widget_look.h>
#include <argand/cell_art.h>
#include <argand/modal.h>
#include <argand/popover.h>
#include <argand/modal_edit.h>
#include <argand/notification.h>
#include <argand/outline_font.h>
#include <argand/paint_mix.h>
#include <argand/paint_view.h>
#include <argand/particle_effect.h>
#include <argand/prompt.h>
#include <argand/prompt_material.h>
#include <argand/tdf.h>
#include <argand/text_transition.h>
#include <argand/window_chrome.h>
#include <argand/window_transition.h>
#include <argand/window_background.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "text_transition_internal.h"
#include "window_transition_internal.h"
#include "window_background_internal.h"
#include "color_map_internal.h"

#define AVERAGES "linear srgb srgb-floor oklab oklch hsl last"
#define SAMPLINGS ARGAND_SAMPLING_NAMES

typedef ArgandResult (*Provider)(void *instance, void *record);

/* Run the formula provider a CALLBACK argument names over a record. */
static ArgandResult provide(ArgandSceneContext *c, ArgandSceneArg arg, void *record)
{
    if (!argand_scene_present(arg)) return ARGAND_RESULT_OK;
    const ArgandSceneCallback *cb;
    void *instance;
    ArgandResult r = argand_scene_context_instance(c, arg, &cb, &instance);
    if (r) return r;
    if (cb->kind != ARGAND_SCENE_CALLBACK_FUNCTION) return argand_scene_context_fail(c, arg.field->name, "Not a formula provider");
    return ((Provider)cb->function)(instance, record) ? argand_scene_context_fail(c, arg.field->name, "Formula provider failed") :
                                                         ARGAND_RESULT_OK;
}

/* A function callback and its instance, for records with one callback. */
static void (*function_of(ArgandSceneContext *c, ArgandSceneArg arg, void **user, ArgandResult *status))(void)
{
    const ArgandSceneCallback *cb;
    *user = NULL;
    if (*status || !argand_scene_present(arg)) return NULL;
    *status = argand_scene_context_instance(c, arg, &cb, user);
    if (*status) return NULL;
    if (cb->kind == ARGAND_SCENE_CALLBACK_FUNCTION) return cb->function;
    *status = argand_scene_context_fail(c, arg.field->name, "Not a function callback");
    return NULL;
}

static ArgandCellPoint point_of(ArgandSceneArg o)
{
    return (ArgandCellPoint){(int32_t)argand_scene_integer(argand_scene_member(o, "x")), (int32_t)argand_scene_integer(argand_scene_member(o, "y"))};
}

static ArgandCellSize cells_of(ArgandSceneArg o)
{
    return (ArgandCellSize){(uint32_t)argand_scene_integer(argand_scene_member(o, "columns")), (uint32_t)argand_scene_integer(argand_scene_member(o, "rows"))};
}

static ArgandTint tint_of(ArgandSceneArg o)
{
    return (ArgandTint){.color = argand_scene_color(argand_scene_member(o, "color")), .alpha = argand_scene_number(argand_scene_member(o, "alpha"))};
}

static const ArgandSceneField point_fields[] = {
    FLD("x", ARGAND_SCENE_INTEGER, B, -2147483647.0, 2147483647.0, NULL, NULL, NULL),
    FLD("y", ARGAND_SCENE_INTEGER, B, -2147483647.0, 2147483647.0, NULL, NULL, NULL),
};
static const ArgandSceneField cell_rect_fields[] = {
    FLD("x", ARGAND_SCENE_INTEGER, B, -2147483647.0, 2147483647.0, NULL, NULL, NULL),
    FLD("y", ARGAND_SCENE_INTEGER, B, -2147483647.0, 2147483647.0, NULL, NULL, NULL),
    FLD("columns", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("rows", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
};
static ArgandCellRect cell_rect_of(ArgandSceneArg o) { return (ArgandCellRect){point_of(o), cells_of(o)}; }

static const ArgandSceneField tint_fields[] = {
    FLD("color", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
    FLD("alpha", ARGAND_SCENE_NUMBER, B, -1e9, 1e9, NULL, NULL, "Coverage, clamped to 0..1 where it mixes."),
};
static const ArgandSceneField mix_fields[] = {
    FLD("ink", ARGAND_SCENE_CHOICE, 0, 0, 0, "keep tinted all", NULL, "Which glyph ink beneath a fill takes the tint."),
    FLD("erase", ARGAND_SCENE_CHOICE, 0, 0, 0, "none text all", NULL, NULL),
    CBK("classify", "glyph-ink", 0, "A registered glyph classifier; absent is the stock one."),
    FLD("rounding", ARGAND_SCENE_CHOICE, 0, 0, 0, "nearest truncate-permille", NULL, NULL),
    OBJ("width", width_fields, "Measure glyphs under this policy; absent writes every glyph one column."),
};

static ArgandMixOptions mix_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandResult *status)
{
    static const ArgandMixRounding roundings[] = {ARGAND_MIX_ROUND_NEAREST, ARGAND_MIX_TRUNCATE_PERMILLE};
    ArgandMixOptions m = {.ink = (ArgandMixInk)argand_scene_choice(argand_scene_member(o, "ink")), .erase = (ArgandMixErase)argand_scene_choice(argand_scene_member(o, "erase")),
                          .rules = {.rounding = roundings[argand_scene_choice(argand_scene_member(o, "rounding"))]}};
    if (argand_scene_present(argand_scene_member(o, "width"))) m.width = width_of(argand_scene_member(o, "width"));
    m.rules.classify = (ArgandGlyphInkFn)function_of(c, argand_scene_member(o, "classify"), &m.rules.user, status);
    return m;
}

/* ---- text effect ---- */

static const ArgandSceneField axis_fields[] = {
    FLD("min", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("max", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("bounded", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
};
static const ArgandSceneField text_layout_fields[] = {
    OBJ("width", width_fields, NULL),
    OBJ("columns", axis_fields, "Layout bounds across."), OBJ("rows", axis_fields, "Layout bounds down."),
    FLD("wrap", ARGAND_SCENE_CHOICE, 0, 0, 0, "none word cluster", NULL, NULL),
    FLD("align", ARGAND_SCENE_CHOICE, 0, 0, 0, "start center end", NULL, NULL),
    FLD("direction", ARGAND_SCENE_CHOICE, 0, 0, 0, "auto ltr rtl", NULL, NULL),
    FLD("tabStop", ARGAND_SCENE_INTEGER, B, 0, 256, NULL, NULL, "Zero selects 4."),
    FLD("ellipsis", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
};
static const ArgandSceneField span_fields[] = {
    FLD("begin", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "Source byte range start."),
    FLD("end", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL), FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
    LINK_FIELD,
    LETTERS_FIELDS,
};
static const ArgandSceneField schedule_fields[] = {
    FLD("staggerUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("jitterUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("durationVariationUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("batchSize", ARGAND_SCENE_INTEGER, B, 0, 9007199254740991.0, NULL, NULL, NULL),
    FLD("seed", ARGAND_SCENE_INTEGER, B, 0, 9007199254740991.0, NULL, NULL, NULL),
};
static const ArgandSceneField glyph_effect_fields[] = {
    FLD("kind", ARGAND_SCENE_CHOICE, 0, 0, 0, "original scramble flipboard", NULL, NULL),
    {.name = "alphabet", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Glyphs to cycle through; absent: space, A-Z and 0-9.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 4096, .property = 0},
    FLD("intervalUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("rotations", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
};
static const ArgandSceneField trails_fields[] = {
    FLD("count", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("spacingUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("decay", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, NULL),
    FLD("mode", ARGAND_SCENE_CHOICE, 0, 0, 0, "history echo echo-rising", NULL, NULL),
};
/* The rules of FLATTEN ink; absent members are the effect's stock. */
static const ArgandSceneField text_mix_fields[] = {
    FLD("rounding", ARGAND_SCENE_CHOICE, 0, 0, 0, "nearest weighted truncate-permille linear-light", NULL, NULL),
    FLD("flatten", ARGAND_SCENE_CHOICE, 0, 0, 0, "coverage half-blocks background shapes", NULL, NULL),
};
static const ArgandSceneField effect_fields[] = {
    FLD("delayUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("durationUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    OBJ("schedule", schedule_fields, NULL),
    FLD("order", ARGAND_SCENE_CHOICE, 0, 0, 0, "logical reverse-logical visual reverse-visual rows columns diagonals rings spiral random spread", NULL,
        "Which letters begin first; spread goes from one letter to its neighbors."),
    FLD("visibility", ARGAND_SCENE_CHOICE, 0, 0, 0, "reveal hide visible", NULL, NULL),
    FLD("opacityEasing", ARGAND_SCENE_CHOICE, 0, 0, 0, EASINGS, NULL, NULL),
    OBJ("glyphs", glyph_effect_fields, NULL),
    FLD("seed", ARGAND_SCENE_INTEGER, B, 0, 9007199254740991.0, NULL, NULL, NULL),
    OBJ("trails", trails_fields, NULL),
    CBK("formula", "text-effect", 0, "Provider of transform, schedule hook and their context."),
    FLD("transformAll", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("hue", ARGAND_SCENE_CHOICE, 0, 0, 0, "hsl oklab", NULL, NULL),
    FLD("quantize", ARGAND_SCENE_CHOICE, 0, 0, 0, "encoded linear", NULL, NULL),
    FLD("ink", ARGAND_SCENE_CHOICE, 0, 0, 0, "over flatten", NULL, NULL),
    FLD("rounding", ARGAND_SCENE_CHOICE, 0, 0, 0, "nearest half-up floor", NULL, NULL),
    OBJ("mix", text_mix_fields, "How FLATTEN ink reads the cell beneath and mixes toward the pose."),
    OBJ("orderFrom", scene_text_point_fields, "Where rings, spiral and spread begin: shares of the way from the text's middle to its edges."),
    FLD("orderReverse", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The last begin first."),
    FLD("orderSpanUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "From the first beginning to the last, in place of the schedule's stagger."),
    OBJ("path", scene_text_path_fields, "The way on which the letters come to their cells. The last picture is the plain text, and visibility hide plays the whole backwards."),
    OBJ("light", scene_text_light_fields, "Lights that wander over the text and flashes; letters are dark where none falls."),
    OBJ("sparks", scene_text_sparks_fields, "What flies off where a letter arrives."),
    LST("extras", scene_text_extra_fields, 0, 16, "Characters that are not in the text."),
};
/* The stock transitions, in argand_text_transition_info order
 * (tests/consumer/text_transition.c checks the two agree). */
#define TEXT_TRANSITIONS \
    "direct-ink ink-dissolve glyph-rain cipher-resolve station-board ribbon-left ribbon-right travelling-line " \
    "satellite-type star-map-type prism-stitch gravity-loom scanline-type elastic-type keystep curtain-type " \
    "glyph-fall ash-type instant-ink velvet-dissolve skyfall-type static-resolve departure-board weft-left " \
    "weft-right rising-ink falling-ink ticker-type iris-type constellation-type prism-weave ink-tide " \
    "comet-stitch orbital-type folded-type zipper-type gather burst tumble orbit-in trade-places comet spread " \
    "line-jitter spotlights rings rain-in storm swarm row-shuffle print-head fall-and-return"
/* ArgandTextTransitionOptions; an absent member is the transition's stock. */
static const ArgandSceneField transition_fields[] = {
    FLD("seed", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, "2030", NULL),
    FLD("phase", ARGAND_SCENE_CHOICE, 0, 0, 0, "show hide", NULL, "hide plays the transition out."),
    FLD("model", ARGAND_SCENE_CHOICE, 0, 0, 0, "canonical source reverse-show source-paint", NULL,
        "How poses are placed and inked (ArgandTextTransitionModel)."),
    FLD("durationUs", ARGAND_SCENE_INTEGER, B, 0, 60000000, NULL, NULL, "Each cluster's duration, which variation makes longer or shorter; absent: 1.2 s. The whole run is over at the element's endsUs in the scene's info."),
    FLD("staggerUs", ARGAND_SCENE_INTEGER, B, 0, 10000000, NULL, NULL, "Start step from one rank to the next."),
    FLD("jitterUs", ARGAND_SCENE_INTEGER, B, 0, 10000000, NULL, NULL, "Seeded start jitter of a scattered transition."),
    FLD("delayUs", ARGAND_SCENE_INTEGER, B, 0, 60000000, NULL, NULL, NULL),
    FLD("batchSize", ARGAND_SCENE_INTEGER, B, 0, 128, NULL, NULL, "Clusters that share a start; zero is one."),
    FLD("distance", ARGAND_SCENE_NUMBER, B, 0, 100, NULL, NULL, "Travel across rows, in cells. A glyph on its way may be drawn anywhere in the element's bounds, also beside the settled words."),
    FLD("scatter", ARGAND_SCENE_NUMBER, B, 0, 120, NULL, NULL, "Travel across columns, in cells."),
    FLD("variation", ARGAND_SCENE_NUMBER, B, 0, 2, NULL, NULL, "Seeded share by which durations vary; zero: every cluster takes durationUs."),
    FLD("wind", ARGAND_SCENE_NUMBER, B, -100, 100, NULL, NULL, NULL),
    FLD("overshoot", ARGAND_SCENE_NUMBER, B, 0, 3, NULL, NULL, NULL),
    FLD("cycles", ARGAND_SCENE_NUMBER, B, 0, 50, NULL, NULL, "Turns of an orbit or flipboard."),
    FLD("scrambleHz", ARGAND_SCENE_NUMBER, B, 0, 120, NULL, NULL, NULL),
    FLD("hueSpread", ARGAND_SCENE_NUMBER, B, -360, 360, NULL, NULL, "Degrees of hue across the run."),
    FLD("trailLength", ARGAND_SCENE_INTEGER, B, 0, 8, NULL, NULL, "Echo trails of the transitions that draw them."),
    FLD("easing", ARGAND_SCENE_CHOICE, 0, 0, 0, "smooth linear ease-in ease-out smoother sine step cubic back bounce spring", NULL, NULL),
    FLD("alphabet", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Glyphs scrambles and flipboards cycle through; absent: space, A-Z, 0-9."),
    FLD("reverseOrder", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("randomOrder", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Clusters start in a seeded shuffle."),
    FLD("local", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Hold every cluster settled and visible."),
    FLD("inkOverSpans", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Paint the ink over the colors of spans too; absent, a span keeps the colors it names."),
    OBJ("screen", size_fields, "The frame source-paint wraps and clips by; absent does neither."),
};
static const ArgandSceneField text_effect_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    OBJ("layout", text_layout_fields, NULL),
    OBJ("position", point_fields, "Node-local origin of the layout."),
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, INK("text"), "Base paint color."),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
    LST("spans", span_fields, 0, 4096, "Per-range colors, links and letters; the last matching span wins."),
    LINK_FIELD,
    LETTERS_FIELDS,
    FLD("gamut", ARGAND_SCENE_CHOICE, 0, 0, 0, "clip reduce-chroma reject", NULL, NULL),
    OBJ("effect", effect_fields, NULL),
    {.name = "transition", .type = ARGAND_SCENE_CHOICE, .flags = ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = TEXT_TRANSITIONS,
     .fallback = NULL, .help = "A stock transition (<argand/text_transition.h>) in place of effect: its schedule, poses, trails and ink. "
                               "The text's width is the layout's column bound, its origin position and its ink foreground.",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    OBJ("transitionOptions", transition_fields, "The transition's seed and parameters."),
    FLD("startUs", ARGAND_SCENE_INTEGER, B, 0, (double)SCENE_LAST_US, NULL, NULL, "Tree time the effect clock starts."),
    FLD("doneUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "Stop repainting this long after start; zero: when its last cluster has settled, which for text without an effect is at once."),
    FLD("frameUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "Repaint cadence; zero selects 16 ms."),
    OBJ("preferred", size_fields, NULL),
};

static ArgandExtentRange axis_of(ArgandSceneArg o)
{
    return (ArgandExtentRange){.min = (uint32_t)argand_scene_integer(argand_scene_member(o, "min")), .max = (uint32_t)argand_scene_integer(argand_scene_member(o, "max")),
                          .bounded = argand_scene_bool(argand_scene_member(o, "bounded"))};
}

/* Element ops have no separate check pass: op_text_effect runs this first. */
static ArgandResult check_text_effect(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const bool transition = argand_scene_present(argand_scene_get(a, "transition"));
    if (transition && argand_scene_present(argand_scene_get(a, "effect")))
        return argand_scene_context_fail(c, "transition", "A transition is the whole effect: give transition or effect, not both");
    if (!transition && argand_scene_present(argand_scene_get(a, "transitionOptions")))
        return argand_scene_context_fail(c, "transitionOptions", "transitionOptions requires transition");
    return ARGAND_RESULT_OK;
}

/* The transition the element names, built in memory kept for this
 * realization, as the effect record. */
static ArgandResult transition_effect(ArgandSceneContext *c, const ArgandSceneArgs *a, ArgandByteView text, ArgandTextEffect *effect)
{
    const ArgandSceneArg t = argand_scene_get(a, "transitionOptions"), screen = argand_scene_member(t, "screen");
    const ArgandSceneArg layout = argand_scene_get(a, "layout");
    ArgandTextTransitionOptions o;
    memset(&o, 0, sizeof o);
#define SET_US(field, bit, member) \
    if (argand_scene_present(argand_scene_member(t, field))) { o.member = (ArgandTimeUs)argand_scene_integer(argand_scene_member(t, field)); o.set |= bit; }
#define SET_NUMBER(field, bit, member) \
    if (argand_scene_present(argand_scene_member(t, field))) { o.member = argand_scene_number(argand_scene_member(t, field)); o.set |= bit; }
    SET_US("durationUs", ARGAND_TEXT_TRANSITION_SET_DURATION, duration_us)
    SET_US("staggerUs", ARGAND_TEXT_TRANSITION_SET_STAGGER, stagger_us)
    SET_US("jitterUs", ARGAND_TEXT_TRANSITION_SET_JITTER, jitter_us)
    SET_NUMBER("distance", ARGAND_TEXT_TRANSITION_SET_DISTANCE, distance)
    SET_NUMBER("scatter", ARGAND_TEXT_TRANSITION_SET_SCATTER, scatter)
    SET_NUMBER("variation", ARGAND_TEXT_TRANSITION_SET_VARIATION, variation)
    SET_NUMBER("wind", ARGAND_TEXT_TRANSITION_SET_WIND, wind)
    SET_NUMBER("overshoot", ARGAND_TEXT_TRANSITION_SET_OVERSHOOT, overshoot)
    SET_NUMBER("cycles", ARGAND_TEXT_TRANSITION_SET_CYCLES, cycles)
    SET_NUMBER("scrambleHz", ARGAND_TEXT_TRANSITION_SET_SCRAMBLE, scramble_hz)
    SET_NUMBER("hueSpread", ARGAND_TEXT_TRANSITION_SET_HUE_SPREAD, hue_spread)
    if (argand_scene_present(argand_scene_member(t, "trailLength"))) {
        o.trail_length = (uint32_t)argand_scene_integer(argand_scene_member(t, "trailLength"));
        o.set |= ARGAND_TEXT_TRANSITION_SET_TRAILS;
    }
#undef SET_US
#undef SET_NUMBER
    o.delay_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(t, "delayUs"));
    o.batch = (uint32_t)argand_scene_integer(argand_scene_member(t, "batchSize"));
    o.easing = (ArgandTextTransitionEasing)argand_scene_choice(argand_scene_member(t, "easing"));
    o.alphabet = argand_scene_text(argand_scene_member(t, "alphabet"));
    o.hide = argand_scene_choice(argand_scene_member(t, "phase")) == 1;
    o.reverse_order = argand_scene_bool(argand_scene_member(t, "reverseOrder"));
    o.random_order = argand_scene_bool(argand_scene_member(t, "randomOrder"));
    o.local = argand_scene_bool(argand_scene_member(t, "local"));
    o.keep_spans = !argand_scene_bool(argand_scene_member(t, "inkOverSpans"));
    o.model = (ArgandTextTransitionModel)argand_scene_choice(argand_scene_member(t, "model"));
    o.position = point_of(argand_scene_get(a, "position"));
    o.width = (uint32_t)argand_scene_integer(argand_scene_member(argand_scene_member(layout, "columns"), "max"));
    o.screen = cells_of(screen);
    o.start_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "startUs"));
    ArgandTextTransitionInfo info;
    if (argand_text_transition_info(argand_scene_choice(argand_scene_get(a, "transition")), &info))
        return argand_scene_context_fail(c, "transition", "Unknown transition");
    /* Letters on a path keep the colors of their spans. */
    if (!info.path) o.ink = argand_scene_color(argand_scene_get(a, "foreground"));
    const char *name = info.name;
    const uint32_t seed = (uint32_t)argand_scene_integer(argand_scene_member(t, "seed"));
    size_t bytes;
    void *memory;
    ArgandResult r = argand_text_transition_measure_(name, text, &o, &bytes);
    if (r) return argand_scene_context_fail(c, "transition", r == ARGAND_RESULT_OUT_OF_RANGE ? "Text or option out of range" : "Invalid transition");
    if ((r = argand_scene_context_keep(c, bytes, &memory))) return r;
    if ((r = argand_text_transition_build_(memory, bytes, name, seed, text, &o))) return argand_scene_context_fail(c, "transition", "Invalid transition");
    return argand_text_transition_effect(memory, effect);
}

/* A scramble or a flipboard given no alphabet, or no interval, takes the stock ones, as the transitions do: space,
 * A to Z and 0 to 9, each glyph shown for 42 ms. */
static const char STOCK_ALPHABET[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
enum { STOCK_GLYPH_INTERVAL_US = 42000 };

static ArgandResult op_text_effect(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    ArgandResult checked = check_text_effect(c, a, user);
    if (checked) return checked;
    const ArgandSceneArg layout = argand_scene_get(a, "layout"), effect = argand_scene_get(a, "effect");
    const ArgandSceneArg spans = argand_scene_get(a, "spans"), glyphs = argand_scene_member(effect, "glyphs");
    const ArgandSceneArg alphabet = argand_scene_member(glyphs, "alphabet");
    const bool cycling = argand_scene_choice(argand_scene_member(glyphs, "kind")) != ARGAND_TEXT_ORIGINAL_GLYPHS;
    const size_t given = argand_scene_items(alphabet), glyph_count = given ? given : cycling ? sizeof STOCK_ALPHABET - 1 : 0;
    const ArgandTimeUs interval = (ArgandTimeUs)argand_scene_integer(argand_scene_member(glyphs, "intervalUs"));
    const size_t span_count = argand_scene_items(spans);
    ArgandTextPaintSpan *span = calloc(span_count ? span_count : 1, sizeof *span);
    ArgandByteView *letters = calloc(glyph_count ? glyph_count : 1, sizeof *letters);
    if (!span || !letters) { free(span); free(letters); return ARGAND_RESULT_ALLOCATION_FAILED; }
    for (size_t i = 0; i < span_count; i++) {
        const ArgandSceneArg s = argand_scene_item(spans, i);
        span[i] = (ArgandTextPaintSpan){.source = {(size_t)argand_scene_integer(argand_scene_member(s, "begin")), (size_t)argand_scene_integer(argand_scene_member(s, "end"))},
                                        .style = {.color = {.foreground = argand_scene_color(argand_scene_member(s, "foreground")), .background = argand_scene_color(argand_scene_member(s, "background"))}, .owner = 0, .foreground = NULL, .background = NULL}};
        span[i].style.letters = scene_letters_in(s);
        checked = scene_link_of(c, "spans", argand_scene_member(s, "link"), &span[i].style.link);
        if (checked) { free(span); free(letters); return checked; }
    }
    for (size_t i = 0; i < glyph_count; i++)
        letters[i] = given ? argand_scene_text(argand_scene_item(alphabet, i)) : (ArgandByteView){STOCK_ALPHABET + i, 1};
    ArgandTextEffectViewOptions o;
    memset(&o, 0, sizeof o);
    o.text = argand_scene_text(argand_scene_get(a, "text"));
    o.layout = (ArgandTextLayoutOptions){.width = width_of(argand_scene_member(layout, "width")),
                                         .bounds = {.columns = axis_of(argand_scene_member(layout, "columns")), .rows = axis_of(argand_scene_member(layout, "rows"))},
                                         .wrap = (ArgandWrapMode)argand_scene_choice(argand_scene_member(layout, "wrap")),
                                         .align = (ArgandAlign)argand_scene_choice(argand_scene_member(layout, "align")),
                                         .base_direction = (ArgandDirection)argand_scene_choice(argand_scene_member(layout, "direction")),
                                         .tab_stop = (uint32_t)argand_scene_integer(argand_scene_member(layout, "tabStop")),
                                         .ellipsis = argand_scene_bool(argand_scene_member(layout, "ellipsis"))};
    if (!argand_scene_present(argand_scene_member(layout, "width"))) o.layout.width = (ArgandWidthPolicy){.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO};
    o.position = point_of(argand_scene_get(a, "position"));
    o.paint.base.color = (ArgandCellStyle){.foreground = argand_scene_color(argand_scene_get(a, "foreground")), .background = argand_scene_color(argand_scene_get(a, "background"))};
    o.paint.base.letters = scene_letters_of(a);
    checked = scene_link_of(c, "link", argand_scene_get(a, "link"), &o.paint.base.link);
    if (checked) { free(span); free(letters); return checked; }
    o.paint.spans = span_count ? span : NULL;
    o.paint.count = span_count;
    o.paint.gamut = (ArgandGamutPolicy)argand_scene_choice(argand_scene_get(a, "gamut"));
    ArgandTextEffect *e = &o.effect;
    const bool transition = argand_scene_present(argand_scene_get(a, "transition"));
    ArgandResult r = transition ? transition_effect(c, a, o.text, e) : provide(c, argand_scene_member(effect, "formula"), e);
    if (!transition) {
        const ArgandSceneArg sched = argand_scene_member(effect, "schedule"), trails = argand_scene_member(effect, "trails");
        e->delay_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(effect, "delayUs"));
        e->duration_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(effect, "durationUs"));
        e->schedule = (ArgandTrackSchedule){.stagger_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(sched, "staggerUs")),
                                            .jitter_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(sched, "jitterUs")),
                                            .duration_variation_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(sched, "durationVariationUs")),
                                            .batch_size = (uint64_t)argand_scene_integer(argand_scene_member(sched, "batchSize")),
                                            .seed = (uint64_t)argand_scene_integer(argand_scene_member(sched, "seed"))};
        e->order = (ArgandTextEffectOrder)argand_scene_choice(argand_scene_member(effect, "order"));
        e->visibility = (ArgandTextVisibility)argand_scene_choice(argand_scene_member(effect, "visibility"));
        e->opacity_easing = (ArgandEasing)argand_scene_choice(argand_scene_member(effect, "opacityEasing"));
        e->glyphs = (ArgandTextGlyphEffect){.kind = (ArgandTextGlyphEffectKind)argand_scene_choice(argand_scene_member(glyphs, "kind")),
                                            .alphabet = glyph_count ? letters : NULL, .count = glyph_count,
                                            .interval_us = interval ? interval : cycling ? STOCK_GLYPH_INTERVAL_US : 0,
                                            .rotations = (uint32_t)argand_scene_integer(argand_scene_member(glyphs, "rotations"))};
        e->seed = (uint64_t)argand_scene_integer(argand_scene_member(effect, "seed"));
        e->trails = (ArgandTextTrails){.count = (uint32_t)argand_scene_integer(argand_scene_member(trails, "count")),
                                       .spacing_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(trails, "spacingUs")),
                                       .decay = argand_scene_number(argand_scene_member(trails, "decay")),
                                       .mode = (ArgandTextTrailMode)argand_scene_choice(argand_scene_member(trails, "mode"))};
        e->transform_all = argand_scene_bool(argand_scene_member(effect, "transformAll"));
        e->hue = (ArgandTextHue)argand_scene_choice(argand_scene_member(effect, "hue"));
        e->quantize = (ArgandQuantize)argand_scene_choice(argand_scene_member(effect, "quantize"));
        e->ink = (ArgandTextInk)argand_scene_choice(argand_scene_member(effect, "ink"));
        e->rounding = (ArgandTextRounding)argand_scene_choice(argand_scene_member(effect, "rounding"));
        static const ArgandMixRounding text_roundings[] = {ARGAND_MIX_ROUND_NEAREST, ARGAND_MIX_ROUND_WEIGHTED, ARGAND_MIX_TRUNCATE_PERMILLE, ARGAND_MIX_LINEAR_LIGHT};
        static const ArgandFlatten text_flattens[] = {ARGAND_FLATTEN_COVERAGE, ARGAND_FLATTEN_HALF_BLOCKS, ARGAND_FLATTEN_BACKGROUND, ARGAND_FLATTEN_SHAPES};
        const ArgandSceneArg text_mix = argand_scene_member(effect, "mix");
        e->mix = (ArgandMixRules){.rounding = text_roundings[argand_scene_choice(argand_scene_member(text_mix, "rounding"))],
                                  .flatten = text_flattens[argand_scene_choice(argand_scene_member(text_mix, "flatten"))]};
        e->order_from = scene_text_point_of(argand_scene_member(effect, "orderFrom"));
        e->order_reverse = argand_scene_bool(argand_scene_member(effect, "orderReverse"));
        e->order_span_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(effect, "orderSpanUs"));
        e->path = scene_text_path_of(c, argand_scene_member(effect, "path"), &r);
        e->light = scene_text_light_of(argand_scene_member(effect, "light"));
        e->sparks = scene_text_sparks_of(c, argand_scene_member(effect, "sparks"), &r);
        e->extras = scene_text_extras_of(c, argand_scene_member(effect, "extras"), &e->extra_count, &r);
    }
    o.start_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "startUs"));
    o.done_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "doneUs"));
    o.frame_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "frameUs"));
    o.preferred = cells_of(argand_scene_get(a, "preferred"));
    const ArgandNodeId node = argand_scene_context_node(c);
    ArgandNodeId out = node;
    if (!r) r = node.tree ? argand_text_effect_view_set(argand_scene_context_tree(c), node, &o) :
                place(c, argand_text_effect_view_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
    free(span);
    free(letters);
    return r;
}

/* ---- mixed layers ---- */

static const ArgandSceneField mix_text_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "One cluster per cell from the origin; a hard break starts a row."),
    OBJ("ink", tint_fields, NULL), OBJ("scrim", tint_fields, NULL),
    CBK("inkAt", "mix-ink", 0, "Per-cell ink: ArgandMixInkAt."),
    OBJ("mix", mix_fields, NULL),
    FLD("repaintUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
};

static ArgandResult op_mix_text(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = ARGAND_RESULT_OK;
    ArgandMixTextOptions o = {.text = argand_scene_text(argand_scene_get(a, "text")), .ink = tint_of(argand_scene_get(a, "ink")), .scrim = tint_of(argand_scene_get(a, "scrim")),
                              .ink_at = NULL, .user = NULL, .mix = mix_of(c, argand_scene_get(a, "mix"), &r), .repaint_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "repaintUs"))};
    o.ink_at = (ArgandMixInkAt)function_of(c, argand_scene_get(a, "inkAt"), &o.user, &r);
    if (r) return r;
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_mix_text_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return place(c, argand_mix_text_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

static const ArgandSceneField mix_frame_fields[] = {
    OBJ("glyphs", border_fields, "Strokes; empty ones are square."),
    OBJ("ink", tint_fields, NULL), OBJ("scrim", tint_fields, NULL),
    CBK("inkAt", "mix-ink", 0, "Per-cell ink by offset along the side."),
    OBJ("mix", mix_fields, NULL),
    FLD("repaintUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
};

static ArgandResult op_mix_frame(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = ARGAND_RESULT_OK;
    ArgandMixFrameOptions o = {.glyphs = border_of(argand_scene_get(a, "glyphs")), .ink = tint_of(argand_scene_get(a, "ink")), .scrim = tint_of(argand_scene_get(a, "scrim")),
                               .ink_at = NULL, .user = NULL, .mix = mix_of(c, argand_scene_get(a, "mix"), &r), .repaint_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "repaintUs"))};
    o.ink_at = (ArgandMixInkAt)function_of(c, argand_scene_get(a, "inkAt"), &o.user, &r);
    if (r) return r;
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_mix_frame_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return place(c, argand_mix_frame_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

/* ---- shade ---- */

static const ArgandSceneField subcell_fields[] = {
    FLD("layout", ARGAND_SCENE_CHOICE, 0, 0, 0, "cell half-block half-columns braille quadrant sextant octant wedge finest", NULL, NULL),
    CBK("sample", "subcell-sample", 0, "The field: ArgandSubcellSample."),
    CBK("threshold", "subcell-threshold", 0, "Braille dot thresholds; absent raises a dot above 0.5."),
    FLD("ink", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL), FLD("paper", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
};
#define LIST_OF(n, type_, lo, hi, most, help_) {.name = n, .type = type_, .flags = ARGAND_SCENE_LIST | B, .minimum = lo, .maximum = hi, .choices = NULL, \
    .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = most, .property = 0}
/* ArgandWindowPaletteOptions: an absent member is the stock. */
static const ArgandSceneField window_palette_fields[] = {
    LIST_OF("colors", ARGAND_SCENE_COLOR, 0, 0, 32, "Up to 32 stops; none is the stock five."),
    LIST_OF("stopWidths", ARGAND_SCENE_NUMBER, 0.001, 1000, 32, "A width a stop; missing ones are 1."),
    FLD("background", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "The paper; absent: #101319."),
    FLD("ink", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Absent: #dfd8cc."),
    FLD("lockLightness", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Absent: true."),
    FLD("lightness", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "Absent: 0.62."), FLD("chroma", ARGAND_SCENE_NUMBER, B, 0, .4, NULL, NULL, "Absent: 0.14."),
    FLD("brightness", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "Absent: 0.28."), FLD("hueOffset", ARGAND_SCENE_NUMBER, B, -3600, 3600, NULL, NULL, "Degrees."),
    FLD("feather", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "Absent: 1."), FLD("textLightness", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "Absent: 0.83."),
    FLD("textChroma", ARGAND_SCENE_NUMBER, B, 0, .4, NULL, NULL, "Absent: 0.1."),
};
/* ArgandWindowBackgroundOptions: an absent member is the stock. */
const ArgandSceneField scene_window_background_fields[15] = {
    FLD("sampling", ARGAND_SCENE_CHOICE, 0, 0, 0, "half-block half-columns braille cell quadrant sextant octant wedge finest", NULL,
        "Half blocks, side-by-side halves, braille dots, whole cells, parts of 2 x 2, 2 x 3 or 2 x 4, edges at an angle, or the closest of all but octants."),
    FLD("stars", ARGAND_SCENE_CHOICE, 0, 0, 0, "twinkle none", NULL, NULL),
    FLD("gradientScreens", ARGAND_SCENE_NUMBER, B, .01, 100, NULL, NULL, "Screens one turn of the ramp spans; absent: 0.75."),
    FLD("gradientAngle", ARGAND_SCENE_NUMBER, B, -1e6, 1e6, NULL, NULL, "Degrees; absent: -18."),
    FLD("gradientSpeed", ARGAND_SCENE_NUMBER, B, -100, 100, NULL, NULL, "Absent: 0.06."),
    FLD("gradientPhase", ARGAND_SCENE_NUMBER, B, -1e6, 1e6, NULL, NULL, NULL),
    FLD("pivotX", ARGAND_SCENE_NUMBER, B, -10, 10, NULL, NULL, "Absent: 0.5."), FLD("pivotY", ARGAND_SCENE_NUMBER, B, -10, 10, NULL, NULL, "Absent: 0.5."),
    FLD("axisPitch", ARGAND_SCENE_NUMBER, B, -1e6, 1e6, NULL, NULL, "Degrees; absent: 20."),
    FLD("rotationSpeed", ARGAND_SCENE_NUMBER, B, -1e6, 1e6, NULL, NULL, "Degrees a second; absent: 4."),
    FLD("secondAxisSpeed", ARGAND_SCENE_NUMBER, B, -1e6, 1e6, NULL, NULL, "Degrees a second; absent: 2."),
    FLD("starDensity", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "The share of cells that twinkle; absent: 0.035."),
    OBJ("palette", window_palette_fields, "Absent is the stock palette."),
    FLD("variant", ARGAND_SCENE_CHOICE, 0, 0, 0, "workspace observatory", NULL,
        "workspace: series sines, stars peaking at 0.7 and the workspace flight; observatory: bundled sines, stars peaking at 0.65 and the observatory flight."),
    FLD("cellInk", ARGAND_SCENE_CHOICE, 0, 0, 0, "ink match", NULL, "Cell sampling: a blank cell's foreground is the palette ink, or its own background."),
};
static const ArgandSceneField glass_fields[] = {
    FLD("color", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL), FLD("alpha", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, NULL),
    {.name = "lines", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "ASCII text of the first rows, one a row.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    LIST_OF("ink", ARGAND_SCENE_COLOR, 0, 0, 0, "The ink of each line; a line without one is drawn in transparent black."),
    FLD("indent", ARGAND_SCENE_INTEGER, B, 0, 4096, NULL, NULL, "Columns kept clear on each side."),
};
static const ArgandSceneField recolor_story_fields[] = {
    LIST_OF("colors", ARGAND_SCENE_COLOR, 0, 0, 256, "The accents, in their order; the five that differ most are used."),
    FLD("ground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "What the page lies on. Absent: the darkest color."),
    FLD("ink", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "What is written on it. Absent: the color farthest from the ground."),
};
static const ArgandSceneField recolor_pair_fields[] = {
    FLD("from", ARGAND_SCENE_COLOR, ARGAND_SCENE_REQUIRED, 0, 0, NULL, NULL, "A color beneath."),
    FLD("to", ARGAND_SCENE_COLOR, ARGAND_SCENE_REQUIRED, 0, 0, NULL, NULL, "The color it becomes."),
};
#define ROLE(name_, help_) FLD(name_, ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, help_)
static const ArgandSceneField recolor_role_fields[] = {
    ROLE("ink", "The lowest ground."), ROLE("deep", "The ground of a panel."), ROLE("raised", "The ground of a button or a card."), ROLE("line", "Frames."),
    ROLE("faint", "The faintest words."), ROLE("dim", "Words that stand back."), ROLE("text", "What is read."), ROLE("bright", "Titles."),
    ROLE("a", "The first accent."), ROLE("b", "The second accent."), ROLE("c", "The third accent."), ROLE("d", "The fourth accent."), ROLE("e", "The fifth accent."),
    ROLE("good", "What went well."), ROLE("warn", "What needs a look."), ROLE("bad", "What went wrong."),
};
typedef char every_page_role_has_a_field[COUNT(recolor_role_fields) == ARGAND_PAGE_ROLES ? 1 : -1];
#undef ROLE
static const ArgandSceneField recolor_fields[] = {
    FLD("from", ARGAND_SCENE_CHOICE, 0, 0, 0, PAGE_PALETTES, NULL, "The page palette what lies beneath was drawn in."),
    OBJ("roles", recolor_role_fields, "The colors it was drawn in by the role each plays, over those of from: for a picture with colors of its own."),
    {.name = "to", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "The palette it is shown in, role for role: a page palette by name, or a shipped one by id.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    OBJ("story", recolor_story_fields, "A palette of your own in place of to: a ground, an ink and accents, from which the sixteen roles are made."),
    {.name = "pairs", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "This color becomes that one; the colors between follow. With to or story, they come before its roles.",
     .fields = recolor_pair_fields, .field_count = sizeof recolor_pair_fields / sizeof *recolor_pair_fields, .min_items = 0, .max_items = 240, .property = 0},
};
static const ArgandSceneField shade_fields[] = {
    CBK("shade", "cell-shade", 0, "The shade: ArgandCellShade. Absent uses subcells."),
    OBJ("subcells", subcell_fields, "A field sampled per cell or subcell."),
    {.name = "background", .type = ARGAND_SCENE_CHOICE, .flags = ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = WINDOW_BACKGROUNDS,
     .fallback = NULL, .help = "A stock window background (<argand/window_background.h>) as the shade, on the paint clock.",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    OBJ("backgroundOptions", scene_window_background_fields, "The background's sampling, motion, stars and palette."),
    OBJ("glass", glass_fields, "Stock glass (argand_window_glass_shade) as the shade: a translucent pane with a line of text a row."),
    OBJ("recolor", recolor_fields, "What lies beneath in other colors (<argand/color_map.h>): another page palette, a palette of your own, or pairs of colors."),
    OBJ("shader", scene_shader_fields, "A picture that a GLSL fragment shader draws (<argand/shader.h>). The other ways may be given beside it: what they draw is shown where no shader can be."),
    OBJ("region", cell_rect_fields, "Node-local region; zero size is the whole node."),
    FLD("repaintUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    OBJ("preferred", size_fields, NULL),
};
#undef LIST_OF

ArgandResult scene_window_background(ArgandSceneContext *c, const char *field, ArgandSceneArg name, ArgandSceneArg options, ArgandWindowBackground **out)
{
    const ArgandSceneArg p = argand_scene_member(options, "palette");
    ArgandWindowBackgroundOptions o;
    ArgandWindowPaletteOptions po;
    ArgandRgba colors[ARGAND_WINDOW_PALETTE_STOPS];
    double weights[ARGAND_WINDOW_PALETTE_STOPS];
    memset(&o, 0, sizeof o);
    memset(&po, 0, sizeof po);
    po.color_count = argand_scene_items(argand_scene_member(p, "colors"));
    po.weight_count = argand_scene_items(argand_scene_member(p, "stopWidths"));
    if (po.color_count > ARGAND_WINDOW_PALETTE_STOPS || po.weight_count > ARGAND_WINDOW_PALETTE_STOPS) return argand_scene_context_fail(c, field, "Too many palette stops");
    for (size_t i = 0; i < po.color_count; i++) colors[i] = argand_scene_color(argand_scene_item(argand_scene_member(p, "colors"), i));
    for (size_t i = 0; i < po.weight_count; i++) weights[i] = argand_scene_number(argand_scene_item(argand_scene_member(p, "stopWidths"), i));
    po.colors = colors;
    po.weights = weights;
#define SET(arg, record, name, bit, member, read) \
    if (argand_scene_present(argand_scene_member(arg, name))) { record.member = read(argand_scene_member(arg, name)); record.set |= bit; }
    SET(p, po, "background", ARGAND_WINDOW_PALETTE_SET_BACKGROUND, background, argand_scene_color)
    SET(p, po, "ink", ARGAND_WINDOW_PALETTE_SET_INK, ink, argand_scene_color)
    SET(p, po, "lockLightness", ARGAND_WINDOW_PALETTE_SET_LOCK_LIGHTNESS, lock_lightness, argand_scene_bool)
    SET(p, po, "lightness", ARGAND_WINDOW_PALETTE_SET_LIGHTNESS, lightness, argand_scene_number)
    SET(p, po, "chroma", ARGAND_WINDOW_PALETTE_SET_CHROMA, chroma, argand_scene_number)
    SET(p, po, "brightness", ARGAND_WINDOW_PALETTE_SET_BRIGHTNESS, brightness, argand_scene_number)
    SET(p, po, "feather", ARGAND_WINDOW_PALETTE_SET_FEATHER, feather, argand_scene_number)
    SET(p, po, "textLightness", ARGAND_WINDOW_PALETTE_SET_TEXT_LIGHTNESS, text_lightness, argand_scene_number)
    SET(p, po, "textChroma", ARGAND_WINDOW_PALETTE_SET_TEXT_CHROMA, text_chroma, argand_scene_number)
    SET(options, o, "gradientScreens", ARGAND_WINDOW_BACKGROUND_SET_SCREENS, gradient_screens, argand_scene_number)
    SET(options, o, "gradientAngle", ARGAND_WINDOW_BACKGROUND_SET_ANGLE, gradient_angle, argand_scene_number)
    SET(options, o, "gradientSpeed", ARGAND_WINDOW_BACKGROUND_SET_SPEED, gradient_speed, argand_scene_number)
    SET(options, o, "pivotX", ARGAND_WINDOW_BACKGROUND_SET_PIVOT_X, pivot_x, argand_scene_number)
    SET(options, o, "pivotY", ARGAND_WINDOW_BACKGROUND_SET_PIVOT_Y, pivot_y, argand_scene_number)
    SET(options, o, "axisPitch", ARGAND_WINDOW_BACKGROUND_SET_AXIS_PITCH, axis_pitch, argand_scene_number)
    SET(options, o, "rotationSpeed", ARGAND_WINDOW_BACKGROUND_SET_ROTATION, rotation_speed, argand_scene_number)
    SET(options, o, "secondAxisSpeed", ARGAND_WINDOW_BACKGROUND_SET_SECOND_AXIS, second_axis_speed, argand_scene_number)
    SET(options, o, "starDensity", ARGAND_WINDOW_BACKGROUND_SET_STAR_DENSITY, star_density, argand_scene_number)
#undef SET
    po.hue_offset = argand_scene_number(argand_scene_member(p, "hueOffset"));
    o.gradient_phase = argand_scene_number(argand_scene_member(options, "gradientPhase"));
    o.sampling = argand_scene_glyph_style(argand_scene_member(options, "sampling"));
    o.stars = (ArgandWindowBackgroundStars)argand_scene_choice(argand_scene_member(options, "stars"));
    o.variant = (ArgandWindowBackgroundVariant)argand_scene_choice(argand_scene_member(options, "variant"));
    o.cell_ink = (ArgandWindowBackgroundCellInk)argand_scene_choice(argand_scene_member(options, "cellInk"));
    ArgandNameInfo info;
    if (argand_window_background_info(argand_scene_choice(name), &info)) return argand_scene_context_fail(c, field, "Unknown window background");
    ArgandWindowPalette *palette = malloc(sizeof *palette);
    if (!palette) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandResult r = argand_window_palette_prepare(&po, palette);
    if (r) { free(palette); return argand_scene_context_fail(c, field, r == ARGAND_RESULT_OUT_OF_RANGE ? "Palette option out of range" : "Invalid palette"); }
    o.palette = palette;
    void *memory;
    if (!(r = argand_scene_context_keep(c, argand_window_background_size_(), &memory))) {
        r = argand_window_background_init_(memory, info.name, &o);
        if (r) r = argand_scene_context_fail(c, field, r == ARGAND_RESULT_OUT_OF_RANGE ? "Window background option out of range" : "Invalid window background");
    }
    free(palette);
    if (!r) *out = memory;
    return r;
}

ArgandResult scene_page_palette(ArgandSceneContext *c, const char *field, ArgandSceneArg arg, ArgandPagePalette *out)
{
    const ArgandByteView name = argand_scene_text(arg);
    char text[64];          /* the longest palette name, with room */
    if (name.count >= sizeof text) return argand_scene_context_fail(c, field, "No palette has that name");
    memcpy(text, name.data, name.count);
    text[name.count] = 0;
    return scene_named_palette(text, out) ? ARGAND_RESULT_OK : argand_scene_context_fail(c, field, "No palette has that name");
}

static ArgandResult recolor_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandColorMap **out)
{
    const ArgandSceneArg to = argand_scene_member(o, "to"), story = argand_scene_member(o, "story"), list = argand_scene_member(o, "pairs");
    if (argand_scene_present(to) && argand_scene_present(story)) return argand_scene_context_fail(c, "recolor.story", "Give one of to and story");
    ArgandColorPair pairs[ARGAND_COLOR_MAP_PAIRS];
    size_t count = 0;
    for (; count < argand_scene_items(list); ++count) {
        const ArgandSceneArg pair = argand_scene_item(list, count);
        pairs[count] = (ArgandColorPair){argand_scene_color(argand_scene_member(pair, "from")), argand_scene_color(argand_scene_member(pair, "to"))};
        for (size_t k = 0; k < count; ++k)
            if (pairs[k].from.red == pairs[count].from.red && pairs[k].from.green == pairs[count].from.green && pairs[k].from.blue == pairs[count].from.blue)
                return argand_scene_context_fail(c, "recolor.pairs", "Two pairs start with the same color");
    }
    if (argand_scene_present(to) || argand_scene_present(story)) {
        ArgandPagePalette before, after;
        ArgandResult r = argand_page_palette_get((size_t)argand_scene_choice(argand_scene_member(o, "from")), &before);
        for (size_t k = 0; k < ARGAND_PAGE_ROLES && !r; ++k) {
            const ArgandSceneArg role = argand_scene_member(argand_scene_member(o, "roles"), recolor_role_fields[k].name);
            if (argand_scene_present(role)) before.roles[k] = argand_scene_color(role);
        }
        if (!r && argand_scene_present(to)) {
            if ((r = scene_page_palette(c, "recolor.to", to, &after))) return r;
        }
        else if (!r) {
            const ArgandSceneArg colors = argand_scene_member(story, "colors"), ground = argand_scene_member(story, "ground"), ink = argand_scene_member(story, "ink");
            ArgandRgba accents[256];
            const size_t accent_count = argand_scene_items(colors);
            for (size_t i = 0; i < accent_count; ++i) accents[i] = argand_scene_color(argand_scene_item(colors, i));
            r = argand_page_palette_make((ArgandPaletteView){accents, accent_count}, argand_scene_present(ground) ? argand_scene_color(ground) : (ArgandRgba){0},
                                         argand_scene_present(ink) ? argand_scene_color(ink) : (ArgandRgba){0}, &after);
        }
        if (r) return argand_scene_context_fail(c, "recolor.story", "A story needs colors, or a ground and an ink");
        ArgandColorPair roles[ARGAND_PAGE_ROLES];
        const size_t role_count = argand_color_map_story_pairs_(&before, &after, roles), given = count;
        for (size_t i = 0; i < role_count; ++i) {
            bool named = false;
            for (size_t k = 0; k < given && !named; ++k)
                named = pairs[k].from.red == roles[i].from.red && pairs[k].from.green == roles[i].from.green && pairs[k].from.blue == roles[i].from.blue;
            if (!named) pairs[count++] = roles[i];
        }
    }
    if (!count) return argand_scene_context_fail(c, "recolor", "Give to, story or pairs");
    void *memory;
    ArgandResult r = argand_scene_context_keep(c, argand_color_map_size_(), &memory);
    if (!r) r = argand_color_map_init_(memory, pairs, count);
    if (!r) *out = memory;
    return r;
}

static ArgandResult op_shade(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg sub = argand_scene_get(a, "subcells"), background = argand_scene_get(a, "background"), glass = argand_scene_get(a, "glass");
    const int routes = argand_scene_present(argand_scene_get(a, "shade")) + argand_scene_present(sub) + argand_scene_present(background) + argand_scene_present(glass) +
                       argand_scene_present(argand_scene_get(a, "recolor"));
    if (routes > 1) return argand_scene_context_fail(c, "shade", "Give one of shade, subcells, background, glass and recolor");
    if (!argand_scene_present(background) && argand_scene_present(argand_scene_get(a, "backgroundOptions")))
        return argand_scene_context_fail(c, "backgroundOptions", "backgroundOptions requires background");
    ArgandResult r = ARGAND_RESULT_OK;
    ArgandShadeViewOptions o;
    memset(&o, 0, sizeof o);
    if (argand_scene_present(background)) {
        ArgandWindowBackground *b;
        if ((r = scene_window_background(c, "background", background, argand_scene_get(a, "backgroundOptions"), &b))) return r;
        o.shade = argand_window_background_shade;
        o.context = b;
    } else if (argand_scene_present(glass)) {
        /* The glass, its lines, their inks and copies of the text, kept in one block for this realization. */
        const ArgandSceneArg lines = argand_scene_member(glass, "lines"), ink = argand_scene_member(glass, "ink");
        const size_t count = argand_scene_items(lines);
        size_t text = 0;
        for (size_t i = 0; i < count; i++) {
            const ArgandByteView t = argand_scene_text(argand_scene_item(lines, i));
            for (size_t k = 0; k < t.count; k++)
                if ((unsigned char)t.data[k] < 32 || (unsigned char)t.data[k] > 126) return argand_scene_context_fail(c, "glass", "Glass lines are printable ASCII");
            text += t.count;
        }
        struct GlassKept { ArgandWindowGlass glass; ArgandByteView views[]; } *g;
        const size_t views = sizeof *g + count * sizeof(ArgandByteView), inks = views + count * sizeof(ArgandRgba);
        if ((r = argand_scene_context_keep(c, inks + text, (void **)&g))) return r;
        ArgandRgba *ink_of = (ArgandRgba *)((char *)g + views);
        char *at = (char *)g + inks;
        for (size_t i = 0; i < count; i++) {
            const ArgandByteView t = argand_scene_text(argand_scene_item(lines, i));
            if (t.count) memcpy(at, t.data, t.count);
            g->views[i] = (ArgandByteView){at, t.count};
            at += t.count;
            ink_of[i] = i < argand_scene_items(ink) ? argand_scene_color(argand_scene_item(ink, i)) : (ArgandRgba){0};
        }
        g->glass.lines = g->views;
        g->glass.ink = ink_of;
        g->glass.line_count = count;
        g->glass.color = argand_scene_color(argand_scene_member(glass, "color"));
        g->glass.alpha = argand_scene_number(argand_scene_member(glass, "alpha"));
        g->glass.indent = (int32_t)argand_scene_integer(argand_scene_member(glass, "indent"));
        o.shade = argand_window_glass_shade;
        o.context = &g->glass;
    } else if (argand_scene_present(argand_scene_get(a, "recolor"))) {
        ArgandColorMap *map = NULL;
        if ((r = recolor_of(c, argand_scene_get(a, "recolor"), &map))) return r;
        o.shade = argand_color_map_shade;
        o.context = map;
    } else {
        o.shade = (ArgandCellShade)function_of(c, argand_scene_get(a, "shade"), &o.context, &r);
    }
    o.subcells.layout = argand_scene_glyph_style(argand_scene_member(sub, "layout"));
    o.subcells.sample = (ArgandSubcellSample)function_of(c, argand_scene_member(sub, "sample"), &o.subcells.sample_context, &r);
    o.subcells.threshold = (ArgandSubcellThreshold)function_of(c, argand_scene_member(sub, "threshold"), &o.subcells.threshold_context, &r);
    o.subcells.ink = argand_scene_color(argand_scene_member(sub, "ink"));
    o.subcells.paper = argand_scene_color(argand_scene_member(sub, "paper"));
    o.region = cell_rect_of(argand_scene_get(a, "region"));
    o.repaint_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "repaintUs"));
    o.preferred = cells_of(argand_scene_get(a, "preferred"));
    if (r) return r;
    const ArgandSceneArg shader = argand_scene_get(a, "shader");
    if (argand_scene_present(shader)) {
        if ((r = scene_shader_of(c, shader, &o))) return r;
    } else if (!o.shade && !o.subcells.sample) {
        return argand_scene_context_fail(c, "shade", "A shade, a subcell sample, a background, glass, recolor or a shader is required");
    }
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_shade_view_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return place(c, argand_shade_view_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

/* ---- keys ---- */

static const char *const key_names[] = {"escape", "enter", "tab", "backspace", "insert", "delete", "home", "end", "page-up",
                                        "page-down", "up", "down", "left", "right", "f1", "f2", "f3", "f4", "f5", "f6", "f7",
                                        "f8", "f9", "f10", "f11", "f12"};
#define MODIFIERS "shift alt control super hyper meta caps-lock num-lock"

/* A key: one of the names above, or a single character's scalar. */
uint32_t scene_key_of(ArgandByteView k)
{
    for (size_t i = 0; i < sizeof key_names / sizeof *key_names; i++)
        if (k.count == strlen(key_names[i]) && !memcmp(k.data, key_names[i], k.count)) return ARGAND_KEY_ESCAPE + (uint32_t)i;
    const unsigned char *b = (const unsigned char *)k.data;
    if (k.count == 1) return b[0];
    if (k.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (k.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    if (k.count == 4) return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
    return 0;
}
static uint32_t key_of(ArgandSceneArg arg) { return scene_key_of(argand_scene_text(arg)); }

static uint32_t modifiers_of(ArgandSceneArg list)
{
    uint32_t m = 0;
    for (size_t i = 0; i < argand_scene_items(list); i++) m |= 1u << argand_scene_choice(argand_scene_item(list, i));
    return m;
}

#define KEY_FIELDS \
    FLD("key", ARGAND_SCENE_STRING, ARGAND_SCENE_REQUIRED | B, 1, 16, NULL, NULL, "escape enter tab backspace insert delete home end page-up page-down up down left right f1..f12, or one character."), \
    {.name = "modifiers", .type = ARGAND_SCENE_CHOICE, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = MODIFIERS, .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 8, .property = 0}

static ArgandResult keymap_of(ArgandSceneContext *c, ArgandSceneArg list, ArgandEditorKeyMap *out);

const ArgandSceneField scene_binding_fields[7] = {
    KEY_FIELDS,
    FLD("action", ARGAND_SCENE_CHOICE, 0, 0, 0, "move delete-previous delete-next newline undo redo history-older history-newer "
        "register-copy register-paste", NULL, NULL),
    FLD("move", ARGAND_SCENE_CHOICE, 0, 0, 0, "previous-cluster next-cluster line-start line-end document-start document-end", NULL, NULL),
    FLD("slot", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("extend", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("repeat", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
};

ArgandResult scene_keys_of(ArgandSceneContext *c, ArgandSceneArg list, const ArgandEditorKeyMap **out)
{
    *out = NULL;
    if (!argand_scene_present(list)) { *out = argand_editor_stock_keys(); return ARGAND_RESULT_OK; }
    const size_t n = argand_scene_items(list);
    if (!n) return ARGAND_RESULT_OK;
    ArgandEditorKeyMap *map;
    ArgandResult r = argand_scene_context_keep(c, sizeof *map, (void **)&map);
    if (r || (r = keymap_of(c, list, map))) return r;
    *out = map;
    return ARGAND_RESULT_OK;
}

static ArgandResult keymap_of(ArgandSceneContext *c, ArgandSceneArg list, ArgandEditorKeyMap *out)
{
    const size_t n = argand_scene_items(list);
    ArgandEditorBinding *b = NULL;
    ArgandResult r = n ? argand_scene_context_keep(c, n * sizeof *b, (void **)&b) : ARGAND_RESULT_OK;
    for (size_t i = 0; !r && i < n; i++) {
        const ArgandSceneArg o = argand_scene_item(list, i);
        b[i] = (ArgandEditorBinding){.chord = {.key = key_of(argand_scene_member(o, "key")), .modifiers = modifiers_of(argand_scene_member(o, "modifiers"))},
                                     .action = (ArgandEditorAction)argand_scene_choice(argand_scene_member(o, "action")),
                                     .move = (ArgandTextMove)argand_scene_choice(argand_scene_member(o, "move")),
                                     .slot = (size_t)argand_scene_integer(argand_scene_member(o, "slot")), .extend = argand_scene_bool(argand_scene_member(o, "extend")),
                                     .repeat = argand_scene_bool(argand_scene_member(o, "repeat"))};
    }
    *out = (ArgandEditorKeyMap){.bindings = b, .count = n, .registers = NULL};
    return r;
}

/* ---- caret ---- */

static const ArgandSceneField caret_fields[] = {
    FLD("shape", ARGAND_SCENE_CHOICE, 0, 0, 0, "tint glyph glyph-on-space hidden", NULL, NULL),
    FLD("glyph", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, "Empty selects a left one-eighth block."),
    OBJ("frames", pattern_fields, "Animated glyph frames."),
    FLD("color", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL), FLD("secondary", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
    FLD("alpha", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "Glyph coverage; zero selects 1."),
    FLD("tintAlpha", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "Tint coverage; zero selects 0.25."),
    FLD("ink", ARGAND_SCENE_CHOICE, 0, 0, 0, "fixed pulse cycle", NULL, NULL),
    FLD("inkPeriodUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("blinkUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("duty", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, NULL), FLD("eraseHidden", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    CBK("style", "caret-style", 0, "A formula restyling the caret each frame: ArgandResult (*)(void *, ArgandCaretState *)."),
};

static ArgandCaretOptions caret_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandResult *status)
{
    ArgandCaretOptions k;
    memset(&k, 0, sizeof k);
    k.shape = (ArgandCaretShape)argand_scene_choice(argand_scene_member(o, "shape"));
    k.glyph = argand_scene_glyph(argand_scene_member(o, "glyph"));
    const ArgandResult kept = pattern_of(c, argand_scene_member(o, "frames"), &k.frames);
    if (kept) *status = kept;
    k.color = argand_scene_color(argand_scene_member(o, "color"));
    k.secondary = argand_scene_color(argand_scene_member(o, "secondary"));
    k.alpha = argand_scene_number(argand_scene_member(o, "alpha"));
    k.tint_alpha = argand_scene_number(argand_scene_member(o, "tintAlpha"));
    k.ink = (ArgandCaretInk)argand_scene_choice(argand_scene_member(o, "ink"));
    k.ink_period_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(o, "inkPeriodUs"));
    k.blink_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(o, "blinkUs"));
    k.duty = argand_scene_number(argand_scene_member(o, "duty"));
    k.erase_hidden = argand_scene_bool(argand_scene_member(o, "eraseHidden"));
    k.style = (ArgandResult (*)(void *, ArgandCaretState *))function_of(c, argand_scene_member(o, "style"), &k.user, status);
    return k;
}

/* ---- status area ---- */

static const ArgandSceneField status_action_style_fields[] = { OBJ("fill", tint_fields, NULL), OBJ("border", tint_fields, NULL), OBJ("label", tint_fields, NULL) };
static const ArgandSceneField status_action_fields[] = {
    FLD("id", ARGAND_SCENE_INTEGER, R | B, 1, 9007199254740991.0, NULL, NULL, NULL), FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    FLD("value", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL), FLD("dismiss", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
};
static const ArgandSceneField status_message_fields[] = {
    FLD("id", ARGAND_SCENE_INTEGER, R | B, 1, 9007199254740991.0, NULL, NULL, "Posted once; a message gone from the list is dismissed."),
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL), FLD("key", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    FLD("mode", ARGAND_SCENE_CHOICE, 0, 0, 0, "static horizontal vertical fade pop horizontal-fade vertical-fade", NULL, NULL),
    FLD("priority", ARGAND_SCENE_INTEGER, B, 0, 100, NULL, NULL, NULL),
    FLD("readyUs", ARGAND_SCENE_INTEGER, B, 0, (double)SCENE_LAST_US, NULL, NULL, NULL),
    FLD("durationUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("dwellPerClusterUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("minDurationUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("maxDurationUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    OBJ("position", point_fields, "Direct layout."),
    FLD("coalesce", ARGAND_SCENE_CHOICE, 0, 0, 0, "none count replace-queued", NULL, NULL),
    FLD("important", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    LST("actions", status_action_fields, 0, 4294967295u, NULL),
};
static const ArgandSceneField status_area_fields[] = {
    OBJ("fill", tint_fields, NULL), OBJ("fillMix", mix_fields, NULL), FLD("framed", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    OBJ("border", border_fields, NULL), OBJ("borderInk", tint_fields, NULL),
    FLD("padding", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL), FLD("margin", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
    FLD("layout", ARGAND_SCENE_CHOICE, 0, 0, 0, "ordered queue direct", NULL, NULL),
    FLD("speedX", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "Cells per second."), FLD("speedY", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
    FLD("fadeUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL), FLD("gapUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("hideEmpty", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), OBJ("text", tint_fields, NULL),
    CBK("ink", "status-ink", 0, "Per-glyph ink: ArgandStatusInk."), OBJ("actionBorder", border_fields, NULL),
    OBJ("action", status_action_style_fields, NULL), OBJ("actionUsed", status_action_style_fields, NULL),
    LST("messages", status_message_fields, 0, 4294967295u, NULL),
    FLD("maxMessages", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The messages the area keeps, finished ones too; zero or absent: 48."),
    FLD("maxActions", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The actions a message takes; zero or absent: 4."),
    FLD("maxKeyBytes", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The bytes of a message's key; zero or absent: 63."),
};

/* The messages this element has posted: the list's identities and the area's. The arrays come from the scene's
 * heap and grow with the list. */
typedef struct Posted { const ArgandAllocator *heap; uint64_t *ids, *assigned; size_t count, capacity; } Posted;
static void posted_release(void *memory)
{
    Posted *p = memory;
    if (!p->heap) return;
    argand_heap_free(p->heap, p->ids);
    argand_heap_free(p->heap, p->assigned);
}

static ArgandResult posted_room(Posted *p)
{
    if (p->count < p->capacity) return ARGAND_RESULT_OK;
    const size_t next = p->capacity ? p->capacity * 2 : 16;
    if (next > SIZE_MAX / sizeof *p->ids) return ARGAND_RESULT_OUT_OF_RANGE;
    uint64_t *ids = argand_heap_resize(p->heap, p->ids, next * sizeof *ids);
    if (!ids) return ARGAND_RESULT_ALLOCATION_FAILED;
    p->ids = ids;
    uint64_t *assigned = argand_heap_resize(p->heap, p->assigned, next * sizeof *assigned);
    if (!assigned) return ARGAND_RESULT_ALLOCATION_FAILED;
    p->assigned = assigned;
    p->capacity = next;
    return ARGAND_RESULT_OK;
}

static ArgandStatusActionStyle action_style_of(ArgandSceneArg o)
{
    return (ArgandStatusActionStyle){.fill = tint_of(argand_scene_member(o, "fill")), .border = tint_of(argand_scene_member(o, "border")), .label = tint_of(argand_scene_member(o, "label"))};
}

static ArgandResult op_status_area(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = ARGAND_RESULT_OK;
    ArgandStatusAreaOptions o;
    memset(&o, 0, sizeof o);
    o.fill = tint_of(argand_scene_get(a, "fill"));
    o.fill_mix = mix_of(c, argand_scene_get(a, "fillMix"), &r);
    o.framed = argand_scene_bool(argand_scene_get(a, "framed"));
    o.border = border_of(argand_scene_get(a, "border"));
    o.border_ink = tint_of(argand_scene_get(a, "borderInk"));
    o.padding = (uint32_t)argand_scene_integer(argand_scene_get(a, "padding"));
    o.margin = (uint32_t)argand_scene_integer(argand_scene_get(a, "margin"));
    o.layout = (ArgandStatusLayout)argand_scene_choice(argand_scene_get(a, "layout"));
    o.speed_x = argand_scene_number(argand_scene_get(a, "speedX"));
    o.speed_y = argand_scene_number(argand_scene_get(a, "speedY"));
    o.fade_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "fadeUs"));
    o.gap_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "gapUs"));
    o.hide_empty = argand_scene_bool(argand_scene_get(a, "hideEmpty"));
    o.text = tint_of(argand_scene_get(a, "text"));
    o.ink = (ArgandStatusInk)function_of(c, argand_scene_get(a, "ink"), &o.ink_user, &r);
    o.action_border = border_of(argand_scene_get(a, "actionBorder"));
    o.action = action_style_of(argand_scene_get(a, "action"));
    o.action_used = action_style_of(argand_scene_get(a, "actionUsed"));
    o.max_messages = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxMessages"));
    o.max_actions = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxActions"));
    o.max_key_bytes = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxKeyBytes"));
    if (r) return r;
    const uint32_t most_messages = o.max_messages ? o.max_messages : ARGAND_STATUS_MAX_MESSAGES;
    const uint32_t most_actions = o.max_actions ? o.max_actions : ARGAND_STATUS_MAX_ACTIONS;
    const uint32_t most_key = o.max_key_bytes ? o.max_key_bytes : ARGAND_STATUS_MAX_KEY_BYTES;
    char past[160];
    const ArgandSceneArg listed = argand_scene_get(a, "messages");
    if (argand_scene_items(listed) > most_messages) {
        snprintf(past, sizeof past, "%zu messages: at most %u (maxMessages)", argand_scene_items(listed), most_messages);
        return argand_scene_context_fail(c, "messages", past);
    }
    for (size_t i = 0; i < argand_scene_items(listed); i++) {
        const ArgandSceneArg m = argand_scene_item(listed, i);
        const size_t na = argand_scene_items(argand_scene_member(m, "actions")), key = argand_scene_text(argand_scene_member(m, "key")).count;
        if (na > most_actions) snprintf(past, sizeof past, "%zu actions: at most %u (maxActions)", na, most_actions);
        else if (key > most_key) snprintf(past, sizeof past, "%zu bytes in a key: at most %u (maxKeyBytes)", key, most_key);
        else continue;
        return argand_scene_context_fail(c, "messages", past);
    }
    ArgandTree *tree = argand_scene_context_tree(c);
    ArgandNodeId node = argand_scene_context_node(c);
    r = node.tree ? argand_status_area_set(tree, node, &o) :
                 place(c, argand_status_area_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &o, &node), &node);
    Posted *posted;
    if (!r) r = argand_scene_context_memory(c, sizeof *posted, posted_release, (void **)&posted);
    if (r) return r;
    if (!posted->heap) posted->heap = &argand_scene_context_scene(c)->allocator;
    const ArgandSceneArg messages = argand_scene_get(a, "messages");
    /* Dismiss what left the list, then post what is new, in list order. */
    for (size_t k = 0; !r && k < posted->count;) {
        bool kept = false;
        for (size_t i = 0; i < argand_scene_items(messages) && !kept; i++)
            kept = (uint64_t)argand_scene_integer(argand_scene_member(argand_scene_item(messages, i), "id")) == posted->ids[k];
        if (kept) { k++; continue; }
        argand_status_dismiss(tree, node, posted->assigned[k]);
        posted->ids[k] = posted->ids[posted->count - 1];
        posted->assigned[k] = posted->assigned[--posted->count];
    }
    for (size_t i = 0; !r && i < argand_scene_items(messages); i++) {
        const ArgandSceneArg m = argand_scene_item(messages, i);
        const uint64_t id = (uint64_t)argand_scene_integer(argand_scene_member(m, "id"));
        bool seen = false;
        for (size_t k = 0; k < posted->count && !seen; k++) seen = posted->ids[k] == id;
        if (seen) continue;
        if ((r = posted_room(posted))) return r;
        const ArgandSceneArg acts = argand_scene_member(m, "actions"), at = argand_scene_member(m, "position");
        const size_t na = argand_scene_items(acts);
        ArgandStatusAction *actions = NULL;
        if (na && (r = argand_scene_context_keep(c, na * sizeof *actions, (void **)&actions))) return r;
        for (size_t k = 0; k < na; k++) {
            const ArgandSceneArg x = argand_scene_item(acts, k);
            actions[k] = (ArgandStatusAction){.id = (uint64_t)argand_scene_integer(argand_scene_member(x, "id")), .label = argand_scene_text(argand_scene_member(x, "label")),
                                              .value = argand_scene_number(argand_scene_member(x, "value")), .dismiss = argand_scene_bool(argand_scene_member(x, "dismiss"))};
        }
        const ArgandStatusMessage msg = {
            .id = 0, .text = argand_scene_text(argand_scene_member(m, "text")), .key = argand_scene_text(argand_scene_member(m, "key")),
            .mode = (ArgandStatusMode)argand_scene_choice(argand_scene_member(m, "mode")), .priority = (uint32_t)argand_scene_integer(argand_scene_member(m, "priority")),
            .ready_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(m, "readyUs")), .duration_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(m, "durationUs")),
            .dwell_per_cluster_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(m, "dwellPerClusterUs")), .min_duration_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(m, "minDurationUs")),
            .max_duration_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(m, "maxDurationUs")), .position = point_of(at),
            .coalesce = (ArgandStatusCoalesce)argand_scene_choice(argand_scene_member(m, "coalesce")), .important = argand_scene_bool(argand_scene_member(m, "important")),
            .actions = na ? actions : NULL, .action_count = na};
        uint64_t assigned = 0;
        if ((r = argand_status_post(tree, node, &msg, &assigned))) {
            if (r != ARGAND_RESULT_OUT_OF_RANGE) return argand_scene_context_fail(c, "messages", "Message rejected");
            snprintf(past, sizeof past, "The area keeps %u messages, none of them finished: at most %u (maxMessages)", most_messages, most_messages);
            return argand_scene_context_fail(c, "messages", past);
        }
        posted->ids[posted->count] = id;
        posted->assigned[posted->count++] = assigned;
    }
    return r;
}

/* ---- prompt ---- */

static const ArgandSceneField label_tint_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    FLD("anchor", ARGAND_SCENE_CHOICE, 0, 0, 0, "top-left top-right bottom-left bottom-right", NULL, NULL),
    OBJ("offset", point_fields, NULL), FLD("maxColumns", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    OBJ("ink", tint_fields, NULL), FLD("above", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Drawn after the caret."),
    FLD("source", ARGAND_SCENE_CHOICE, 0, 0, 0, "text mode status", NULL, NULL),
};
static const ArgandSceneField gutter_fields[] = {
    FLD("enabled", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("minColumns", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
    OBJ("ink", tint_fields, NULL),
};
static const ArgandSceneField effects_fields[] = {
    FLD("enabled", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("paste", ARGAND_SCENE_CHOICE, 0, 0, 0, "each burst off", NULL, NULL),
    FLD("intensity", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, NULL), FLD("limit", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("capacity", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("deletions", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("submissions", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
};
static const ArgandSceneField modal_binding_fields[] = {
    KEY_FIELDS,
    FLD("action", ARGAND_SCENE_CHOICE, 0, 0, 0, "unbound move operator command register command-line enter", NULL, NULL),
    FLD("value", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL,
        "The motion, operator or command name (char-previous ... word-end, delete change yank, insert-newline ... select-all)."),
    FLD("big", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("extend", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("collapse", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("notAfterOperator", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("nextMode", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "One-based mode to enter after; zero stays."),
};
static const ArgandSceneField modal_mode_fields[] = {
    FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL), LST("bindings", modal_binding_fields, 0, 4096, NULL),
    FLD("inserts", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("counts", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("registers", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("commandLine", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("returnMode", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL), FLD("ownCaret", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    OBJ("caret", caret_fields, NULL),
};
static const ArgandSceneField modal_fields[] = {
    LST("modes", modal_mode_fields, 1, 64, NULL), FLD("initialMode", ARGAND_SCENE_INTEGER, B, 0, 63, NULL, NULL, NULL),
    FLD("countLimit", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("unnamedRegister", ARGAND_SCENE_STRING, B, 0, 4, NULL, NULL, "A register name: one character."),
    FLD("discardRegister", ARGAND_SCENE_STRING, B, 0, 4, NULL, NULL, NULL), FLD("searchPrefix", ARGAND_SCENE_STRING, B, 0, 4, NULL, NULL, NULL),
    CBK("wordClass", "modal-word-class", 0, NULL), CBK("execute", "modal-execute", 0, "Runs a finished command line."),
    FLD("notFound", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
};
static const ArgandSceneField draft_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL), FLD("caret", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "Byte offset."),
};
#define UNIT(n, help) FLD(n, ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, help)
static const ArgandSceneField prompt_twinkle_fields[] = {
    FLD("shape", ARGAND_SCENE_CHOICE, 0, 0, 0, "none sine pulse envelope", NULL, "How brightness varies with time; none is a steady light."),
    FLD("periodUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "The shortest period."),
    FLD("periodRangeUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "Each light adds its own share of this to its period."),
    UNIT("floor", "Brightness at rest."), UNIT("peak", "Brightness at the top; zero is 1."),
    FLD("exponent", ARGAND_SCENE_NUMBER, B, 0, 1024, NULL, NULL, "Pulse: how brief the flare is; zero is 8."),
    UNIT("duty", "Envelope: the share of the period spent lit; zero is 0.5."), UNIT("attack", "Envelope: the share of the lit time spent rising; zero is 0.35."),
};
static const ArgandSceneField prompt_stars_fields[] = {
    FLD("seed", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL), UNIT("density", "The share of cells holding a star; zero is 0.03."),
    FLD("glyphs", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "One character per kind of star."),
    {.name = "palette", .type = ARGAND_SCENE_COLOR, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "A star takes one of these.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 256, .property = 0},
    FLD("color", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL), UNIT("alpha", "Scales every star; zero is 1."), OBJ("twinkle", prompt_twinkle_fields, NULL),
};
static const ArgandSceneField prompt_origin_items[] = {
    FLD("x", ARGAND_SCENE_INTEGER, B, -2147483647.0, 2147483647.0, NULL, NULL, NULL), FLD("y", ARGAND_SCENE_INTEGER, B, -2147483647.0, 2147483647.0, NULL, NULL, NULL),
};

/* The stock prompt materials, in argand_prompt_material_info order
 * (tests/consumer/prompt_material.c checks the two agree). */
#define PROMPT_LOOKS \
    "black-creme lavender-hush sage-embers liquid-linen diagonal-silk tidepool iris dusk-plasma nebula " \
    "chromatic-type quiet-machinery small-pocket pearl-signal split-light braille-field plasma-360"
/* ArgandPromptMaterial.captions, in ArgandPromptMaterialCaption order (menu is the six MENU captions). */
static const char *const LOOK_CAPTIONS[] = {"mark", "title", "above", "below", "footer", "heading", "collection", "menu", "signal",
                                           "unit", "rail", "graph", "closing", "modalTitle", "modalLine", "modalButtons",
                                           "ribbonTitle", "ribbonFooter", "scopeTitle", "scopeLine", "scopeValue"};
#define CAPTION_FIELD(n, help) FLD(n, ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, help)
static const ArgandSceneField look_caption_fields[] = {
    CAPTION_FIELD("mark", "Before the input row."), CAPTION_FIELD("title", "Prompt layout: the top line."),
    CAPTION_FIELD("above", "Prompt layout: two rows above the input row."), CAPTION_FIELD("below", "Prompt layout: two rows below it."),
    CAPTION_FIELD("footer", "Prompt layout: the bottom line."), CAPTION_FIELD("heading", "Controls: on the frame."),
    CAPTION_FIELD("collection", "Controls: over the menu."),
    {.name = "menu", .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "Controls: the six menu rows.", .fields = NULL, .field_count = 0, .min_items = 6, .max_items = 6, .property = 0},
    CAPTION_FIELD("signal", "Controls: over the value's bar."), CAPTION_FIELD("unit", "Controls: after the value."),
    CAPTION_FIELD("rail", "Controls: over the rail."), CAPTION_FIELD("graph", "Controls: over the graph."),
    CAPTION_FIELD("closing", "Controls: on the bottom frame."), CAPTION_FIELD("modalTitle", NULL), CAPTION_FIELD("modalLine", NULL),
    CAPTION_FIELD("modalButtons", NULL), CAPTION_FIELD("ribbonTitle", NULL), CAPTION_FIELD("ribbonFooter", NULL),
    CAPTION_FIELD("scopeTitle", NULL), CAPTION_FIELD("scopeLine", NULL), CAPTION_FIELD("scopeValue", "Scope: before the value."),
};
#undef CAPTION_FIELD
#define PERMILLE(n, help) FLD(n, ARGAND_SCENE_INTEGER, B, 0, 1000, NULL, NULL, help)
#define DEGREES(n, help) FLD(n, ARGAND_SCENE_INTEGER, B, -360000, 360000, NULL, NULL, help)
/* ArgandPromptMaterial; an absent member keeps the look's own. */
static const ArgandSceneField look_fields[] = {
    FLD("effect", ARGAND_SCENE_CHOICE, 0, 0, 0, "solid linear diagonal wave rotation plasma", NULL, "The field's formula."),
    FLD("color", ARGAND_SCENE_CHOICE, 0, 0, 0, "palette hue-wheel rgb-sine", NULL, "How the field's value becomes a color."),
    FLD("pixels", ARGAND_SCENE_CHOICE, 0, 0, 0, "cell upper-half left-half shade braille", NULL, "How a cell shows the field."),
    FLD("layout", ARGAND_SCENE_CHOICE, 0, 0, 0, "field prompt controls ribbon scope", NULL,
        "What surrounds the field; field and scope have no input row."),
    FLD("seed", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    TUP("origin", prompt_origin_items, 0, 0, 0, "[x, y] cells the field and stars are shifted by."),
    FLD("periodMs", ARGAND_SCENE_INTEGER, B, 1, 86400000, NULL, NULL, "One turn of the field's phase."),
    DEGREES("phase", NULL), DEGREES("angle", "The diagonal's angle."),
    FLD("scale", ARGAND_SCENE_INTEGER, B, 1, 65536, NULL, NULL, "Cells one turn of the field spans."),
    FLD("aspect", ARGAND_SCENE_INTEGER, B, 1, 100000, NULL, NULL, "Thousandths of a column a row counts as."),
    FLD("waveAmplitude", ARGAND_SCENE_INTEGER, B, 0, 100000, NULL, NULL, NULL), DEGREES("baseHue", NULL),
    PERMILLE("saturation", NULL), PERMILLE("brightness", "How far the field mixes over base."), PERMILLE("grain", NULL),
    {.name = "palette", .type = ARGAND_SCENE_COLOR, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "The palette's stops.", .fields = NULL, .field_count = 0, .min_items = 1, .max_items = 0, .property = 0},
    FLD("bands", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Rows fall off from the focus row, as in the stock looks drawn around a prompt."),
    FLD("focusRow", ARGAND_SCENE_INTEGER, B, -1, 1000000, NULL, NULL, "-1 is the middle row."),
    FLD("rowSpeed", ARGAND_SCENE_INTEGER, B, 1, 1000000, NULL, NULL, "Thousandths of the speed each row away keeps."),
    PERMILLE("rowSaturation", NULL), PERMILLE("rowBrightness", NULL),
    FLD("stars", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), PERMILLE("starDensity", "Thousandths of cells holding a star."),
    FLD("starGlyphs", ARGAND_SCENE_CHOICE, 0, 0, 0, "mixed braille punctuation math custom", NULL, NULL),
    FLD("glyphs", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "The custom star glyphs, one character each."),
    FLD("starPeriodMs", ARGAND_SCENE_INTEGER, B, 1, 1000000, NULL, NULL, NULL),
    FLD("starPeriodRangeMs", ARGAND_SCENE_INTEGER, B, 0, 1000000, NULL, NULL, NULL),
    PERMILLE("starDuty", NULL), PERMILLE("starAttack", NULL), PERMILLE("starFloor", NULL), PERMILLE("starPeak", NULL),
    {.name = "starPalette", .type = ARGAND_SCENE_COLOR, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "A star takes one of these.", .fields = NULL, .field_count = 0, .min_items = 1, .max_items = 0, .property = 0},
    FLD("foreground", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Text and labels."), FLD("base", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "The paper."),
    DEGREES("hueStep", "Degrees of hue from one index to the next."), DEGREES("hueSpeed", "Degrees of hue a second."),
    PERMILLE("hueSaturation", NULL), PERMILLE("hueBrightness", NULL), PERMILLE("textScrim", NULL),
    FLD("cursor", ARGAND_SCENE_CHOICE, 0, 0, 0, "block underline bar orbit", NULL, NULL),
    FLD("motion", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "False holds every clock at zero."),
    FLD("border", ARGAND_SCENE_CHOICE, 0, 0, 0, "rounded square double heavy", NULL, NULL),
    FLD("selection", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The lit menu row of the controls layout."),
    FLD("value", ARGAND_SCENE_INTEGER, B, 0, 1000000, NULL, NULL, "The live value, thousandths of a bar."),
    FLD("modal", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Dim the controls layout under a modal panel."),
    OBJ("captions", look_caption_fields, "The layout's text; an empty caption draws nothing."),
    {.name = "fieldPaint", .type = ARGAND_SCENE_RESOURCE, .flags = 0, .minimum = 0, .maximum = 0, .choices = "paint", .fallback = NULL,
     .help = "Any paint as the field, in place of the effect.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
};
#undef PERMILLE
#undef DEGREES

/* The look the element names, with its options applied. */
static ArgandResult look_of(ArgandSceneContext *c, const ArgandSceneArgs *a, ArgandPromptMaterial *m)
{
    ArgandNameInfo info;
    if (argand_prompt_material_info(argand_scene_choice(argand_scene_get(a, "look")), &info) || argand_prompt_material_stock(info.name, m))
        return argand_scene_context_fail(c, "look", "Unknown look");
    const ArgandSceneArg o = argand_scene_get(a, "lookOptions");
#define HAS(n) argand_scene_present(argand_scene_member(o, n))
#define INT(n) argand_scene_integer(argand_scene_member(o, n))
#define SET_INT(n, member, type) if (HAS(n)) m->member = (type)INT(n);
#define SET_CHOICE(n, member, type) if (HAS(n)) m->member = (type)argand_scene_choice(argand_scene_member(o, n));
#define SET_BOOL(n, member) if (HAS(n)) m->member = argand_scene_bool(argand_scene_member(o, n));
#define SET_COLOR(n, member) if (HAS(n)) m->member = argand_scene_color(argand_scene_member(o, n));
    SET_CHOICE("effect", effect, ArgandPattern) SET_CHOICE("color", color, ArgandPatternColor)
    SET_CHOICE("pixels", pixels, ArgandPromptMaterialPixels) SET_CHOICE("layout", layout, ArgandPromptMaterialLayout)
    SET_INT("seed", seed, uint32_t)
    if (HAS("origin")) {
        m->origin_x = (int32_t)argand_scene_integer(argand_scene_item(argand_scene_member(o, "origin"), 0));
        m->origin_y = (int32_t)argand_scene_integer(argand_scene_item(argand_scene_member(o, "origin"), 1));
    }
    SET_INT("periodMs", period_ms, uint32_t) SET_INT("phase", phase, int32_t) SET_INT("angle", angle, int32_t)
    SET_INT("scale", scale, int32_t) SET_INT("aspect", aspect, int32_t) SET_INT("waveAmplitude", wave_amplitude, int32_t)
    SET_INT("baseHue", base_hue, int32_t) SET_INT("saturation", saturation, int32_t) SET_INT("brightness", brightness, int32_t)
    SET_INT("grain", grain, int32_t) SET_BOOL("bands", bands) SET_INT("focusRow", focus_row, int32_t)
    SET_INT("rowSpeed", row_speed, int32_t) SET_INT("rowSaturation", row_saturation, int32_t)
    SET_INT("rowBrightness", row_brightness, int32_t) SET_BOOL("stars", stars) SET_INT("starDensity", star_density, int32_t)
    SET_CHOICE("starGlyphs", star_glyphs, ArgandPromptMaterialStarGlyphs) SET_INT("starPeriodMs", star_period_ms, uint32_t)
    SET_INT("starPeriodRangeMs", star_period_range_ms, uint32_t) SET_INT("starDuty", star_duty, int32_t)
    SET_INT("starAttack", star_attack, int32_t) SET_INT("starFloor", star_floor, int32_t) SET_INT("starPeak", star_peak, int32_t)
    SET_COLOR("foreground", foreground) SET_COLOR("base", base) SET_INT("hueStep", hue_step, int32_t)
    SET_INT("hueSpeed", hue_speed, int32_t) SET_INT("hueSaturation", hue_saturation, int32_t)
    SET_INT("hueBrightness", hue_brightness, int32_t) SET_INT("textScrim", text_scrim, int32_t)
    SET_CHOICE("cursor", cursor, ArgandPromptMaterialCursor) SET_BOOL("motion", motion)
    SET_INT("selection", selection, uint32_t) SET_INT("value", value, int32_t) SET_BOOL("modal", modal)
    if (HAS("border")) {
        static const ArgandBorderStyle borders[] = {ARGAND_BORDER_ROUNDED, ARGAND_BORDER_SQUARE, ARGAND_BORDER_DOUBLE, ARGAND_BORDER_HEAVY};
        m->border = borders[argand_scene_choice(argand_scene_member(o, "border")) % 4];
    }
    const ArgandSceneArg palette = argand_scene_member(o, "palette"), stars = argand_scene_member(o, "starPalette");
    /* The lists live as long as the realization; the surface copies them. */
    ArgandResult r = ARGAND_RESULT_OK;
    for (int k = 0; k < 2; k++) {
        const ArgandSceneArg list = k ? stars : palette;
        const size_t n = argand_scene_items(list);
        ArgandRgba *colors;
        if (!n) continue;
        if ((r = argand_scene_context_keep(c, n * sizeof *colors, (void **)&colors))) return r;
        for (size_t i = 0; i < n; i++) colors[i] = argand_scene_color(argand_scene_item(list, i));
        if (k) { m->star_palette = colors; m->star_palette_count = (uint32_t)n; }
        else { m->palette = colors; m->palette_count = (uint32_t)n; }
    }
    if (HAS("glyphs")) {
        const ArgandByteView kinds = argand_scene_text(argand_scene_member(o, "glyphs"));
        uint32_t *scalars = NULL, n = 0;
        if (kinds.count && (r = argand_scene_context_keep(c, kinds.count * sizeof *scalars, (void **)&scalars))) return r;
        for (size_t at = 0; at < kinds.count; n++) {
            uint32_t scalar;
            if (argand_utf8_decode(kinds, &at, &scalar) || scalar < 32)
                return argand_scene_context_fail(c, "lookOptions", "glyphs holds a character that cannot be drawn");
            scalars[n] = scalar;
        }
        m->glyphs = scalars;
        m->glyph_count = n;
    }
    const ArgandSceneArg captions = argand_scene_member(o, "captions");
    ArgandByteView *own = NULL;
    if (argand_scene_present(captions)) {
        /* The look's own captions, kept with the realization: the stock ones, then the document's. */
        if ((r = argand_scene_context_keep(c, ARGAND_PROMPT_MATERIAL_CAPTIONS * sizeof *own, (void **)&own))) return r;
        for (uint32_t i = 0; i < ARGAND_PROMPT_MATERIAL_CAPTIONS; i++) own[i] = i < m->caption_count ? m->captions[i] : (ArgandByteView){0};
        m->captions = own;
        m->caption_count = ARGAND_PROMPT_MATERIAL_CAPTIONS;
    }
    for (size_t i = 0, k = 0; own && i < COUNT(LOOK_CAPTIONS); i++) {
        const ArgandSceneArg caption = argand_scene_member(captions, LOOK_CAPTIONS[i]);
        const size_t span = i == ARGAND_PROMPT_CAPTION_MENU ? 6 : 1;
        if (argand_scene_present(caption))
            for (size_t j = 0; j < span; j++)
                own[k + j] = argand_scene_text(span > 1 ? argand_scene_item(caption, j) : caption);
        k += span;
    }
    r = ARGAND_RESULT_OK;
    if (HAS("fieldPaint") && (r = scene_paint_of(c, argand_scene_member(o, "fieldPaint"), &m->paint))) return r;
#undef HAS
#undef INT
#undef SET_INT
#undef SET_CHOICE
#undef SET_BOOL
#undef SET_COLOR
    return argand_prompt_material_valid(m) ? ARGAND_RESULT_OK : argand_scene_context_fail(c, "lookOptions", "Look option out of range");
}

static ArgandResult prompt_stars_of(ArgandSceneContext *c, ArgandSceneArg o, const ArgandCellStars **out)
{
    ArgandCellStars *stars;
    ArgandResult r = argand_scene_context_keep(c, sizeof *stars, (void **)&stars);
    if (r) return r;
    const ArgandSceneArg t = argand_scene_member(o, "twinkle"), palette = argand_scene_member(o, "palette");
    *stars = (ArgandCellStars){.seed = (uint32_t)argand_scene_integer(argand_scene_member(o, "seed")), .density = argand_scene_number(argand_scene_member(o, "density")),
                               .color = argand_scene_color(argand_scene_member(o, "color")), .alpha = argand_scene_number(argand_scene_member(o, "alpha")),
                               .twinkle = {.shape = (ArgandTwinkleShape)argand_scene_choice(argand_scene_member(t, "shape")), .period_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(t, "periodUs")),
                                           .period_range_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(t, "periodRangeUs")), .floor = argand_scene_number(argand_scene_member(t, "floor")),
                                           .peak = argand_scene_number(argand_scene_member(t, "peak")), .exponent = argand_scene_number(argand_scene_member(t, "exponent")),
                                           .duty = argand_scene_number(argand_scene_member(t, "duty")), .attack = argand_scene_number(argand_scene_member(t, "attack"))}};
    const size_t colors = argand_scene_items(palette);
    if (colors) {
        ArgandRgba *list;
        if ((r = argand_scene_context_keep(c, colors * sizeof *list, (void **)&list))) return r;
        for (size_t i = 0; i < colors; i++) list[i] = argand_scene_color(argand_scene_item(palette, i));
        stars->palette = list;
        stars->palette_count = colors;
    }
    const ArgandByteView kinds = argand_scene_text(argand_scene_member(o, "glyphs"));
    if (kinds.count) {
        uint32_t *scalars;
        if ((r = argand_scene_context_keep(c, kinds.count * sizeof *scalars, (void **)&scalars))) return r;
        size_t n = 0;
        for (size_t offset = 0; offset < kinds.count; n++)
            if (argand_utf8_decode(kinds, &offset, &scalars[n]) || scalars[n] < 32) return argand_scene_context_fail(c, "stars", "glyphs holds a character that cannot be drawn");
        stars->glyphs = scalars;
        stars->glyph_count = n;
    }
    *out = stars;
    return ARGAND_RESULT_OK;
}

static const ArgandSceneField prompt_fields[] = {
    FLD("text", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "Initial document, used when the element is created."),
    FLD("lines", ARGAND_SCENE_CHOICE, 0, 0, 0, "multiline single-line", NULL, NULL), FLD("readOnly", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("private", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The text is never copied or cut to the clipboard. Used when the element is created. A saved scene still holds the text."),
    LST("keys", scene_binding_fields, 0, 4096, "Editor key bindings. Absent selects the conventional map (argand_editor_stock_keys); an empty list enables none."),
    FLD("flow", ARGAND_SCENE_CHOICE, 0, 0, 0, "marquee grow grow-words", NULL, NULL), FLD("unit", ARGAND_SCENE_CHOICE, 0, 0, 0, "cluster scalar", NULL, NULL),
    FLD("bareMarks", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Under the scalar unit, store a lone combining mark without its dotted circle."),
    {.name = "fillPaint", .type = ARGAND_SCENE_RESOURCE, .flags = 0, .minimum = 0, .maximum = 0, .choices = "paint", .fallback = NULL, .help = "The field behind the prompt, cell by cell, in place of the fill color.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "selectionPaint", .type = ARGAND_SCENE_RESOURCE, .flags = 0, .minimum = 0, .maximum = 0, .choices = "paint", .fallback = NULL, .help = "The selection, in place of its color.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "inkPaint", .type = ARGAND_SCENE_RESOURCE, .flags = 0, .minimum = 0, .maximum = 0, .choices = "paint", .fallback = NULL, .help = "The text ink, character by character.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    FLD("fillIndexRows", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Sample the fill paint at an index equal to each row's distance from the caret's row."),
    FLD("inkIndex", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
    FLD("inkIndexStep", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "Character n samples the ink paint at inkIndex + inkIndexStep * n."),
    OBJ("stars", prompt_stars_fields, "Stock twinkling cells over the fill and beneath the text."),
    TUP("paintOrigin", prompt_origin_items, 0, 0, 0, "[x, y] of the prompt's (0, 0) in the paints' space."),
    FLD("minRows", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL), FLD("maxRows", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
    FLD("extraRows", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL), FLD("sizeByTextRows", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    FLD("overhangRows", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL), OBJ("insets", insets_fields, NULL),
    OBJ("fill", tint_fields, NULL), OBJ("fillMix", mix_fields, NULL), FLD("framed", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    OBJ("border", border_fields, NULL), OBJ("borderInk", tint_fields, NULL),
    LST("labels", label_tint_fields, 0, 0, NULL), OBJ("gutter", gutter_fields, NULL),
    FLD("prefix", ARGAND_SCENE_STRING, B, 0, ARGAND_MARK_BYTES - 1, NULL, NULL, NULL), OBJ("prefixInk", tint_fields, NULL),
    OBJ("textInk", tint_fields, "Document ink."), OBJ("textScrim", tint_fields, NULL), OBJ("textMix", mix_fields, NULL),
    FLD("show", ARGAND_SCENE_CHOICE, 0, 0, 0, "all before-caret-tail before-caret-head", NULL, NULL),
    FLD("center", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("newline", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL),
    CBK("ink", "prompt-ink", 0, "Per-cluster ink: ArgandResult (*)(void *, size_t, ArgandTimeUs, ArgandRgba *)."),
    OBJ("selection", tint_fields, NULL), FLD("selectionAbove", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    OBJ("caret", caret_fields, NULL), FLD("submitOnEnter", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    OBJ("modal", modal_fields, "Modal editing: modes and bindings as data."), OBJ("effects", effects_fields, "Input-effect records."),
    FLD("repaintUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    OBJ("draft", draft_fields, "Replace the document as an accepted draft when this changes."),
    {.name = "look", .type = ARGAND_SCENE_CHOICE, .flags = ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = PROMPT_LOOKS, .fallback = NULL,
     .help = "A stock prompt material (<argand/prompt_material.h>) drawn over the whole element: its field, stars, layout, "
             "input row and cursor (argand_prompt_surface_mount). With a look only text, lines, readOnly, keys, caret, modal, "
             "effects, submitOnEnter and draft apply; text defaults to the look's own.",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "lookOptions", .type = ARGAND_SCENE_OBJECT, .flags = ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "Members of the look to change.", .fields = look_fields, .field_count = COUNT(look_fields), .min_items = 0, .max_items = 0, .property = 0},
};

typedef struct PromptMemory {
    ArgandScene *scene;
    Instances modal_instances;
    ArgandEditor *editor;
    ArgandModalEditor *modal;
    ArgandModalMode *modes;
    ArgandModalBinding *bindings;
    char *modal_json, *draft_json;
    bool look;                  /* The node is a prompt surface. */
} PromptMemory;

static void prompt_release(void *memory)
{
    PromptMemory *p = memory;
    argand_modal_editor_destroy(p->modal);
    if (p->scene) scene_instances_drop(p->scene, &p->modal_instances);
    argand_editor_destroy(p->editor);
    free(p->modes); free(p->bindings); free(p->modal_json); free(p->draft_json);
}

static uint32_t register_of(ArgandSceneArg arg)
{
    const ArgandByteView t = argand_scene_text(arg);
    return t.count ? (uint32_t)(unsigned char)t.data[0] : 0;
}

static uint32_t modal_value(ArgandSceneArg action, ArgandSceneArg value)
{
    /* A motion by its name: ArgandTextMove does not keep the order of these names. */
    static const struct { const char *name; ArgandTextMove move; } motion_names[] = {
        {"char-previous", ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER}, {"char-next", ARGAND_TEXT_MOVE_NEXT_CLUSTER},
        {"row-up", ARGAND_TEXT_MOVE_ROW_UP}, {"row-down", ARGAND_TEXT_MOVE_ROW_DOWN},
        {"document-start", ARGAND_TEXT_MOVE_DOCUMENT_START}, {"document-end", ARGAND_TEXT_MOVE_DOCUMENT_END},
        {"line-start", ARGAND_TEXT_MOVE_LINE_START}, {"line-first", ARGAND_TEXT_MOVE_LINE_FIRST},
        {"line-last", ARGAND_TEXT_MOVE_LINE_LAST}, {"line-end", ARGAND_TEXT_MOVE_LINE_END},
        {"word-next", ARGAND_TEXT_MOVE_WORD_NEXT}, {"word-previous", ARGAND_TEXT_MOVE_WORD_PREVIOUS},
        {"word-end", ARGAND_TEXT_MOVE_WORD_END},
    };
    static const char *const operators = "delete change yank";
    static const char *const commands = "insert-newline delete-backward delete-forward delete-under delete-before "
                                        "delete-to-line-end put-after put-before open-below open-above step-right undo redo "
                                        "repeat escape search-next select-all";
    const size_t kind = argand_scene_choice(action);
    const ArgandByteView v = argand_scene_text(value);
    if (kind == ARGAND_MODAL_MOVE) {
        for (size_t i = 0; i < sizeof motion_names / sizeof *motion_names; ++i)
            if (strlen(motion_names[i].name) == v.count && !memcmp(motion_names[i].name, v.data, v.count)) return motion_names[i].move;
        return 0;
    }
    const char *list = kind == ARGAND_MODAL_OPERATOR ? operators : kind == ARGAND_MODAL_COMMAND ? commands : NULL;
    uint32_t index = 0;
    for (const char *p = list; p && *p; index++) {
        const char *q = p;
        while (*q && *q != ' ') q++;
        if ((size_t)(q - p) == v.count && !memcmp(p, v.data, v.count)) return index;
        p = *q ? q + 1 : q;
    }
    return 0;
}

static ArgandResult modal_create(ArgandSceneContext *c, ArgandSceneArg o, PromptMemory *p)
{
    Instances made = {0};
    ArgandSceneContext modal_context = *c;
    modal_context.instances = &made;
    ArgandResult r = ARGAND_RESULT_OK;
    const ArgandSceneArg modes = argand_scene_member(o, "modes");
    const size_t n = argand_scene_items(modes);
    size_t total = 0;
    for (size_t i = 0; i < n; i++) total += argand_scene_items(argand_scene_member(argand_scene_item(modes, i), "bindings"));
    ArgandModalMode *m = calloc(n ? n : 1, sizeof *m);
    ArgandModalBinding *b = calloc(total ? total : 1, sizeof *b);
    if (!m || !b) { free(m); free(b); return ARGAND_RESULT_ALLOCATION_FAILED; }
    size_t at = 0;
    for (size_t i = 0; i < n; i++) {
        const ArgandSceneArg mode = argand_scene_item(modes, i), list = argand_scene_member(mode, "bindings");
        const size_t first = at;
        for (size_t k = 0; k < argand_scene_items(list); k++, at++) {
            const ArgandSceneArg x = argand_scene_item(list, k);
            b[at] = (ArgandModalBinding){.chord = {.key = key_of(argand_scene_member(x, "key")), .modifiers = modifiers_of(argand_scene_member(x, "modifiers"))},
                                         .action = (ArgandModalAction)argand_scene_choice(argand_scene_member(x, "action")),
                                         .value = modal_value(argand_scene_member(x, "action"), argand_scene_member(x, "value")),
                                         .big = argand_scene_bool(argand_scene_member(x, "big")), .extend = argand_scene_bool(argand_scene_member(x, "extend")),
                                         .collapse = argand_scene_bool(argand_scene_member(x, "collapse")), .not_after_operator = argand_scene_bool(argand_scene_member(x, "notAfterOperator")),
                                         .next_mode = (uint32_t)argand_scene_integer(argand_scene_member(x, "nextMode"))};
        }
        m[i] = (ArgandModalMode){.label = argand_scene_text(argand_scene_member(mode, "label")), .bindings = b + first, .count = at - first,
                                 .inserts = argand_scene_bool(argand_scene_member(mode, "inserts")), .counts = argand_scene_bool(argand_scene_member(mode, "counts")),
                                 .registers = argand_scene_bool(argand_scene_member(mode, "registers")), .command_line = argand_scene_bool(argand_scene_member(mode, "commandLine")),
                                 .return_mode = (uint32_t)argand_scene_integer(argand_scene_member(mode, "returnMode")), .own_caret = argand_scene_bool(argand_scene_member(mode, "ownCaret")),
                                 .caret = caret_of(&modal_context, argand_scene_member(mode, "caret"), &r)};
    }
    ArgandModalOptions mo = {.modes = m, .mode_count = n, .initial_mode = (uint32_t)argand_scene_integer(argand_scene_member(o, "initialMode")),
                             .count_limit = (uint32_t)argand_scene_integer(argand_scene_member(o, "countLimit")), .unnamed_register = register_of(argand_scene_member(o, "unnamedRegister")),
                             .discard_register = register_of(argand_scene_member(o, "discardRegister")), .search_prefix = register_of(argand_scene_member(o, "searchPrefix")),
                             .word_class = NULL, .word_user = NULL, .execute = NULL, .execute_user = NULL, .not_found = argand_scene_text(argand_scene_member(o, "notFound"))};
    mo.word_class = (int (*)(void *, uint32_t))function_of(&modal_context, argand_scene_member(o, "wordClass"), &mo.word_user, &r);
    mo.execute = (ArgandResult (*)(void *, ArgandModalEditor *, ArgandByteView))function_of(&modal_context, argand_scene_member(o, "execute"), &mo.execute_user, &r);
    ArgandModalEditor *modal;
    if (!r && argand_modal_editor_create(NULL, p->editor, &mo, &modal))
        r = argand_scene_context_fail(c, "modal", "Modal editor rejected its modes");
    if (r) { scene_instances_drop(c->scene, &made); free(m); free(b); return r; }
    argand_modal_editor_destroy(p->modal);
    scene_instances_drop(c->scene, &p->modal_instances);
    p->scene = c->scene;
    p->modal_instances = made;
    free(p->modes);
    free(p->bindings);
    p->modal = modal;
    p->modes = m;
    p->bindings = b;
    return ARGAND_RESULT_OK;
}

static char *json_text(ArgandSceneArg arg)
{
    uint32_t at;
    const ArgandJson *j = argand_scene_json(arg, &at);
    if (!j) return NULL;
    const ArgandByteView v = argand_json_span(j, at);
    char *out = malloc(v.count + 1);
    if (out) { memcpy(out, v.data, v.count); out[v.count] = 0; }
    return out;
}

static bool same_text(const char *a, const char *b) { return (!a && !b) || (a && b && !strcmp(a, b)); }

/* The prompt fields a look draws itself. */
static const char *const LOOK_DRAWS[] = {
    "flow", "unit", "bareMarks", "fillPaint", "selectionPaint", "inkPaint", "fillIndexRows", "inkIndex", "inkIndexStep", "stars",
    "paintOrigin", "minRows", "maxRows", "extraRows", "sizeByTextRows", "overhangRows", "insets", "fill", "fillMix", "framed",
    "border", "borderInk", "labels", "gutter", "prefix", "prefixInk", "textInk", "textScrim", "textMix", "show", "center",
    "newline", "ink", "selection", "selectionAbove", "repaintUs"};

/* Element ops have no separate check pass: op_prompt runs this first. */
static ArgandResult check_prompt(ArgandSceneContext *c, const ArgandSceneArgs *a)
{
    const bool look = argand_scene_present(argand_scene_get(a, "look"));
    if (!look && argand_scene_present(argand_scene_get(a, "lookOptions")))
        return argand_scene_context_fail(c, "lookOptions", "lookOptions requires look");
    for (size_t i = 0; look && i < COUNT(LOOK_DRAWS); i++)
        if (argand_scene_present(argand_scene_get(a, LOOK_DRAWS[i])))
            return argand_scene_context_fail(c, LOOK_DRAWS[i], "A look draws this itself: change the look in lookOptions, or drop look");
    return ARGAND_RESULT_OK;
}

/* What the document gives a look's input row. */
typedef struct LookRow { const ArgandPromptOptions *given; bool caret, effects; } LookRow;
static ArgandResult look_row(void *user, ArgandPromptOptions *o)
{
    const LookRow *row = user;
    if (row->caret) o->caret = row->given->caret;
    if (row->effects) o->effects = row->given->effects;
    o->modal = row->given->modal;
    o->submit_on_enter = row->given->submit_on_enter;
    return ARGAND_RESULT_OK;
}

/* The node drafts, effects and saved state go through: the prompt, or a
 * look's input row (zero when its layout has none). */
static ArgandNodeId prompt_node(ArgandSceneContext *c, const PromptMemory *p)
{
    ArgandNodeId node = argand_scene_context_node(c), row = {0};
    if (!p->look || !node.tree) return node;
    return argand_prompt_surface_row(argand_scene_context_tree(c), node, &row) ? (ArgandNodeId){0} : row;
}

static ArgandResult op_prompt(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    PromptMemory *p;
    ArgandResult r = check_prompt(c, a);
    if (r || (r = argand_scene_context_memory(c, sizeof *p, prompt_release, (void **)&p))) return r;
    const bool look = argand_scene_present(argand_scene_get(a, "look"));
    ArgandPromptMaterial material;
    if (look && (r = look_of(c, a, &material))) return r;
    if (!p->editor) {
        const ArgandEditorOptions eo = {.lines = (ArgandEditorLineMode)argand_scene_choice(argand_scene_get(a, "lines")), .read_only = argand_scene_bool(argand_scene_get(a, "readOnly"))};
        const ArgandByteView text = look && !argand_scene_present(argand_scene_get(a, "text")) ? material.text : argand_scene_text(argand_scene_get(a, "text"));
        if (argand_editor_create(NULL, text, &eo, &p->editor))
            return argand_scene_context_fail(c, "text", "Editor rejected its document");
        if (argand_editor_set_undo_limit(p->editor, ARGAND_SCENE_UNDO_RECORDS))
            return argand_scene_context_fail(c, "text", "Editor could not keep an undo history");
        if ((r = argand_editor_set_private(p->editor, argand_scene_bool(argand_scene_get(a, "private"))))) return r;
        /* A look shows the text before the caret: open with it all shown. */
        if (look) {
            const ArgandCaret end = {.offset = text.count, .affinity = ARGAND_CARET_LEADING};
            (void)argand_editor_set_selection(p->editor, (ArgandEditorSelection){.anchor = end, .active = end});
        }
    }
    ArgandPromptOptions o = argand_prompt_options_default();
    if ((r = scene_keys_of(c, argand_scene_get(a, "keys"), &o.keys))) return r;
    o.editor = p->editor;
    o.flow = (ArgandPromptFlow)argand_scene_choice(argand_scene_get(a, "flow"));
    o.unit = (ArgandPromptUnit)argand_scene_choice(argand_scene_get(a, "unit"));
    o.bare_marks = argand_scene_bool(argand_scene_get(a, "bareMarks"));
    if ((r = scene_paint_of(c, argand_scene_get(a, "fillPaint"), &o.fill_paint)) || (r = scene_paint_of(c, argand_scene_get(a, "selectionPaint"), &o.selection_paint)) ||
        (r = scene_paint_of(c, argand_scene_get(a, "inkPaint"), &o.ink_paint))) return r;
    o.fill_index_rows = argand_scene_bool(argand_scene_get(a, "fillIndexRows"));
    o.ink_index = argand_scene_number(argand_scene_get(a, "inkIndex"));
    o.ink_index_step = argand_scene_number(argand_scene_get(a, "inkIndexStep"));
    o.paint_origin = (ArgandCellPoint){(int32_t)argand_scene_integer(argand_scene_item(argand_scene_get(a, "paintOrigin"), 0)), (int32_t)argand_scene_integer(argand_scene_item(argand_scene_get(a, "paintOrigin"), 1))};
    if (argand_scene_present(argand_scene_get(a, "stars")) && (r = prompt_stars_of(c, argand_scene_get(a, "stars"), &o.stars))) return r;
    o.min_rows = (uint32_t)argand_scene_integer(argand_scene_get(a, "minRows"));
    o.max_rows = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxRows"));
    o.extra_rows = (uint32_t)argand_scene_integer(argand_scene_get(a, "extraRows"));
    o.size_by_text_rows = argand_scene_bool(argand_scene_get(a, "sizeByTextRows"));
    o.overhang_rows = (uint32_t)argand_scene_integer(argand_scene_get(a, "overhangRows"));
    o.insets = insets_of(argand_scene_get(a, "insets"));
    o.fill = tint_of(argand_scene_get(a, "fill"));
    o.fill_mix = mix_of(c, argand_scene_get(a, "fillMix"), &r);
    o.framed = argand_scene_bool(argand_scene_get(a, "framed"));
    o.border = border_of(argand_scene_get(a, "border"));
    o.border_ink = tint_of(argand_scene_get(a, "borderInk"));
    const ArgandSceneArg labels = argand_scene_get(a, "labels");
    o.label_count = argand_scene_items(labels);
    /* The prompt copies its labels; this block lasts as long as the realization. */
    ArgandPromptLabel *label_list = NULL;
    if (o.label_count && (r = argand_scene_context_keep(c, o.label_count * sizeof *label_list, (void **)&label_list))) return r;
    o.labels = label_list;
    for (size_t i = 0; i < o.label_count; i++) {
        const ArgandSceneArg l = argand_scene_item(labels, i);
        label_list[i] = (ArgandPromptLabel){.text = argand_scene_text(argand_scene_member(l, "text")), .anchor = (ArgandPromptAnchor)argand_scene_choice(argand_scene_member(l, "anchor")),
                                          .offset = point_of(argand_scene_member(l, "offset")), .max_columns = (uint32_t)argand_scene_integer(argand_scene_member(l, "maxColumns")),
                                          .ink = tint_of(argand_scene_member(l, "ink")), .above = argand_scene_bool(argand_scene_member(l, "above")),
                                          .source = (ArgandPromptLabelSource)argand_scene_choice(argand_scene_member(l, "source"))};
    }
    const ArgandSceneArg gutter = argand_scene_get(a, "gutter"), effects = argand_scene_get(a, "effects");
    o.gutter = (ArgandPromptGutter){.enabled = argand_scene_bool(argand_scene_member(gutter, "enabled")), .min_columns = (uint32_t)argand_scene_integer(argand_scene_member(gutter, "minColumns")),
                                    .ink = tint_of(argand_scene_member(gutter, "ink"))};
    o.prefix = mark_of(argand_scene_get(a, "prefix"));
    o.prefix_ink = tint_of(argand_scene_get(a, "prefixInk"));
    if (argand_scene_present(argand_scene_get(a, "textInk"))) o.text = tint_of(argand_scene_get(a, "textInk"));
    o.text_scrim = tint_of(argand_scene_get(a, "textScrim"));
    o.text_mix = mix_of(c, argand_scene_get(a, "textMix"), &r);
    o.show = (ArgandPromptShow)argand_scene_choice(argand_scene_get(a, "show"));
    o.center = argand_scene_bool(argand_scene_get(a, "center"));
    o.newline = argand_scene_glyph(argand_scene_get(a, "newline"));
    o.ink = (ArgandResult (*)(void *, size_t, ArgandTimeUs, ArgandRgba *))function_of(c, argand_scene_get(a, "ink"), &o.ink_user, &r);
    o.selection = tint_of(argand_scene_get(a, "selection"));
    o.selection_above = argand_scene_bool(argand_scene_get(a, "selectionAbove"));
    if (argand_scene_present(argand_scene_get(a, "caret"))) o.caret = caret_of(c, argand_scene_get(a, "caret"), &r);
    if (r) return r;
    o.submit_on_enter = argand_scene_bool(argand_scene_get(a, "submitOnEnter"));
    char *modal_json = json_text(argand_scene_get(a, "modal"));
    if (!same_text(modal_json, p->modal_json)) {
        if (modal_json && (r = modal_create(c, argand_scene_get(a, "modal"), p))) { free(modal_json); return r; }
        if (!modal_json) {
            argand_modal_editor_destroy(p->modal);
            scene_instances_drop(p->scene, &p->modal_instances);
            p->modal = NULL;
        }
        free(p->modal_json);
        p->modal_json = modal_json;
    } else free(modal_json);
    o.modal = p->modal;
    o.effects = (ArgandInputEffectOptions){.enabled = argand_scene_bool(argand_scene_member(effects, "enabled")), .paste = (ArgandPastePolicy)argand_scene_choice(argand_scene_member(effects, "paste")),
                                           .intensity = argand_scene_number(argand_scene_member(effects, "intensity")), .limit = (uint32_t)argand_scene_integer(argand_scene_member(effects, "limit")),
                                           .capacity = (uint32_t)argand_scene_integer(argand_scene_member(effects, "capacity")),
                                           .deletions = argand_scene_bool(argand_scene_member(effects, "deletions")), .submissions = argand_scene_bool(argand_scene_member(effects, "submissions"))};
    o.repaint_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "repaintUs"));
    ArgandTree *tree = argand_scene_context_tree(c);
    ArgandNodeId node = argand_scene_context_node(c);
    /* A prompt that gains or loses its look mounts again as the other component. */
    if (node.tree && p->look != look) {
        if ((r = argand_tree_remove(tree, node))) return r;
        node = (ArgandNodeId){0};
    }
    if (look) {
        const LookRow row = {&o, argand_scene_present(argand_scene_get(a, "caret")), argand_scene_present(argand_scene_get(a, "effects"))};
        const ArgandPromptSurfaceOptions so = {.material = material, .editor = p->editor, .keys = o.keys, .row = look_row, .row_user = (void *)&row};
        r = node.tree ? argand_prompt_surface_set(tree, node, &so) : place(c, argand_prompt_surface_mount(tree, argand_scene_context_parent(c), mount_of(c, a, false), &so, &node), &node);
    } else
        r = node.tree ? argand_prompt_set(tree, node, &o) : place(c, argand_prompt_mount(tree, argand_scene_context_parent(c), mount_of(c, a, true), &o, &node), &node);
    if (!r) p->look = look;
    char *draft_json = r ? NULL : json_text(argand_scene_get(a, "draft"));
    if (!r && draft_json && !same_text(draft_json, p->draft_json)) {
        const ArgandSceneArg d = argand_scene_get(a, "draft");
        const ArgandByteView text = argand_scene_text(argand_scene_member(d, "text"));
        const size_t caret = (size_t)argand_scene_integer(argand_scene_member(d, "caret"));
        const ArgandNodeId target = prompt_node(c, p);
        if (target.tree) r = argand_prompt_draft(tree, target, text, caret);
        else {
            /* A look without an input row still holds the document. */
            const ArgandByteView now = argand_text_bytes(argand_editor_text(p->editor));
            const ArgandCaret at = {.offset = caret, .affinity = ARGAND_CARET_LEADING};
            r = caret > text.count ? ARGAND_RESULT_OUT_OF_RANGE :
                argand_editor_replace(p->editor, (ArgandByteSpan){0, now.count}, text, (ArgandEditorSelection){.anchor = at, .active = at});
            if (!r) r = argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_PAINT);
        }
        /* A draft is the host replacing the document: undo does not reach back across it. */
        if (!r) r = argand_scene_forget_undo(p->editor);
        if (r) r = argand_scene_context_fail(c, "draft", "Draft rejected");
    }
    if (!r) { free(p->draft_json); p->draft_json = draft_json; } else free(draft_json);
    return r;
}

/* Accepted input reported as events "/element/<id>/input-effect". */
static ArgandResult collect_prompt(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    ArgandInputEffect records[64];
    size_t count = 0;
    PromptMemory *p;
    ArgandResult r = argand_scene_context_memory(c, sizeof *p, prompt_release, (void **)&p);
    if (r) return r;
    const ArgandNodeId node = prompt_node(c, p);
    if (!node.tree) return ARGAND_RESULT_OK;
    r = argand_prompt_input_effects(argand_scene_context_tree(c), node, records, 64, &count);
    static const char *const kinds[] = {"typed", "pasted", "drafted", "deleted", "submitted"};
    for (size_t i = 0; !r && i < count; i++) {
        char payload[256];
        const ArgandInputEffect *e = &records[i];
        const int n = snprintf(payload, sizeof payload,
                               "{\"serial\":%llu,\"kind\":\"%s\",\"atUs\":%llu,\"cell\":[%d,%d],\"offset\":%llu,\"intensity\":%.17g}",
                               (unsigned long long)e->serial, kinds[e->kind], (unsigned long long)e->at, (int)e->cell.x, (int)e->cell.y,
                               (unsigned long long)e->offset, e->intensity);
        r = argand_scene_context_emit(c, "input-effect", (double)e->serial, (ArgandByteView){payload, (size_t)n});
    }
    return r;
}

static ArgandResult save_prompt(ArgandSceneContext *c, ArgandJsonWriter *w, void *user)
{
    (void)user;
    PromptMemory *p;
    ArgandResult r = argand_scene_context_memory(c, sizeof *p, prompt_release, (void **)&p);
    if (r || !p->editor) return r ? r : ARGAND_RESULT_WRONG_PHASE;
    const ArgandEditorSelection sel = argand_editor_selection(p->editor);
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "text");
    argand_json_write_string(w, argand_text_bytes(argand_editor_text(p->editor)));
    argand_json_write_key(w, "selection");
    argand_json_write_begin(w, '[');
    argand_json_write_integer(w, (int64_t)sel.anchor.offset);
    argand_json_write_integer(w, sel.anchor.affinity);
    argand_json_write_integer(w, (int64_t)sel.active.offset);
    argand_json_write_integer(w, sel.active.affinity);
    argand_json_write_end(w);
    argand_json_write_key(w, "mode");
    argand_json_write_integer(w, p->modal ? argand_modal_editor_mode(p->modal) : 0);
    return argand_json_write_end(w);
}

static ArgandResult load_prompt(ArgandSceneContext *c, const ArgandJson *j, uint32_t at, void *user)
{
    (void)user;
    PromptMemory *p;
    ArgandResult r = argand_scene_context_memory(c, sizeof *p, prompt_release, (void **)&p);
    if (r || !p->editor) return r ? r : ARGAND_RESULT_WRONG_PHASE;
    const uint32_t text = argand_json_field(j, at, "text"), sel = argand_json_field(j, at, "selection"), mode = argand_json_field(j, at, "mode");
    const ArgandJsonToken *t = argand_json_token(j, text), *s = argand_json_token(j, sel);
    if (!t || t->type != ARGAND_JSON_STRING || !s || s->type != ARGAND_JSON_ARRAY || s->count != 4)
        return argand_scene_context_fail(c, NULL, "Invalid prompt state");
    double v[4];
    uint32_t item = sel + 1;
    for (int k = 0; k < 4; k++, item = argand_json_token(j, item)->next) v[k] = argand_json_token(j, item)->number;
    char *bytes = malloc(t->end - t->start + 1);
    size_t n = 0;
    if (!bytes || argand_json_string(j, text, bytes, t->end - t->start + 1, &n)) { free(bytes); return ARGAND_RESULT_ALLOCATION_FAILED; }
    const ArgandEditorSelection selection = {.anchor = {.offset = (size_t)v[0], .affinity = v[1] ? ARGAND_CARET_TRAILING : ARGAND_CARET_LEADING},
                                             .active = {.offset = (size_t)v[2], .affinity = v[3] ? ARGAND_CARET_TRAILING : ARGAND_CARET_LEADING}};
    const ArgandByteView now = argand_text_bytes(argand_editor_text(p->editor));
    r = argand_editor_replace(p->editor, (ArgandByteSpan){0, now.count}, (ArgandByteView){bytes, n}, selection);
    free(bytes);
    if (!r) r = argand_scene_forget_undo(p->editor);
    if (!r && p->modal && mode != ARGAND_JSON_NONE) r = argand_modal_editor_set_mode(p->modal, (uint32_t)argand_json_token(j, mode)->number);
    if (!r) r = argand_tree_invalidate(argand_scene_context_tree(c), argand_scene_context_node(c), ARGAND_INVALIDATE_LAYOUT);
    return r ? argand_scene_context_fail(c, NULL, "Prompt rejected its saved state") : r;
}

/* ---- modal stack and layers ---- */

static const ArgandSceneField modal_stack_fields[] = {
    FLD("settle", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, "true", "Keep focus inside the top layer."),
    FLD("maxLayers", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most layers it takes; zero or absent: 8."),
};

static ArgandResult op_modal_stack(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandTree *tree = argand_scene_context_tree(c);
    ArgandNodeId node = argand_scene_context_node(c);
    const uint32_t most = (uint32_t)argand_scene_integer(argand_scene_get(a, "maxLayers"));
    if (node.tree) {
        const ArgandResult r = argand_modal_stack_set_max_layers(tree, node, most);
        if (r) return r;
        return argand_scene_bool(argand_scene_get(a, "settle")) ? argand_modal_settle(tree, node) : ARGAND_RESULT_OK;
    }
    const ArgandResult r = argand_modal_stack_mount(tree, argand_scene_context_parent(c), mount_of(c, a, false), &node);
    return place(c, r ? r : argand_modal_stack_set_max_layers(tree, node, most), &node);
}

static const ArgandSceneField modal_layer_fields[] = {
    OBJ("bounds", cell_rect_fields, "Stack-local content rectangle; zero size fills the stack."),
    FLD("dismissible", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL),
    CBK("backdrop", "cell-shade", 0, "Drawn over everything beneath the layer, e.g. a dim."),
};

/* A layer is pushed on its parent stack element, in creation order. */
static ArgandResult op_modal_layer(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = ARGAND_RESULT_OK;
    ArgandModalLayerOptions o = {.bounds = cell_rect_of(argand_scene_get(a, "bounds")), .dismissible = argand_scene_bool(argand_scene_get(a, "dismissible")), .backdrop = NULL, .backdrop_context = NULL};
    o.backdrop = (ArgandCellShade)function_of(c, argand_scene_get(a, "backdrop"), &o.backdrop_context, &r);
    if (r) return r;
    ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_modal_layer_set(argand_scene_context_tree(c), node, &o);
    r = argand_modal_push(argand_scene_context_tree(c), argand_scene_context_parent(c), &o, &node);
    if (r == ARGAND_RESULT_OUT_OF_RANGE) {
        size_t depth = 0;
        argand_modal_depth(argand_scene_context_tree(c), argand_scene_context_parent(c), &depth);
        char past[120];
        snprintf(past, sizeof past, "The stack holds %zu layers, its most (the stack's maxLayers)", depth);
        return argand_scene_context_fail(c, "parent", past);
    }
    return r ? argand_scene_context_fail(c, "parent", "A modal layer goes on a modal stack element") : argand_scene_context_bind(c, node);
}

static const ArgandSceneField popover_at_fields[] = {
    FLD("x", ARGAND_SCENE_INTEGER, B, -2147483647.0, 2147483647.0, NULL, NULL, "Its column in the stack."),
    FLD("y", ARGAND_SCENE_INTEGER, B, -2147483647.0, 2147483647.0, NULL, NULL, "Its row in the stack."),
    FLD("columns", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "Its width; zero with zero rows is a point."),
    FLD("rows", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "Its height; zero with zero columns is a point."),
};

static const ArgandSceneField popover_fields[] = {
    FLD("anchor", ARGAND_SCENE_ELEMENT, ARGAND_SCENE_NULLABLE, 0, 0, NULL, NULL,
        "The element it stands beside: one in the stack's content before it, or in a layer beneath; null for none."),
    OBJ("at", popover_at_fields, "With no anchor: a stack-local rectangle, or a point, to stand beside."),
    FLD("columns", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "Its content's columns; absent or zero: the content's own."),
    FLD("rows", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "Its content's rows; absent or zero: the content's own."),
    FLD("side", ARGAND_SCENE_CHOICE, 0, 0, 0, "below above right left", "\"below\"", "The side wanted; another when it does not fit there."),
    FLD("align", ARGAND_SCENE_CHOICE, 0, 0, 0, "start center end", "\"start\"", "Along that side: lined up with the anchor's start, middle or end."),
    FLD("stay", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "A press outside leaves it open; otherwise the press raises dismiss."),
};

/* A popover is pushed on its parent stack element, beside the element it names. */
static ArgandResult op_popover(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandPopoverOptions o = {.at = cell_rect_of(argand_scene_get(a, "at")),
                              .size = {(uint32_t)argand_scene_integer(argand_scene_get(a, "columns")),
                                       (uint32_t)argand_scene_integer(argand_scene_get(a, "rows"))},
                              .side = (ArgandPlaceSide)argand_scene_choice(argand_scene_get(a, "side")),
                              .align = (ArgandAlign)argand_scene_choice(argand_scene_get(a, "align")),
                              .stay = argand_scene_bool(argand_scene_get(a, "stay"))};
    const uint32_t named = argand_json_field(c->element->args, 0, "anchor");
    if (named != ARGAND_JSON_NONE && argand_json_token(c->element->args, named)->type == ARGAND_JSON_STRING) {
        const Element *anchor = scene_element_at(c->model, c->element->args, named);
        if (!anchor || !anchor->node.tree) return argand_scene_context_fail(c, "anchor", "The anchor is an element realized before the popover");
        o.anchor = anchor->node;
    }
    ArgandTree *tree = argand_scene_context_tree(c);
    ArgandNodeId node = argand_scene_context_node(c);
    ArgandResult r = node.tree ? argand_popover_set(tree, node, &o) : argand_popover_push(tree, argand_scene_context_parent(c), &o, &node);
    if (r == ARGAND_RESULT_INVALID_ARGUMENT && o.anchor.tree)
        return argand_scene_context_fail(c, "anchor", "The anchor is in the stack, before the popover, and not in it");
    if (r == ARGAND_RESULT_OUT_OF_RANGE) return argand_scene_context_fail(c, "parent", "The stack holds its most layers (its maxLayers)");
    if (r) return argand_scene_context_fail(c, "parent", "A popover goes on a modal stack element");
    return argand_scene_context_bind(c, node);
}

/* ---- window chrome ---- */

static const ArgandSceneField window_control_fields[] = {
    FLD("action", ARGAND_SCENE_CHOICE, 0, 0, 0, "close minimize maximize background custom", NULL, NULL),
    FLD("glyph", ARGAND_SCENE_GLYPH, 0, 0, 0, NULL, NULL, NULL), FLD("label", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, NULL),
    OBJ("ink", style_fields, "Text and frame ink; the background fills the face."),
    FLD("framed", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), OBJ("border", border_fields, "Empty strokes are light square ones."),
};
static const ArgandSceneField window_chrome_fields[] = {
    LST("controls", window_control_fields, 0, 0, NULL),
    FLD("side", ARGAND_SCENE_CHOICE, 0, 0, 0, "right left", NULL, NULL), OBJ("control", size_fields, "Every control's size."),
    FLD("inset", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL), FLD("gap", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
    FLD("top", ARGAND_SCENE_INTEGER, B, 0, 65535, NULL, NULL, NULL),
};

static ArgandResult op_window_chrome(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandWindowChrome o;
    memset(&o, 0, sizeof o);
    const ArgandSceneArg list = argand_scene_get(a, "controls");
    o.count = argand_scene_items(list);
    /* The controls are copied by mount and set; this block lasts as long as the realization. */
    ArgandWindowControl *controls = NULL;
    ArgandResult r;
    if (o.count && (r = argand_scene_context_keep(c, o.count * sizeof *controls, (void **)&controls))) return r;
    o.controls = controls;
    for (size_t i = 0; i < o.count; i++) {
        const ArgandSceneArg k = argand_scene_item(list, i);
        controls[i] = (ArgandWindowControl){.action = (ArgandWindowAction)argand_scene_choice(argand_scene_member(k, "action")), .glyph = argand_scene_glyph(argand_scene_member(k, "glyph")),
                                              .label = argand_scene_text(argand_scene_member(k, "label")), .ink = style_of(argand_scene_member(k, "ink")),
                                              .framed = argand_scene_bool(argand_scene_member(k, "framed")), .border = border_of(argand_scene_member(k, "border"))};
    }
    o.side = (ArgandWindowChromeSide)argand_scene_choice(argand_scene_get(a, "side"));
    o.control = cells_of(argand_scene_get(a, "control"));
    o.inset = (uint32_t)argand_scene_integer(argand_scene_get(a, "inset"));
    o.gap = (uint32_t)argand_scene_integer(argand_scene_get(a, "gap"));
    o.top = (uint32_t)argand_scene_integer(argand_scene_get(a, "top"));
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_window_chrome_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return place(c, argand_window_chrome_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, true), &o, &out), &out);
}

/* ---- particles ---- */

static const ArgandSceneField xy_items[] = { FLD("x", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL), FLD("y", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL) };
static const ArgandSceneField range_fields[] = { TUP("min", xy_items, 0, 0, 0, NULL), TUP("max", xy_items, 0, 0, 0, NULL) };
static const ArgandSceneField stepping_fields[] = {
    FLD("rate", ARGAND_SCENE_INTEGER, B, 0, 1000000, NULL, NULL, "Steps per second; nonzero makes a stepped emitter."),
    FLD("quantum", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL), FLD("limit", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
};
static const ArgandSceneField emitter_fields[] = {
    FLD("seed", ARGAND_SCENE_INTEGER, B, 0, 9007199254740991.0, NULL, NULL, NULL), FLD("stream", ARGAND_SCENE_INTEGER, B, 0, 9007199254740991.0, NULL, NULL, NULL),
    FLD("startUs", ARGAND_SCENE_INTEGER, B, 0, (double)SCENE_LAST_US, NULL, NULL, NULL), FLD("periodUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("emissionLimit", ARGAND_SCENE_INTEGER, B, 0, 9007199254740991.0, NULL, NULL, NULL),
    FLD("birthsPerTick", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("capacity", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("maxBirthsPerTick", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most birthsPerTick may be; zero or absent: 4096."),
    FLD("maxCapacity", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most capacity may be; zero or absent: 4096."),
    FLD("lifetimeMinUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL), FLD("lifetimeMaxUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    OBJ("origin", range_fields, NULL), OBJ("velocity", range_fields, NULL), TUP("acceleration", xy_items, 0, 0, 0, NULL),
    FLD("birthColor", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL), FLD("endColor", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, NULL),
    FLD("colorEasing", ARGAND_SCENE_CHOICE, 0, 0, 0, EASINGS, NULL, NULL),
    CBK("random", "particle-random", 0, "The unit draw: double (*)(void *, uint64_t seed, uint64_t id, uint64_t salt)."),
    CBK("program", "particle-program", 0, "Provider of the program's formulas and context."),
    OBJ("stepping", stepping_fields, NULL),
};
static const ArgandSceneField trail_fields[] = {
    FLD("spacingUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("samples", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
    FLD("maxSamples", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most samples may be; zero or absent: 16."),
};
static const ArgandSceneField particle_paint_fields[] = {
    FLD("glyph", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL, "One display cell."),
    FLD("maxGlyphBytes", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most bytes in glyph; zero or absent: 128."),
    OBJ("width", width_fields, NULL), OBJ("trail", trail_fields, NULL), FLD("trailOpacity", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, NULL),
};
static const ArgandSceneField motion_fields[] = {
    FLD("radial", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, NULL), FLD("directionTurns", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
    FLD("sweepTurns", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL), FLD("speedMin", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
    FLD("speedMax", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL), TUP("swayAmplitude", xy_items, 0, 0, 0, NULL),
    FLD("swayPeriodUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("glitterPeriodUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
    FLD("glitterMinAlpha", ARGAND_SCENE_INTEGER, B, 0, 255, NULL, NULL, NULL),
};
static const ArgandSceneField particle_view_fields[] = {
    OBJ("emitter", emitter_fields, NULL), OBJ("paint", particle_paint_fields, NULL), OBJ("preferred", size_fields, NULL),
    FLD("frameIntervalUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL),
};
static const ArgandSceneField particle_effect_fields[] = {
    OBJ("emitter", emitter_fields, NULL), OBJ("paint", particle_paint_fields, NULL), OBJ("preferred", size_fields, NULL),
    FLD("frameIntervalUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL), OBJ("motion", motion_fields, NULL),
};

static ArgandPoint xy_of(ArgandSceneArg t) { return (ArgandPoint){argand_scene_number(argand_scene_item(t, 0)), argand_scene_number(argand_scene_item(t, 1))}; }
static ArgandParticleRange range_of(ArgandSceneArg o) { return (ArgandParticleRange){.min = xy_of(argand_scene_member(o, "min")), .max = xy_of(argand_scene_member(o, "max"))}; }

static ArgandResult view_options_of(ArgandSceneContext *c, const ArgandSceneArgs *a, ArgandParticleViewOptions *v)
{
    *v = argand_particle_view_options_default();
    const ArgandSceneArg e = argand_scene_get(a, "emitter"), p = argand_scene_get(a, "paint"), st = argand_scene_member(e, "stepping");
    ArgandParticleEmitterOptions *o = &v->emitter;
    memset(o, 0, sizeof *o);
    o->seed = (uint64_t)argand_scene_integer(argand_scene_member(e, "seed"));
    o->stream = (uint64_t)argand_scene_integer(argand_scene_member(e, "stream"));
    o->start_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(e, "startUs"));
    o->period_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(e, "periodUs"));
    o->emission_limit = (uint64_t)argand_scene_integer(argand_scene_member(e, "emissionLimit"));
    o->births_per_tick = (uint32_t)argand_scene_integer(argand_scene_member(e, "birthsPerTick"));
    o->capacity = (uint32_t)argand_scene_integer(argand_scene_member(e, "capacity"));
    o->max_births_per_tick = (uint32_t)argand_scene_integer(argand_scene_member(e, "maxBirthsPerTick"));
    o->max_capacity = (uint32_t)argand_scene_integer(argand_scene_member(e, "maxCapacity"));
    o->lifetime_min_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(e, "lifetimeMinUs"));
    o->lifetime_max_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(e, "lifetimeMaxUs"));
    o->origin = range_of(argand_scene_member(e, "origin"));
    o->velocity = range_of(argand_scene_member(e, "velocity"));
    o->acceleration = xy_of(argand_scene_member(e, "acceleration"));
    o->birth_color = argand_scene_color(argand_scene_member(e, "birthColor"));
    o->end_color = argand_scene_color(argand_scene_member(e, "endColor"));
    o->color_easing = (ArgandEasing)argand_scene_choice(argand_scene_member(e, "colorEasing"));
    ArgandResult r = ARGAND_RESULT_OK;
    o->random.unit = (double (*)(void *, uint64_t, uint64_t, uint64_t))function_of(c, argand_scene_member(e, "random"), &o->random.context, &r);
    if (r) return r;
    if (argand_scene_present(argand_scene_member(e, "program"))) {
        ArgandParticleProgram *program;
        r = argand_scene_context_keep(c, sizeof *program, (void **)&program);
        if (!r) r = provide(c, argand_scene_member(e, "program"), program);
        if (r) return r;
        o->program = program;
    }
    o->stepping = (ArgandParticleStepping){.rate = (uint32_t)argand_scene_integer(argand_scene_member(st, "rate")), .quantum = argand_scene_number(argand_scene_member(st, "quantum")),
                                           .limit = argand_scene_number(argand_scene_member(st, "limit")), .deposits = NULL};
    if (argand_scene_present(argand_scene_member(p, "glyph"))) v->paint.glyph = argand_scene_text(argand_scene_member(p, "glyph"));
    if (argand_scene_present(argand_scene_member(p, "width"))) v->paint.width = width_of(argand_scene_member(p, "width"));
    const ArgandSceneArg trail = argand_scene_member(p, "trail");
    v->paint.trail = (ArgandParticleTrailOptions){.spacing_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(trail, "spacingUs")),
                                                  .samples = (uint32_t)argand_scene_integer(argand_scene_member(trail, "samples")),
                                                  .max_samples = (uint32_t)argand_scene_integer(argand_scene_member(trail, "maxSamples"))};
    v->paint.trail_opacity = argand_scene_number(argand_scene_member(p, "trailOpacity"));
    v->paint.max_glyph_bytes = (uint32_t)argand_scene_integer(argand_scene_member(p, "maxGlyphBytes"));
    /* Each limit refused by name, where the document says it. */
    const uint32_t most_births = o->max_births_per_tick ? o->max_births_per_tick : ARGAND_PARTICLE_MAX_BATCH,
                   most_capacity = o->max_capacity ? o->max_capacity : ARGAND_PARTICLE_MAX_CAPACITY,
                   most_samples = v->paint.trail.max_samples ? v->paint.trail.max_samples : ARGAND_PARTICLE_MAX_TRAIL_SAMPLES,
                   most_glyph = v->paint.max_glyph_bytes ? v->paint.max_glyph_bytes : ARGAND_PARTICLE_MAX_GLYPH_BYTES;
    char past[120];
    if (o->births_per_tick > most_births) {
        snprintf(past, sizeof past, "%u births a tick: at most %u (maxBirthsPerTick)", o->births_per_tick, most_births);
        return argand_scene_context_fail(c, "emitter.birthsPerTick", past);
    }
    if (o->capacity > most_capacity) {
        snprintf(past, sizeof past, "A capacity of %u: at most %u (maxCapacity)", o->capacity, most_capacity);
        return argand_scene_context_fail(c, "emitter.capacity", past);
    }
    if (v->paint.trail.samples > most_samples) {
        snprintf(past, sizeof past, "%u trail samples: at most %u (maxSamples)", v->paint.trail.samples, most_samples);
        return argand_scene_context_fail(c, "paint.trail.samples", past);
    }
    if (v->paint.glyph.count > most_glyph) {
        snprintf(past, sizeof past, "%zu bytes in a glyph: at most %u (maxGlyphBytes)", v->paint.glyph.count, most_glyph);
        return argand_scene_context_fail(c, "paint.glyph", past);
    }
    v->preferred = cells_of(argand_scene_get(a, "preferred"));
    v->frame_interval_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "frameIntervalUs"));
    return ARGAND_RESULT_OK;
}

static ArgandResult op_particle_view(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandParticleViewOptions o;
    ArgandResult r = view_options_of(c, a, &o);
    if (r) return r;
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_particle_view_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return place(c, argand_particle_view_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

static ArgandResult op_particle_effect(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandParticleEffectOptions o;
    memset(&o, 0, sizeof o);
    ArgandResult r = view_options_of(c, a, &o.view);
    if (r) return r;
    const ArgandSceneArg m = argand_scene_get(a, "motion");
    o.motion = (ArgandParticleEffectMotion){.radial = argand_scene_bool(argand_scene_member(m, "radial")), .direction_turns = argand_scene_number(argand_scene_member(m, "directionTurns")),
                                            .sweep_turns = argand_scene_number(argand_scene_member(m, "sweepTurns")), .speed_min = argand_scene_number(argand_scene_member(m, "speedMin")),
                                            .speed_max = argand_scene_number(argand_scene_member(m, "speedMax")), .sway_amplitude = xy_of(argand_scene_member(m, "swayAmplitude")),
                                            .sway_period_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(m, "swayPeriodUs")),
                                            .glitter_period_us = (ArgandTimeUs)argand_scene_integer(argand_scene_member(m, "glitterPeriodUs")),
                                            .glitter_min_alpha = (uint8_t)argand_scene_integer(argand_scene_member(m, "glitterMinAlpha"))};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_particle_effect_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return place(c, argand_particle_effect_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

/* ---- panel meshes ---- */

/* The stock window transitions, in argand_window_transition_info order
 * (tests/consumer/window_transition.c checks the two agree). */
#define WINDOW_TRANSITIONS \
    "glass-dissolve elastic-pop lamp-genie scroll-up scroll-down rail-left rail-right rail-top rail-bottom " \
    "center-aperture northwest-aperture northeast-aperture southwest-aperture southeast-aperture circular-iris " \
    "shard-burst concertina portal-fold orbital-bloom venetian ribbon-unfurl silk-dissolve center-bloom " \
    "northwest-bloom northeast-bloom southwest-bloom southeast-bloom circle-bloom reel-up reel-down pocket-left " \
    "pocket-right pocket-top pocket-bottom spring-pop ribbon-genie fragment-scatter accordion-fold origami " \
    "vortex-fold ribbon-unspool petal-bloom gravity-well"
static const ArgandSceneField world_xyz[] = {
    FLD("x", ARGAND_SCENE_NUMBER, B, -1e9, 1e9, NULL, NULL, NULL), FLD("y", ARGAND_SCENE_NUMBER, B, -1e9, 1e9, NULL, NULL, NULL),
    FLD("z", ARGAND_SCENE_NUMBER, B, -1e9, 1e9, NULL, NULL, NULL),
};
static const ArgandSceneField window_camera_fields[] = {
    TUP("position", world_xyz, 0, 0, 0, "World units; absent is (0, 0, 40)."),
    FLD("yaw", ARGAND_SCENE_NUMBER, B, -1e9, 1e9, NULL, NULL, "Degrees."), FLD("pitch", ARGAND_SCENE_NUMBER, B, -1e9, 1e9, NULL, NULL, NULL),
    FLD("roll", ARGAND_SCENE_NUMBER, B, -1e9, 1e9, NULL, NULL, NULL),
    FLD("fov", ARGAND_SCENE_NUMBER, B, 0, 179, NULL, "60", "Degrees; zero is the stock camera."),
    FLD("near", ARGAND_SCENE_NUMBER, B, 0, 1e9, NULL, NULL, "Absent or zero: 0.1."), FLD("far", ARGAND_SCENE_NUMBER, B, 0, 1e12, NULL, NULL, "Absent or zero: 1000."),
    FLD("projection", ARGAND_SCENE_CHOICE, 0, 0, 0, "vertical horizontal", NULL, "ArgandWindowProjection: the field of view across the height or the width."),
    FLD("exact", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "horizontal: argand_sin, argand_cos and argand_tan instead of the series."),
    OBJ("screen", size_fields, "The screen it projects onto, view-local; absent is the viewport's size."),
};
/* ArgandWindowTransitionOptions of a NATIVE or SOURCE transition, and its clock. */
static const ArgandSceneField window_transition_fields[] = {
    FLD("seed", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, "2030", NULL),
    FLD("geometry", ARGAND_SCENE_CHOICE, 0, 0, 0, "native source", NULL, "ArgandWindowGeometry: the family of formulas and the mesh."),
    FLD("phase", ARGAND_SCENE_CHOICE, 0, 0, 0, "enter exit", NULL, NULL),
    FLD("durationUs", ARGAND_SCENE_INTEGER, B, 1, 60000000, NULL, "1000000", "The element's clock (microseconds) runs the transition over this long, smoothstep eased."),
    FLD("repeatUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "The clock starts over this often; absent or zero never."),
    FLD("visibility", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "Holds the window at this visibility instead of the clock."),
    FLD("shape", ARGAND_SCENE_CHOICE, 0, 0, 0, "rectangle rounded ellipse hexagon diamond capsule ticket squircle petal wave", NULL, NULL),
    FLD("width", ARGAND_SCENE_NUMBER, B, 0, 2147483647.0, NULL, NULL, "World units; absent or zero: 30."),
    FLD("height", ARGAND_SCENE_NUMBER, B, 0, 2147483647.0, NULL, NULL, "World units; absent or zero: 14."),
    FLD("overshoot", ARGAND_SCENE_NUMBER, B, 0, 3, NULL, NULL, "Absent: 0.18."), FLD("bend", ARGAND_SCENE_NUMBER, B, -100, 100, NULL, NULL, "Absent: 9."),
    FLD("scatter", ARGAND_SCENE_NUMBER, B, 0, 500, NULL, NULL, "Absent: 32."),
    FLD("anchorX", ARGAND_SCENE_NUMBER, B, -10, 10, NULL, NULL, "Absent: 0.5."), FLD("anchorY", ARGAND_SCENE_NUMBER, B, -10, 10, NULL, NULL, "Absent: 1.15."),
    FLD("folds", ARGAND_SCENE_INTEGER, B, 0, 64, NULL, NULL, "Absent or zero: 6."), FLD("alpha", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "Absent: 0.8."),
    TUP("position", world_xyz, 0, 0, 0, "The window's centre in world units."),
    FLD("yaw", ARGAND_SCENE_NUMBER, B, -1e9, 1e9, NULL, NULL, "Degrees."), FLD("pitch", ARGAND_SCENE_NUMBER, B, -1e9, 1e9, NULL, NULL, NULL),
    FLD("roll", ARGAND_SCENE_NUMBER, B, -1e9, 1e9, NULL, NULL, NULL),
    OBJ("camera", window_camera_fields, "Absent is the stock camera."),
};
static const ArgandSceneField panel_mesh_item_fields[] = {
    {.name = "source", .type = ARGAND_SCENE_RESOURCE, .flags = ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = "frame", .fallback = NULL, .help = "The texture frame.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    OBJ("region", cell_rect_fields, "Source crop."), OBJ("viewport", cell_rect_fields, "View-local clip."),
    FLD("columns", ARGAND_SCENE_INTEGER, B, 1, 4096, NULL, "1", NULL), FLD("rows", ARGAND_SCENE_INTEGER, B, 1, 4096, NULL, "1", NULL),
    FLD("seam", ARGAND_SCENE_NUMBER, B, 0, 0.5, NULL, NULL, NULL),
    CBK("formula", "panel-mesh", 0, "Provider of place, shade and their contexts; give a formula or a transition."),
    {.name = "transition", .type = ARGAND_SCENE_CHOICE, .flags = ARGAND_SCENE_NULLABLE, .minimum = 0, .maximum = 0, .choices = WINDOW_TRANSITIONS,
     .fallback = NULL, .help = "A stock window transition (<argand/window_transition.h>) in place of formula: its place and blend, and its own grid "
                                     "(columns, rows and seam are the formula's).",
     .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    OBJ("transitionOptions", window_transition_fields, "The transition's parameters, pose, camera and clock."),
    FLD("owner", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, NULL),
};
static const ArgandSceneField panel_mesh_fields[] = {
    LST("meshes", panel_mesh_item_fields, 0, 256, "Drawn in order."), FLD("depth", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Share one depth buffer."),
    FLD("depthTolerance", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, NULL),
    FLD("repaintUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, NULL), OBJ("preferred", size_fields, NULL),
    FLD("clock", ARGAND_SCENE_NUMBER, 0, 0, 0, NULL, NULL, "Any value; an expression of time realizes the element at every settle."),
};

static ArgandVec3 world_of(ArgandSceneArg t)
{
    return (ArgandVec3){argand_scene_number(argand_scene_item(t, 0)), argand_scene_number(argand_scene_item(t, 1)), argand_scene_number(argand_scene_item(t, 2))};
}

/* The mesh of the stock window transition an item names, built in memory
 * kept for this realization, at the visibility of the element's clock. */
static ArgandResult transition_mesh(ArgandSceneContext *c, const ArgandSceneArgs *a, ArgandSceneArg m, ArgandPanelMesh *mesh)
{
    const ArgandSceneArg t = argand_scene_member(m, "transitionOptions"), cam = argand_scene_member(t, "camera");
    if (argand_scene_present(argand_scene_member(m, "formula")))
        return argand_scene_context_fail(c, "meshes", "A transition is the whole formula: give formula or transition, not both");
    ArgandWindowTransitionOptions o;
    memset(&o, 0, sizeof o);
#define SET_NUMBER(field, bit, member) \
    if (argand_scene_present(argand_scene_member(t, field))) { o.member = argand_scene_number(argand_scene_member(t, field)); o.set |= bit; }
    SET_NUMBER("overshoot", ARGAND_WINDOW_TRANSITION_SET_OVERSHOOT, overshoot)
    SET_NUMBER("bend", ARGAND_WINDOW_TRANSITION_SET_BEND, bend)
    SET_NUMBER("scatter", ARGAND_WINDOW_TRANSITION_SET_SCATTER, scatter)
    SET_NUMBER("anchorX", ARGAND_WINDOW_TRANSITION_SET_ANCHOR_X, anchor_x)
    SET_NUMBER("anchorY", ARGAND_WINDOW_TRANSITION_SET_ANCHOR_Y, anchor_y)
    SET_NUMBER("alpha", ARGAND_WINDOW_TRANSITION_SET_ALPHA, alpha)
#undef SET_NUMBER
    o.geometry = (ArgandWindowGeometry)argand_scene_choice(argand_scene_member(t, "geometry"));
    o.shape = (ArgandShape)argand_scene_choice(argand_scene_member(t, "shape"));
    o.width = argand_scene_number(argand_scene_member(t, "width"));
    o.height = argand_scene_number(argand_scene_member(t, "height"));
    o.folds = (uint32_t)argand_scene_integer(argand_scene_member(t, "folds"));
    o.position = world_of(argand_scene_member(t, "position"));
    o.yaw = argand_scene_number(argand_scene_member(t, "yaw"));
    o.pitch = argand_scene_number(argand_scene_member(t, "pitch"));
    o.roll = argand_scene_number(argand_scene_member(t, "roll"));
    if (argand_scene_present(cam)) {
        const ArgandSceneArg at = argand_scene_member(cam, "position");
        o.camera = (ArgandWindowCamera){.position = argand_scene_present(at) ? world_of(at) : (ArgandVec3){0, 0, 40},
                                        .yaw = argand_scene_number(argand_scene_member(cam, "yaw")), .pitch = argand_scene_number(argand_scene_member(cam, "pitch")),
                                        .roll = argand_scene_number(argand_scene_member(cam, "roll")), .fov_degrees = argand_scene_number(argand_scene_member(cam, "fov")),
                                    /* fov's fallback is 60, so only an explicit zero selects the stock camera. */
                                        .near_plane = argand_scene_number(argand_scene_member(cam, "near")), .far_plane = argand_scene_number(argand_scene_member(cam, "far")),
                                        .projection = (ArgandWindowProjection)argand_scene_choice(argand_scene_member(cam, "projection")),
                                        .exact = argand_scene_bool(argand_scene_member(cam, "exact")), .screen = cells_of(argand_scene_member(cam, "screen"))};
    }
    double visibility;
    if (argand_scene_present(argand_scene_member(t, "visibility"))) visibility = argand_scene_number(argand_scene_member(t, "visibility"));
    else {
        /* An absent transitionOptions has no fallbacks to read: the stock second. */
        const double duration = argand_scene_present(t) ? (double)argand_scene_integer(argand_scene_member(t, "durationUs")) : 1000000;
        const double repeat = (double)argand_scene_integer(argand_scene_member(t, "repeatUs"));
        double clock = argand_scene_number(argand_scene_get(a, "clock"));
        if (repeat > 0 && clock == clock) clock -= floor(clock / repeat) * repeat;
        const double ratio = clock / duration;
        const double p = !(ratio > 0) ? 0 : ratio > 1 ? 1 : ratio, eased = p * p * (3 - 2 * p);
        visibility = argand_scene_choice(argand_scene_member(t, "phase")) == 1 ? 1 - eased : eased;
    }
    ArgandWindowTransitionInfo info;
    if (argand_window_transition_info(argand_scene_choice(argand_scene_member(m, "transition")), &info))
        return argand_scene_context_fail(c, "meshes", "Unknown window transition");
    void *memory;
    ArgandResult r = argand_scene_context_keep(c, argand_window_transition_size_(&o), &memory);
    if (r) return r;
    const uint32_t seed = argand_scene_present(t) ? (uint32_t)argand_scene_integer(argand_scene_member(t, "seed")) : 2030;
    r = argand_window_transition_init_(memory, info.name, seed, &o);
    if (r) return argand_scene_context_fail(c, "meshes", r == ARGAND_RESULT_OUT_OF_RANGE ? "Window transition option out of range" : "Invalid window transition");
    return argand_window_transition_mesh(memory, visibility, mesh->source, mesh->region, mesh->viewport, mesh);
}

static ArgandResult op_panel_mesh(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg list = argand_scene_get(a, "meshes");
    const size_t n = argand_scene_items(list);
    ArgandPanelMesh *meshes = NULL;
    ArgandResult r = n ? argand_scene_context_keep(c, n * sizeof *meshes, (void **)&meshes) : ARGAND_RESULT_OK;
    for (size_t i = 0; !r && i < n; i++) {
        const ArgandSceneArg m = argand_scene_item(list, i);
        void *frame;
        if ((r = argand_scene_context_resource(c, argand_scene_member(m, "source"), &frame, NULL))) break;
        meshes[i] = (ArgandPanelMesh){.source = frame, .region = cell_rect_of(argand_scene_member(m, "region")), .viewport = cell_rect_of(argand_scene_member(m, "viewport")),
                                      .columns = (uint32_t)argand_scene_integer(argand_scene_member(m, "columns")), .rows = (uint32_t)argand_scene_integer(argand_scene_member(m, "rows")),
                                      .seam = argand_scene_number(argand_scene_member(m, "seam")), .place = NULL, .place_context = NULL, .shade = NULL, .shade_context = NULL,
                                      .owner = (ArgandOwnerToken)argand_scene_integer(argand_scene_member(m, "owner"))};
        const ArgandOwnerToken owner = meshes[i].owner;
        if (argand_scene_present(argand_scene_member(m, "transition"))) {
            if ((r = transition_mesh(c, a, m, &meshes[i]))) break;
            meshes[i].owner = owner;
        } else if (!argand_scene_present(argand_scene_member(m, "formula"))) {
            r = argand_scene_context_fail(c, "meshes", "A mesh needs a formula or a transition");
        } else {
            if (argand_scene_present(argand_scene_member(m, "transitionOptions")))
                r = argand_scene_context_fail(c, "meshes", "transitionOptions requires transition");
            else r = provide(c, argand_scene_member(m, "formula"), &meshes[i]);
        }
    }
    if (r) return r;
    const ArgandMeshViewOptions o = {.meshes = meshes, .count = n, .depth = argand_scene_bool(argand_scene_get(a, "depth")), .depth_tolerance = argand_scene_number(argand_scene_get(a, "depthTolerance")),
                                     .repaint_us = (ArgandTimeUs)argand_scene_integer(argand_scene_get(a, "repaintUs")), .preferred = cells_of(argand_scene_get(a, "preferred"))};
    const ArgandNodeId node = argand_scene_context_node(c);
    if (node.tree) return argand_mesh_view_set(argand_scene_context_tree(c), node, &o);
    ArgandNodeId out;
    return place(c, argand_mesh_view_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount_of(c, a, false), &o, &out), &out);
}

#define EL(name_, help_, fields_, apply_, realizes_) \
    {.name = name_, .help = help_, .kind = ARGAND_SCENE_OP_ELEMENT, .fields = fields_, .field_count = COUNT(fields_), .check = NULL, .apply = apply_, .user = NULL, .flags = 0, .realizes = realizes_, .save = NULL, .load = NULL, .collect = NULL}

/* ---- the widget looks (<argand/widget_look.h>) as stock callbacks ----
 * Each takes its record's members as params; absent ones are the stock's. */

static bool look_number(const ArgandJson *params, uint32_t at, const char *name, double *out)
{
    const uint32_t t = params ? argand_json_field(params, at, name) : ARGAND_JSON_NONE;
    if (t == ARGAND_JSON_NONE) return false;
    if (argand_json_token(params, t)->type != ARGAND_JSON_NUMBER) { *out = NAN; return true; }
    *out = argand_json_token(params, t)->number;
    return true;
}

/* A colour param: 0xRRGGBB as a number, or "#rrggbb" as every other scene colour is written. */
static bool look_color(const ArgandJson *params, uint32_t at, const char *name, ArgandRgba *out)
{
    const uint32_t t = params ? argand_json_field(params, at, name) : ARGAND_JSON_NONE;
    if (t != ARGAND_JSON_NONE && argand_json_token(params, t)->type == ARGAND_JSON_STRING) {
        char text[16];
        size_t length = 0;
        if (argand_json_string(params, t, text, sizeof text, &length) || length != 7 || text[0] != '#') return false;
        uint32_t c = 0;
        for (int k = 1; k < 7; ++k) {
            const char d = text[k];
            const int v = d >= '0' && d <= '9' ? d - '0' : d >= 'a' && d <= 'f' ? d - 'a' + 10 : d >= 'A' && d <= 'F' ? d - 'A' + 10 : -1;
            if (v < 0) return false;
            c = c << 4 | (uint32_t)v;
        }
        *out = (ArgandRgba){(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, 255};
        return true;
    }
    double v;
    if (!look_number(params, at, name, &v)) return true;
    if (!(v >= 0 && v <= 16777215) || v != (double)(uint32_t)v) return false;
    const uint32_t c = (uint32_t)v;
    *out = (ArgandRgba){(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, 255};
    return true;
}

/* An integer param within lo..hi, or false. */
static bool look_integer(const ArgandJson *params, uint32_t at, const char *name, double lo, double hi, double *out)
{
    double v;
    if (!look_number(params, at, name, &v)) return true;
    if (!(v >= lo && v <= hi) || v != (double)(int64_t)v) return false;
    *out = v;
    return true;
}

static void *look_copy(const void *record, size_t bytes)
{
    void *copy = malloc(bytes);
    if (copy) memcpy(copy, record, bytes);
    return copy;
}

static void look_release(void *user, void *instance)
{
    (void)user;
    free(instance);
}

static ArgandResult make_rule_hue(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    ArgandRuleHue h = argand_rule_hue_stock();
    double step = h.column_step, period = (double)h.step_us;
    bool ok = look_integer(params, at, "columnStep", -3600, 3600, &step) && look_integer(params, at, "stepUs", 1, 3600000000.0, &period);
    if (ok && look_number(params, at, "lightness", &h.lightness)) ok = h.lightness >= 0 && h.lightness <= 1;
    if (ok && look_number(params, at, "chroma", &h.chroma)) ok = h.chroma >= 0 && h.chroma <= .4;
    if (!ok) return ARGAND_RESULT_INVALID_ARGUMENT;
    h.column_step = (int32_t)step;
    h.step_us = (ArgandTimeUs)period;
    return (*instance = look_copy(&h, sizeof h)) ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static ArgandResult make_segment_hue(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    ArgandSegmentHue h = argand_segment_hue_stock();
    double segment = h.segment_step, slot = h.slot_step, period = (double)h.step_us;
    bool ok = look_integer(params, at, "segmentStep", -3600, 3600, &segment) && look_integer(params, at, "slotStep", -3600, 3600, &slot) &&
              look_integer(params, at, "stepUs", 1, 3600000000.0, &period);
    if (ok && look_number(params, at, "lightness", &h.lightness)) ok = h.lightness >= 0 && h.lightness <= 1;
    if (ok && look_number(params, at, "chroma", &h.chroma)) ok = h.chroma >= 0 && h.chroma <= .4;
    if (!ok) return ARGAND_RESULT_INVALID_ARGUMENT;
    h.segment_step = (int32_t)segment;
    h.slot_step = (int32_t)slot;
    h.step_us = (ArgandTimeUs)period;
    return (*instance = look_copy(&h, sizeof h)) ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static ArgandResult make_bar_ink(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    ArgandBarInk k = argand_bar_ink_stock();
    bool ok = look_color(params, at, "ink", &k.ink) && look_color(params, at, "toward", &k.toward);
    if (ok && look_number(params, at, "share", &k.share)) ok = k.share >= 0 && k.share <= 1;
    if (!ok) return ARGAND_RESULT_INVALID_ARGUMENT;
    return (*instance = look_copy(&k, sizeof k)) ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static ArgandResult make_pulse_fill(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    ArgandPulseFill f = argand_pulse_fill_stock();
    double period = (double)f.period_us;
    bool ok = look_color(params, at, "color", &f.color) && look_integer(params, at, "periodUs", 1, 3600000000.0, &period);
    if (ok && look_number(params, at, "base", &f.base)) ok = f.base >= 0 && f.base <= 1;
    if (ok && look_number(params, at, "amplitude", &f.amplitude)) ok = f.amplitude >= 0 && f.amplitude <= 1;
    if (ok && look_number(params, at, "scale", &f.scale)) ok = f.scale >= 0 && f.scale <= 1;
    if (!ok || f.base + f.amplitude > 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    f.period_us = (ArgandTimeUs)period;
    return (*instance = look_copy(&f, sizeof f)) ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static ArgandResult register_widget_looks(ArgandScene *scene)
{
    /* make builds every realization's record, stock members included, so
     * the registered callbacks carry no record of their own. */
    const ArgandSceneCallback looks[] = {
        {.name = "rule-hue", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = argand_rule_hue_hook(NULL), .make = make_rule_hue,
         .release = look_release,
         .help = "argand_rule_hue_glyph: an OKLCH hue travelling along the node and with time; params lightness (0.70), chroma (0.065), "
                 "columnStep (7 degrees a column), stepUs (a degree every 20000)."},
        {.name = "segment-hue", .kind = ARGAND_SCENE_CALLBACK_DIGITS_INK, .ink = argand_segment_hue_ink(NULL), .make = make_segment_hue,
         .release = look_release,
         .help = "argand_segment_hue_color: an OKLCH hue per digit segment and slot, turning with time; params lightness (0.78), "
                 "chroma (0.11), segmentStep (47), slotStep (90), stepUs (20000)."},
        {.name = "bar-ink", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))argand_bar_ink_color, .user = NULL,
         .signature = "plot-ink", .make = make_bar_ink, .release = look_release,
         .help = "argand_bar_ink_color: a bar brightens with its level as drawn; params ink (0x71c2bc or \"#71c2bc\"), toward (0xe3e1cb), share (0.3)."},
        {.name = "pulse-fill", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = argand_pulse_fill_hook(NULL), .make = make_pulse_fill,
         .release = look_release,
         .help = "argand_pulse_fill_paint: a fill breathing over the node; params color (0x71c2bc), base (0.2), amplitude (0.15), "
                 "scale (1), periodUs (1000000)."},
    };
    for (size_t i = 0; i < COUNT(looks); i++) {
        const ArgandResult r = scene_register_stock_callback(scene, &looks[i]);
        if (r) return r;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult scene_register_views(ArgandScene *scene)
{
    const ArgandSceneOp ops[] = {
        {.name = "text-effect", .help = "Text through a text effect: every ArgandTextEffect option as data, the transform and schedule as a formula, "
                                        "or one of the stock transitions by name.",
         .kind = ARGAND_SCENE_OP_ELEMENT, .fields = text_effect_fields, .field_count = COUNT(text_effect_fields), .check = NULL,
         .apply = op_text_effect, .user = NULL, .flags = 0,
         .realizes = "argand_text_effect_view_mount argand_text_effect_view_set argand_text_transition_effect", .save = NULL, .load = NULL, .collect = NULL},
        EL("mix-text", "Text mixed over what lies beneath, in encoded sRGB.", mix_text_fields, op_mix_text,
           "argand_mix_text_mount argand_mix_text_set"),
        EL("mix-frame", "A frame mixed over what lies beneath.", mix_frame_fields, op_mix_frame, "argand_mix_frame_mount argand_mix_frame_set"),
        EL("shade", "A shade rewriting a region from what lies beneath: glass, dims, sampled fields, stock window backgrounds, shaders.", shade_fields,
           op_shade, "argand_shade_view_mount argand_shade_view_set argand_window_background_shade argand_window_glass_shade argand_shader_create argand_shader_set argand_shader_shade"),
        EL("status-area", "Posted messages with their own motion and lifetime, mixed over the scene.", status_area_fields,
           op_status_area, "argand_status_area_mount argand_status_area_set argand_status_post argand_status_dismiss"),
        {.name = "prompt", .help = "A prompt over an editor the element owns, with modal editing as data and input-effect events.",
         .kind = ARGAND_SCENE_OP_ELEMENT, .fields = prompt_fields, .field_count = COUNT(prompt_fields), .check = NULL, .apply = op_prompt, .user = NULL, .flags = 0,
         .realizes = "argand_prompt_mount argand_prompt_set argand_prompt_draft argand_prompt_input_effects argand_modal_editor_create argand_prompt_surface_mount argand_prompt_surface_set argand_prompt_surface_row argand_prompt_material_stock", .save = save_prompt, .load = load_prompt,
         .collect = collect_prompt},
        EL("modal-stack", "A modal stack: children are the base content; modal-layer children are pushed layers.",
           modal_stack_fields, op_modal_stack, "argand_modal_stack_mount argand_modal_settle"),
        EL("modal-layer", "A layer pushed on its parent modal stack, holding its content.", modal_layer_fields, op_modal_layer,
           "argand_modal_push argand_modal_layer_set"),
        EL("popover", "A layer pushed on its parent modal stack beside the element it names, holding its content; it raises "
           "dismiss on Escape and on a press outside it.", popover_fields, op_popover, "argand_popover_push argand_popover_set"),
        EL("window-chrome", "Title-bar controls.", window_chrome_fields, op_window_chrome, "argand_window_chrome_mount argand_window_chrome_set"),
        EL("particle-view", "An analytic particle emitter drawn with a glyph.", particle_view_fields, op_particle_view,
           "argand_particle_view_mount argand_particle_view_set"),
        EL("particle-effect", "A particle view with radial motion, sway and glitter.", particle_effect_fields, op_particle_effect,
           "argand_particle_effect_mount argand_particle_effect_set"),
        EL("panel-mesh", "Panel meshes projected over the node: textured grids placed and shaded by formulas or stock window transitions.",
           panel_mesh_fields, op_panel_mesh, "argand_mesh_view_mount argand_mesh_view_set argand_paint_project_meshes argand_window_transition_mesh"),
    };
    for (size_t i = 0; i < COUNT(ops); i++) {
        const ArgandResult r = argand_scene_register(scene, &ops[i]);
        if (r) return r;
    }
    /* The stock breathing cursor, for a caret's style, and the widget looks. */
    const ArgandSceneCallback breathe = {.name = "caret-breathe", .kind = ARGAND_SCENE_CALLBACK_FUNCTION,
                                         .function = (void (*)(void))argand_caret_breathe, .signature = "caret-style",
                                         .help = "argand_caret_breathe: the tint breathes 0.25 +- 0.15 over 4.32 s, 0.4 held still."};
    ArgandResult r = scene_register_stock_callback(scene, &breathe);
    return r ? r : register_widget_looks(scene);
}
