#include "document.h"

#include <argand/focus.h>
#include <argand/scene_graph.h>
#include <argand/scene_spatial.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *scene_file_read(const char *path, size_t *length)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 1 << 16, n = 0;
    char *data = malloc(cap);
    for (size_t got; data && (got = fread(data + n, 1, cap - n, f)) > 0;) {
        n += got;
        if (n == cap) { char *grown = realloc(data, cap *= 2); if (!grown) { free(data); data = NULL; } else data = grown; }
    }
    fclose(f);
    *length = n;
    return data;
}

bool scene_open(const SceneSetup *setup, ArgandScene **out, char *why, size_t capacity)
{
    *out = NULL;
    ArgandScene *scene = NULL;
    /* Documents carry fonts, meshes and textures: raise the stock token limit. */
    const ArgandSceneOptions options = {.advance_chunk_steps = setup->chunk, .json = {.bytes = 0, .tokens = 1u << 20, .depth = 0}};
    if (argand_scene_create(NULL, &options, &scene) || argand_scene_register_stock(scene) ||
        (setup->extend ? setup->extend(scene) : argand_scene_register_spatial(scene) || argand_scene_register_graph(scene))) {
        snprintf(why, capacity, "scene setup failed");
        argand_scene_destroy(scene);
        return false;
    }
    for (int k = 0; k < setup->pack_count; k++)
        if (argand_scene_register_pack(scene, (ArgandByteView){setup->packs[k].data, setup->packs[k].length})) {
            snprintf(why, capacity, "pack %s: %s", setup->packs[k].path, argand_scene_error(scene));
            argand_scene_destroy(scene);
            return false;
        }
    if (setup->restore) {
        size_t n;
        char *bytes = scene_file_read(setup->restore, &n);
        const bool taken = bytes && !argand_scene_restore(scene, (ArgandByteView){bytes, n});
        free(bytes);
        if (!taken) {
            snprintf(why, capacity, "restore failed: %s", bytes ? argand_scene_error(scene) : "cannot read it");
            argand_scene_destroy(scene);
            return false;
        }
    }
    *out = scene;
    return true;
}

/* The value of a number that is whole and from low to high. */
static bool whole(const ArgandJson *json, uint32_t token, double low, double high, double *out)
{
    const ArgandJsonToken *t = argand_json_token(json, token);
    if (!t || t->type != ARGAND_JSON_NUMBER || !(t->number >= low && t->number <= high) || (double)(int64_t)t->number != t->number) return false;
    *out = t->number;
    return true;
}

bool scene_size_valid(double columns, double rows)
{
    return columns >= 1 && columns <= 4096 && rows >= 1 && rows <= 4096;
}

/* The moments a scene has, in microseconds. */
#define LAST_US 9007199254740991.0

bool scene_document_parse(ArgandByteView text, SceneDocument *out, SceneFault *fault)
{
    *out = (SceneDocument){.time_us = -1};
    ArgandJsonError error;
    const ArgandJsonLimits limits = {.bytes = 0, .tokens = 1u << 22, .depth = 0};
    if (argand_json_parse(NULL, text, &limits, &out->json, &error)) {
        fault->offset = error.offset;
        snprintf(fault->text, sizeof fault->text, "%s", error.message);
        return false;
    }
    const ArgandJson *json = out->json;
    if (argand_json_token(json, 0)->type == ARGAND_JSON_ARRAY) return true;
    const uint32_t steps = argand_json_field(json, 0, "steps"), size = argand_json_field(json, 0, "size"), time = argand_json_field(json, 0, "timeUs");
    const ArgandJsonToken *t = argand_json_token(json, time);
    double columns = 0, rows = 0;
    const char *why = NULL;
    uint32_t at = 0;
    if (steps == ARGAND_JSON_NONE) why = "document needs steps";
    else if (argand_json_token(json, steps)->type != ARGAND_JSON_ARRAY) { why = "steps is a list"; at = steps; }
    else if (size != ARGAND_JSON_NONE && (argand_json_token(json, size)->type != ARGAND_JSON_ARRAY || argand_json_token(json, size)->count != 2 ||
             !whole(json, size + 1, 0, 1e9, &columns) || !whole(json, size + 2, 0, 1e9, &rows) || !scene_size_valid(columns, rows))) {
        why = "size is [columns, rows], each from 1 to 4096";
        at = size;
    } else if (t && (t->type != ARGAND_JSON_NUMBER || t->number < 0 || t->number > LAST_US)) { why = "timeUs is a number of microseconds"; at = time; }
    if (why) {
        fault->offset = argand_json_token(json, at)->start;
        snprintf(fault->text, sizeof fault->text, "%s", why);
        scene_document_free(out);
        return false;
    }
    out->steps = steps;
    out->size = (ArgandCellSize){(uint32_t)columns, (uint32_t)rows};
    if (t) out->time_us = t->number;
    return true;
}

