#include <argand/animation.h>
#include <argand/motion.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Checks stay active in Release builds too. */
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
#define NEAR(a,b) CHECK(fabs((a) - (b)) < 1e-10)

static void easing_contract(void) {
    double value = 17;
    for (int e = ARGAND_LINEAR; e <= ARGAND_STEP_END; ++e) {
        CHECK(argand_ease((ArgandEasing)e, 0, &value) == ARGAND_OK); NEAR(value, 0);
        CHECK(argand_ease((ArgandEasing)e, 1, &value) == ARGAND_OK); NEAR(value, 1);
        double previous = 0;
        for (int i = 0; i <= 100; ++i) {
            CHECK(argand_ease((ArgandEasing)e, i / 100.0, &value) == ARGAND_OK);
            CHECK(value >= previous && value <= 1); previous = value;
        }
        for (int exponent = 1; exponent <= 16; ++exponent) {
            CHECK(argand_ease((ArgandEasing)e, 1 - pow(10, -exponent), &value) == ARGAND_OK);
            CHECK(value >= 0 && value <= 1);
        }
    }
    value = 17;
    CHECK(argand_ease((ArgandEasing)99, .5, &value) == ARGAND_INVALID_ARGUMENT);
    CHECK(argand_ease(ARGAND_LINEAR, NAN, &value) == ARGAND_INVALID_ARGUMENT);
    CHECK(argand_ease(ARGAND_LINEAR, -.01, &value) == ARGAND_INVALID_ARGUMENT);
    NEAR(value, 17);
}

static void tween_contract(void) {
    ArgandTween tween = { .from = 10, .to = 30, .duration_us = 100, .delay_us = 50, .easing = ARGAND_LINEAR, .repeat = ARGAND_ONCE };
    ArgandAnimationSample sample;
    CHECK(argand_tween_sample(&tween, 49, &sample) == ARGAND_OK);
    CHECK(sample.phase == ARGAND_DELAYED); NEAR(sample.value, 10);
    CHECK(argand_tween_sample(&tween, 50, &sample) == ARGAND_OK);
    CHECK(sample.phase == ARGAND_RUNNING); NEAR(sample.value, 10);
    CHECK(argand_tween_sample(&tween, 100, &sample) == ARGAND_OK); NEAR(sample.value, 20);
    CHECK(argand_tween_sample(&tween, 150, &sample) == ARGAND_OK);
    CHECK(sample.phase == ARGAND_FINISHED); NEAR(sample.value, 30);
    CHECK(argand_tween_sample(&tween, UINT64_MAX, &sample) == ARGAND_OK); NEAR(sample.value, 30);
    tween.repeat = ARGAND_LOOP;
    CHECK(argand_tween_sample(&tween, 150, &sample) == ARGAND_OK);
    NEAR(sample.value, 10); CHECK(sample.iteration == 1);
    tween.repeat = ARGAND_PING_PONG;
    CHECK(argand_tween_sample(&tween, 150, &sample) == ARGAND_OK);
    NEAR(sample.value, 30); CHECK(sample.direction == -1);
    CHECK(argand_tween_sample(&tween, 175, &sample) == ARGAND_OK); NEAR(sample.value, 25);
    CHECK(argand_tween_sample(&tween, 250, &sample) == ARGAND_OK); NEAR(sample.value, 10);
    tween.duration_us = 0;
    ArgandAnimationSample before = sample;
    CHECK(argand_tween_sample(&tween, 60, &sample) == ARGAND_INVALID_ARGUMENT);
    CHECK(memcmp(&sample, &before, sizeof sample) == 0);
    tween.repeat = ARGAND_ONCE;
    CHECK(argand_tween_sample(&tween, 49, &sample) == ARGAND_OK); NEAR(sample.value, 10);
    CHECK(argand_tween_sample(&tween, 50, &sample) == ARGAND_OK); NEAR(sample.value, 30);
    tween = (ArgandTween){.from = -DBL_MAX, .to = DBL_MAX, .duration_us = 100, .delay_us = 0, .easing = ARGAND_LINEAR, .repeat = ARGAND_ONCE};
    CHECK(argand_tween_sample(&tween, 50, &sample) == ARGAND_OK); NEAR(sample.value, 0);
    tween = (ArgandTween){.from = 0, .to = 1, .duration_us = UINT64_MAX, .delay_us = 0, .easing = ARGAND_LINEAR, .repeat = ARGAND_PING_PONG};
    CHECK(argand_tween_sample(&tween, UINT64_MAX, &sample) == ARGAND_OK);
    NEAR(sample.value, 1); CHECK(sample.direction == -1);
    before = sample; tween.from = INFINITY;
    CHECK(argand_tween_sample(&tween, 0, &sample) == ARGAND_INVALID_ARGUMENT);
    CHECK(memcmp(&sample, &before, sizeof sample) == 0);
}

