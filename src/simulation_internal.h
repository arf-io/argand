#ifndef ARGAND_SIMULATION_INTERNAL_H
#define ARGAND_SIMULATION_INTERNAL_H

#include <argand/simulation.h>
#include <math.h>
#include "fp_environment_internal.h"
#include "spatial_exact_internal.h"

#if defined(__clang__) && !defined(__wasm__)
#pragma STDC FENV_ACCESS ON
#elif defined(_MSC_VER)
#pragma fenv_access(on)
/* The flow's unit-step response of count reservoirs (STEP_EXPONENTIAL). */
double argand_flow_step_response(const ArgandFlow *flow, const double *tau, size_t count, double time, double *rate);

#endif

#define ARGAND_SIMULATION_COORDINATE_LIMIT 1000000.0
#define ARGAND_FLOW_STAGE_TIME_LIMIT UINT64_C(86400000000)
#define ARGAND_SIMULATION_STEP_LIMIT UINT64_C(1000000)

/* Keep exact-arithmetic phases in separate frames so they can reuse stack
 * storage in optimized builds. */
#if defined(_MSC_VER)
#define ARGAND_SIMULATION_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#define ARGAND_SIMULATION_NOINLINE __attribute__((noinline))
#else
#define ARGAND_SIMULATION_NOINLINE
/* The flow's unit-step response of count reservoirs (STEP_EXPONENTIAL). */
double argand_flow_step_response(const ArgandFlow *flow, const double *tau, size_t count, double time, double *rate);

#endif

typedef struct ArgandSimulationDouble { double high, low; } ArgandSimulationDouble;

ArgandSimulationDouble argand_simulation_ratio(const ArgandSpatialExact *n, const ArgandSpatialExact *d);
void argand_simulation_double_exact(ArgandSpatialExact *out, ArgandSimulationDouble value, int power);
void argand_simulation_decay(ArgandSimulationDouble exponent, ArgandSpatialExact *out);
void argand_simulation_small_response(const ArgandSpatialExact *n, const ArgandSpatialExact *d,
                                      ArgandSpatialExact *numerator, ArgandSpatialExact *denominator);
void argand_simulation_loss(const ArgandSpatialExact *numerator, const ArgandSpatialExact *denominator,
                            ArgandSpatialExact *loss, ArgandSpatialExact *unit);
void argand_simulation_exponential_loss(double rate, ArgandTimeUs elapsed, ArgandSpatialExact *loss, ArgandSpatialExact *unit);
bool argand_simulation_valid_body(const ArgandFloatingBody *body);

static inline bool argand_simulation_bounded(double value)
{
    return isfinite(value) && fabs(value) <= ARGAND_SIMULATION_COORDINATE_LIMIT;
}

static inline bool argand_simulation_vector(ArgandVec3 value)
{
    return argand_simulation_bounded(value.x) && argand_simulation_bounded(value.y) &&
        argand_simulation_bounded(value.z);
}

static inline void argand_simulation_product(ArgandSpatialExact *out, double a, double b)
{
    ArgandSpatialExact left, right;
    argand_spatial_exact_number(&left,a,0);
    argand_spatial_exact_number(&right,b,0);
    argand_spatial_exact_multiply(out,&left,&right);
}

static inline void argand_simulation_exact_vec(ArgandVec3 point, ArgandSpatialExact out[3])
{
    argand_spatial_exact_number(&out[0],point.x,0);
    argand_spatial_exact_number(&out[1],point.y,0);
    argand_spatial_exact_number(&out[2],point.z,0);
}

static inline void argand_simulation_accumulate(ArgandSpatialExact *total, const ArgandSpatialExact *value)
{
    ArgandSpatialExact sum;
    argand_spatial_exact_add(&sum,total,value);
    argand_spatial_exact_copy(total,&sum);
}

static inline ArgandResult argand_simulation_finish(const fenv_t *saved, ArgandResult result)
{
    return argand_finish_standard_fp(saved) ? result : ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}

/* The flow's unit-step response of count reservoirs (STEP_EXPONENTIAL). */
double argand_flow_step_response(const ArgandFlow *flow, const double *tau, size_t count, double time, double *rate);

#endif