void scene_document_free(SceneDocument *document)
{
    argand_json_destroy(document->json);
    *document = (SceneDocument){.time_us = -1};
}

typedef struct Why { char *text; size_t capacity; } Why;

static ArgandResult refuse(Why why, const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(why.text, why.capacity, format, arguments);
    va_end(arguments);
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

typedef enum Step { ADVANCE, RENDER, CLICK, MOVE, PRESS, RELEASE, TEXT, PASTE, KEY, STEPS } Step;
static const char *const step_names[STEPS] = {"advance", "render", "click", "move", "press", "release", "text", "paste", "key"};

/* Which step an object without an op is, and the token of its value. */
static ArgandResult step_of(const ArgandJson *json, uint32_t step, Step *kind, uint32_t *value, Why why)
{
    *kind = STEPS;
    for (uint32_t key = argand_json_first(json, step); key != ARGAND_JSON_NONE; key = argand_json_after(json, step, key)) {
        Step k = ADVANCE;
        while (k < STEPS && !argand_json_string_equal(json, key, step_names[k])) k++;
        const ArgandByteView name = argand_json_span(json, key);
        if (k == STEPS && !argand_json_string_equal(json, key, "modifiers"))
            return refuse(why, "%.*s is no field of a step: a command has an op, any other step is one of advance, render, click, move, press, release, text, paste and key",
                          (int)(name.count < 80 ? name.count : 80), (const char *)name.data);
        if (k == STEPS) continue;
        if (*kind != STEPS) return refuse(why, "%s and %s are two steps", step_names[*kind], step_names[k]);
        *kind = k;
        *value = key + 1;
    }
    if (*kind == STEPS) return refuse(why, "an empty step");
    if (*kind != KEY && argand_json_field(json, step, "modifiers") != ARGAND_JSON_NONE) return refuse(why, "only a key has modifiers");
    return ARGAND_RESULT_OK;
}

static ArgandResult send(ArgandScene *scene, ArgandEvent event)
{
    const ArgandDispatchPolicy policy = {.traverse_focus = true, .clipboard = true};
    ArgandDispatchResult routed;
    ArgandResult result;
    event.at = argand_scene_time(scene);
    ArgandByteView text = {0};
    do {
        result = argand_scene_dispatch(scene, &event, text, &policy, &routed);
        event.kind = ARGAND_EVENT_KEY;    /* And the key of a hint that was pressed. */
    } while (result == ARGAND_RESULT_OK && argand_tree_take_pressed_key(argand_scene_tree(scene), &event.data.key, &text));
    return result;
}

static ArgandResult point(ArgandScene *scene, Step kind, ArgandCellPoint at, uint32_t *held)
{
    if (kind == PRESS) *held |= ARGAND_BUTTON_PRIMARY;
    if (kind == RELEASE) *held &= ~(uint32_t)ARGAND_BUTTON_PRIMARY;
    ArgandEvent event = {.kind = kind == MOVE ? ARGAND_EVENT_POINTER_MOVE : kind == PRESS ? ARGAND_EVENT_POINTER_DOWN : ARGAND_EVENT_POINTER_UP};
    event.data.pointer = (ArgandPointerInput){.id = 1, .position = at, .has_position = true, .button = kind == MOVE ? 0 : ARGAND_BUTTON_PRIMARY, .pressed = *held};
    return send(scene, event);
}

/* Tab is the one key that a host sees to, not the scene: its modifiers are the host's to read, too. */
static bool tab(const ArgandJson *json, uint32_t key, uint32_t modifiers, uint32_t *bits)
{
    static const char *const names[] = {"shift", "alt", "control", "super", "hyper", "meta", "caps-lock", "num-lock"};
    *bits = 0;
    if (!argand_json_string_equal(json, key, "tab")) return false;
    for (uint32_t item = modifiers == ARGAND_JSON_NONE ? modifiers : argand_json_first(json, modifiers); item != ARGAND_JSON_NONE; item = argand_json_after(json, modifiers, item)) {
        size_t i = 0;
        while (i < sizeof names / sizeof *names && !argand_json_string_equal(json, item, names[i])) i++;
        if (i == sizeof names / sizeof *names) return false;    /* the scene's command says what is wrong with it */
        *bits |= 1u << i;
    }
    return true;
}

/* A key by its name goes through the scene's own command, which knows the names. */
static ArgandResult key_by_name(ArgandScene *scene, const ArgandJson *json, uint32_t key, uint32_t modifiers)
{
    ArgandJsonWriter *w;
    ArgandResult r = argand_json_writer_create(NULL, 0, &w);
    if (r) return r;
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "op");
    argand_json_write_text(w, "key");
    argand_json_write_key(w, "key");
    argand_json_write_raw(w, argand_json_span(json, key));
    if (modifiers != ARGAND_JSON_NONE) {
        argand_json_write_key(w, "modifiers");
        argand_json_write_raw(w, argand_json_span(json, modifiers));
    }
    argand_json_write_end(w);
    r = argand_json_writer_status(w);
    if (!r) r = argand_scene_command(scene, argand_json_writer_view(w));
    argand_json_writer_destroy(w);
    return r;
}

