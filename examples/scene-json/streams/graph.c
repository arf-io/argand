/* The graph-3d example's formulas: its numeric kernels, the depth-faded
 * cards (params {"source": bool} selects compact cards), the stars under
 * the graph, and the chrome's caret and header fill. */
#include "streams.h"

#include "../../graph-3d/graph3d_art.h"

#include <stdlib.h>

static ArgandResult math(void *instance, void *record)
{
    (void)instance;
    *(ArgandMath *)record = (ArgandMath){.sine = graph3d_table_sin, .cosine = graph3d_table_cos, .square_root = graph3d_newton_sqrt};
    return ARGAND_RESULT_OK;
}

static ArgandResult make_cards(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    bool *source = malloc(sizeof *source);
    if (!source) return ARGAND_RESULT_ALLOCATION_FAILED;
    const uint32_t field = params ? argand_json_field(params, at, "source") : ARGAND_JSON_NONE;
    *source = field != ARGAND_JSON_NONE && argand_json_token(params, field)->type == ARGAND_JSON_TRUE;
    *instance = source;
    return ARGAND_RESULT_OK;
}

static void release(void *user, void *instance) { (void)user; free(instance); }

ArgandResult register_graph_stream(ArgandScene *scene)
{
    static bool flat = false;
    const ArgandSceneCallback callbacks[] = {
        {.name = "graph3d-math", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))math, .signature = "graph-math",
         .help = "The example's table sine and cosine and Newton square root."},
        {.name = "graph3d-cards", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))graph3d_fade_card,
         .signature = "graph-card", .user = &flat, .make = make_cards, .release = release,
         .help = "Cards fade with depth; params {source} gives the compact source cards."},
        {.name = "graph3d-sky", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))graph3d_draw_sky,
         .signature = "graph-underlay", .help = "The environment's stars around the recipe's camera."},
        {.name = "graph3d-breathe", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))graph3d_breathe,
         .signature = "caret-style", .help = "The compact caret's breathing tint, table sine."},
        {.name = "graph3d-header", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = {.before = graph3d_header_fill},
         .help = "0x0b1118 mixed in at 0.9 with tinted ink, beneath a node."},
    };
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; !r && i < sizeof callbacks / sizeof *callbacks; i++) r = argand_scene_register_callback(scene, &callbacks[i]);
    return r;
}
