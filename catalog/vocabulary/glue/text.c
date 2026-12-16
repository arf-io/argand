/* The catalog text op: a run of one of the SDK's text transitions
 * (<argand/text_transition.h>: the canonical and source phase models and
 * source paint), drawn by a stock text effect view with the material slot's
 * ink in place of the stock ink. Each run is the
 * element "old.text-<id>.view" in the shell's text layer (under widgets,
 * which draw after text), covering the screen so a glyph may
 * travel anywhere on it. */
#include "screen.h"

#include "../../../examples/text-transitions/transitions.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const effects =
    "text/direct-ink text/ink-dissolve text/glyph-rain text/cipher-resolve text/station-board text/ribbon-left text/ribbon-right "
    "text/travelling-line text/satellite-type text/star-map-type text/prism-stitch text/gravity-loom text/scanline-type "
    "text/elastic-type text/keystep text/curtain-type text/glyph-fall text/ash-type text/instant-ink text/velvet-dissolve "
    "text/skyfall-type text/static-resolve text/departure-board text/weft-left text/weft-right text/rising-ink text/falling-ink "
    "text/ticker-type text/iris-type text/constellation-type text/prism-weave text/ink-tide text/comet-stitch text/orbital-type "
    "text/folded-type text/zipper-type";

/* ---- the run's callback: an SDK transition with the material slot's ink ---- */

typedef struct TextRun { Run run; CatalogMaterial material; } TextRun;

