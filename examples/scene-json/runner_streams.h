#ifndef SCENE_JSON_RUNNER_STREAMS_H
#define SCENE_JSON_RUNNER_STREAMS_H

#include "streams/streams.h"

#include <argand/scene_graph.h>
#include <argand/scene_spatial.h>
#ifdef SCENE_JSON_FLOAT
#include <argand/scene_simulation.h>
#endif

/* What the runner knows beside the stock ops: spatial, graph, and the formulas of the example streams this build was
 * made with (SCENE_JSON_<NAME>). Streams whose sources link together share one build of the runner; the others define
 * the same helper names and get their own. The Galleries take it from here too, with every stream at once. */
static ArgandResult register_streams(ArgandScene *scene)
{
    ArgandResult r = argand_scene_register_spatial(scene);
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
    return r;
}

#endif
