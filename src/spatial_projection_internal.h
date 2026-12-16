#ifndef ARGAND_INTERNAL_SPATIAL_PROJECTION_H
#define ARGAND_INTERNAL_SPATIAL_PROJECTION_H

#if defined(__clang__) && !defined(__wasm__)
#pragma STDC FENV_ACCESS ON
#elif defined(_MSC_VER)
#pragma fenv_access(on)
#endif

#include "spatial_internal.h"
#include "spatial_exact_internal.h"

typedef enum ArgandSpatialPlane {
    ARGAND_SPATIAL_NEAR, ARGAND_SPATIAL_FAR,
    ARGAND_SPATIAL_LEFT, ARGAND_SPATIAL_RIGHT, ARGAND_SPATIAL_BOTTOM, ARGAND_SPATIAL_TOP,
    ARGAND_SPATIAL_WEIGHT_A, ARGAND_SPATIAL_WEIGHT_B, ARGAND_SPATIAL_WEIGHT_C
} ArgandSpatialPlane;

typedef struct ArgandSpatialWeights {
    ArgandSpatialExact value[3];
    ArgandSpatialExact divisor;
} ArgandSpatialWeights;

typedef struct ArgandSpatialScreenBounds {
    ArgandSpatialScreen minimum, maximum;
    bool empty;
} ArgandSpatialScreenBounds;

typedef struct ArgandSpatialScreenRatio {
    ArgandSpatialScreen numerator, denominator;
} ArgandSpatialScreenRatio;

/* What plain doubles, with a bound on their error, can say of a triangle under a ray. Where neither miss nor hit is set,
 * or ranged is not, the exact arithmetic has to decide. [low, high] certainly contains the depth of the hit. */
typedef struct ArgandSpatialEstimate { bool miss, hit, ranged; double low, high; } ArgandSpatialEstimate;
/* The three weights and their sum in pairs of doubles, each with a bound on its error. */
typedef struct ArgandSpatialPair { double high, low; } ArgandSpatialPair;
typedef struct ArgandSpatialQuick { ArgandSpatialPair weight[3], divisor; double error[3], divisor_error; } ArgandSpatialQuick;

ArgandResult argand_spatial_begin_projection(const ArgandSpatialProjection *projection, fenv_t *saved);
static inline ArgandResult argand_spatial_end_projection(const fenv_t *saved, ArgandResult status)
{
    return argand_finish_standard_fp(saved) ? status : ARGAND_RESULT_OUT_OF_RANGE;
}
bool argand_spatial_screen_finite(ArgandSpatialScreen screen);
bool argand_spatial_screen_inside(ArgandSpatialScreen screen);
void argand_spatial_plane_score(const ArgandSpatialProjection *projection, ArgandSpatialPlane plane, ArgandVec3 view,
                             ArgandSpatialExact *out);
bool argand_spatial_intersect_weights(const ArgandSpatialExact first[3], const ArgandSpatialExact second[3],
                                      ArgandSpatialWeights *out);
void argand_spatial_weighted(const ArgandSpatialWeights *weights, double a, double b, double c,
                             ArgandSpatialExact *out);
ArgandVec3 argand_spatial_weights_value(const ArgandSpatialWeights *weights);
void argand_spatial_project_vertex(const ArgandSpatialProjection *projection, const ArgandSpatialExact *x,
                                const ArgandSpatialExact *y, const ArgandSpatialExact *depth,
                                const ArgandSpatialExact *divisor, ArgandSpatialProjected *out);
void argand_spatial_clipped_vertex(const ArgandSpatialProjection *projection, const ArgandVec3 view[3],
                                const ArgandSpatialWeights *weights, ArgandSpatialClipVertex *out);
bool argand_spatial_nearest_weights(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                               const ArgandSpatialPickTriangle *triangles, const ArgandSpatialScreenBounds *bounds,
                               size_t count, size_t *index, ArgandSpatialWeights *selected,
                               ArgandSpatialExact *best_depth);
ArgandSpatialEstimate argand_spatial_estimate(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                                              const ArgandVec3 view[3]);
/* The exact weights of a triangle under a ray; false when the ray misses it. */
bool argand_spatial_ray_weights(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                                const ArgandVec3 view[3], ArgandSpatialWeights *weights);
/* False when the numbers are too large or too small for pairs, or the target has no plain double arithmetic. */
bool argand_spatial_quick_weights(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                                  const ArgandVec3 view[3], ArgandSpatialQuick *out);
/* The weighted mean of a, b and c, rounded to nearest: the same double the exact weights give. False, with nothing
 * written, when the error bound leaves more than one double possible. */
bool argand_spatial_quick_mean(const ArgandSpatialQuick *quick, double a, double b, double c, double *out);
/* Whether a screen position lies outside a triangle's bounds. */
static inline bool argand_spatial_outside(const ArgandSpatialScreenBounds *bounds, ArgandSpatialScreen at)
{
    return bounds->empty || at.x < bounds->minimum.x || at.x > bounds->maximum.x ||
           at.y < bounds->minimum.y || at.y > bounds->maximum.y;
}
/* The nearest hit strictly after (floor depth, floor index) in depth then
 * input order. A NULL floor is the plain nearest search. */
bool argand_spatial_nearest_weights_after(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                               const ArgandSpatialPickTriangle *triangles, const ArgandSpatialScreenBounds *bounds,
                               size_t count, const ArgandSpatialExact *floor_depth,
                               const ArgandSpatialExact *floor_divisor, size_t floor_index, size_t *index,
                               ArgandSpatialWeights *selected, ArgandSpatialExact *best_depth);
/* The same search over an ascending list of candidate triangle indices. */
bool argand_spatial_nearest_candidate(const ArgandSpatialProjection *projection, ArgandSpatialScreenRatio screen,
                               const ArgandSpatialPickTriangle *triangles, const ArgandSpatialScreenBounds *bounds,
                               const uint32_t *candidates, size_t count, const ArgandSpatialExact *floor_depth,
                               const ArgandSpatialExact *floor_divisor, size_t floor_index, size_t *index,
                               ArgandSpatialWeights *selected, ArgandSpatialExact *best_depth);
#endif