static ArgandResult run_step(ArgandScene *scene, ArgandCellSize size, const ArgandJson *json, uint32_t step, uint32_t *held, Why why)
{
    if (argand_json_token(json, step)->type != ARGAND_JSON_OBJECT || argand_json_field(json, step, "op") != ARGAND_JSON_NONE)
        return argand_scene_command(scene, argand_json_span(json, step));
    Step kind;
    uint32_t value = 0;
    ArgandResult r = step_of(json, step, &kind, &value, why);
    if (r) return r;
    const ArgandJsonToken *v = argand_json_token(json, value);
    const uint32_t modifiers = argand_json_field(json, step, "modifiers");
    double column = 0, row = 0, code = 0, bits = 0;
    char text[4096];
    size_t bytes = 0;
    switch (kind) {
    case ADVANCE:
        if (v->type != ARGAND_JSON_NUMBER || v->number < 0 || v->number > LAST_US) return refuse(why, "advance is a moment in microseconds");
        return argand_scene_advance(scene, (ArgandTimeUs)v->number, ARGAND_MOTION_FULL);
    case RENDER:
        if (v->type != ARGAND_JSON_TRUE) return refuse(why, "render is true");
        break;
    case CLICK: case MOVE: case PRESS: case RELEASE:
        if (v->type != ARGAND_JSON_ARRAY || v->count != 2 || !whole(json, value + 1, -65536, 65536, &column) || !whole(json, value + 2, -65536, 65536, &row))
            return refuse(why, "%s is [column, row]", step_names[kind]);
        break;
    case TEXT: case PASTE:
        if (argand_json_string(json, value, text, sizeof text, &bytes)) return refuse(why, "%s is a text of at most %zu bytes", step_names[kind], sizeof text - 1);
        break;
    default:
        if (v->type != ARGAND_JSON_STRING && !whole(json, value, 1, UINT32_MAX, &code)) return refuse(why, "key is a name or a code");
        if (v->type == ARGAND_JSON_STRING ? modifiers != ARGAND_JSON_NONE && argand_json_token(json, modifiers)->type != ARGAND_JSON_ARRAY
                                          : modifiers != ARGAND_JSON_NONE && !whole(json, modifiers, 0, UINT32_MAX, &bits))
            return refuse(why, "modifiers is a list of names beside a key's name, and a number beside its code");
        break;
    }
    const ArgandFrame *ignored;     /* Input goes where the picture shows it. */
    if ((r = argand_scene_render(scene, size, &ignored)) || kind == RENDER) return r;
    uint32_t held_keys = (uint32_t)bits;
    if (kind == KEY && v->type == ARGAND_JSON_STRING) {
        if (!tab(json, value, modifiers, &held_keys)) return key_by_name(scene, json, value, modifiers);
        code = ARGAND_KEY_TAB;
    }
    if (kind == KEY)
        return send(scene, (ArgandEvent){.kind = ARGAND_EVENT_KEY, .data = {.key = {.key = (uint32_t)code, .modifiers = held_keys, .state = ARGAND_KEY_PRESS}}});
    if (kind == TEXT || kind == PASTE)
        return send(scene, (ArgandEvent){.kind = kind == TEXT ? ARGAND_EVENT_TEXT : ARGAND_EVENT_PASTE, .data = {.text = {text, bytes}}});
    const ArgandCellPoint at = {(int32_t)column, (int32_t)row};
    if (kind != CLICK) return point(scene, kind, at, held);
    uint32_t alone = 0;
    r = point(scene, PRESS, at, &alone);
    return r ? r : point(scene, RELEASE, at, &alone);
}

