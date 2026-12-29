#ifndef ARGAND_INTERNAL_SIMULATION_HULL_H
#define ARGAND_INTERNAL_SIMULATION_HULL_H

#include "simulation_internal.h"
#include "simulation_wide_internal.h"
#include "spatial_geometry_internal.h"
#include "spatial_internal.h"

struct ArgandHull {
    ArgandAllocator allocator;
    size_t bytes, vertex_count, triangle_count;
    ArgandVec3 *vertices;          /* Both after the record, in its own block. */
    ArgandHullTriangle *triangles;
    ArgandVec3 origin; /* Exact shift applied before clipping. */
    ArgandSpatialExact six_volume;
    double volume;
};

typedef struct ArgandHullMeasure {
    ArgandSpatialExact six_volume, moment[3]; /* Six times volume, 24 times first moment. */
} ArgandHullMeasure;

typedef struct ArgandHullExactVertex {
    ArgandSpatialExact coordinate[3], divisor;
} ArgandHullExactVertex;

typedef struct ArgandHullTetraScratch {
    ArgandSimulationWide determinant, ab, cd, divisor;
    ArgandSimulationWide pair, first, second, sum;
} ArgandHullTetraScratch;

typedef struct ArgandHullInteger {
    uint32_t *limbs;
    size_t capacity;
    unsigned count;
    int offset;
} ArgandHullInteger;

typedef struct ArgandHullRefinement {
    ArgandAllocator allocator;
    ArgandResult status;
    ArgandHullInteger numerator, denominator, work[3];
} ArgandHullRefinement;

static inline void argand_hull_normal(ArgandVec3 a, ArgandVec3 b, ArgandVec3 c, ArgandSpatialExact out[3])
{
    ArgandSpatialExact ab[3], ac[3];
    argand_exact_displacement(b,a,ab);
    argand_exact_displacement(c,a,ac);
    argand_exact_cross(ab,ac,out);
}

ArgandResult argand_hull_body_transform(const ArgandFloatingBody *body, ArgandSpatialTransform *out);
void argand_hull_measure_tetra(ArgandHullMeasure *measure, ArgandVec3 base, ArgandVec3 a, ArgandVec3 b, ArgandVec3 c);
bool argand_hull_measure_exact(ArgandHullMeasure *measure, ArgandHullRefinement *refinement,
                            const ArgandHullExactVertex *vertices[4], ArgandHullTetraScratch *work);
bool argand_hull_refine_add(ArgandHullRefinement *refinement, const ArgandSpatialExact *volume);
bool argand_hull_refine_order(ArgandHullRefinement *refinement, const ArgandSpatialExact *threshold, int *order);
void argand_hull_refine_clear(ArgandHullRefinement *refinement);
int argand_hull_orientation_2d(ArgandPoint a, ArgandPoint b, ArgandPoint c);
bool argand_hull_overlap_2d(const ArgandPoint a[3], const ArgandPoint b[3]);

#endif
