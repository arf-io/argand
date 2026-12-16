#include <argand/animation.h>
#include "fp_environment_internal.h"
#include "scaled_ticks_internal.h"
#include "spring_range_internal.h"
#include "argand_math.h"

static bool spring_valid(const ArgandSpring *spring)
{
    return spring && spring->tuning.response_us &&
        isfinite(spring->tuning.position_tolerance) && spring->tuning.position_tolerance > 0 &&
        isfinite(spring->tuning.velocity_tolerance) && spring->tuning.velocity_tolerance > 0 &&
        isfinite(spring->initial_value) && isfinite(spring->initial_velocity) &&
        isfinite(spring->target) && isfinite(spring->settling_age) && spring->settling_age >= 1;
}

static double settling_bound(ArgandScaledTerm envelope, double tolerance)
{
    if (!envelope.fraction) return 1;
    const ArgandScaledTerm half = argand_scaled_term(tolerance, -1);
    const double logarithm = argand_log(envelope.fraction / half.fraction) +
        (envelope.exponent - half.exponent) * 0.69314718055994530942;
    return (4.0 / 3.0) * logarithm;
}

static ArgandScaledSum spring_displacement(const ArgandSpring *spring)
{
    ArgandScaledSum displacement = {0};
    argand_scaled_add(&displacement, argand_scaled_term(spring->initial_value, 0));
    argand_scaled_add(&displacement, argand_scaled_term(-spring->target, 0));
    return displacement;
}

static double spring_settling_age(const ArgandSpring *spring)
{
    const double rate = 1000000.0 / (double)spring->tuning.response_us;
    const ArgandScaledTerm speed = argand_scaled_term(fabs(spring->initial_velocity), 0);
    const ArgandScaledSum difference = spring_displacement(spring);
    const ArgandScaledTerm distance = argand_scaled_value(&difference);
    /* (1+u)exp(-u/4) <= 2 and u exp(-u/4) <= 2 for all u >= 0.
     * Bound the residual and derivative by constants times exp(-3u/4).
     * This gives one fixed settling boundary for out-of-order sampling. */
    ArgandScaledSum position_bound = {0}, speed_bound = {0};
    argand_scaled_add(&position_bound, argand_scaled_term(fabs(distance.fraction), distance.exponent + 1));
    argand_scaled_add_product(&position_bound, speed, argand_scaled_term(2 / rate, 0));
    argand_scaled_add_product(&speed_bound, argand_scaled_term(fabs(distance.fraction), distance.exponent),
                              argand_scaled_term(2 * rate, 0));
    argand_scaled_add(&speed_bound, argand_scaled_term(speed.fraction, speed.exponent + 1));
    const double age = fmax(settling_bound(argand_scaled_value(&position_bound),
                                          spring->tuning.position_tolerance),
                            settling_bound(argand_scaled_value(&speed_bound),
                                          spring->tuning.velocity_tolerance));
    /* At 1600 both residuals are below half the least positive binary64
     * tolerance, even with maximum inputs and any allowed time constant. */
    return fmin(1600, fmax(1, age));
}

/* 1 - (1+u)exp(-u). Near zero, sum the integrated exponential series so
 * the O(u^2) position change survives cancellation of the linear terms. */
static double initial_blend(double u)
{
    double term = 0.5;
    double sum = term;
    for (int n = 1; n <= 10; ++n) {
        term *= -u * (n + 1) / (n * (n + 2));
        sum += term;
    }
    return u * u * sum;
}

static void add_million_ticks(ArgandScaledSum *sum, double value, uint64_t a, uint64_t b)
{
    /* Each sum has at most 33 bits. Multiplication by one million adds
     * at most 20 bits, so each part is exactly representable in binary64. */
    const uint64_t low = (uint64_t)(uint32_t)a + (uint32_t)b;
    const uint64_t high = (a >> 32) + (b >> 32);
    const ArgandScaledTerm factor = argand_scaled_term(value, 0);
    argand_scaled_add_product(sum, factor, argand_scaled_term((double)(low * 1000000), 0));
    argand_scaled_add_product(sum, factor, argand_scaled_term((double)(high * 1000000), 32));
}