static void keyframe_contract(void) {
    ArgandKeyframe keys[] = {{.at_us = 0, .value = 0, .easing = ARGAND_EASE_IN}, {.at_us = 100, .value = 10, .easing = ARGAND_LINEAR}, {.at_us = 300, .value = 30, .easing = ARGAND_LINEAR}};
    ArgandKeyframeTrack track = {.keys = keys, .count = 3, .delay_us = 20, .repeat = ARGAND_ONCE};
    ArgandAnimationSample sample;
    CHECK(argand_keyframes_sample(&track, 70, &sample) == ARGAND_OK); NEAR(sample.value, 2.5);
    CHECK(argand_keyframes_sample(&track, 120, &sample) == ARGAND_OK); NEAR(sample.value, 10);
    CHECK(argand_keyframes_sample(&track, 220, &sample) == ARGAND_OK); NEAR(sample.value, 20);
    CHECK(argand_keyframes_sample(&track, 320, &sample) == ARGAND_OK); NEAR(sample.value, 30);
    track.repeat = ARGAND_PING_PONG;
    CHECK(argand_keyframes_sample(&track, 570, &sample) == ARGAND_OK); NEAR(sample.value, 2.5);
    ArgandAnimationSample before = sample; keys[2].at_us = 100;
    CHECK(argand_keyframes_sample(&track, 0, &sample) == ARGAND_INVALID_ARGUMENT);
    CHECK(memcmp(&sample, &before, sizeof sample) == 0);
    track.count = 1; track.repeat = ARGAND_ONCE;
    CHECK(argand_keyframes_sample(&track, 20, &sample) == ARGAND_OK);
    NEAR(sample.value, 0); CHECK(sample.phase == ARGAND_FINISHED);
    ArgandKeyframe long_keys[] = {{.at_us = 0, .value = 10, .easing = ARGAND_LINEAR}, {.at_us = UINT64_MAX - 1, .value = 20, .easing = ARGAND_LINEAR},
                                  {.at_us = UINT64_MAX, .value = 30, .easing = ARGAND_LINEAR}};
    track = (ArgandKeyframeTrack){.keys = long_keys, .count = 3, .delay_us = 0, .repeat = ARGAND_ONCE};
    CHECK(argand_keyframes_sample(&track, UINT64_MAX - 1, &sample) == ARGAND_OK); NEAR(sample.value, 20);
    CHECK(argand_keyframes_sample(&track, UINT64_MAX, &sample) == ARGAND_OK); NEAR(sample.value, 30);
}

