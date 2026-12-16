#ifndef SCENE_JSON_STREAMS_H
#define SCENE_JSON_STREAMS_H

/* Each stream's named callbacks: the same formulas its C example uses,
 * compiled from that example's own sources. */
#include <argand/scene.h>

#include <stdbool.h>

ArgandResult register_text_stream(ArgandScene *scene);
ArgandResult register_prompt_stream(ArgandScene *scene);
ArgandResult register_graph_stream(ArgandScene *scene);
ArgandResult register_stage_stream(ArgandScene *scene);
ArgandResult register_window_stream(ArgandScene *scene);
ArgandResult register_weather_stream(ArgandScene *scene);
ArgandResult register_sky_stream(ArgandScene *scene);
ArgandResult register_float_stream(ArgandScene *scene);

/* Parameter helpers for callback factories. at is the params object. */
const char *param_text(const ArgandJson *params, uint32_t at, const char *name, char *buffer, size_t size);
bool param_number(const ArgandJson *params, uint32_t at, const char *name, double *out);

#endif
