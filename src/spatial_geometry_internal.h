#ifndef ARGAND_INTERNAL_SPATIAL_GEOMETRY_H
#define ARGAND_INTERNAL_SPATIAL_GEOMETRY_H

#include "spatial_exact_internal.h"
#include <argand/spatial.h>

typedef struct ArgandSpatialFraction {
    ArgandSpatialExact numerator, divisor;
} ArgandSpatialFraction;

static inline void argand_spatial_fraction_set(ArgandSpatialFraction *out, double value)
{
    argand_spatial_exact_number(&out->numerator,value,0);
    argand_spatial_exact_number(&out->divisor,1,0);
}

static inline void argand_spatial_fraction_copy(ArgandSpatialFraction *out, const ArgandSpatialFraction *at)
{
    argand_spatial_exact_copy(&out->numerator,&at->numerator);
    argand_spatial_exact_copy(&out->divisor,&at->divisor);
}

static inline int argand_spatial_fraction_order(const ArgandSpatialFraction *a, const ArgandSpatialFraction *b)
{
    return argand_spatial_compare_ratios(&a->numerator,&a->divisor,&b->numerator,&b->divisor);
}

/* Intersect the current interval with a closed linear half-space given
 * by the signed scores at the original endpoints. */
static inline bool argand_spatial_clip_fraction(ArgandSpatialFraction *first, ArgandSpatialFraction *last,
                                                const ArgandSpatialExact *a, const ArgandSpatialExact *b)
{
    if (a->negative && b->negative) return false;
    if (a->negative == b->negative) return true;
    const bool entering = a->negative;
    ArgandSpatialFraction crossing;
    argand_spatial_exact_copy(&crossing.numerator,a);
    crossing.numerator.negative = false;
    argand_spatial_exact_subtract(&crossing.divisor,entering ? b : a,entering ? a : b);
    ArgandSpatialFraction *limit = entering ? first : last;
    const int order = argand_spatial_fraction_order(&crossing,limit);
    if (entering ? order > 0 : order < 0) argand_spatial_fraction_copy(limit,&crossing);
    return argand_spatial_fraction_order(first,last) <= 0;
}

static inline void argand_exact_difference(double a, double b, ArgandSpatialExact *out)
{
    ArgandSpatialExact first, last;
    argand_spatial_exact_number(&first,a,0);
    argand_spatial_exact_number(&last,b,0);
    argand_spatial_exact_subtract(out,&first,&last);
}

static inline void argand_exact_displacement(ArgandVec3 a, ArgandVec3 b, ArgandSpatialExact out[3])
{
    argand_exact_difference(a.x,b.x,&out[0]);
    argand_exact_difference(a.y,b.y,&out[1]);
    argand_exact_difference(a.z,b.z,&out[2]);
}

static inline void argand_exact_determinant(const ArgandSpatialExact *a, const ArgandSpatialExact *b,
                                            const ArgandSpatialExact *c, const ArgandSpatialExact *d,
                                            ArgandSpatialExact *out)
{
    ArgandSpatialExact ad, bc;
    argand_spatial_exact_multiply(&ad,a,d);
    argand_spatial_exact_multiply(&bc,b,c);
    argand_spatial_exact_subtract(out,&ad,&bc);
}

static inline void argand_exact_cross(const ArgandSpatialExact a[3], const ArgandSpatialExact b[3],
                                      ArgandSpatialExact out[3])
{
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned j = (i+1)%3, k = (i+2)%3;
        argand_exact_determinant(&a[j],&a[k],&b[j],&b[k],&out[i]);
    }
}

static inline void argand_exact_dot(const ArgandSpatialExact a[3], const ArgandSpatialExact b[3],
                                    ArgandSpatialExact *out)
{
    argand_spatial_exact_number(out,0,0);
    for (unsigned i = 0; i < 3; ++i) {
        ArgandSpatialExact product, sum;
        argand_spatial_exact_multiply(&product,&a[i],&b[i]);
        argand_spatial_exact_add(&sum,out,&product);
        argand_spatial_exact_copy(out,&sum);
    }
}

static inline void argand_exact_mix(const ArgandSpatialExact *a, const ArgandSpatialExact *b,
                                    const ArgandSpatialFraction *at, ArgandSpatialExact *out)
{
    ArgandSpatialExact before, first, last;
    argand_spatial_exact_subtract(&before,&at->divisor,&at->numerator);
    argand_spatial_exact_multiply(&first,a,&before);
    argand_spatial_exact_multiply(&last,b,&at->numerator);
    argand_spatial_exact_add(out,&first,&last);
}

#endif
