#include "animation_internal.h"
#include <math.h>
#include "argand_math.h"

static int repeat_valid(ArgandRepeat repeat) {
    return repeat >= ARGAND_ONCE && repeat <= ARGAND_PING_PONG;
}

ArgandStatus argand_ease(ArgandEasing easing, double progress, double *out) {
    if (!out || !argand_easing_valid(easing) || !isfinite(progress) ||
        progress < 0 || progress > 1) return ARGAND_INVALID_ARGUMENT;
    double t = progress;
    switch (easing) {
        case ARGAND_LINEAR: break;
        case ARGAND_EASE_IN: t *= t; break;
        case ARGAND_EASE_OUT: t = 1 - (1 - t) * (1 - t); break;
        case ARGAND_EASE_IN_OUT:
            t = t < .5 ? 2 * t * t : 1 - 2 * (1 - t) * (1 - t); break;
        case ARGAND_SMOOTH: t = t * t * (3 - 2 * t); break;
        case ARGAND_SMOOTHER: t = t * t * t * (t * (6 * t - 15) + 10); break;
        case ARGAND_SINE: t = (1 - argand_cos(3.14159265358979323846 * t)) / 2; break;
        case ARGAND_STEP_START: t = t == 0 ? 0 : 1; break;
        case ARGAND_STEP_END: t = t == 1 ? 1 : 0; break;
        case ARGAND_CUBIC_IN_OUT: {
            const double u = 2 - 2 * t;
            t = t < .5 ? 4 * t * t * t : 1 - u * u * u * .5;
            break;
        }
        case ARGAND_BOUNCE_OUT: {
            const double a = 7.5625, b = 2.75;
            if (t < 1 / b) t = a * t * t;
            else if (t < 2 / b) { t -= 1.5 / b; t = a * t * t + .75; }
            else if (t < 2.5 / b) { t -= 2.25 / b; t = a * t * t + .9375; }
            else { t -= 2.625 / b; t = a * t * t + .984375; }
            break;
        }
        case ARGAND_SPRING: {
            /* 1.35 swings in the time, damped so that the spring stands at its end at 1. */
            const double w = 8.482300164692441, k = 6.1627518049559304;
            *out = t == 1 ? 1 : fmax(0, 1 - argand_exp(-k * t) * (argand_cos(w * t) + k / w * argand_sin(w * t)));
            return ARGAND_OK;
        }
    }
    /* Polynomial roundoff near the endpoint must not escape a property's
     * normalized domain (for example opacity or progress). */
    *out = fmax(0, fmin(1, t));
    return ARGAND_OK;
}

ArgandStatus argand_ease_back_out(double overshoot, double progress, double *out) {
    if (!out || !isfinite(overshoot) || overshoot < 0 || !isfinite(progress) ||
        progress < 0 || progress > 1) return ARGAND_INVALID_ARGUMENT;
    const double q = progress - 1;
    *out = 1 + (overshoot + 1) * q * q * q + overshoot * q * q;
    return ARGAND_OK;
}

double argand_animation_progress(uint64_t at, uint64_t duration)
{
    const double progress = (double)at / (double)duration;
    /* Preserve a distinct endpoint for discontinuous easing even when a
     * final interior integer tick rounds to one in double precision. */
    return at < duration && progress >= 1.0 ? nextafter(1.0, 0.0) : progress;
}

uint64_t argand_animation_timing(uint64_t elapsed, uint64_t delay, uint64_t duration,
                       ArgandRepeat repeat, ArgandAnimationSample *sample) {
    sample->iteration = 0;
    sample->direction = 1;
    if (elapsed < delay) {
        sample->phase = ARGAND_DELAYED;
        sample->progress = 0;
        return 0;
    }
    uint64_t age = elapsed - delay;
    if (repeat == ARGAND_ONCE && age >= duration) {
        sample->phase = ARGAND_FINISHED;
        sample->progress = 1;
        return duration;
    }
    sample->phase = ARGAND_RUNNING;
    uint64_t at = age;
    if (repeat != ARGAND_ONCE) {
        /* Division by one leg avoids duration*2 overflow for ping-pong. */
        sample->iteration = age / duration;
        at = age % duration;
        if (repeat == ARGAND_PING_PONG && (sample->iteration & 1)) {
            at = duration - at;
            sample->direction = -1;
        }
    }
    sample->progress = argand_animation_progress(at,duration);
    return at;
}

ArgandStatus argand_tween_sample(const ArgandTween *tween, uint64_t elapsed_us,
                                 ArgandAnimationSample *out) {
    if (!tween || !out || !isfinite(tween->from) || !isfinite(tween->to) ||
        !argand_easing_valid(tween->easing) || !repeat_valid(tween->repeat) ||
        (!tween->duration_us && tween->repeat != ARGAND_ONCE)) return ARGAND_INVALID_ARGUMENT;
    ArgandAnimationSample sample = {0};
    argand_animation_timing(elapsed_us, tween->delay_us, tween->duration_us, tween->repeat, &sample);
    double eased;
    ArgandStatus status = argand_ease(tween->easing, sample.progress, &eased);
    if (status != ARGAND_OK) return status;
    sample.value = argand_animation_mix(tween->from, tween->to, eased);
    if (!isfinite(sample.value)) return ARGAND_OUT_OF_RANGE;
    *out = sample;
    return ARGAND_OK;
}