static ArgandScaledTerm spring_decay(double logarithm)
{
    /* Splitting the exponential keeps its scale after a single exp()
     * would underflow. The expanded result may still be representable. */
    int exponent;
    const double third = frexp(argand_exp(logarithm / 3.0), &exponent);
    return argand_scaled_term(third * third * third, exponent * 3);
}

static double spring_position(const ArgandSpring *spring, uint64_t elapsed, double u)
{
    const uint64_t response = spring->tuning.response_us;
    ArgandScaledSum divisor = {0}, momentum = {0};
    add_million_ticks(&divisor, 1, response, elapsed);
    argand_scaled_add_tick_product(&momentum, spring->initial_velocity, elapsed, response);

    /* With D = 1e6*(response+elapsed), set P = x0 + v0*elapsed*response/D.
     * The position is g + (P-g)*(1+u)*exp(-u). Keep D*(P-g) exact
     * through the cancellation before weighting or dividing. */
    ArgandScaledSum amplitude = momentum;
    add_million_ticks(&amplitude, spring->initial_value, response, elapsed);
    add_million_ticks(&amplitude, -spring->target, response, elapsed);
    if (!amplitude.count) return spring->target;

    ArgandScaledSum position = {0};
    if (u < 1.0 / 16.0) {
        /* P - (P-g)*(1-(1+u)*exp(-u)) near zero. The small correction
         * keeps a strictly inward sample inward even at a finite limit. */
        position = momentum;
        add_million_ticks(&position, spring->initial_value, response, elapsed);
        argand_scaled_add_sum(&position, &amplitude, argand_scaled_term(-initial_blend(u), 0));
    } else {
        add_million_ticks(&position, spring->target, response, elapsed);
        argand_scaled_add_sum(&position, &amplitude, spring_decay(argand_log1p(u) - u));
    }
    const double approximate = argand_scaled_quotient(&position, &divisor, argand_scaled_value(&divisor));
    if (fabs(approximate) < DBL_MAX * .5) return approximate;
    ArgandScaledSum time_constant = {0};
    add_million_ticks(&time_constant, 1, response, 0);
    return argand_spring_near_limit(spring->target, &amplitude, &time_constant,
                                    elapsed, response, approximate);
}

static double spring_velocity(const ArgandSpring *spring, uint64_t elapsed, double u)
{
    const uint64_t response = spring->tuning.response_us;
    ArgandScaledSum derivative = {0}, divisor = {0};
    argand_scaled_add_tick_product(&divisor, 1, response, response);
    /* The numerator is (g-x0)*elapsed*1e6 +
     * v0*(response-elapsed)*response. Subtract on the integer clock
     * to preserve the side of the velocity turning point. */
    add_million_ticks(&derivative, spring->target, elapsed, 0);
    add_million_ticks(&derivative, -spring->initial_value, elapsed, 0);
    const bool returning = elapsed > response;
    argand_scaled_add_tick_product(&derivative, returning ? -spring->initial_velocity : spring->initial_velocity,
                     returning ? elapsed - response : response - elapsed, response);
    ArgandScaledSum velocity = {0};
    if (u < 1.0 / 16.0) {
        velocity = derivative;
        argand_scaled_add_sum(&velocity, &derivative, argand_scaled_term(argand_expm1(-u), 0));
    } else {
        argand_scaled_add_sum(&velocity, &derivative, spring_decay(-u));
    }
    const double approximate = argand_scaled_quotient(&velocity, &divisor, argand_scaled_value(&divisor));
    return fabs(approximate) < DBL_MAX * .5 ? approximate :
        argand_spring_near_limit(0, &derivative, &divisor, elapsed, response, approximate);
}

