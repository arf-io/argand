/* The scene's words for letters that leave their place (<argand/text_path.h>):
 * the members orderFrom, path, light, sparks and extras of a text's effect. */
#include "scene_fields.h"

#define US 86400000000.0
#define FAR 1000000.0
#define STRINGS(n, most, help_) {.name = n, .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = most, .property = 0}
#define COLORS(n, help_) {.name = n, .type = ARGAND_SCENE_COLOR, .flags = ARGAND_SCENE_LIST, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = help_, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 16, .property = 0}
#define PLACES "home box ring here other other-row"

const ArgandSceneField scene_text_point_fields[2] = {
    FLD("x", ARGAND_SCENE_NUMBER, B, -FAR, FAR, NULL, NULL, "Across: to the right is above zero."),
    FLD("y", ARGAND_SCENE_NUMBER, B, -FAR, FAR, NULL, NULL, "Down: further down is above zero."),
};
static const ArgandSceneField waypoint_fields[] = {
    FLD("across", ARGAND_SCENE_CHOICE, 0, 0, 0, PLACES, NULL,
        "home: the letter's own column; box: share of the way from the text's middle to its edge; ring: on a circle around the middle; "
        "here: where the leg begins, moved by share of the way home; other: another letter's; other-row: home."),
    FLD("down", ARGAND_SCENE_CHOICE, 0, 0, 0, PLACES, NULL, "The same for the row; other-row: another line's, the same for the whole line."),
    OBJ("share", scene_text_point_fields, "For box, -1 is left or top, 0 the middle and 1 right or bottom, and more goes past it; for here, 0 stays and 1 is home."),
    OBJ("offset", scene_text_point_fields, "Cells added."),
    OBJ("scatter", scene_text_point_fields, "Cells at most to either side, by chance: one chance for each of the path's groups."),
    OBJ("stray", scene_text_point_fields, "The same with a chance for each letter."),
    FLD("radius", ARGAND_SCENE_NUMBER, B, 0, FAR, NULL, NULL, "ring: in rows; zero is around the whole text."),
    FLD("angle", ARGAND_SCENE_NUMBER, B, -FAR, FAR, NULL, NULL, "ring: degrees clockwise from the right of the middle."),
    FLD("angleScatter", ARGAND_SCENE_NUMBER, B, -FAR, FAR, NULL, NULL, "ring: degrees at most to either side, by chance."),
};
static const ArgandSceneField leg_fields[] = {
    LST("points", waypoint_fields, 0, 16, "Where the leg leads. The letter's own cell always comes after the last leg's."),
    FLD("way", ARGAND_SCENE_CHOICE, 0, 0, 0, "straight curved around", NULL, "From point to point, one bow through all of them, or around the text's middle."),
    FLD("turns", ARGAND_SCENE_INTEGER, B, -FAR, FAR, NULL, NULL, "around: whole turns more; below zero against the clock."),
    FLD("turnsStep", ARGAND_SCENE_INTEGER, B, -FAR, FAR, NULL, NULL, "around: turns added for each ring further out."),
    FLD("counter", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "around: every second ring turns the other way."),
    FLD("waitUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "Before it sets out."),
    FLD("durationUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "Time on the way; zero: speed says it."),
    FLD("speed", ARGAND_SCENE_NUMBER, B, 0, FAR, NULL, NULL, "Columns a second; a row counts as two."),
    FLD("easing", ARGAND_SCENE_CHOICE, 0, 0, 0, EASINGS, NULL, "How the letter speeds up and slows down on the leg."),
    FLD("repeat", ARGAND_SCENE_INTEGER, B, 0, 64, NULL, NULL, "How often, each time with new chances; zero is once."),
    STRINGS("glyphs", 256, "What stands in for the letter where it is as wide: spread over the way, or by glyphUs. An empty one is the letter itself."),
    FLD("glyphUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "The step in which the glyphs follow one another, again and again."),
    COLORS("colors", "Laid over the letter's own color, alpha saying how much of it they hide: over the way, or by colorUs."),
    FLD("colorUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "The step in which the colors follow one another, again and again."),
    FLD("dim", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "How much of its strength the letter has lost at the end of the leg."),
};
const ArgandSceneField scene_text_path_fields[6] = {
    OBJ("start", waypoint_fields, "Where the letters set out; absent: their own cells."),
    LST("legs", leg_fields, 0, 16, "Without one nothing moves."),
    FLD("group", ARGAND_SCENE_CHOICE, 0, 0, 0, "letter word row column all", NULL, "Who shares one chance of a point's scatter."),
    FLD("rings", ARGAND_SCENE_INTEGER, B, 0, 64, NULL, NULL, "How many circles the letters are dealt to, side by side, further ones holding more."),
    FLD("shown", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "The letters stand at the start before they set out."),
    FLD("fade", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "The share of the way on which a letter appears; zero: at once."),
};
const ArgandSceneField scene_text_light_fields[10] = {
    FLD("count", ARGAND_SCENE_INTEGER, B, 0, 16, NULL, NULL, "Lights that wander over the text and show what they fall on."),
    FLD("radius", ARGAND_SCENE_NUMBER, B, 0, FAR, NULL, NULL, "In columns; zero: 8."),
    FLD("soft", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "The share of the radius on which a light fades."),
    FLD("rest", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "How strong the letters are where no light falls."),
    FLD("color", ARGAND_SCENE_COLOR, 0, 0, 0, NULL, NULL, "Laid over the lit letters, alpha saying how much."),
    FLD("wanderUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "From one turning point to the next; zero: 0.9 s."),
    FLD("durationUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "How long they wander; zero: until every letter has arrived."),
    FLD("openUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "How long they then take to open until all is lit; zero: at once."),
    FLD("flashEveryUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "One flash that lights everything falls in each stretch of this length; zero: none."),
    FLD("flashUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "How long a flash lasts, fading; zero: 0.12 s."),
};
const ArgandSceneField scene_text_sparks_fields[8] = {
    FLD("count", ARGAND_SCENE_INTEGER, B, 0, 16, NULL, NULL, "Thrown where a letter arrives; zero: none."),
    FLD("every", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "Only at every so manyth letter; zero: at all."),
    FLD("lifeUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "Zero: 0.4 s."),
    FLD("speed", ARGAND_SCENE_NUMBER, B, 0, FAR, NULL, NULL, "Columns a second; zero: 12."),
    FLD("spread", ARGAND_SCENE_NUMBER, B, -FAR, FAR, NULL, NULL, "The fan they fly up in, in degrees; zero: 160."),
    FLD("gravity", ARGAND_SCENE_NUMBER, B, -FAR, FAR, NULL, NULL, "Rows a second faster downwards each second."),
    STRINGS("glyphs", 256, "One column wide, over a spark's life; absent: a middle dot."),
    COLORS("colors", "Over a spark's life, laid over the letter's color."),
};
const ArgandSceneField scene_text_extra_fields[11] = {
    STRINGS("glyphs", 256, "One column wide, over the way, by glyphUs, or from copy to copy; at least one."),
    FLD("glyphUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "The step in which the glyphs follow one another."),
    FLD("count", ARGAND_SCENE_INTEGER, B, 0, 1024, NULL, NULL, "Copies; zero is one."),
    FLD("writes", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "They stand on the letter that set out last, each copy one letter behind, until all have arrived; absent: they go their path."),
    OBJ("path", scene_text_path_fields, "Their way to a cell of the text found by chance, where they are gone."),
    FLD("startUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "When the first sets out."),
    FLD("stepUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "From one copy to the next."),
    FLD("jitterUs", ARGAND_SCENE_INTEGER, B, 0, US, NULL, NULL, "Later by chance, at most so much."),
    OBJ("offset", scene_text_point_fields, "writes: cells from the letter."),
    COLORS("colors", "Over the way, or from copy to copy, laid over the text's color."),
    FLD("dim", ARGAND_SCENE_NUMBER, B, 0, 1, NULL, NULL, "How much of its strength it has lost at the end of the way, or at the last copy."),
};

static double number(ArgandSceneArg o, const char *name) { return argand_scene_number(argand_scene_member(o, name)); }
static ArgandTimeUs time_of(ArgandSceneArg o, const char *name) { return (ArgandTimeUs)argand_scene_integer(argand_scene_member(o, name)); }
static uint32_t whole(ArgandSceneArg o, const char *name) { return (uint32_t)argand_scene_integer(argand_scene_member(o, name)); }

ArgandPoint scene_text_point_of(ArgandSceneArg o) { return (ArgandPoint){number(o, "x"), number(o, "y")}; }

static ArgandTextWaypoint waypoint_of(ArgandSceneArg o)
{
    return (ArgandTextWaypoint){
        .across = (ArgandTextPlace)argand_scene_choice(argand_scene_member(o, "across")), .down = (ArgandTextPlace)argand_scene_choice(argand_scene_member(o, "down")),
        .share = scene_text_point_of(argand_scene_member(o, "share")), .offset = scene_text_point_of(argand_scene_member(o, "offset")),
        .scatter = scene_text_point_of(argand_scene_member(o, "scatter")), .stray = scene_text_point_of(argand_scene_member(o, "stray")),
        .radius = number(o, "radius"), .angle_degrees = number(o, "angle"), .angle_scatter_degrees = number(o, "angleScatter")};
}

/* Lists live in memory kept for this realization; an empty one is none. */
static void *kept(ArgandSceneContext *c, size_t count, size_t size, ArgandResult *status)
{
    void *memory = NULL;
    if (*status || !count) return NULL;
    *status = argand_scene_context_keep(c, count * size, &memory);
    return *status ? NULL : memory;
}

static const ArgandByteView *strings(ArgandSceneContext *c, ArgandSceneArg list, size_t *count, ArgandResult *status)
{
    ArgandByteView *out = kept(c, argand_scene_items(list), sizeof *out, status);
    *count = out ? argand_scene_items(list) : 0;
    for (size_t i = 0; i < *count; ++i) out[i] = argand_scene_text(argand_scene_item(list, i));
    return out;
}

static const ArgandRgba *colors(ArgandSceneContext *c, ArgandSceneArg list, size_t *count, ArgandResult *status)
{
    ArgandRgba *out = kept(c, argand_scene_items(list), sizeof *out, status);
    *count = out ? argand_scene_items(list) : 0;
    for (size_t i = 0; i < *count; ++i) out[i] = argand_scene_color(argand_scene_item(list, i));
    return out;
}

ArgandTextPath scene_text_path_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandResult *status)
{
    const ArgandSceneArg list = argand_scene_member(o, "legs");
    ArgandTextLeg *legs = kept(c, argand_scene_items(list), sizeof *legs, status);
    ArgandTextPath path = {.start = waypoint_of(argand_scene_member(o, "start")), .legs = legs, .count = legs ? argand_scene_items(list) : 0,
                           .group = (ArgandTextGroup)argand_scene_choice(argand_scene_member(o, "group")), .rings = whole(o, "rings"),
                           .shown = argand_scene_bool(argand_scene_member(o, "shown")), .fade = number(o, "fade")};
    for (size_t i = 0; i < path.count; ++i) {
        const ArgandSceneArg l = argand_scene_item(list, i), points = argand_scene_member(l, "points");
        ArgandTextWaypoint *at = kept(c, argand_scene_items(points), sizeof *at, status);
        legs[i] = (ArgandTextLeg){
            .points = at, .count = at ? argand_scene_items(points) : 0, .way = (ArgandTextWay)argand_scene_choice(argand_scene_member(l, "way")),
            .turns = (int32_t)argand_scene_integer(argand_scene_member(l, "turns")), .turns_step = (int32_t)argand_scene_integer(argand_scene_member(l, "turnsStep")),
            .counter = argand_scene_bool(argand_scene_member(l, "counter")), .wait_us = time_of(l, "waitUs"), .duration_us = time_of(l, "durationUs"),
            .speed = number(l, "speed"), .easing = (ArgandEasing)argand_scene_choice(argand_scene_member(l, "easing")), .repeat = whole(l, "repeat"),
            .glyph_us = time_of(l, "glyphUs"), .color_us = time_of(l, "colorUs"), .dim = number(l, "dim")};
        for (size_t k = 0; k < legs[i].count; ++k) at[k] = waypoint_of(argand_scene_item(points, k));
        legs[i].glyphs = strings(c, argand_scene_member(l, "glyphs"), &legs[i].glyph_count, status);
        legs[i].colors = colors(c, argand_scene_member(l, "colors"), &legs[i].color_count, status);
    }
    return path;
}

ArgandTextLight scene_text_light_of(ArgandSceneArg o)
{
    return (ArgandTextLight){.count = whole(o, "count"), .radius = number(o, "radius"), .soft = number(o, "soft"), .rest = number(o, "rest"),
                             .color = argand_scene_color(argand_scene_member(o, "color")), .wander_us = time_of(o, "wanderUs"),
                             .duration_us = time_of(o, "durationUs"), .open_us = time_of(o, "openUs"),
                             .flash_every_us = time_of(o, "flashEveryUs"), .flash_us = time_of(o, "flashUs")};
}

ArgandTextSparks scene_text_sparks_of(ArgandSceneContext *c, ArgandSceneArg o, ArgandResult *status)
{
    ArgandTextSparks sparks = {.count = whole(o, "count"), .every = whole(o, "every"), .life_us = time_of(o, "lifeUs"), .speed = number(o, "speed"),
                               .spread_degrees = number(o, "spread"), .gravity = number(o, "gravity")};
    sparks.glyphs = strings(c, argand_scene_member(o, "glyphs"), &sparks.glyph_count, status);
    sparks.colors = colors(c, argand_scene_member(o, "colors"), &sparks.color_count, status);
    return sparks;
}

const ArgandTextExtra *scene_text_extras_of(ArgandSceneContext *c, ArgandSceneArg list, size_t *count, ArgandResult *status)
{
    ArgandTextExtra *out = kept(c, argand_scene_items(list), sizeof *out, status);
    *count = out ? argand_scene_items(list) : 0;
    for (size_t i = 0; i < *count; ++i) {
        const ArgandSceneArg o = argand_scene_item(list, i);
        out[i] = (ArgandTextExtra){.glyph_us = time_of(o, "glyphUs"), .count = whole(o, "count"), .writes = argand_scene_bool(argand_scene_member(o, "writes")),
                                   .path = scene_text_path_of(c, argand_scene_member(o, "path"), status), .start_us = time_of(o, "startUs"),
                                   .step_us = time_of(o, "stepUs"), .jitter_us = time_of(o, "jitterUs"),
                                   .offset = scene_text_point_of(argand_scene_member(o, "offset")), .dim = number(o, "dim")};
        out[i].glyphs = strings(c, argand_scene_member(o, "glyphs"), &out[i].glyph_count, status);
        out[i].colors = colors(c, argand_scene_member(o, "colors"), &out[i].color_count, status);
    }
    return out;
}
