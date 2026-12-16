/* The example's camera math: the SDK's table sine and Newton root with a
 * bounded polynomial arc tangent, as the ArgandMath its eased flights and its
 * pointer pick use. */
#include "look_math.h"

#include <argand/numeric.h>

#include <math.h>

double look_clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
double look_sin(double d) { return argand_table_sin(d); }
double look_cos(double d) { return argand_table_cos(d); }

/* A bounded arc tangent approximation, degrees. */
static double look_angle(double y, double x)
{
    if (fabs(x) + fabs(y) < 1e-12) return 0;
    const double a = fabs(y) + 1e-14;
    double r, theta;
    if (x >= 0) { r = (x - a) / (x + a); theta = 45; }
    else { r = (x + a) / (a - x); theta = 135; }
    theta += (.1963 * r * r - .9817) * r * 180 / 3.14159265358979323846;
    return y < 0 ? -theta : theta;
}

static double table_sine(void *user, double degrees) { (void)user; return argand_table_sin(degrees); }
static double table_cosine(void *user, double degrees) { (void)user; return argand_table_cos(degrees); }
static double approximate_angle(void *user, double y, double x) { (void)user; return look_angle(y, x); }
static double newton_root(void *user, double v) { (void)user; return argand_newton_sqrt(v); }

const ArgandMath look_table_math = {.sine = table_sine, .cosine = table_cosine, .arc_tangent = approximate_angle, .square_root = newton_root, .user = NULL};
