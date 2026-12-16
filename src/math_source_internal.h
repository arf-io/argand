/* How a component resolves an ArgandMath record. A member is called with the
 * angle in the record's unit; a missing member comes from the record's
 * source, and false means the component's own stock. */
#ifndef ARGAND_MATH_SOURCE_INTERNAL_H
#define ARGAND_MATH_SOURCE_INTERNAL_H

#include <argand/numeric.h>

#include <math.h>

#define ARGAND_MATH_PI 3.14159265358979323846

/* An angle in the component's unit as the record's members take it. */
static inline double argand_math_in(const ArgandMath *m, double angle, ArgandAngleUnit native)
{
    if (m->unit == native) return angle;
    return native == ARGAND_ANGLE_RADIANS ? angle * 180 / ARGAND_MATH_PI : angle * ARGAND_MATH_PI / 180;
}
/* A member's arc tangent in the component's unit. */
static inline double argand_math_out(const ArgandMath *m, double angle, ArgandAngleUnit native)
{
    if (m->unit == native) return angle;
    return native == ARGAND_ANGLE_RADIANS ? angle * ARGAND_MATH_PI / 180 : angle * 180 / ARGAND_MATH_PI;
}
static inline double argand_math_degrees(double angle, ArgandAngleUnit native)
{
    return native == ARGAND_ANGLE_DEGREES ? angle : angle * 180 / ARGAND_MATH_PI;
}
static inline double argand_math_radians(double angle, ArgandAngleUnit native)
{
    return native == ARGAND_ANGLE_RADIANS ? angle : angle * 0.017453292519943295769;
}
static inline bool argand_math_source_sin(const ArgandMath *m, double angle, ArgandAngleUnit native, double *out)
{
    if (m->source == ARGAND_MATH_TABLE) { *out = argand_table_sin(argand_math_degrees(angle, native)); return true; }
    if (m->source == ARGAND_MATH_BUNDLED) { *out = argand_sin(argand_math_radians(angle, native)); return true; }
    return false;
}
static inline bool argand_math_source_cos(const ArgandMath *m, double angle, ArgandAngleUnit native, double *out)
{
    if (m->source == ARGAND_MATH_TABLE) { *out = argand_table_cos(argand_math_degrees(angle, native)); return true; }
    if (m->source == ARGAND_MATH_BUNDLED) { *out = argand_cos(argand_math_radians(angle, native)); return true; }
    return false;
}
static inline bool argand_math_source_atan2(const ArgandMath *m, double y, double x, ArgandAngleUnit native, double *out)
{
    if (m->source != ARGAND_MATH_BUNDLED) return false;
    const double radians = argand_atan2(y, x);
    *out = native == ARGAND_ANGLE_RADIANS ? radians : radians * 180 / ARGAND_MATH_PI;
    return true;
}
/* A square root through the record; the stock is the C library's. */
static inline double argand_math_root(const ArgandMath *m, double value)
{
    return m && m->square_root ? m->square_root(m->user, value) : sqrt(value);
}

#endif
