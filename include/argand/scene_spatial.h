#ifndef ARGAND_SCENE_SPATIAL_H
#define ARGAND_SCENE_SPATIAL_H

#include <argand/scene.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The spatial library's scene vocabulary, registered from outside the core
 * through the public scene API: mesh and image resources, the model view,
 * the 3D graph scene, backdrops with starfields and fields, camera poses
 * from rigs and flight plans, and the layer view (a layer raster drawn by
 * formulas and resolved into the node's cells). See docs/SCENE.md. */
ArgandResult argand_scene_register_spatial(ArgandScene *scene);

#ifdef __cplusplus
}
#endif
#endif
