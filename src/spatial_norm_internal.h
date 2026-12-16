#ifndef ARGAND_INTERNAL_SPATIAL_NORM_H
#define ARGAND_INTERNAL_SPATIAL_NORM_H

#include "scaled_sum_internal.h"

#include <limits.h>
#include "argand_math.h"

static inline ArgandScaledSum argand_spatial_difference(double a, double b)
{
    ArgandScaledSum result = {0};
    argand_scaled_add(&result, argand_scaled_term(a, 0));
    argand_scaled_add(&result, argand_scaled_term(-b, 0));
    return result;
}

static inline void argand_spatial_add_square(ArgandScaledSum *out, const ArgandScaledSum *value, int sign)
{
    for (size_t i = 0; i < value->count; ++i) {
        ArgandScaledTerm factor = value->partials[i];
        factor.fraction *= sign;
        argand_scaled_add_sum(out, value, factor);
    }
}

static inline ArgandScaledSum argand_spatial_norm_squared(const ArgandScaledSum components[3])
{
    ArgandScaledSum squared = {0};
    for (size_t i = 0; i < 3; ++i) argand_spatial_add_square(&squared, &components[i], 1);
    return squared;
}

static inline int argand_spatial_length_order(const ArgandScaledSum *squared, double prefix,
                                              ArgandScaledTerm a, ArgandScaledTerm b)
{
    ArgandScaledSum distance = {0};
    --a.exponent;
    --b.exponent;
    argand_scaled_add(&distance, a);
    argand_scaled_add(&distance, b);
    argand_scaled_add(&distance, argand_scaled_term(-prefix, 0));
    if (!distance.count || distance.partials[distance.count-1].fraction < 0) return 1;
    ArgandScaledSum residual = *squared;
    argand_spatial_add_square(&residual, &distance, -1);
    if (!residual.count) return 0;
    return residual.partials[residual.count-1].fraction > 0 ? 1 : -1;
}

/* Round prefix + sqrt(squared) once. Compare neighboring midpoints by
 * squaring their exact difference from prefix, including the overflow
 * midpoint between DBL_MAX and the next theoretical binary64 value. */
static inline double argand_spatial_round_length(const ArgandScaledSum *squared, double prefix)
{
    if (!squared->count) return prefix;
    ArgandScaledTerm estimate = argand_scaled_value(squared);
    const double root = estimate.exponent % 2 ? sqrt(estimate.fraction*2) : sqrt(estimate.fraction);
    if (estimate.exponent % 2) --estimate.exponent;
    const double rough = prefix + scalbn(root, estimate.exponent/2);
    double candidate = isfinite(rough) ? rough : DBL_MAX;
    for (;;) {
        const ArgandScaledTerm middle = argand_scaled_term(candidate, 0);
        const bool odd = odd_significand(candidate);
        if (candidate > 0) {
            const double lower = nextafter(candidate, 0);
            const int order = argand_spatial_length_order(squared, prefix, argand_scaled_term(lower, 0), middle);
            if (order < 0 || (order == 0 && odd)) {
                candidate = lower;
                continue;
            }
        }
        const double upper = nextafter(candidate, INFINITY);
        const ArgandScaledTerm next = isfinite(upper) ? argand_scaled_term(upper, 0) :
                                                   (ArgandScaledTerm){.5, DBL_MAX_EXP+1};
        const int order = argand_spatial_length_order(squared, prefix, middle, next);
        if (order < 0 || (order == 0 && !odd)) return candidate;
        if (!isfinite(upper)) return upper;
        candidate = upper;
    }
}

static inline bool argand_spatial_unit_terms(const ArgandScaledTerm components[3], ArgandVec3 *out)
{
    int exponent = INT_MIN;
    for (size_t i = 0; i < 3; ++i)
        if (components[i].fraction && components[i].exponent > exponent) exponent = components[i].exponent;
    if (exponent == INT_MIN) return false;
    double values[3];
    for (size_t i = 0; i < 3; ++i)
        values[i] = scalbn(components[i].fraction, components[i].exponent-exponent);
    const double norm = argand_hypot(argand_hypot(values[0], values[1]), values[2]);
    *out = (ArgandVec3){values[0]/norm, values[1]/norm, values[2]/norm};
    return true;
}

static inline bool argand_spatial_unit_sums(const ArgandScaledSum sums[3], ArgandVec3 *out)
{
    const ArgandScaledTerm components[] = {argand_scaled_value(&sums[0]), argand_scaled_value(&sums[1]),
                                           argand_scaled_value(&sums[2])};
    return argand_spatial_unit_terms(components, out);
}

#endif
