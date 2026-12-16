#ifndef ARGAND_SPATIAL_SURFACE_H
#define ARGAND_SPATIAL_SURFACE_H

#include <argand/spatial.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandSpatialSurfaceMotion {
    ArgandVec3 pivot;             /* World-space pivot at time zero. */
    ArgandVec3 linear_velocity;   /* World units per second. */
    ArgandVec3 angular_velocity;  /* World-axis radians per second. */
} ArgandSpatialSurfaceMotion;

typedef struct ArgandSpatialSurfaceSample {
    ArgandVec3 position, velocity;  /* Instantaneous world-space values. */
} ArgandSpatialSurfaceSample;

/* Map geometry from its time-zero world placement at a signed elapsed time. */
ArgandResult argand_spatial_surface_pose(const ArgandSpatialSurfaceMotion *motion, double seconds,
                                         ArgandSpatialTransform *out);
ArgandResult argand_spatial_surface_sample(const ArgandSpatialSurfaceMotion *motion, double seconds,
                                           ArgandVec3 initial_point, ArgandSpatialSurfaceSample *out);

typedef struct ArgandSpatialSweepTriangle {
    ArgandVec3 initial[3];
    ArgandVec3 displacement;    /* Common vertex movement over the interval. */
    uint64_t object_id, primitive_id;
} ArgandSpatialSweepTriangle;

typedef struct ArgandSpatialContact {
    uint64_t object_id, primitive_id;
    size_t triangle_index;
    double fraction;            /* Closed interval [0, 1]. */
    ArgandVec3 position, weights, normal;
} ArgandSpatialContact;

/* Sweep a world-space point from first to last against translating triangles.
 * Closed edges and coplanar contacts count. Exact time ties keep input order.
 * A successful miss writes only found=false. */
ArgandResult argand_spatial_sweep_point(ArgandVec3 first, ArgandVec3 last, const ArgandSpatialSweepTriangle *triangles,
                                        size_t count, bool *found, ArgandSpatialContact *out);

#ifdef __cplusplus
}
#endif
#endif
