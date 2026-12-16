#include "simulation_internal.h"
#include "argand_math.h"

static const double radians_per_turn = 0x1.921fb54442d18p+2;

typedef struct WaveSum {
    ArgandSpatialExact height, dx, dz, velocity, laplacian;
} WaveSum;

static void wave_trig(ArgandWaterWave wave, ArgandPoint xz, double seconds, double *sine, double *cosine)
{
    ArgandSpatialExact x, z, time, phase, position, shifted, turns, one;
    argand_simulation_product(&x,wave.cycles_per_unit.x,xz.x);
    argand_simulation_product(&z,wave.cycles_per_unit.y,xz.y);
    argand_simulation_product(&time,wave.cycles_per_second,seconds);
    argand_spatial_exact_number(&phase,wave.phase_turns,0);
    argand_spatial_exact_add(&position,&x,&z);
    argand_spatial_exact_subtract(&shifted,&position,&time);
    argand_spatial_exact_add(&turns,&shifted,&phase);
    argand_spatial_exact_number(&one,1,0);

    /* The bounded quarter index fits exactly in binary64. Subtract it
     * before rounding the angle so cancellation retains small residuals. */
    const double quarters = nearbyint(4*argand_spatial_exact_quotient(&turns,&one));
    ArgandSpatialExact origin, residual, factor, radians;
    argand_spatial_exact_number(&origin,quarters,-2);
    argand_spatial_exact_subtract(&residual,&turns,&origin);
    argand_spatial_exact_number(&factor,radians_per_turn,0);
    argand_spatial_exact_multiply(&radians,&residual,&factor);
    const double angle = argand_spatial_exact_quotient(&radians,&one);
    const double s = argand_sin(angle), c = argand_cos(angle);
    const unsigned quadrant = (unsigned)((uint64_t)(int64_t)quarters & UINT64_C(3));
    switch (quadrant) {
    case 0: *sine = s; *cosine = c; break;
    case 1: *sine = c; *cosine = -s; break;
    case 2: *sine = -s; *cosine = -c; break;
    default: *sine = -c; *cosine = s; break;
    }
}

static void wave_accumulate(WaveSum *sum, ArgandWaterWave wave, double sine, double cosine)
{
    ArgandSpatialExact height, slope, kx, kz, frequency, contribution;
    argand_simulation_product(&height,wave.amplitude,cosine);
    argand_simulation_product(&slope,-wave.amplitude,sine);
    argand_spatial_exact_number(&kx,wave.cycles_per_unit.x,0);
    argand_spatial_exact_number(&kz,wave.cycles_per_unit.y,0);
    argand_spatial_exact_number(&frequency,-wave.cycles_per_second,0);

    argand_simulation_accumulate(&sum->height,&height);
    argand_spatial_exact_multiply(&contribution,&slope,&kx);
    argand_simulation_accumulate(&sum->dx,&contribution);
    argand_spatial_exact_multiply(&contribution,&slope,&kz);
    argand_simulation_accumulate(&sum->dz,&contribution);
    argand_spatial_exact_multiply(&contribution,&slope,&frequency);
    argand_simulation_accumulate(&sum->velocity,&contribution);

    ArgandSpatialExact x_squared, z_squared, wave_number_squared;
    argand_spatial_exact_multiply(&x_squared,&kx,&kx);
    argand_spatial_exact_multiply(&z_squared,&kz,&kz);
    argand_spatial_exact_add(&wave_number_squared,&x_squared,&z_squared);
    argand_spatial_exact_multiply(&contribution,&height,&wave_number_squared);
    argand_spatial_exact_negate(&contribution);
    argand_simulation_accumulate(&sum->laplacian,&contribution);
}

static double wave_round(const ArgandSpatialExact *sum, const ArgandSpatialExact *factor,
                         const ArgandSpatialExact *one)
{
    ArgandSpatialExact scaled;
    argand_spatial_exact_multiply(&scaled,sum,factor);
    return argand_spatial_exact_quotient(&scaled,one);
}

ArgandResult argand_water_wave_sample(const ArgandWaterWave *waves, size_t count, ArgandPoint xz,
                               double seconds, ArgandWaterWaveSample *out)
{
    if (!out || (count && !waves)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > ARGAND_WATER_MAX_WAVES) return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!argand_simulation_bounded(xz.x) || !argand_simulation_bounded(xz.y) ||
        !argand_simulation_bounded(seconds))
        return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    WaveSum sum = {0};
    for (size_t i = 0; i < count; ++i) {
        const ArgandWaterWave w = waves[i];
        if (!argand_simulation_bounded(w.amplitude) || !argand_simulation_bounded(w.cycles_per_unit.x) ||
            !argand_simulation_bounded(w.cycles_per_unit.y) || !argand_simulation_bounded(w.cycles_per_second) ||
            !argand_simulation_bounded(w.phase_turns))
            return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
        double sine, cosine;
        wave_trig(w,xz,seconds,&sine,&cosine);
        wave_accumulate(&sum,w,sine,cosine);
    }
    /* Apply the common turn-to-radian factors after summing each field. */
    ArgandSpatialExact one, radians, radians_squared;
    argand_spatial_exact_number(&one,1,0);
    argand_spatial_exact_number(&radians,radians_per_turn,0);
    argand_spatial_exact_multiply(&radians_squared,&radians,&radians);
    ArgandWaterWaveSample result = {
        .height = argand_spatial_exact_quotient(&sum.height,&one),
        .gradient = {wave_round(&sum.dx,&radians,&one),wave_round(&sum.dz,&radians,&one)},
        .vertical_velocity = wave_round(&sum.velocity,&radians,&one),
        .laplacian = wave_round(&sum.laplacian,&radians_squared,&one),
    };
    const double length = sqrt(1.0 + result.gradient.x*result.gradient.x + result.gradient.y*result.gradient.y);
    result.normal = (ArgandVec3){-result.gradient.x/length,1.0/length,-result.gradient.y/length};
    const ArgandResult status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
    if (status == ARGAND_RESULT_OK) *out = result;
    return status;
}
