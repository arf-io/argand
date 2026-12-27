#ifndef ARGAND_MODEL_MIRROR_INTERNAL_H
#define ARGAND_MODEL_MIRROR_INTERNAL_H

#include <argand/model_view.h>

#include "seen_lights_internal.h"

/* The surface of a model that reflects what stands behind it. The lights are kept as a map of all directions, which is made
 * anew when one of them has changed; a point of the surface looks into it along the way its line of sight is thrown back. */
typedef struct ModelMirror ModelMirror;

/* Look at the lights of `node` as they are at one time, for a picture with this camera. `*mirror` is made when it is not
 * there yet. */
ArgandResult argand_model_mirror_look(ModelMirror **mirror, const ArgandAllocator *allocator, const ArgandModelViewOptions *options,
                                      const ArgandSpatialCamera *camera, const ArgandSpatialProjection *projection, const ArgandNode *node,
                                      SeenLights lights);
void argand_model_mirror_destroy(ModelMirror *mirror);
/* The same number is the same reflection, for the same surface under the same camera. */
uint64_t argand_model_mirror_stamp(const ModelMirror *mirror);
/* The light from a point of the surface: `light` is what it would give without the mirror, and becomes what it gives. All
 * of it is linear and in view space; `base` is the surface's own color, and the normal has the length one. */
void argand_model_mirror_shine(const ModelMirror *mirror, const float at[3], const float normal[3], const float base[3], float light[3]);
/* The same for a color. */
ArgandRgba argand_model_mirror_color(const ModelMirror *mirror, ArgandVec3 at, ArgandVec3 normal, ArgandRgba base, ArgandRgba lit);

/* The normals of a mesh whose vertices lie at `at`: one for each face, or one for each vertex, between its faces. Either may
 * be NULL. What has none is zero. */
void argand_model_normals(const ArgandSpatialMesh *mesh, const ArgandVec3 *at, ArgandVec3 *faces, ArgandVec3 *vertices);

#endif