static void playback_contract(void) {
    ArgandPlayback playback; uint64_t elapsed;
    CHECK(argand_playback_init(&playback, 100) == ARGAND_OK);
    CHECK(argand_playback_elapsed(&playback, 150, &elapsed) == ARGAND_OK); CHECK(elapsed == 50);
    CHECK(argand_playback_pause(&playback, 180) == ARGAND_OK);
    CHECK(argand_playback_elapsed(&playback, 900, &elapsed) == ARGAND_OK); CHECK(elapsed == 80);
    CHECK(argand_playback_seek(&playback, 900, 80) == ARGAND_OK);
    CHECK(playback.state == ARGAND_PAUSED);
    CHECK(argand_playback_pause(&playback, 950) == ARGAND_OK);
    CHECK(argand_playback_resume(&playback, 1000) == ARGAND_OK);
    CHECK(argand_playback_elapsed(&playback, 1020, &elapsed) == ARGAND_OK); CHECK(elapsed == 100);
    CHECK(argand_playback_seek(&playback, 1020, 500) == ARGAND_OK);
    CHECK(argand_playback_elapsed(&playback, 1030, &elapsed) == ARGAND_OK); CHECK(elapsed == 510);
    ArgandPlayback before = playback;
    CHECK(argand_playback_pause(&playback, 1019) == ARGAND_INVALID_ARGUMENT);
    CHECK(memcmp(&playback, &before, sizeof playback) == 0);
    CHECK(argand_playback_cancel(&playback, 1030) == ARGAND_OK);
    CHECK(argand_playback_elapsed(&playback, 2000, &elapsed) == ARGAND_OK); CHECK(elapsed == 510);
    CHECK(argand_playback_resume(&playback, 2000) == ARGAND_INVALID_ARGUMENT);
    CHECK(argand_playback_seek(&playback, 2000, 0) == ARGAND_INVALID_ARGUMENT);
    CHECK(argand_playback_init(&playback, 0) == ARGAND_OK);
    CHECK(argand_playback_seek(&playback, 0, UINT64_MAX) == ARGAND_OK);
    before = playback;
    CHECK(argand_playback_pause(&playback, 1) == ARGAND_OUT_OF_RANGE);
    CHECK(memcmp(&playback, &before, sizeof playback) == 0);
}

static void path_contract(void) {
    const ArgandPoint points[] = {{0, 0}, {3, 0}, {3, 4}};
    ArgandPath path = {.points = points, .count = 3, .closed = 0, .boundary = ARGAND_ONCE}; ArgandPathSample sample;
    CHECK(argand_path_sample(&path, 5, &sample) == ARGAND_OK);
    NEAR(sample.length, 7); NEAR(sample.position.x, 3); NEAR(sample.position.y, 2);
    NEAR(sample.tangent.x, 0); NEAR(sample.tangent.y, 1);
    CHECK(argand_path_sample(&path, 3, &sample) == ARGAND_OK); NEAR(sample.tangent.y, 1);
    CHECK(argand_path_sample(&path, -2, &sample) == ARGAND_OK); NEAR(sample.position.x, 0);
    CHECK(argand_path_sample(&path, 100, &sample) == ARGAND_OK); NEAR(sample.position.y, 4);
    path.boundary = ARGAND_LOOP;
    CHECK(argand_path_sample(&path, -1, &sample) == ARGAND_OK); NEAR(sample.position.y, 3);
    CHECK(argand_path_sample(&path, 7, &sample) == ARGAND_OK); NEAR(sample.position.x, 0);
    path.boundary = ARGAND_PING_PONG;
    CHECK(argand_path_sample(&path, 8, &sample) == ARGAND_OK); NEAR(sample.position.y, 3); NEAR(sample.tangent.y, -1);
    CHECK(argand_path_sample(&path, -1, &sample) == ARGAND_OK); NEAR(sample.position.x, 1); NEAR(sample.tangent.x, -1);
    CHECK(argand_path_sample(&path, 7, &sample) == ARGAND_OK); NEAR(sample.tangent.y, -1);
    CHECK(argand_path_sample(&path, 11, &sample) == ARGAND_OK); NEAR(sample.tangent.x, -1);
    NEAR(sample.tangent.y, 0);
    path.closed = 1; path.boundary = ARGAND_ONCE;
    CHECK(argand_path_sample(&path, 12, &sample) == ARGAND_OK); NEAR(sample.position.x, 0); NEAR(sample.position.y, 0);
    ArgandPathSample before = sample;
    CHECK(argand_path_sample(&path, NAN, &sample) == ARGAND_INVALID_ARGUMENT);
    CHECK(memcmp(&sample, &before, sizeof sample) == 0);
    ArgandPoint degenerate[] = {{0, 0}, {0, 0}};
    path = (ArgandPath){.points = degenerate, .count = 2, .closed = 0, .boundary = ARGAND_ONCE};
    CHECK(argand_path_sample(&path, 1, &sample) == ARGAND_INVALID_ARGUMENT);
    CHECK(memcmp(&sample, &before, sizeof sample) == 0);
    const ArgandPoint huge[] = {{-DBL_MAX, 0}, {DBL_MAX, 0}};
    path.points = huge;
    CHECK(argand_path_sample(&path, 1, &sample) == ARGAND_OUT_OF_RANGE);
    CHECK(memcmp(&sample, &before, sizeof sample) == 0);
    const ArgandPoint unequal_magnitudes[] = {{-1e16, 0}, {1, 0}};
    path.points = unequal_magnitudes;
    CHECK(argand_path_sample(&path, DBL_MAX, &sample) == ARGAND_OK); NEAR(sample.position.x, 1);
}

