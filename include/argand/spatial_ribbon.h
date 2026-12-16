#ifndef ARGAND_SPATIAL_RIBBON_H
#define ARGAND_SPATIAL_RIBBON_H

#include <argand/numeric.h>
#include <argand/spatial.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandRibbonInterpolation {
    ARGAND_RIBBON_LINEAR,          /* The points themselves. */
    ARGAND_RIBBON_CATMULL_ROM      /* subdivisions samples per segment of a uniform
                                    * Catmull-Rom spline through the points. */
} ArgandRibbonInterpolation;

/* A flat strip of constant or per-point width along a polyline. Each
 * point is offset both ways along the side direction cross(up, tangent),
 * normalized; interior and closed points use the normalized sum of the
 * neighbouring sides, scaled by 1 / alignment to keep the edges parallel
 * (a miter). Zero fields select width 1, up +Y and miter_limit 4. */
typedef struct ArgandRibbonOptions {
    const ArgandVec3 *points;
    size_t count;                  /* At least 2, or 3 when closed. */
    const double *widths;          /* One per point, or NULL to use width. */
    double width;
    ArgandVec3 up;
    bool closed;
    double miter_limit;            /* Largest 1 / alignment accepted. */
    /* Catmull-Rom replaces the polyline before the strip is built: segment
     * i from point i to i + 1 is sampled at k / subdivisions for k in
     * 0 .. subdivisions - 1, with sample 0 the point itself; an open curve
     * repeats its end points as the outer controls and ends on its last
     * point. Widths interpolate linearly along each segment. Zero
     * subdivisions selects 8; at most 64. Linear requires zero. */
    ArgandRibbonInterpolation interpolation;
    uint32_t subdivisions;
    /* The square root that normalizes directions comes from math; its stock
     * is the C library's. argand_newton_sqrt in numeric.h gives pinned results. */
    const ArgandMath *math;
} ArgandRibbonOptions;

/* Two triangles per (sampled) segment i to next: (left_i, right_i, left_next) and
 * (right_i, right_next, left_next), as consecutive vertex triples. The
 * capacity counts vertices; NULL or too little space writes only the
 * required count with INSUFFICIENT_BUFFER. A zero-length segment, one
 * parallel to up, a reversal or a miter beyond the limit is
 * INVALID_ARGUMENT. */
ArgandResult argand_ribbon_triangles(const ArgandRibbonOptions *options, ArgandVec3 *vertices, size_t capacity, size_t *count);

#ifdef __cplusplus
}
#endif
#endif
