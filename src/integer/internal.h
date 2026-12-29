/* SPDX-License-Identifier: GPL-2.0-only OR Apache-2.0 */
/* What the integer core's files share. Q24 and Q30 are fixed point with that
 * many fraction bits; a turn of angle is 2^32. Right shifts of negative
 * numbers are arithmetic (gcc and clang define them so); nothing shifts a
 * negative number left. */
#ifndef ARGAND_INTEGER_INTERNAL_H
#define ARGAND_INTEGER_INTERNAL_H

#include "argand_integer.h"

#define ONE16 (INT64_C(1) << 16)
#define ONE24 (INT64_C(1) << 24)
#define ONE30 (INT64_C(1) << 30)
#define ARGAND_INT_READY_SKY 0x41534b59u
#define ARGAND_INT_READY_TEXT 0x41545854u

static inline int64_t m30(int64_t a, int64_t b) { return (a * b) >> 30; }
static inline int64_t m24(int64_t a, int64_t b) { return (a * b) >> 24; }
static inline int64_t clip(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int64_t magnitude(int64_t v) { return v < 0 ? -v : v; }
static inline int64_t divide_down(int64_t a, int64_t b) { return a / b - (a % b != 0 && (a < 0) != (b < 0)); }
static inline int within(int64_t v, int64_t lo, int64_t hi) { return v >= lo && v <= hi; }

/* Argand's hash32 (lowbias32). */
static inline uint32_t argand_int_hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

/* from + (to - from) * alpha, each channel, halves up; alpha Q24. */
static inline uint32_t argand_int_mix(uint32_t from, uint32_t to, int64_t alpha)
{
    uint32_t out = 0;
    alpha = clip(alpha, 0, ONE24);
    for (int shift = 16; shift >= 0; shift -= 8) {
        const int64_t a = from >> shift & 255, b = to >> shift & 255;
        out |= (uint32_t)((a * (ONE24 - alpha) + b * alpha + ONE24 / 2) >> 24) << shift;
    }
    return out;
}

int64_t argand_int_sin(uint32_t turn);                      /* Q30 */
int64_t argand_int_root(uint64_t v);                        /* floor of the square root */
void argand_int_rgb_to_lab(uint32_t rgb, int64_t lab[3]);   /* Q30 */
/* OKLab to the nearest sRGB bytes, out-of-range channels clipped. */
uint32_t argand_int_lab_clipped(const int64_t lab[3]);
/* OKLab to sRGB with chroma reduced into gamut by `steps` halvings and bytes
 * chosen in linear light. */
uint32_t argand_int_lab_reduced(const int64_t lab[3], int steps);

/* The sky in memory is one that init accepted. */
static inline int argand_int_sky_ok(const ArgandIntSky *sky) { return sky && sky->ready == ARGAND_INT_READY_SKY; }

static inline int argand_int_surface_ok(const ArgandIntSurface *s)
{
    return s && s->pixels && within(s->width, 1, ARGAND_INT_MAX_WIDTH) && within(s->height, 1, ARGAND_INT_MAX_HEIGHT) &&
           within(s->stride, s->width, ARGAND_INT_MAX_WIDTH * 2) && within(s->cell_width, 1, ARGAND_INT_MAX_CELL_WIDTH) &&
           within(s->cell_height, 1, ARGAND_INT_MAX_CELL_HEIGHT);
}

#endif
