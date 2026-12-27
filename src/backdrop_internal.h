#ifndef ARGAND_BACKDROP_INTERNAL_H
#define ARGAND_BACKDROP_INTERNAL_H

#include <argand/backdrop.h>

#include "seen_lights_internal.h"

/* The stars of a backdrop, in every direction from its camera, with their looks and their twinkle at the view's time. The
 * other layers, streaks, and a starfield's own projection and mask are of the picture in front of the viewer and are left out. */
ArgandResult argand_backdrop_lights(const ArgandBackdropLayer *layers, size_t count, const ArgandBackdropView *view, SeenLights *lights);

#endif
