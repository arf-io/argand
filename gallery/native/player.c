/* Entry scenes. The runner's source is compiled here with its entry point
 * renamed, as gallery/wasm/gallery.c does, so the callbacks, stream
 * registration and input delivery are the runner's own. */
#define main scene_json_main
#include "../../examples/scene-json/main.c"
#undef main

#include "catalog.h"
#include "player.h"

bool player_catalog_document(const ArgandJson *doc)
{
    const uint32_t v = argand_json_token(doc, 0)->type == ARGAND_JSON_OBJECT ? argand_json_field(doc, 0, "vocabulary") : ARGAND_JSON_NONE;
    return v != ARGAND_JSON_NONE && argand_json_string_equal(doc, v, "catalog");
}

static void fail(Player *p, const char *why)
{
    if (!p->failures++) snprintf(p->error, sizeof p->error, "%s", why);
}

static ArgandResult create(Player *p)
{
    const ArgandJson *doc = p->doc;
    const bool object = argand_json_token(doc, 0)->type == ARGAND_JSON_OBJECT;
    ArgandResult r;
    if (p->catalog) {
        const ArgandSceneOptions options = catalog_scene_options();
        const uint32_t seed = argand_json_field(doc, 0, "seed");
        r = argand_scene_create(NULL, &options, &p->scene);
        if (!r) r = argand_scene_register_stock(p->scene);
        if (!r) r = register_streams(p->scene);
        if (!r) r = catalog_register_vocabulary(p->scene);
        if (!r) r = catalog_start(p->scene, seed != ARGAND_JSON_NONE ? argand_json_token(doc, seed)->number : 2030);
        if (!r) r = catalog_scene_size(p->scene, &p->size);
    } else {
        const ArgandSceneOptions options = {.json = {.bytes = 0, .tokens = 1u << 20, .depth = 0}};
        r = argand_scene_create(NULL, &options, &p->scene);
        if (!r) r = argand_scene_register_stock(p->scene);
        if (!r) r = register_streams(p->scene);
        p->size = (ArgandCellSize){80, 24};
        const uint32_t size = object ? argand_json_field(doc, 0, "size") : ARGAND_JSON_NONE;
        if (size != ARGAND_JSON_NONE && argand_json_token(doc, size)->count == 2)
            p->size = (ArgandCellSize){(uint32_t)argand_json_token(doc, size + 1)->number, (uint32_t)argand_json_token(doc, size + 2)->number};
    }
    if (r && p->scene) {
        argand_scene_destroy(p->scene);
        p->scene = NULL;
    }
    return r;
}

static ArgandResult step(Player *p, uint32_t s)
{
    const ArgandJson *doc = p->doc;
    const bool plain = argand_json_token(doc, s)->type == ARGAND_JSON_OBJECT && argand_json_field(doc, s, "op") == ARGAND_JSON_NONE;
    const uint32_t advance = argand_json_field(doc, s, "advance");
    if (advance != ARGAND_JSON_NONE) return argand_scene_advance(p->scene, (ArgandTimeUs)argand_json_token(doc, advance)->number, ARGAND_MOTION_FULL);
    static const char *const inputs[] = {"move", "press", "release", "text", "paste", "key"};
    for (int k = 0; plain && k < 6; k++) {
        const uint32_t input = argand_json_field(doc, s, inputs[k]);
        if (input != ARGAND_JSON_NONE) return deliver(p->scene, p->size, doc, s, k, input, &p->held);
    }
    const ArgandFrame *ignored;
    if (plain && argand_json_field(doc, s, "render") != ARGAND_JSON_NONE) return argand_scene_render(p->scene, p->size, &ignored);
    const uint32_t click = plain ? argand_json_field(doc, s, "click") : ARGAND_JSON_NONE;
    if (click != ARGAND_JSON_NONE) {
        const ArgandCellPoint at = {(int32_t)argand_json_token(doc, click + 1)->number, (int32_t)argand_json_token(doc, click + 2)->number};
        const ArgandTimeUs now = argand_scene_time(p->scene);
        const ArgandEvent down = {.kind = ARGAND_EVENT_POINTER_DOWN, .at = now, .data = {.pointer = {.id = 1, .position = at, .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY, .has_position = true, .modifiers = 0}}};
        const ArgandEvent up = {.kind = ARGAND_EVENT_POINTER_UP, .at = now, .data = {.pointer = {.id = 1, .position = at, .button = ARGAND_BUTTON_PRIMARY, .pressed = 0, .has_position = true, .modifiers = 0}}};
        ArgandDispatchResult routed;
        ArgandResult r = argand_scene_render(p->scene, p->size, &ignored);
        if (!r) r = argand_scene_dispatch(p->scene, &down, (ArgandByteView){0}, NULL, &routed);
        if (!r) r = argand_scene_dispatch(p->scene, &up, (ArgandByteView){0}, NULL, &routed);
        return r;
    }
    return player_command(p, argand_json_span(doc, s));
}

ArgandResult player_play(Player *p, ArgandTimeUs time_us, ArgandMotionPolicy motion)
{
    if (!p->scene) return ARGAND_RESULT_WRONG_PHASE;
    for (; p->next != ARGAND_JSON_NONE; p->next = argand_json_after(p->doc, p->steps, p->next)) {
        const uint32_t advance = argand_json_field(p->doc, p->next, "advance");
        if (advance != ARGAND_JSON_NONE && argand_json_token(p->doc, advance)->number > (double)time_us) break;
        if (step(p, p->next)) fail(p, argand_scene_error(p->scene));
    }
    const ArgandResult r = argand_scene_advance(p->scene, time_us, motion);
    if (r) fail(p, argand_scene_error(p->scene));
    if (p->catalog) catalog_scene_size(p->scene, &p->size);
    return r;
}

ArgandResult player_open(Player *p, const ArgandJson *doc, ArgandTimeUs time_us, ArgandMotionPolicy motion)
{
    if (p->scene) return ARGAND_RESULT_WRONG_PHASE;
    *p = (Player){.doc = doc, .catalog = player_catalog_document(doc)};
    p->steps = argand_json_token(doc, 0)->type == ARGAND_JSON_ARRAY ? 0 : argand_json_field(doc, 0, "steps");
    if (p->steps == ARGAND_JSON_NONE || argand_json_token(doc, p->steps)->type != ARGAND_JSON_ARRAY) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->next = argand_json_first(doc, p->steps);
    const ArgandResult r = create(p);
    return r ? r : player_play(p, time_us, motion);
}

void player_close(Player *p)
{
    if (p->scene) argand_scene_destroy(p->scene);
    p->scene = NULL;
}

ArgandResult player_command(Player *p, ArgandByteView json)
{
    if (!p->catalog) return argand_scene_command(p->scene, json);
    const ArgandResult r = catalog_command(p->scene, json);
    if (!r) catalog_scene_size(p->scene, &p->size);
    return r;
}

ArgandResult player_frame(Player *p, const ArgandFrame **out)
{
    return p->scene ? argand_scene_render(p->scene, p->size, out) : ARGAND_RESULT_WRONG_PHASE;
}

ArgandResult player_dispatch(Player *p, const ArgandEvent *event, bool *consumed)
{
    const ArgandFrame *ignored;
    ArgandDispatchResult routed = {0};
    ArgandEvent at = *event;
    at.at = argand_scene_time(p->scene);
    ArgandResult r = argand_scene_render(p->scene, p->size, &ignored);
    if (!r) r = argand_scene_dispatch(p->scene, &at, (ArgandByteView){0}, NULL, &routed);
    *consumed = !r && routed.consumed;
    return r;
}
