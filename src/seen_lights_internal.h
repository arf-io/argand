#ifndef ARGAND_SEEN_LIGHTS_INTERNAL_H
#define ARGAND_SEEN_LIGHTS_INTERNAL_H

#include "component_internal.h"

/* What a mirror sees of a component that stands behind it (ArgandNode.lights): its ground, and its lights, which are so far
 * away that only their direction counts. A direction is one of the component's own space; right, up and backward are the
 * axes of its camera in there, by which it is turned to the screen. */
typedef struct SeenLights {
    /* Given. */
    ArgandCellSize size;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
    ArgandResult (*light)(void *user, ArgandVec3 toward, ArgandRgba color, double alpha);
    void *user;
    /* Told. */
    ArgandRgba ground;
    ArgandVec3 right, up, backward;
} SeenLights;

#endif