static ArgandStatus spring_sample(const ArgandSpring *spring, uint64_t now_us,
                                  bool reduced_motion, ArgandSpringSample *out)
{
    const ArgandSpringSample settled = {.value = spring->target, .velocity = 0, .phase = ARGAND_FINISHED};
    if (reduced_motion) {
        *out = settled;
        return ARGAND_OK;
    }
    if (now_us < spring->start_us) {
        *out = (ArgandSpringSample){.value = spring->initial_value, .velocity = 0, .phase = ARGAND_DELAYED};
        return ARGAND_OK;
    }
    if (spring->initial_value == spring->target && spring->initial_velocity == 0) {
        *out = settled;
        return ARGAND_OK;
    }
    const uint64_t elapsed = now_us - spring->start_us;
    if (!elapsed) {
        *out = (ArgandSpringSample){.value = spring->initial_value, .velocity = spring->initial_velocity, .phase = ARGAND_RUNNING};
        return ARGAND_OK;
    }
    const double u = (double)elapsed / (double)spring->tuning.response_us;
    *out = u >= spring->settling_age ? settled : (ArgandSpringSample){
        .value = spring_position(spring, elapsed, u), .velocity = spring_velocity(spring, elapsed, u), .phase = ARGAND_RUNNING
    };
    return isfinite(out->value) && isfinite(out->velocity) ? ARGAND_OK : ARGAND_OUT_OF_RANGE;
}

ArgandStatus argand_spring_init(ArgandSpring *spring, ArgandSpringTuning tuning, double value,
                                double velocity, double target, uint64_t start_us)
{
    if (!spring) return ARGAND_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_OUT_OF_RANGE;
    ArgandSpring candidate = {.tuning = tuning, .initial_value = value, .initial_velocity = velocity, .target = target, .start_us = start_us, .settling_age = 1};
    const bool valid = spring_valid(&candidate);
    if (valid) candidate.settling_age = spring_settling_age(&candidate);
    if (!argand_finish_standard_fp(&saved)) return ARGAND_OUT_OF_RANGE;
    if (!valid) return ARGAND_INVALID_ARGUMENT;
    *spring = candidate;
    return ARGAND_OK;
}

ArgandStatus argand_spring_sample(const ArgandSpring *spring, uint64_t now_us,
                                  bool reduced_motion, ArgandSpringSample *out)
{
    if (!spring || !out) return ARGAND_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_OUT_OF_RANGE;
    ArgandSpringSample candidate;
    const ArgandStatus status = spring_valid(spring) ? spring_sample(spring, now_us, reduced_motion, &candidate)
                                                : ARGAND_INVALID_ARGUMENT;
    if (!argand_finish_standard_fp(&saved)) return ARGAND_OUT_OF_RANGE;
    if (status == ARGAND_OK) *out = candidate;
    return status;
}

ArgandStatus argand_spring_retarget(ArgandSpring *spring, uint64_t now_us, double target,
                                    ArgandRetargetPolicy policy)
{
    if (!spring || policy < ARGAND_RETARGET_KEEP_VELOCITY || policy > ARGAND_RETARGET_SETTLE)
        return ARGAND_INVALID_ARGUMENT;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_OUT_OF_RANGE;
    ArgandStatus status = ARGAND_INVALID_ARGUMENT;
    ArgandSpring candidate;
    if (spring_valid(spring) && now_us >= spring->start_us && isfinite(target)) {
        ArgandSpringSample initial = {.value = target, .velocity = 0, .phase = ARGAND_FINISHED};
        status = policy == ARGAND_RETARGET_SETTLE ? ARGAND_OK : spring_sample(spring, now_us, false, &initial);
        if (status == ARGAND_OK) {
            const double velocity = policy == ARGAND_RETARGET_RESET_VELOCITY ? 0 : initial.velocity;
            candidate = (ArgandSpring){.tuning = spring->tuning, .initial_value = initial.value, .initial_velocity = velocity, .target = target, .start_us = now_us, .settling_age = 1};
            candidate.settling_age = spring_settling_age(&candidate);
        }
    }
    if (!argand_finish_standard_fp(&saved)) return ARGAND_OUT_OF_RANGE;
    if (status == ARGAND_OK) *spring = candidate;
    return status;
}