static ArgandResult material_ink(void *user, const ArgandTextTransitionInkSample *s, ArgandRgba *color, double *alpha)
{
    const CatalogMaterial *m = user;
    const int index = (int)s->index, paint = s->model == ARGAND_TEXT_TRANSITION_SOURCE_PAINT && m->space == 0 && !m->gradient_count;
    const int64_t now_us = (int64_t)s->now_us;
    const double n = m->scope ? index : 0, hue = s->hue_degrees;
    ArgandRgba rgba;
    if (paint) {
        /* The slot's OKLCH tracks through the transition's hue wheel. */
        const double l = screen_track(&m->channel[0], now_us, n), chroma = screen_track(&m->channel[1], now_us, n);
        const double h = (s->trail ? 0 : screen_track(&m->channel[2], now_us, n)) + m->hue_step * n + hue;
        if (argand_text_transition_wheel(l, chroma < 0 ? 0 : chroma > .4 ? .4 : chroma, h, &rgba)) return ARGAND_RESULT_INVALID_ARGUMENT;
        const double a = screen_track(&m->alpha, now_us, n);
        *alpha = a < 0 ? 0 : a > 1 ? 1 : a;
    } else {
        uint32_t rgb;
        const ArgandResult r = screen_material_paint_slot(m, now_us, index, &rgb, alpha);
        if (r) return r;
        rgba = (ArgandRgba){(uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb, 255};
    }
    return argand_text_transition_hue(rgba, paint ? 0 : hue, color);
}

static ArgandResult fill_run(void *instance, void *record)
{
    const TextRun *t = instance;
    ArgandTextEffect *effect = record;
    effect->transform = argand_text_transition_transform;
    effect->schedule_hook = argand_text_transition_schedule;
    effect->context = t->run.transition;
    return ARGAND_RESULT_OK;
}

static ArgandResult make_run(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user;
    if (!params) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t run = argand_json_field(params, at, "run");
    char name[64] = "";
    const uint32_t effect = run == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(params, run, "effect");
    if (effect != ARGAND_JSON_NONE) argand_json_string(params, effect, name, sizeof name, NULL);
    if (tt_find(name) < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    TextRun *t = calloc(1, sizeof *t);
    if (!t) return ARGAND_RESULT_ALLOCATION_FAILED;
    Run *q = &t->run;
    const uint32_t seed = argand_json_field(params, run, "seed");
    tt_defaults(q, name, (uint32_t)(seed != ARGAND_JSON_NONE ? argand_json_token(params, seed)->number : 2030));
    const ArgandByteView text = argand_scene_text(argand_scene_get(element, "text"));
    if (text.count >= sizeof q->text) { free(t); return ARGAND_RESULT_OUT_OF_RANGE; }
    memcpy(q->text, text.data, text.count);
    q->text[text.count] = 0;
    const ArgandSceneArg layout = argand_scene_get(element, "layout"), position = argand_scene_get(element, "position");
    q->options.width = (uint32_t)argand_scene_integer(argand_scene_member(argand_scene_member(layout, "columns"), "max"));
    q->options.position = (ArgandCellPoint){(int32_t)argand_scene_integer(argand_scene_member(position, "x")),
                                            (int32_t)argand_scene_integer(argand_scene_member(position, "y"))};
    static char value[MAX_TEXT * 4 + 1];
    for (uint32_t key = argand_json_first(params, run); key != ARGAND_JSON_NONE; key = argand_json_after(params, run, key)) {
        char k[64];
        argand_json_string(params, key, k, sizeof k, NULL);
        if (!strcmp(k, "effect") || !strcmp(k, "seed")) continue;
        const ArgandJsonToken *v = argand_json_token(params, key + 1);
        if (v->type == ARGAND_JSON_STRING) argand_json_string(params, key + 1, value, sizeof value, NULL);
        else if (v->type == ARGAND_JSON_NUMBER) snprintf(value, sizeof value, "%.17g", v->number);
        else if (v->type == ARGAND_JSON_TRUE || v->type == ARGAND_JSON_FALSE) snprintf(value, sizeof value, "%s", v->type == ARGAND_JSON_TRUE ? "true" : "false");
        else { free(t); return ARGAND_RESULT_INVALID_ARGUMENT; }
        if (!tt_set_param(q, k, value)) { free(t); return ARGAND_RESULT_INVALID_ARGUMENT; }
    }
    const uint32_t material = argand_json_field(params, at, "material");
    if (material != ARGAND_JSON_NONE && screen_material_read(params, material, &t->material) && t->material.used) {
        q->options.ink_at = material_ink;
        q->options.ink_user = &t->material;
    }
    const ArgandResult r = tt_start(q);
    if (r) { free(t); return r; }
    *instance = t;
    return ARGAND_RESULT_OK;
}

static void release_run(void *user, void *instance)
{
    (void)user;
    if (instance) tt_stop(&((TextRun *)instance)->run);
    free(instance);
}

/* ---- the catalog op ---- */

/* The run keys the record carries to the callback, as the catalog command names them. */
static const char *const run_keys[] = {"effect", "phase", "phaseModel", "local", "durationMs", "staggerMs", "jitterMs", "batchSize",
                                       "distance", "scatter", "variation", "wind", "overshoot", "cycles", "scrambleHz", "hueSpread",
                                       "seed", "alphabet", "easing", "delayMs", "reverseOrder", "randomOrder", "trailLength"};

static int phase_model_of(const ArgandJson *record)
{
    char model[16];
    if (!catalog_text(record, "phaseModel", model, sizeof model, NULL)) return ARGAND_TEXT_TRANSITION_CANONICAL;
    return !strcmp(model, "source") ? ARGAND_TEXT_TRANSITION_SOURCE : !strcmp(model, "reverse-show") ? ARGAND_TEXT_TRANSITION_REVERSE_SHOW
                                                                                                 : ARGAND_TEXT_TRANSITION_SOURCE_PAINT;
}

/* The SDK's description of a transition by catalog name, or NULL. */
static const ArgandTextTransitionInfo *info_of(const char *name, ArgandTextTransitionInfo *info)
{
    const int index = tt_find(name);
    return index >= 0 && argand_text_transition_info((size_t)index, info) == ARGAND_RESULT_OK ? info : NULL;
}

static ArgandResult text_emit(ArgandSceneContext *c, const char *id)
{
    const ArgandJson *r = catalog_record(c, id);
    if (!r) return ARGAND_RESULT_OK;
    const CatalogSize size = catalog_size(c);
    char effect[64], phase[8];
    catalog_text(r, "effect", effect, sizeof effect, "text/ink-dissolve");
    catalog_text(r, "phase", phase, sizeof phase, "show");
    ArgandTextTransitionInfo info_storage;
    const ArgandTextTransitionInfo *identity = info_of(effect, &info_storage);
    const int sequenced = identity && identity->profile == ARGAND_TEXT_TRANSITION_SEQUENCED;
    const int model = phase_model_of(r), paint = model == ARGAND_TEXT_TRANSITION_SOURCE_PAINT;
    const int material = (int)catalog_number(r, "material", paint ? 15 : 2);
    CatalogMaterial m;
    screen_material_of(c, material, &m);
    if (!m.used && !paint) screen_material_of(c, 0, &m);
    if (m.used && m.blend && !paint)
        return argand_scene_context_fail(c, "material", "a text material with a blend mode is not drawn by the catalog vocabulary so far");
    const double seed = catalog_number(r, "seed", catalog_number(catalog_record(c, "old.shell"), "seed", 2030));
    const int trails = (int)catalog_number(r, "trailLength", sequenced ? 2 : 0);
    const uint32_t text_at = argand_json_field(r, 0, "text");
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"text-effect\",\"id\":\"%s.view\",\"parent\":\"shell.text\",\"text\":", id);
    if (text_at != ARGAND_JSON_NONE) {
        const ArgandByteView span = argand_json_span(r, text_at);
        catalog_put(&t, "%.*s", (int)span.count, span.data);
    } else catalog_put(&t, "\"\"");
    catalog_put(&t, ",\"layout\":{\"columns\":{\"min\":0,\"max\":%.0f,\"bounded\":true},\"wrap\":\"cluster\",\"tabStop\":8},"
                    "\"position\":{\"x\":%.0f,\"y\":%.0f},\"preferred\":{\"columns\":%u,\"rows\":%u},\"startUs\":%.0f,",
                catalog_number(r, "width", 100), catalog_number(r, "x", 8), catalog_number(r, "y", 12), size.columns, size.rows,
                catalog_number(r, "old.atUs", 0));
    catalog_put(&t, "\"effect\":{\"visibility\":\"%s\",\"seed\":%.0f,\"transformAll\":true,\"ink\":\"flatten\",\"rounding\":\"%s\",",
                strcmp(phase, "hide") ? "reveal" : "hide", seed, paint ? "floor" : "half-up");
    catalog_put(&t, "\"trails\":{\"count\":%d,\"decay\":1,\"mode\":\"%s\"},", paint && identity && !sequenced ? 0 : trails,
                paint ? "echo-rising" : "echo");
    if (paint) catalog_put(&t, "\"mix\":{\"rounding\":\"weighted\",\"flatten\":\"half-blocks\"},");
    catalog_put(&t, "\"formula\":{\"callback\":\"catalog-text\",\"params\":{\"run\":{");
    int first = 1;
    for (size_t k = 0; k < sizeof run_keys / sizeof *run_keys; k++) {
        const uint32_t f = argand_json_field(r, 0, run_keys[k]);
        if (f == ARGAND_JSON_NONE && strcmp(run_keys[k], "seed") && strcmp(run_keys[k], "effect")) continue;
        catalog_put(&t, "%s\"%s\":", first ? "" : ",", run_keys[k]);
        first = 0;
        if (!strcmp(run_keys[k], "seed")) catalog_put(&t, "%.0f", seed);
        else if (!strcmp(run_keys[k], "effect")) catalog_put_string(&t, effect, strlen(effect));
        else { const ArgandByteView span = argand_json_span(r, f); catalog_put(&t, "%.*s", (int)span.count, span.data); }
    }
    catalog_put(&t, ",\"material\":%d,\"screenWidth\":%u,\"screenHeight\":%u,\"startUs\":%.0f}", material, size.columns, size.rows,
                catalog_number(r, "old.atUs", 0));
    if (m.used) {
        catalog_put(&t, ",\"material\":");
        screen_material_put(&t, &m);
    }
    catalog_put(&t, "}}}}");
    const ArgandResult result = catalog_run(c, &t);
    catalog_text_free(&t);
    return result;
}

/* A run reads its slot, or slot 0 for an unused one: every run is emitted again. */
ArgandResult screen_text_material_changed(ArgandSceneContext *c, int id)
{
    (void)id;
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; !r && i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL, *element = argand_scene_context_element_at(c, i, &op);
        if (!strcmp(op, "catalog.text")) r = text_emit(c, element);
    }
    return r;
}