ArgandStatus argand_keyframes_sample(const ArgandKeyframeTrack *track, uint64_t elapsed_us,
                                     ArgandAnimationSample *out) {
    if (!track || !out || !track->keys || !track->count ||
        !repeat_valid(track->repeat) || track->keys[0].at_us != 0 ||
        (track->count == 1 && track->repeat != ARGAND_ONCE)) return ARGAND_INVALID_ARGUMENT;
    for (size_t i = 0; i < track->count; ++i) {
        if (!isfinite(track->keys[i].value) || !argand_easing_valid(track->keys[i].easing) ||
            (i && track->keys[i].at_us <= track->keys[i - 1].at_us)) return ARGAND_INVALID_ARGUMENT;
    }
    ArgandAnimationSample sample = {0};
    uint64_t duration = track->keys[track->count - 1].at_us;
    uint64_t at = argand_animation_timing(elapsed_us, track->delay_us, duration, track->repeat, &sample);
    if (!at) sample.value = track->keys[0].value;
    else if (at == duration) sample.value = track->keys[track->count - 1].value;
    else {
        size_t i = 0;
        while (i + 1 < track->count && at >= track->keys[i + 1].at_us) ++i;
        const ArgandKeyframe *a = &track->keys[i], *b = &track->keys[i + 1];
        double progress = argand_animation_progress(at - a->at_us,b->at_us - a->at_us);
        double eased;
        ArgandStatus status = argand_ease(a->easing, progress, &eased);
        if (status != ARGAND_OK) return status;
        sample.value = argand_animation_mix(a->value, b->value, eased);
    }
    if (!isfinite(sample.value)) return ARGAND_OUT_OF_RANGE;
    *out = sample;
    return ARGAND_OK;
}

static int playback_valid(const ArgandPlayback *playback, uint64_t now_us) {
    return playback && playback->state >= ARGAND_PLAYING && playback->state <= ARGAND_CANCELLED &&
        now_us >= playback->anchor_us;
}

ArgandStatus argand_playback_init(ArgandPlayback *playback, uint64_t now_us) {
    if (!playback) return ARGAND_INVALID_ARGUMENT;
    ArgandPlayback result = {.elapsed_us = 0, .anchor_us = now_us, .state = ARGAND_PLAYING};
    *playback = result;
    return ARGAND_OK;
}

ArgandStatus argand_playback_elapsed(const ArgandPlayback *playback, uint64_t now_us,
                                     uint64_t *out) {
    if (!out || !playback_valid(playback, now_us)) return ARGAND_INVALID_ARGUMENT;
    uint64_t delta = playback->state == ARGAND_PLAYING ? now_us - playback->anchor_us : 0;
    if (delta > UINT64_MAX - playback->elapsed_us) return ARGAND_OUT_OF_RANGE;
    *out = playback->elapsed_us + delta;
    return ARGAND_OK;
}

static ArgandStatus change_state(ArgandPlayback *playback, uint64_t now_us, ArgandPlaybackState state) {
    uint64_t elapsed;
    ArgandStatus status = argand_playback_elapsed(playback, now_us, &elapsed);
    if (status != ARGAND_OK) return status;
    if (playback->state == ARGAND_CANCELLED && state != ARGAND_CANCELLED) return ARGAND_INVALID_ARGUMENT;
    ArgandPlayback result = {.elapsed_us = elapsed, .anchor_us = now_us, .state = state};
    *playback = result;
    return ARGAND_OK;
}

ArgandStatus argand_playback_pause(ArgandPlayback *playback, uint64_t now_us) {
    return change_state(playback, now_us, ARGAND_PAUSED);
}

ArgandStatus argand_playback_resume(ArgandPlayback *playback, uint64_t now_us) {
    return change_state(playback, now_us, ARGAND_PLAYING);
}

ArgandStatus argand_playback_seek(ArgandPlayback *playback, uint64_t now_us, uint64_t elapsed_us) {
    if (!playback_valid(playback, now_us) || playback->state == ARGAND_CANCELLED) return ARGAND_INVALID_ARGUMENT;
    ArgandPlayback result = {.elapsed_us = elapsed_us, .anchor_us = now_us, .state = playback->state};
    *playback = result;
    return ARGAND_OK;
}

ArgandStatus argand_playback_cancel(ArgandPlayback *playback, uint64_t now_us) {
    return change_state(playback, now_us, ARGAND_CANCELLED);
}
