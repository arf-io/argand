/* The scene a catalog host uses: the stock and library vocabularies, every
 * stream's named callbacks the build has, and the catalog vocabulary over them. */
#include "vocabulary.h"
#include "catalog.h"

#include "streams.h"

#include <argand/scene_graph.h>
#include <argand/scene_spatial.h>
#ifdef SCENE_JSON_FLOAT
#include <argand/scene_simulation.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ArgandResult catalog_register_all(ArgandScene *scene)
{
    ArgandResult r = argand_scene_register_stock(scene);
    if (!r) r = argand_scene_register_spatial(scene);
    if (!r) r = argand_scene_register_graph(scene);
#ifdef SCENE_JSON_CORE
    if (!r) r = register_text_stream(scene);
    if (!r) r = register_prompt_stream(scene);
    if (!r) r = register_graph_stream(scene);
    if (!r) r = register_stage_stream(scene);
#endif
#ifdef SCENE_JSON_WINDOW
    if (!r) r = register_window_stream(scene);
#endif
#ifdef SCENE_JSON_WEATHER
    if (!r) r = register_weather_stream(scene);
#endif
#ifdef SCENE_JSON_SKY
    if (!r) r = register_sky_stream(scene);
#endif
#ifdef SCENE_JSON_FLOAT
    if (!r) r = argand_scene_register_simulation(scene);
    if (!r) r = register_float_stream(scene);
#endif
    return r ? r : catalog_register_vocabulary(scene);
}

ArgandResult catalog_register_vocabulary(ArgandScene *scene)
{
    CatalogMaterialStatic material_static = NULL;
    ArgandResult r = catalog_register(scene);
    if (!r) r = catalog_register_world(scene);
#ifdef SCENE_JSON_CORE
    if (!r) r = catalog_register_core(scene);
    if (!r) r = catalog_register_text(scene);
    if (!r) r = catalog_register_assets(scene, &material_static);
    if (!r) r = catalog_register_prompt(scene);
    if (!r) r = catalog_register_stage(scene);
#endif
#ifdef SCENE_JSON_WINDOW
    if (!r) r = catalog_register_window(scene, material_static);
#endif
#ifdef SCENE_JSON_WEATHER
    if (!r) r = catalog_register_weather(scene);
#endif
#ifdef SCENE_JSON_SKY
    if (!r) r = catalog_register_sky(scene);
#endif
#ifdef SCENE_JSON_FLOAT
    if (!r) r = catalog_register_float(scene, material_static);
#endif
    return r;
}

ArgandResult catalog_start(ArgandScene *scene, double seed)
{
    char text[160];
    snprintf(text, sizeof text, "[{\"op\":\"resize\"},{\"op\":\"catalog.shell\",\"id\":\"old.shell\",\"seed\":%.0f},{\"op\":\"resize\"}]", seed);
    return argand_scene_command(scene, (ArgandByteView){text, strlen(text)});
}

ArgandSceneOptions catalog_scene_options(void)
{
    /* The catalog clock: 120 value steps a second, advances committed
     * every 240 steps; its JSON limits are larger than the stock ones. */
    return (ArgandSceneOptions){.steps_per_second = 120, .advance_chunk_steps = 240, .elements = 4096,
                                .json = {.bytes = 0, .tokens = 1u << 20, .depth = 0}};
}

/* The catalog time op is the host's advance. */
static bool is_op(const ArgandJson *j, uint32_t token, const char *name)
{
    const uint32_t op = argand_json_field(j, token, "op");
    return op != ARGAND_JSON_NONE && argand_json_string_equal(j, op, name);
}

ArgandResult catalog_command(ArgandScene *scene, ArgandByteView json)
{
    ArgandJson *j;
    const ArgandSceneOptions options = catalog_scene_options();
    if (argand_json_parse(NULL, json, &options.json, &j, NULL)) return argand_scene_command(scene, json);
    ArgandResult r;
    if (argand_json_token(j, 0)->type == ARGAND_JSON_OBJECT && is_op(j, 0, "time")) {
        const uint32_t at = argand_json_field(j, 0, "timeUs");
        const double t = at != ARGAND_JSON_NONE ? argand_json_token(j, at)->number : -1;
        r = t >= 0 ? argand_scene_advance(scene, (ArgandTimeUs)t, ARGAND_MOTION_FULL) : argand_scene_command(scene, json);
    } else r = argand_scene_command(scene, json);
    argand_json_destroy(j);
    return r;
}

ArgandResult catalog_scene_size(ArgandScene *scene, ArgandCellSize *out)
{
    *out = (ArgandCellSize){160, 48};
    ArgandJsonWriter *w;
    ArgandResult r = argand_json_writer_create(NULL, 0, &w);
    if (!r) r = argand_scene_info(scene, w);
    ArgandJson *j = NULL;
    const ArgandSceneOptions options = catalog_scene_options();
    if (!r) r = argand_json_parse(NULL, argand_json_writer_view(w), &options.json, &j, NULL);
    const uint32_t elements = r ? ARGAND_JSON_NONE : argand_json_field(j, 0, "elements");
    if (elements != ARGAND_JSON_NONE)
        for (uint32_t e = argand_json_first(j, elements); e != ARGAND_JSON_NONE; e = argand_json_after(j, elements, e)) {
            if (!argand_json_string_equal(j, argand_json_field(j, e, "id"), "old.resize")) continue;
            const uint32_t args = argand_json_field(j, e, "args");
            const uint32_t width = argand_json_field(j, args, "width"), height = argand_json_field(j, args, "height");
            if (width != ARGAND_JSON_NONE) out->columns = (uint32_t)argand_json_token(j, width)->number;
            if (height != ARGAND_JSON_NONE) out->rows = (uint32_t)argand_json_token(j, height)->number;
        }
    argand_json_destroy(j);
    argand_json_writer_destroy(w);
    return r;
}