static ArgandResult text_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = screen_integer_in(c, a, "id", 1, 65535);
    if (r) return r;
    if (!argand_scene_present(argand_scene_get(a, "id"))) return argand_scene_context_fail(c, "id", "Text id required");
    char id[64];
    catalog_record_id("text", argand_scene_number(argand_scene_get(a, "id")), id);
    const bool fresh = !catalog_record(c, id);
    size_t texts = 0;
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL;
        argand_scene_context_element_at(c, i, &op);
        texts += !strcmp(op, "catalog.text");
    }
    if (fresh && texts >= 24) return argand_scene_context_fail(c, "id", "Component capacity reached");
    const ArgandSceneArg effect = argand_scene_get(a, "effect");
    int effect_index = 1;   /* text/ink-dissolve */
    if (argand_scene_present(effect) && (r = screen_choice_in(c, a, "effect", effects, &effect_index)))
        return argand_scene_context_fail(c, "effect", "Unknown text effect");
    char name[64];
    snprintf(name, sizeof name, "%.*s", (int)argand_scene_text(effect).count, argand_scene_text(effect).data);
    ArgandTextTransitionInfo info_storage;
    const ArgandTextTransitionInfo *identity = info_of(argand_scene_present(effect) ? name : "text/ink-dissolve", &info_storage);
    int model = 0;
    if ((r = screen_choice_in(c, a, "phaseModel", "source reverse-show source-paint", &model))) return r;
    const int supports = identity && identity->source_travel;
    if (argand_scene_present(argand_scene_get(a, "phaseModel")) && model != 2 && !supports)
        return argand_scene_context_fail(c, "phaseModel", "Text phase model requires source paint or glyph-fall/ash source phase");
    const ArgandSceneArg text = argand_scene_get(a, "text");
    if (argand_scene_present(text)) {
        uint32_t points[MAX_TEXT + 1];
        const ArgandByteView v = argand_scene_text(text);
        const int n = tt_decode(v.data, v.count, points, MAX_TEXT + 1);
        if (n > MAX_TEXT) return argand_scene_context_fail(c, "text", "Text capacity");
        for (int i = 0; i < n; i++)
            if (points[i] < 32 && (points[i] < 9 || points[i] > 13)) return argand_scene_context_fail(c, "text", "Text capacity");
    }
    const ArgandSceneArg alphabet = argand_scene_get(a, "alphabet");
    if (argand_scene_present(alphabet)) {
        uint32_t points[257];
        const ArgandByteView v = argand_scene_text(alphabet);
        const int n = tt_decode(v.data, v.count, points, 257);
        if (n < 1 || n > 256) return argand_scene_context_fail(c, "alphabet", "Alphabet capacity");
    }
    if ((r = screen_choice_in(c, a, "phase", "show hide", NULL))) return r;
    if ((r = screen_integer_in(c, a, "x", -2147483648.0, 2147483647.0)) || (r = screen_integer_in(c, a, "y", -2147483648.0, 2147483647.0)) ||
        (r = screen_integer_in(c, a, "width", 1, 2147483647.0)) || (r = screen_integer_in(c, a, "material", 0, 15)) ||
        (r = screen_integer_in(c, a, "batchSize", 1, 128)) || (r = screen_integer_in(c, a, "seed", 0, 4294967295.0)) ||
        (r = screen_duration_in(c, a, "durationMs", 60000000)) || (r = screen_duration_in(c, a, "staggerMs", 10000000)) ||
        (r = screen_duration_in(c, a, "jitterMs", 10000000)) || (r = screen_number_in(c, a, "distance", 0, 100)) ||
        (r = screen_number_in(c, a, "scatter", 0, 120)) || (r = screen_number_in(c, a, "variation", 0, 2)) ||
        (r = screen_number_in(c, a, "wind", -100, 100)) || (r = screen_number_in(c, a, "overshoot", 0, 3)) ||
        (r = screen_number_in(c, a, "cycles", 0, 50)) || (r = screen_number_in(c, a, "scrambleHz", 0, 120)) ||
        (r = screen_number_in(c, a, "hueSpread", -360, 360)) ||
        (r = screen_choice_in(c, a, "easing", "linear ease-in ease-out smooth smoother sine step cubic back bounce", NULL)) ||
        (r = screen_duration_in(c, a, "delayMs", 60000000)) || (r = screen_integer_in(c, a, "trailLength", 0, 8)))
        return r;
    return ARGAND_RESULT_OK;
}

