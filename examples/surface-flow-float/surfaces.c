/* The example's numerics, handed to the simulation view as
 * formulas: its wave trigonometry, its degree table, its Newton square
 * root and its per-particle draws. */
#include "scene.h"

#include <math.h>

static const double pi = 3.14159265358979323846;

/* The wave trigonometry: reduce to [-pi, pi) and sum sixteen
 * Taylor terms of each series. */
static void taylor_sincos(void *user, double phase, double *sine, double *cosine)
{
    (void)user;
    phase -= floor((phase+pi)/(2*pi))*2*pi;
    double term = phase, s = phase, c = 1, ct = 1;
    const double p2 = phase*phase;
    for (int k = 1; k <= 16; ++k) {
        term *= -p2/((2.0*k)*(2.0*k+1));
        s += term;
        ct *= -p2/((2.0*k-1)*(2.0*k));
        c += ct;
    }
    *sine = s;
    *cosine = c;
}
static double taylor_sine(void *user, double phase) { double s, c; taylor_sincos(user,phase,&s,&c); return s; }
static double taylor_cosine(void *user, double phase) { double s, c; taylor_sincos(user,phase,&s,&c); return c; }
static double newton_sqrt(void *user, double value) { (void)user; return argand_newton_sqrt(value); }
const ArgandMath flow_math = {.unit=ARGAND_ANGLE_RADIANS,.sine=taylor_sine,.cosine=taylor_cosine,.square_root=newton_sqrt};
/* The example's degree trigonometry is the SDK's argand_table_sin. */
const ArgandMath table_math = {.source=ARGAND_MATH_TABLE,.unit=ARGAND_ANGLE_DEGREES,.square_root=newton_sqrt};

/* The example's per-particle draws: lowbias32 of seed, index and salt. */
double flow_draw(uint32_t seed, uint32_t index, uint32_t salt)
{
    return (argand_hash32(seed^(index*0x9e3779b9u)^(salt*0x85ebca6bu)) >> 8)/16777216.0;
}
static double unit(void *context, uint64_t seed, uint64_t id, uint64_t salt)
{
    (void)context;
    return flow_draw((uint32_t)seed,(uint32_t)id,(uint32_t)salt);
}
const ArgandParticleRandom flow_random = {.unit=unit,.context=NULL};

uint32_t mix_rgb(uint32_t a, uint32_t b, double t)
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    uint32_t o = 0;
    for (int k = 0; k < 3; ++k) {
        const int shift = k*8;
        const double x = (a >> shift)&255, y = (b >> shift)&255;
        o |= (uint32_t)(x+(y-x)*t+.5) << shift;
    }
    return o;
}
