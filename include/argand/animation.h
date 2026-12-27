#ifndef ARGAND_ANIMATION_H
#define ARGAND_ANIMATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* All functions leave outputs unchanged on error. Inputs are borrowed for the
 * call. No allocation, I/O, global state, callbacks, or implicit clock. */
typedef enum { ARGAND_OK = 0, ARGAND_INVALID_ARGUMENT, ARGAND_OUT_OF_RANGE } ArgandStatus;
typedef enum { ARGAND_ONCE = 0, ARGAND_LOOP, ARGAND_PING_PONG } ArgandRepeat;
typedef enum {
    ARGAND_LINEAR = 0, ARGAND_EASE_IN, ARGAND_EASE_OUT, ARGAND_EASE_IN_OUT,
    ARGAND_SMOOTH, ARGAND_SMOOTHER, ARGAND_SINE, ARGAND_STEP_START, ARGAND_STEP_END,
    ARGAND_CUBIC_IN_OUT, ARGAND_BOUNCE_OUT, ARGAND_SPRING
} ArgandEasing;
typedef enum { ARGAND_DELAYED = 0, ARGAND_RUNNING, ARGAND_FINISHED } ArgandPhase;

typedef struct {
    double value;
    double progress;       /* Oriented, uneased progress through the whole track. */
    uint64_t iteration;    /* Zero-based leg; odd ping-pong legs travel backward. */
    ArgandPhase phase;
    int direction;        /* +1 forward, -1 backward; describes track time. */
} ArgandAnimationSample;

typedef struct {
    double from, to;
    uint64_t duration_us, delay_us;
    ArgandEasing easing;
    ArgandRepeat repeat;
} ArgandTween;

typedef struct {
    uint64_t at_us;
    double value;
    ArgandEasing easing;  /* Easing for the segment starting at this key. */
} ArgandKeyframe;

typedef struct {
    const ArgandKeyframe *keys;
    size_t count;
    uint64_t delay_us;
    ArgandRepeat repeat;
} ArgandKeyframeTrack;

/* progress must be finite and in [0,1]. CUBIC_IN_OUT is 4t^3 below one half
 * and 1 - (2 - 2t)^3 / 2 above. BOUNCE_OUT is the four-arc 7.5625 / 2.75
 * bounce. SPRING is a damped spring let go at rest: it passes its end by a
 * tenth, comes back and stands exactly there at 1. Every other easing stays
 * in [0,1]; what moves by a spring passes its end, and what cannot (an
 * opacity, a fade, the way from one color to the next) is held at its end by
 * the library. */
ArgandStatus argand_ease(ArgandEasing easing, double progress, double *out);
/* Back-out with a finite nonnegative overshoot s: with q = progress - 1,
 * 1 + (s + 1) q^3 + s q^2. The result is not clamped; it rises above one
 * before settling. */
ArgandStatus argand_ease_back_out(double overshoot, double progress, double *out);
/* elapsed_us is local playback time, not wall-clock time. Zero duration is
 * allowed only for ARGAND_ONCE; it reaches the endpoint at delay_us. */
ArgandStatus argand_tween_sample(const ArgandTween *tween, uint64_t elapsed_us,
                                 ArgandAnimationSample *out);
/* At least one key; first at zero, subsequent times strictly increasing.
 * A single key is a zero-duration, once-only track. No fixed key-count cap. */
ArgandStatus argand_keyframes_sample(const ArgandKeyframeTrack *track, uint64_t elapsed_us,
                                     ArgandAnimationSample *out);

typedef enum { ARGAND_PLAYING = 0, ARGAND_PAUSED, ARGAND_CANCELLED } ArgandPlaybackState;
typedef struct {
    uint64_t elapsed_us, anchor_us;
    ArgandPlaybackState state;
} ArgandPlayback;

/* Initialize before use. Mutations take host monotonic microseconds. Times may
 * not precede the last mutation. Queries are pure; overflow returns RANGE.
 * Pause/cancel freeze elapsed time. Cancel is terminal until reinitialization.
 * Seek changes local time without changing playing/paused state. */
ArgandStatus argand_playback_init(ArgandPlayback *playback, uint64_t now_us);
ArgandStatus argand_playback_elapsed(const ArgandPlayback *playback, uint64_t now_us,
                                     uint64_t *out);
ArgandStatus argand_playback_pause(ArgandPlayback *playback, uint64_t now_us);
ArgandStatus argand_playback_resume(ArgandPlayback *playback, uint64_t now_us);
ArgandStatus argand_playback_seek(ArgandPlayback *playback, uint64_t now_us, uint64_t elapsed_us);
ArgandStatus argand_playback_cancel(ArgandPlayback *playback, uint64_t now_us);

typedef struct ArgandSpringTuning {
    uint64_t response_us;      /* Positive time constant. */
    double position_tolerance; /* Positive absolute settling tolerance. */
    double velocity_tolerance; /* Positive absolute tolerance in units per second. */
} ArgandSpringTuning;

typedef struct ArgandSpring {
    ArgandSpringTuning tuning;
    double initial_value, initial_velocity, target;
    uint64_t start_us;
    double settling_age;       /* Initialized by the API, in time constants. */
} ArgandSpring;

typedef struct ArgandSpringSample {
    double value, velocity; /* Velocity is in property units per second. */
    ArgandPhase phase;
} ArgandSpringSample;

typedef enum ArgandRetargetPolicy {
    ARGAND_RETARGET_KEEP_VELOCITY = 0,
    ARGAND_RETARGET_RESET_VELOCITY,
    ARGAND_RETARGET_SETTLE
} ArgandRetargetPolicy;

/* Initialize a critically damped scalar spring on the caller's clock. */
ArgandStatus argand_spring_init(ArgandSpring *spring, ArgandSpringTuning tuning, double value,
                                double velocity, double target, uint64_t start_us);
/* Sampling is independent of call order. Before start_us, hold the initial
 * position. Reduced motion samples the target with zero velocity immediately. */
ArgandStatus argand_spring_sample(const ArgandSpring *spring, uint64_t now_us,
                                  bool reduced_motion, ArgandSpringSample *out);
/* Replace the current segment at now_us, at or after its start. Keep or reset
 * the sampled velocity while preserving position, or settle at the new target. */
ArgandStatus argand_spring_retarget(ArgandSpring *spring, uint64_t now_us, double target,
                                    ArgandRetargetPolicy policy);

#ifdef __cplusplus
}
#endif
#endif
