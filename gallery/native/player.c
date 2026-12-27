/* Entry scenes. The vocabulary, the stream registration and the steps of a
 * document are the scene-json runner's own. */
#include "document.h"
#include "runner_streams.h"

#include "catalog.h"
#include "player.h"

#include <stdio.h>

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

static void step(Player *p, uint32_t s)
{
    const ArgandJson *doc = p->doc;
    char why[SCENE_WHY_BYTES];
    const bool command = argand_json_token(doc, s)->type != ARGAND_JSON_OBJECT || argand_json_field(doc, s, "op") != ARGAND_JSON_NONE;
    if (!command) { if (scene_step(p->scene, p->size, doc, s, &p->held, why, sizeof why)) fail(p, why); }
    else if (player_command(p, argand_json_span(doc, s))) fail(p, argand_scene_error(p->scene));
}

ArgandResult player_play(Player *p, ArgandTimeUs time_us, ArgandMotionPolicy motion)
{
    if (!p->scene) return ARGAND_RESULT_WRONG_PHASE;
    for (; p->next != ARGAND_JSON_NONE; p->next = argand_json_after(p->doc, p->steps, p->next)) {
        const uint32_t advance = argand_json_field(p->doc, p->next, "advance");
        if (advance != ARGAND_JSON_NONE && argand_json_token(p->doc, advance)->number > (double)time_us) break;
        step(p, p->next);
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
