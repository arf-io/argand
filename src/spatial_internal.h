#ifndef ARGAND_INTERNAL_SPATIAL_H
#define ARGAND_INTERNAL_SPATIAL_H

#include <argand/spatial.h>
#include "fp_environment_internal.h"
#include <math.h>

static inline bool argand_spatial_finite_vec(ArgandVec3 value)
{
    return isfinite(value.x) && isfinite(value.y) && isfinite(value.z);
}

#endif
