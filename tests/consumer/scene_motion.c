/* Motion leaves of the scene's expression language: a keyframe track and a
 * wave move an element's fields with the scene clock, as data. */
#include <argand/color.h>
#include <argand/scene.h>

#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)

static ArgandResult command(ArgandScene *scene, const char *json)
{
    return argand_scene_command(scene, (ArgandByteView){json, strlen(json)});
}

/* The resolved "value" of the progress element, read from the scene's info. */
static double resolved_value(ArgandScene *scene, const char *id)
{
    ArgandJsonWriter *writer;
    if (argand_json_writer_create(NULL, 0, &writer) != ARGAND_RESULT_OK) return NAN;
    double value = NAN;
    ArgandJson *json = NULL;
    if (argand_scene_info(scene, writer) == ARGAND_RESULT_OK && argand_json_parse(NULL, argand_json_writer_view(writer), NULL, &json, NULL) == ARGAND_RESULT_OK) {
        const uint32_t elements = argand_json_field(json, 0, "elements");
        for (uint32_t at = argand_json_first(json, elements); at != ARGAND_JSON_NONE; at = argand_json_after(json, elements, at)) {
            const uint32_t name = argand_json_field(json, at, "id");
            if (name == ARGAND_JSON_NONE || !argand_json_string_equal(json, name, id)) continue;
            const uint32_t resolved = argand_json_field(json, at, "resolved");
            const uint32_t field = resolved == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, resolved, "value");
            if (field != ARGAND_JSON_NONE) value = argand_json_token(json, field)->number;
        }
        argand_json_destroy(json);
    }
    argand_json_writer_destroy(writer);
    return value;
}

