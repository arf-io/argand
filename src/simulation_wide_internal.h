#ifndef ARGAND_INTERNAL_SIMULATION_WIDE_H
#define ARGAND_INTERNAL_SIMULATION_WIDE_H

#include "simulation_internal.h"
#include <string.h>

/* Homogeneous tetrahedral and squared pose expressions can require
 * wider dyadics than spatial queries. The extra width stays local to
 * these simulation operations. */
enum { ARGAND_SIMULATION_WIDE_LIMBS = 1280 };
typedef struct ArgandSimulationWide {
    uint32_t limbs[ARGAND_SIMULATION_WIDE_LIMBS];
    int offset;
    unsigned count;
    bool negative;
} ArgandSimulationWide;

void argand_simulation_wide_number(ArgandSimulationWide *out, double value, int power);
void argand_simulation_wide_copy(ArgandSimulationWide *out, const ArgandSimulationWide *value);
void argand_simulation_wide_add(ArgandSimulationWide *out, const ArgandSimulationWide *a, const ArgandSimulationWide *b);
void argand_simulation_wide_subtract(ArgandSimulationWide *out, const ArgandSimulationWide *a, const ArgandSimulationWide *b);
void argand_simulation_wide_multiply(ArgandSimulationWide *out, const ArgandSimulationWide *a, const ArgandSimulationWide *b);
double argand_simulation_wide_quotient(const ArgandSimulationWide *n, const ArgandSimulationWide *d);
unsigned argand_simulation_multiply_limbs(uint32_t *out, const uint32_t *a, unsigned a_count,
                                          const uint32_t *b, unsigned b_count);
int argand_simulation_compare_limbs(const uint32_t *a, unsigned a_count, int a_offset,
                                    const uint32_t *b, unsigned b_count, int b_offset);
bool argand_simulation_norm_within(const ArgandSpatialExact n[3], const ArgandSpatialExact *limit);
double argand_simulation_round_norm(const ArgandSpatialExact n[3], const ArgandSpatialExact *unit, double estimate);
double argand_simulation_round_parallel_angle(const ArgandSpatialExact n[3], const ArgandSpatialExact *unit,
                                              const ArgandSpatialExact *initial, double angle_sum,
                                              bool opposite, bool *reversed);
void argand_simulation_angle_residual(const ArgandSpatialExact n[3], const ArgandSpatialExact *unit,
                                      const ArgandSpatialExact *initial, double angle_sum, ArgandSpatialExact *out);
void argand_simulation_tiny_vector(const ArgandSpatialExact turn[3], ArgandVec3 initial_axis, double angle,
                                   const ArgandSpatialExact *unit, ArgandSpatialExact out[3]);
double argand_simulation_round_tiny_angle(const ArgandSpatialExact turn[3], ArgandVec3 initial_axis, double angle,
                                          const ArgandSpatialExact *unit, double estimate);

static inline void argand_simulation_widen(ArgandSimulationWide *out, const ArgandSpatialExact *value)
{
    out->offset = value->offset;
    out->count = value->count;
    out->negative = value->negative;
    memcpy(out->limbs,value->limbs,value->count*sizeof(value->limbs[0]));
}

#endif
