/* The example's arithmetic, kept bit-for-bit so the catalog's
 * formulas land on the same cells: a 4096-step interpolated sine table
 * taking degrees, Newton square roots, a series power, the radian series
 * the window equations use, and OKLab/OKLCh conversions.
 *
 * Every example file takes its deterministic math from this header. The
 * table and series trigonometry, Newton roots, series power, hash, the two
 * interface mixes and the OKLab/OKLCh conversions forward to the SDK
 * (<argand/numeric.h>, <argand/cell_layer.h>, <argand/color.h>) and
 * give the same bits. What stays here has no equal method in the SDK: the
 * floor and random helpers. The window transitions' own arithmetic is in
 * the SDK with them (<argand/window_transition.h>). */
#ifndef WINDOW_CATALOG_LOOK_MATH_H
#define WINDOW_CATALOG_LOOK_MATH_H

#include <stdint.h>

#define LOOK_PI 3.14159265358979323846

typedef struct Vec3 { double x, y, z; } Vec3;

void look_math_init(void);
double look_floor(double x);
double look_clamp(double v, double lo, double hi);
double look_abs(double x);
double look_sin(double degrees);
double look_cos(double degrees);
double look_sqrt(double v);
uint32_t look_hash(uint32_t x);
double look_random(uint32_t seed, uint32_t index, uint32_t salt);
double look_source_sin(double radians);
double look_source_cos(double radians);

Vec3 v3(double x, double y, double z);
Vec3 v3_add(Vec3 a, Vec3 b);
Vec3 v3_sub(Vec3 a, Vec3 b);
Vec3 v3_scale(Vec3 a, double b);
double v3_dot(Vec3 a, Vec3 b);
/* Camera basis from yaw, pitch and roll in degrees. */
void look_basis(double yaw, double pitch, double roll, Vec3 *right, Vec3 *up, Vec3 *forward);

/* The interface painter's mix: a+(b-a)*t. */
uint32_t look_lerp(uint32_t a, uint32_t b, double amount);
/* The interface painter's reading of a cell's visible background: half
 * blocks average, braille weighs by dot count, a full block is its ink. */
uint32_t look_flattened(uint32_t glyph, uint32_t fg, uint32_t bg);

/* The engine's easing curves: 1 in, 2 out, 3 smoothstep, 4 smootherstep, 5 cosine, 6 step. */
double look_ease(double p, int easing);
/* OKLab to sRGB with chroma reduced into gamut, and fixed-point OKLCh
 * (L and C in millionths, hue in thousandths of a degree). */
uint32_t look_lab_color(double L, double a, double b);
uint32_t look_oklch(int32_t lightness, int32_t chroma, int32_t hue);

#endif
