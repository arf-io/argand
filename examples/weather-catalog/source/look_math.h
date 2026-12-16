#ifndef WEATHER_CATALOG_LOOK_MATH_H
#define WEATHER_CATALOG_LOOK_MATH_H

#include <argand/camera_rig.h>
#include <stdint.h>

double look_floor(double x);
double look_clamp(double v, double lo, double hi);
double look_sin(double degrees);
double look_cos(double degrees);
double look_sqrt(double v);
double look_angle(double y, double x);
double look_ease(double p, int easing);
uint32_t look_hash(uint32_t x);
double look_random(uint32_t seed, uint32_t index, uint32_t axis);
uint32_t look_mix(uint32_t a, uint32_t b, double t);
uint32_t look_lab_color(double L, double a, double b);
uint32_t look_oklch(int32_t lightness, int32_t chroma, int32_t hue);
double look_pow_positive(double x, double power);

/* The eased flight and the default projection use the table
 * sine, the polynomial arc tangent and the Newton square root. */
extern const ArgandMath look_table_math;

#endif
