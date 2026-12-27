#ifndef ARGAND_INTERNAL_ANIMATION_H
#define ARGAND_INTERNAL_ANIMATION_H

#include <argand/animation.h>

#include <stdbool.h>

static inline double argand_animation_mix(double a, double b, double t)
{
    if (t == 0) return a;
    if (t == 1) return b;
    /* Avoid overflowing b-a when finite endpoints have opposite signs. */
    return (a < 0) != (b < 0) ? (1 - t) * a + t * b : a + t * (b - a);
}

/* Every easing there is; the last one of the enumeration stands here only. */
static inline bool argand_easing_valid(ArgandEasing easing)
{
    return easing >= ARGAND_LINEAR && easing <= ARGAND_SPRING;
}

/* argand_ease for what is a share of something and cannot pass its end. */
static inline ArgandStatus argand_ease_share(ArgandEasing easing, double progress, double *out)
{
    double value;
    const ArgandStatus status = argand_ease(easing,progress,&value);
    if (status == ARGAND_OK) *out = value > 1 ? 1 : value;
    return status;
}

double argand_animation_progress(uint64_t at, uint64_t duration);
uint64_t argand_animation_timing(uint64_t elapsed, uint64_t delay, uint64_t duration,
                                 ArgandRepeat repeat, ArgandAnimationSample *sample);

#endif