static void composition_contract(void) {
    /* Two independent properties and a custom consumer-owned object. Sampling
     * unrelated times must not change the result at a given time. */
    const ArgandPoint points[] = {{0, 0}, {20, 0}, {20, 10}};
    ArgandPath path = {.points = points, .count = 3, .closed = 0, .boundary = ARGAND_ONCE};
    ArgandTween distance = {.from = 0, .to = 30, .duration_us = 1000, .delay_us = 0, .easing = ARGAND_LINEAR, .repeat = ARGAND_ONCE};
    ArgandTween opacity = {.from = 0, .to = 1, .duration_us = 400, .delay_us = 0, .easing = ARGAND_SMOOTH, .repeat = ARGAND_ONCE};
    ArgandAnimationSample travel, alpha; ArgandPathSample position;
    CHECK(argand_tween_sample(&distance, 500, &travel) == ARGAND_OK);
    CHECK(argand_tween_sample(&opacity, 500, &alpha) == ARGAND_OK);
    CHECK(argand_path_sample(&path, travel.value, &position) == ARGAND_OK);
    NEAR(position.position.x, 15); NEAR(position.position.y, 0); NEAR(alpha.value, 1);
    for (uint64_t i = 1000; i > 0; --i) CHECK(argand_tween_sample(&distance, i, &travel) == ARGAND_OK);
    CHECK(argand_tween_sample(&distance, 500, &travel) == ARGAND_OK); NEAR(travel.value, 15);

    /* Equivalent one-segment descriptions must agree through delay, both
     * repeat boundaries, and the reverse leg for every supported easing. */
    for (int e = ARGAND_LINEAR; e <= ARGAND_STEP_END; ++e) {
        ArgandTween tween = {.from = -5, .to = 7, .duration_us = 100, .delay_us = 20, .easing = (ArgandEasing)e, .repeat = ARGAND_PING_PONG};
        ArgandKeyframe keys[] = {{.at_us = 0, .value = -5, .easing = (ArgandEasing)e}, {.at_us = 100, .value = 7, .easing = ARGAND_LINEAR}};
        ArgandKeyframeTrack track = {.keys = keys, .count = 2, .delay_us = 20, .repeat = ARGAND_PING_PONG};
        for (uint64_t time = 0; time < 450; ++time) {
            ArgandAnimationSample a, b;
            CHECK(argand_tween_sample(&tween, time, &a) == ARGAND_OK);
            CHECK(argand_keyframes_sample(&track, time, &b) == ARGAND_OK);
            NEAR(a.value, b.value);
            CHECK(a.phase == b.phase && a.direction == b.direction && a.iteration == b.iteration);
        }
    }
}

int main(void) {
    easing_contract(); tween_contract(); keyframe_contract(); playback_contract();
    path_contract(); composition_contract();
    puts("PASS: easing, tween, keyframes, playback, path, composition");
    return 0;
}
