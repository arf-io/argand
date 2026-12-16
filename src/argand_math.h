/* The math the library's sources use. Transcendental functions come from
 * the bundled fdlibm (<argand/numeric.h>), so frames are identical on
 * every platform: call argand_sin, argand_cos, argand_tan, argand_atan, argand_atan2, argand_exp,
 * argand_expm1, argand_log, argand_log1p, argand_pow, argand_cbrt and argand_hypot, never the C
 * library's. tools/use_bundled_math.py rewrites sources to these names.
 *
 * Policy for the rest: sqrt, fma, floor, ceil, round, trunc, nearbyint,
 * fmod, remainder, remquo, fabs, fmin, fmax, copysign, frexp, ldexp,
 * scalbn, modf and nextafter stay on <math.h>. IEEE 754 and C99 Annex F
 * define each result exactly, so a conforming C library cannot differ.
 * nearbyint depends on the rounding mode, which the library only changes
 * inside scoped fp_environment_internal.h sections. */
#ifndef ARGAND_ARGAND_MATH_H
#define ARGAND_ARGAND_MATH_H

#include <argand/numeric.h>

#include <math.h>

#endif
