#ifndef ARGAND_NUMERIC_H
#define ARGAND_NUMERIC_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Deterministic numerics for reproducible procedural motion. None of these
 * calls an approximating libm function (only floor, which is exact),
 * apart from the stock of an ArgandMath record at the end. The
 * SDK compiles them without fused multiply-add, so given IEEE 754 binary64
 * in round-to-nearest their bits do not depend on the platform's libm;
 * callers that need the same guarantee compile their formulas the same
 * way. Each function names its method because different methods give
 * different last bits, and both are in use. */

/* The lowbias32 integer finalizer: a bijection on 32 bits. */
uint32_t argand_hash32(uint32_t value);

/* Sine and cosine of an angle in degrees from a 4096-segment table of
 * round(sin * 2^30), linearly interpolated. Cosine is sine at degrees+90. */
double argand_table_sin(double degrees);
double argand_table_cos(double degrees);

/* Sine and cosine of an angle in radians: reduction to [-pi/2, pi/2]
 * by whole turns and reflection, then twelve Taylor terms. */
double argand_series_sin(double radians);
double argand_series_cos(double radians);

/* e^-x for x >= 0: halve below 1/8, twenty Taylor terms, square back.
 * Zero above 745. Negative or non-finite x returns NaN. */
double argand_series_exp_negative(double x);

/* x^power for x >= 0 and finite power, by a 20-term atanh logarithm and an
 * 18-term exponential with binary scaling. 0^0 is 1, 0^p is 0. */
double argand_series_pow(double x, double power);
/* x^power for x in [0, 1] and power >= 0, as argand_series_exp_negative of
 * -power * ln(x) with the same logarithm. Clamps x to [0, 1]. */
double argand_series_pow_unit(double x, double power);

/* Square root by seven Newton steps from an exponent-halving estimate.
 * Zero for x <= 0. */
double argand_newton_sqrt(double x);

/* Transcendental functions bundled from fdlibm 5.3, so a formula gives
 * the same bits on every platform. The C library's versions vary by
 * vendor in the last place; these do not. Results are reproducible on
 * any IEEE 754 binary64 target that evaluates double expressions in
 * double (FLT_EVAL_METHOD 0) under round-to-nearest, with the library
 * built as CMake builds it: floating-point contraction off and no
 * fast-math. Accuracy is under one unit in the last place.
 *
 * Special values follow C99 Annex F, including pow(+1, y) == 1 for any
 * y and pow(-1, +-inf) == 1. argand_sin, argand_cos, argand_tan, argand_atan, argand_atan2
 * and argand_exp return pinned results, bit for bit, on every platform.
 *
 * Operations IEEE 754 rounds exactly (sqrt, fma, floor, ceil, round,
 * trunc, fmod, remainder, remquo, fabs, fmin, fmax, copysign, frexp,
 * ldexp, scalbn, modf, nearbyint, nextafter) are already identical on
 * every conforming C library and are not repeated here. */
double argand_sin(double x);
double argand_cos(double x);
double argand_tan(double x);
double argand_atan(double x);
double argand_atan2(double y, double x);
double argand_exp(double x);
double argand_expm1(double x);
double argand_log(double x);
double argand_log1p(double x);
double argand_pow(double x, double y);
double argand_cbrt(double x);
double argand_hypot(double x, double y);

/* A replaceable source of the elementary functions a component evaluates:
 * colour conversion and eased tracks, camera rigs, flight and backdrops,
 * graph layouts, ribbons, surface waves and sweeps all take one. A
 * non-NULL member replaces that function; every other function comes from
 * source:
 *   STOCK    the component's own stock, documented where it takes the record
 *   TABLE    sine and cosine from argand_table_sin and argand_table_cos; the rest stock
 *   BUNDLED  sine, cosine and arc tangent from argand_sin, argand_cos and argand_atan2
 *            (degrees convert as x * (pi / 180)); the rest stock
 * The members' angles, the arc tangent's result included, are in unit; a
 * component working in the other unit converts on the way in and out
 * (x * 180 / pi, x * pi / 180). length is the Euclidean length of a
 * three-vector. A NULL record is a zero one: STOCK. */
typedef enum ArgandMathSource { ARGAND_MATH_STOCK, ARGAND_MATH_TABLE, ARGAND_MATH_BUNDLED } ArgandMathSource;
typedef enum ArgandAngleUnit { ARGAND_ANGLE_DEGREES, ARGAND_ANGLE_RADIANS } ArgandAngleUnit;
typedef struct ArgandMath {
    ArgandMathSource source;
    ArgandAngleUnit unit;
    double (*sine)(void *user, double angle);
    double (*cosine)(void *user, double angle);
    double (*arc_tangent)(void *user, double y, double x);   /* atan2 order. */
    double (*square_root)(void *user, double value);
    double (*length)(void *user, double x, double y, double z);
    void *user;
} ArgandMath;
/* False for an unknown source or unit. */
bool argand_math_valid(const ArgandMath *math);
/* Sine and cosine of degrees through the record. With no record, or a stock
 * one, the SDK's bundled fdlibm: argand_sin(x * (pi / 180)), not the C library
 * (src/numeric.c). NaN for an invalid record. */
double argand_math_sin(const ArgandMath *math, double degrees);
double argand_math_cos(const ArgandMath *math, double degrees);

#ifdef __cplusplus
}
#endif
#endif