static double at(ArgandScene *scene, ArgandTimeUs time, const char *id)
{
    CHECK(argand_scene_advance(scene, time, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    return resolved_value(scene, id);
}

/* A resolved field of an element as JSON text, or "" when absent. */
static void resolved_text(ArgandScene *scene, const char *id, const char *name, char *out, size_t capacity)
{
    out[0] = 0;
    ArgandJsonWriter *writer;
    if (argand_json_writer_create(NULL, 0, &writer) != ARGAND_RESULT_OK) return;
    ArgandJson *json = NULL;
    if (argand_scene_info(scene, writer) == ARGAND_RESULT_OK && argand_json_parse(NULL, argand_json_writer_view(writer), NULL, &json, NULL) == ARGAND_RESULT_OK) {
        const uint32_t elements = argand_json_field(json, 0, "elements");
        for (uint32_t e = argand_json_first(json, elements); e != ARGAND_JSON_NONE; e = argand_json_after(json, elements, e)) {
            const uint32_t ident = argand_json_field(json, e, "id");
            if (ident == ARGAND_JSON_NONE || !argand_json_string_equal(json, ident, id)) continue;
            const uint32_t resolved = argand_json_field(json, e, "resolved");
            const uint32_t field = resolved == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, resolved, name);
            if (field == ARGAND_JSON_NONE) continue;
            const ArgandByteView span = argand_json_span(json, field);
            snprintf(out, capacity, "%.*s", (int)span.count, span.data);
        }
        argand_json_destroy(json);
    }
    argand_json_writer_destroy(writer);
}

/* The foreground of a frame's cell. */
static ArgandRgba ink_at(ArgandScene *scene, int x, int y)
{
    const ArgandFrame *frame;
    ArgandCellView cell = {0};
    CHECK(argand_scene_render(scene, (ArgandCellSize){20, 2}, &frame) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK);
    return cell.style.foreground;
}

static bool same_rgba(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

/* Whether a resolved color object is in space with these channels and alpha (to 1e-9). */
static bool color_is(const char *text, const char *space, double a, double b, double c, double alpha)
{
    ArgandJson *json = NULL;
    if (argand_json_parse(NULL, (ArgandByteView){text, strlen(text)}, NULL, &json, NULL) != ARGAND_RESULT_OK) return false;
    const uint32_t name = argand_json_field(json, 0, "space"), list = argand_json_field(json, 0, "channels"), opacity = argand_json_field(json, 0, "alpha");
    bool ok = name != ARGAND_JSON_NONE && argand_json_string_equal(json, name, space) && list != ARGAND_JSON_NONE && argand_json_token(json, list)->count == 3;
    const double want[3] = {a, b, c};
    int k = 0;
    for (uint32_t at = ok ? argand_json_first(json, list) : ARGAND_JSON_NONE; at != ARGAND_JSON_NONE; at = argand_json_after(json, list, at), ++k)
        ok = ok && argand_json_token(json, at)->type == ARGAND_JSON_NUMBER && fabs(argand_json_token(json, at)->number - want[k]) < 1e-9;
    const double got = opacity == ARGAND_JSON_NONE ? 1.0 : argand_json_token(json, opacity)->number;
    ok = ok && fabs(got - alpha) < 1e-9;
    argand_json_destroy(json);
    return ok;
}

/* A color moves channel by channel: each channel and the alpha of a color
 * object may be an expression, so a track keys a color as it keys a number. */
static void moving_colors(void)
{
    ArgandScene *scene;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK);
    CHECK(argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(command(scene, "{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"}") == ARGAND_RESULT_OK);
    CHECK(command(scene,
        "{\"op\":\"label\",\"id\":\"tint\",\"parent\":\"root\",\"text\":\"Tint\",\"foreground\":{\"space\":\"oklch\",\"channels\":["
        "{\"expression\":{\"track\":{\"keys\":[{\"value\":0.4},{\"atUs\":2000000,\"value\":0.8}]}}},0.12,"
        "{\"expression\":{\"track\":{\"keys\":[{\"value\":30},{\"atUs\":2000000,\"value\":250}]}}}],"
        "\"alpha\":{\"expression\":{\"wave\":{\"shape\":\"square\",\"periodUs\":4000000,\"min\":1,\"max\":0.5}}},\"gamut\":\"clip\"}}") == ARGAND_RESULT_OK);
    char text[256];
    resolved_text(scene, "tint", "foreground", text, sizeof text);
    CHECK(color_is(text, "oklch", 0.4, 0.12, 30, 1) && strstr(text, "\"gamut\":\"clip\""));
    ArgandRgba want;
    CHECK(argand_color_to_rgba((ArgandColor){ARGAND_COLOR_OKLCH, {0.4, 0.12, 30, 0}, 1}, ARGAND_GAMUT_CLIP, &want) == ARGAND_RESULT_OK);
    CHECK(same_rgba(ink_at(scene, 0, 0), want));
    /* Half way: both tracks halfway, the square wave still at its minimum. */
    CHECK(argand_scene_advance(scene, 1000000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    resolved_text(scene, "tint", "foreground", text, sizeof text);
    CHECK(color_is(text, "oklch", 0.6, 0.12, 140, 1));
    CHECK(argand_color_to_rgba((ArgandColor){ARGAND_COLOR_OKLCH, {0.6, 0.12, 140, 0}, 1}, ARGAND_GAMUT_CLIP, &want) == ARGAND_RESULT_OK);
    ArgandRgba got = ink_at(scene, 0, 0);
    CHECK(abs(got.red - want.red) <= 1 && abs(got.green - want.green) <= 1 && abs(got.blue - want.blue) <= 1);
    /* At 3 s the tracks hold their last keys and the wave is at its maximum, 0.5. */
    CHECK(argand_scene_advance(scene, 3000000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    resolved_text(scene, "tint", "foreground", text, sizeof text);
    CHECK(color_is(text, "oklch", 0.8, 0.12, 250, 0.5));
    CHECK(argand_color_to_rgba((ArgandColor){ARGAND_COLOR_OKLCH, {0.8, 0.12, 250, 0}, 0.5}, ARGAND_GAMUT_CLIP, &want) == ARGAND_RESULT_OK);
    CHECK(same_rgba(ink_at(scene, 0, 0), want));

    /* A list of colors moves item by item. */
    CHECK(command(scene,
        "{\"op\":\"color-reduction\",\"id\":\"few\",\"parent\":\"root\",\"colors\":[\"#000000\",{\"space\":\"srgb\",\"channels\":[1,"
        "{\"expression\":{\"track\":{\"keys\":[{\"atUs\":3000000,\"value\":0},{\"atUs\":5000000,\"value\":1}]}}},1]}]}") == ARGAND_RESULT_OK);
    CHECK(argand_scene_advance(scene, 4000000, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    resolved_text(scene, "few", "colors", text, sizeof text);
    CHECK(!strncmp(text, "[\"#000000\",", 11) && strlen(text) > 12);
    if (strlen(text) > 12) text[strlen(text) - 1] = 0;         /* the second item, without the list's bracket */
    CHECK(color_is(text + 11, "srgb", 1, 0.5, 1, 1));
    CHECK(command(scene, "{\"op\":\"remove\",\"id\":\"few\"}") == ARGAND_RESULT_OK);

    /* Refused, changing nothing: a channel that is text, an expression that
     * does not compile, a wrong channel count, and a moving color in a
     * resource, whose fields hold still. At 4 s the square wave is back at 1. */
    static const char *const refused[] = {
        "{\"op\":\"label\",\"id\":\"tint\",\"foreground\":{\"space\":\"oklch\",\"channels\":[\"a\",0.1,{\"expression\":{\"time\":\"s\"}}]}}",
        "{\"op\":\"label\",\"id\":\"tint\",\"foreground\":{\"space\":\"oklch\",\"channels\":[0.5,0.1,{\"expression\":{\"wave\":{\"periodUs\":0}}}]}}",
        "{\"op\":\"label\",\"id\":\"tint\",\"foreground\":{\"space\":\"cmyk\",\"channels\":[0.5,0.1,{\"expression\":{\"time\":\"s\"}}]}}",
        "{\"op\":\"label\",\"id\":\"tint\",\"foreground\":{\"space\":\"lab\",\"channels\":[0.5,0.1,{\"expression\":{\"time\":\"s\"}}]}}",
        "{\"op\":\"paint\",\"id\":\"p\",\"stageInk\":\"solid\",\"stageInkOptions\":{\"color\":{\"space\":\"oklch\",\"channels\":[0.5,0.1,{\"expression\":{\"time\":\"s\"}}]}}}",
    };
    for (size_t i = 0; i < sizeof refused / sizeof refused[0]; ++i) {
        CHECK(command(scene, refused[i]) != ARGAND_RESULT_OK);
        resolved_text(scene, "tint", "foreground", text, sizeof text);
        CHECK(color_is(text, "oklch", 0.8, 0.12, 250, 1));
    }
    /* The same paint with a fixed base is accepted: only the motion was refused. */
    CHECK(command(scene, "{\"op\":\"paint\",\"id\":\"p\",\"stageInk\":\"solid\",\"stageInkOptions\":{\"color\":{\"space\":\"oklch\",\"channels\":[0.5,0.1,40]}}}") == ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
}

/* A track takes as many keys as the scene says it does, 64, each with an easing; one more is refused. So is an
 * expression that is itself too long, however many of its tokens are a track's. */
static void check_many_keys(void)
{
    static char text[8192];
    ArgandScene *scene;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK);
    CHECK(argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(command(scene, "{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"}") == ARGAND_RESULT_OK);
    for (int keys = 64; keys <= 65; ++keys) {
        size_t n = (size_t)snprintf(text, sizeof text, "{\"op\":\"progress\",\"id\":\"%s\",\"parent\":\"root\",\"maximum\":100,\"value\":"
                                    "{\"expression\":{\"round\":{\"track\":{\"keys\":[", keys == 64 ? "many" : "x");
        for (int k = 0; k < keys; ++k)
            n += (size_t)snprintf(text + n, sizeof text - n, "%s{\"atUs\":%d,\"value\":%d,\"easing\":\"cubic-in-out\"}", k ? "," : "", k * 100000, k);
        snprintf(text + n, sizeof text - n, "],\"repeat\":\"once\"}}}}}");
        CHECK((command(scene, text) == ARGAND_RESULT_OK) == (keys == 64));
    }
    size_t n = (size_t)snprintf(text, sizeof text, "{\"op\":\"progress\",\"id\":\"x\",\"parent\":\"root\",\"value\":{\"expression\":{\"if\":"
                                "{\"condition\":true,\"then\":{\"track\":{\"keys\":[{\"value\":1}]}},\"else\":{\"literal\":[0");
    for (int k = 0; k < 130; ++k) n += (size_t)snprintf(text + n, sizeof text - n, ",0");
    snprintf(text + n, sizeof text - n, "]}}}}}");
    CHECK(command(scene, text) != ARGAND_RESULT_OK);
    CHECK(isnan(resolved_value(scene, "x")));
    CHECK(resolved_value(scene, "many") == 0);
    CHECK(at(scene, 1000000, "many") == 10);
    CHECK(at(scene, 6300000, "many") == 63);
    CHECK(at(scene, 9000000, "many") == 63);
    argand_scene_destroy(scene);
}

int main(void)
{
    check_many_keys();

    ArgandScene *scene;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK);
    CHECK(argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(command(scene, "{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\"}") == ARGAND_RESULT_OK);

    /* A track: holds before its first key, eases between keys, holds after the last. */
    CHECK(command(scene,
        "{\"op\":\"progress\",\"id\":\"a\",\"parent\":\"root\",\"maximum\":100,\"value\":{\"expression\":{\"round\":"
        "{\"track\":{\"keys\":[{\"atUs\":1000000,\"value\":10},{\"atUs\":2000000,\"value\":50,\"easing\":\"step-end\"},"
        "{\"atUs\":3000000,\"value\":90}]}}}}}") == ARGAND_RESULT_OK);
    CHECK(resolved_value(scene, "a") == 10);
    CHECK(at(scene, 500000, "a") == 10);
    CHECK(at(scene, 1500000, "a") == 30);
    CHECK(at(scene, 2000000, "a") == 50);
    CHECK(at(scene, 2500000, "a") == 50);      /* step-end holds until the next key */
    CHECK(at(scene, 3000000, "a") == 90);
    CHECK(at(scene, 9000000, "a") == 90);

    /* Repeats and a start time. */
    CHECK(command(scene,
        "{\"op\":\"progress\",\"id\":\"b\",\"parent\":\"root\",\"maximum\":100,\"value\":{\"expression\":{\"round\":"
        "{\"track\":{\"keys\":[{\"value\":0},{\"atUs\":1000000,\"value\":100}],\"repeat\":\"ping-pong\",\"startUs\":10000000}}}}}") == ARGAND_RESULT_OK);
    CHECK(at(scene, 10250000, "b") == 25);
    CHECK(at(scene, 11250000, "b") == 75);     /* travelling back */
    CHECK(at(scene, 12500000, "b") == 50);

    /* A wave: starts at min, reaches max half a period later; phase is in turns. */
    CHECK(command(scene,
        "{\"op\":\"progress\",\"id\":\"c\",\"parent\":\"root\",\"maximum\":100,\"value\":{\"expression\":{\"round\":"
        "{\"wave\":{\"shape\":\"sine\",\"periodUs\":4000000,\"min\":20,\"max\":80,\"startUs\":12500000}}}}}") == ARGAND_RESULT_OK);
    CHECK(resolved_value(scene, "c") == 20);
    CHECK(at(scene, 13500000, "c") == 50);
    CHECK(at(scene, 14500000, "c") == 80);
    CHECK(command(scene,
        "{\"op\":\"progress\",\"id\":\"d\",\"parent\":\"root\",\"maximum\":100,\"value\":{\"expression\":{\"round\":"
        "{\"wave\":{\"shape\":\"saw\",\"periodUs\":1000000,\"min\":0,\"max\":100,\"phase\":0.25}}}}}") == ARGAND_RESULT_OK);
    CHECK(resolved_value(scene, "d") == 75);   /* 14.5 s: half a period in, plus a quarter turn */

    /* Refused, with the scene unchanged: no keys, descending keys, unknown members, a zero period. */
    static const char *const refused[] = {
        "{\"op\":\"progress\",\"id\":\"x\",\"parent\":\"root\",\"value\":{\"expression\":{\"track\":{\"keys\":[]}}}}",
        "{\"op\":\"progress\",\"id\":\"x\",\"parent\":\"root\",\"value\":{\"expression\":{\"track\":{\"keys\":[{\"atUs\":5,\"value\":1},{\"atUs\":5,\"value\":2}]}}}}",
        "{\"op\":\"progress\",\"id\":\"x\",\"parent\":\"root\",\"value\":{\"expression\":{\"track\":{\"keys\":[{\"value\":1,\"ease\":\"sine\"}]}}}}",
        "{\"op\":\"progress\",\"id\":\"x\",\"parent\":\"root\",\"value\":{\"expression\":{\"track\":{\"keys\":[{\"value\":1}],\"speed\":2}}}}",
        "{\"op\":\"progress\",\"id\":\"x\",\"parent\":\"root\",\"value\":{\"expression\":{\"wave\":{\"periodUs\":0}}}}",
        "{\"op\":\"progress\",\"id\":\"x\",\"parent\":\"root\",\"value\":{\"expression\":{\"wave\":{\"periodUs\":10,\"shape\":\"round\"}}}}",
    };
    for (size_t i = 0; i < sizeof refused / sizeof refused[0]; ++i) {
        CHECK(command(scene, refused[i]) != ARGAND_RESULT_OK);
        CHECK(isnan(resolved_value(scene, "x")));
    }

    /* A snapshot keeps the motion: restored into a new scene it continues from the same time. */
    ArgandJsonWriter *writer;
    CHECK(argand_json_writer_create(NULL, 0, &writer) == ARGAND_RESULT_OK);
    CHECK(argand_scene_snapshot(scene, writer) == ARGAND_RESULT_OK);
    ArgandScene *copy;
    CHECK(argand_scene_create(NULL, NULL, &copy) == ARGAND_RESULT_OK);
    CHECK(argand_scene_register_stock(copy) == ARGAND_RESULT_OK);
    CHECK(argand_scene_restore(copy, argand_json_writer_view(writer)) == ARGAND_RESULT_OK);
    CHECK(resolved_value(copy, "c") == 80);
    CHECK(at(copy, 16500000, "c") == 20);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(copy);
    argand_scene_destroy(scene);
    moving_colors();

    if (failures) return 1;
    puts("scene motion: ok");
    return 0;
}