ArgandResult scene_step(ArgandScene *scene, ArgandCellSize size, const ArgandJson *json, uint32_t step, uint32_t *held,
                        char *why, size_t capacity)
{
    why[0] = 0;
    const ArgandResult r = run_step(scene, size, json, step, held, (Why){why, capacity});
    if (!why[0]) snprintf(why, capacity, "%s", argand_scene_error(scene));
    if (r && !why[0]) snprintf(why, capacity, "the scene refused it (%d)", (int)r);
    return r;
}

void scene_play_begin(ScenePlay *play, const SceneDocument *document, ArgandScene *scene, ArgandCellSize size)
{
    *play = (ScenePlay){.document = document, .scene = scene, .size = size, .step = argand_json_first(document->json, document->steps)};
}

void scene_play_until(ScenePlay *play, double until_us, SceneStepDone done, void *user)
{
    const ArgandJson *json = play->document->json;
    while (play->step != ARGAND_JSON_NONE) {
        const uint32_t step = play->step;
        const uint32_t advance = argand_json_field(json, step, "op") == ARGAND_JSON_NONE ? argand_json_field(json, step, "advance") : ARGAND_JSON_NONE;
        /* The moment asked for cuts a script: steps after it do not run. */
        if (advance != ARGAND_JSON_NONE && until_us >= 0 && argand_json_token(json, advance)->number > until_us) return;
        char why[SCENE_WHY_BYTES];
        const ArgandResult r = scene_step(play->scene, play->size, json, step, &play->held, why, sizeof why);
        play->step = argand_json_after(json, play->document->steps, step);
        if (done) done(user, step, r, why);
    }
}

ArgandResult scene_play_to(ScenePlay *play, double until_us, SceneStepDone done, void *user, char *why, size_t capacity)
{
    if (play->document) scene_play_until(play, until_us, done, user);
    why[0] = 0;
    if (until_us < (double)argand_scene_time(play->scene)) return ARGAND_RESULT_OK;
    const ArgandResult r = argand_scene_advance(play->scene, (ArgandTimeUs)until_us, ARGAND_MOTION_FULL);
    snprintf(why, capacity, "%s", argand_scene_error(play->scene));
    if (r && !why[0]) snprintf(why, capacity, "the time cannot go on (%d)", (int)r);
    return r;
}

int scene_blank(ArgandScene *scene, SceneBlankTold told, void *user)
{
    ArgandJsonWriter *w;
    ArgandJson *json = NULL;
    int count = -1;
    if (argand_json_writer_create(NULL, 0, &w)) return count;
    const ArgandJsonLimits limits = {.bytes = 0, .tokens = 1u << 20, .depth = 0};
    if (!argand_scene_blank(scene, w) && !argand_json_parse(NULL, argand_json_writer_view(w), &limits, &json, NULL)) {
        count = 0;
        for (uint32_t item = argand_json_first(json, 0); item != ARGAND_JSON_NONE; item = argand_json_after(json, 0, item), count++) {
            char id[256], op[64], line[SCENE_WHY_BYTES];
            int at[4] = {0};
            uint32_t k = 0;
            const uint32_t bounds = argand_json_field(json, item, "bounds");
            for (uint32_t n = argand_json_first(json, bounds); n != ARGAND_JSON_NONE && k < 4; n = argand_json_after(json, bounds, n)) at[k++] = (int)argand_json_token(json, n)->number;
            if (argand_json_string(json, argand_json_field(json, item, "id"), id, sizeof id, NULL)) snprintf(id, sizeof id, "?");
            if (argand_json_string(json, argand_json_field(json, item, "op"), op, sizeof op, NULL)) op[0] = 0;
            if (argand_json_string_equal(json, argand_json_field(json, item, "why"), "no-room")) snprintf(line, sizeof line, "\"%s\" (%s) got no room", id, op);
            else snprintf(line, sizeof line, "\"%s\" (%s) draws nothing at [%d, %d], %dx%d", id, op, at[0], at[1], at[2], at[3]);
            told(user, id, line);
        }
    }
    argand_json_destroy(json);
    argand_json_writer_destroy(w);
    return count;
}
