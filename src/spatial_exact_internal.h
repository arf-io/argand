#ifndef ARGAND_INTERNAL_SPATIAL_EXACT_H
#define ARGAND_INTERNAL_SPATIAL_EXACT_H

#include <stdbool.h>
#include <stdint.h>

/* Values are signed dyadic integers with a shared exponent in limbs.
 * Ordinary expressions and quotient midpoint tests have at most seven
 * binary64 factors, spanning 14686 bits plus room for sums and alignment.
 * Comparing two ratios uses a separate double-width product. */
enum { ARGAND_SPATIAL_EXACT_LIMBS = 480 };
typedef struct ArgandSpatialExact {
    uint32_t limbs[ARGAND_SPATIAL_EXACT_LIMBS];
    int offset;
    unsigned count;
    bool negative;
} ArgandSpatialExact;

void argand_spatial_exact_number(ArgandSpatialExact *out, double value, int power);
void argand_spatial_exact_copy(ArgandSpatialExact *out, const ArgandSpatialExact *value);
void argand_spatial_exact_add(ArgandSpatialExact *out, const ArgandSpatialExact *a, const ArgandSpatialExact *b);
void argand_spatial_exact_subtract(ArgandSpatialExact *out, const ArgandSpatialExact *a, const ArgandSpatialExact *b);
void argand_spatial_exact_multiply(ArgandSpatialExact *out, const ArgandSpatialExact *a, const ArgandSpatialExact *b);
int argand_spatial_exact_compare(const ArgandSpatialExact *a, const ArgandSpatialExact *b);
int argand_spatial_exact_compare_scaled(const ArgandSpatialExact *a, const ArgandSpatialExact *b, double scale);
int argand_spatial_compare_ratios(const ArgandSpatialExact *a, const ArgandSpatialExact *a_divisor,
                                  const ArgandSpatialExact *b, const ArgandSpatialExact *b_divisor);
double argand_spatial_exact_quotient(const ArgandSpatialExact *numerator, const ArgandSpatialExact *denominator);

static inline int argand_spatial_exact_sign(const ArgandSpatialExact *value)
{
    return value->count ? (value->negative ? -1 : 1) : 0;
}

static inline void argand_spatial_exact_negate(ArgandSpatialExact *value)
{
    if (value->count) value->negative = !value->negative;
}

#endif
