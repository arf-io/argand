#ifndef ARGAND_SCENE_BACKDROP_H
#define ARGAND_SCENE_BACKDROP_H

#include <argand/backdrop.h>
#include <argand/scene.h>
#include "inner_names.h"

/* The backdrop layer table and its reader, shared by the scene ops of the
 * spatial library (backdrop, layer-view) and of the simulation library
 * (simulation-view environment): fields, starfields, cells and paints whose
 * formulas are the backdrop-field, -stars, -cells and -paint providers.
 * Defined in scene_spatial.c. */
extern const ArgandSceneField scene_backdrop_layer_fields[5];
ArgandResult scene_backdrop_layers(ArgandSceneContext *c, ArgandSceneArg list, ArgandBackdropLayer **out, size_t *count);

#endif