static ArgandResult text_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    char id[64];
    catalog_record_id("text", argand_scene_number(argand_scene_get(a, "id")), id);
    /* A command for a text that is there changes the fields it has. New words or another way of
     * writing them start the run again; a place, a width or a material leaves it where it is. */
    bool starts = catalog_number(catalog_record(c, id), "old.atUs", -1) < 0 || argand_scene_present(argand_scene_get(a, "text"));
    for (size_t k = 0; !starts && k < sizeof run_keys / sizeof *run_keys; k++) starts = argand_scene_present(argand_scene_get(a, run_keys[k]));
    if (!starts) return text_emit(c, id);
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"catalog.text\",\"id\":\"%s\",\"old.atUs\":%lld}", id, (long long)argand_scene_context_time(c));
    ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r ? r : text_emit(c, id);
}

ArgandResult catalog_register_text(ArgandScene *scene)
{
    const ArgandSceneCallback run = {
        .name = "catalog-text", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_run,
        .signature = "text-effect", .make = make_run, .release = release_run,
        .help = "A catalog text run: params {run: catalog text keys, material: the catalog material slot} (an SDK text transition)."};
    ArgandResult r = argand_scene_register_callback(scene, &run);
    const CatalogOp text = {
        .name = "text",
        .supported = "id text effect phase phaseModel local x y width durationMs staggerMs jitterMs batchSize distance scatter variation "
                     "wind overshoot cycles scrambleHz hueSpread material seed alphabet easing delayMs reverseOrder randomOrder trailLength",
        .drives = "text-effect (argand_text_effect_view_mount); catalog-text: SDK text transitions, catalog material ink",
        .check = text_check, .apply = text_apply};
    return r ? r : catalog_implement(scene, &text);
}
