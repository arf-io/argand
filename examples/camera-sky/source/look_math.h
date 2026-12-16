#ifndef CAMERA_SKY_LOOK_MATH_H
#define CAMERA_SKY_LOOK_MATH_H

#include <argand/camera_rig.h>

double look_clamp(double v, double lo, double hi);
double look_sin(double degrees);
double look_cos(double degrees);

/* The eased flight and the pointer pick use the table sine, a polynomial
 * arc tangent and the Newton square root. */
extern const ArgandMath look_table_math;

#endif
