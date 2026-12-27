#ifndef ARGAND_TEXT_TRANSITION_H
#define ARGAND_TEXT_TRANSITION_H

#include <argand/text_effect.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Stock text transitions ------------------------------------------
 *
 * 52 named reveals and hides, each a complete ArgandTextEffect: a per-cluster
 * schedule, a pose formula (offset, glyph, opacity and hue), trails, ink,
 * rounding and mix rules. Select one by name with a seed and an options
 * record, then paint the effect argand_text_transition_effect returns with
 * argand_text_effect_paint, argand_paint_text_effect or a text effect view. Every
 * formula stays replaceable: wrap argand_text_transition_transform and
 * argand_text_transition_schedule in your own callbacks, or replace the ink
 * with ink_at.
 *
 * Each transition belongs to a profile, which sets its stock parameters
 * and how it is timed:
 *   SCATTERED  clusters start in rank order with a seeded jitter and a
 *              seeded duration variation (at least a tenth of the duration);
 *              no trails; hue steps 10 degrees a code point.
 *   SEQUENCED  clusters start in rank order without jitter; durations vary
 *              by a seeded share; two echo trails; the hue spread is a
 *              per-formula sweep.
 * Stock parameters, SCATTERED / SEQUENCED: duration 1.2 s, stagger 24 / 28
 * ms, jitter 360 / 0 ms, distance 18 / 13 cells, scatter 5 / 8 cells,
 * variation 0.4 / 0.55, wind 1.3 / 2, overshoot 0.2 / 1.2, cycles 3 / 1.5,
 * scramble 24 / 18 Hz, hue spread 10 / 110 degrees, trails 0 / 2.
 *
 * In 36 of them a formula moves each cluster about its own cell. In the
 * other 16, whose info says path, the letters leave their place: gather,
 * burst, tumble, orbit-in, trade-places, comet, spread, line-jitter,
 * spotlights, rings, rain-in, storm, swarm, row-shuffle, print-head and
 * fall-and-return. These are data in the effect's path, light, sparks and
 * extras (<argand/text_path.h>), to take over and change:
 *   - Each has its own order, time and easing. The letters keep the text's
 *     own colors unless ink or ink_at is set, the last picture is the plain
 *     text, and hiding is showing played backwards. argand_text_effect_measure
 *     tells how long one takes.
 *   - Options that are not set change nothing. duration_us is the time for
 *     a letter's whole way, stagger_us replaces the stock's span from the
 *     first letter to the last, distance and scatter stretch the rows and
 *     the columns of the way against 13 and 8, wind is added to where a
 *     letter sets out, cycles are the whole turns of the ways around the
 *     middle, hue_spread turns the letters' hue on the way, trail_length
 *     draws where a letter was 40 ms before and so on, and an alphabet or a
 *     scramble_hz lets the letters scramble where the way has no characters
 *     of its own. An easing other than zero replaces the ways' own; BACK is
 *     SPRING, and overshoot is not used.
 *   - All models draw them as CANONICAL, and there is no schedule hook:
 *     argand_text_transition_schedule refuses them. */
typedef enum ArgandTextTransitionProfile { ARGAND_TEXT_TRANSITION_SCATTERED, ARGAND_TEXT_TRANSITION_SEQUENCED } ArgandTextTransitionProfile;

/* How poses are placed and drawn.
 *   CANONICAL     offsets relative to each cluster's settled cell, rounded
 *                 half up; sines and cosines from argand_table_sin; ink is the
 *                 options' ink with the pose hue (argand_text_transition_hue);
 *                 flattened ink with the stock mix rules.
 *   SOURCE        CANONICAL, except that glyph-fall and ash-type travel away
 *                 from the settled cell whether they reveal or hide.
 *   REVERSE_SHOW  drawn as CANONICAL.
 *   SOURCE_PAINT  every glyph is stamped at an absolute cell, floored, with
 *                 sines from argand_series_sin; the ink is the hue wheel
 *                 (argand_text_transition_wheel at lightness 0.83, chroma 0.1 and
 *                 hue 13 degrees a code point plus 12 degrees a second of
 *                 start_us + elapsed, plus the pose hue); mix rounding is
 *                 WEIGHTED with HALF_BLOCKS flatten. A SEQUENCED run is laid
 *                 out in one row by columns, wrapping at the screen's columns
 *                 less ten (at least ten) with three rows a wrap, and drawn only
 *                 from row 5 to the eighth row from the screen's bottom; its
 *                 trails are middle dots drawn rising before the glyph. A
 *                 screen with a zero side neither wraps nor clips. The ink
 *                 drifts with the clock, so even a settled run changes hue. */
typedef enum ArgandTextTransitionModel {
    ARGAND_TEXT_TRANSITION_CANONICAL, ARGAND_TEXT_TRANSITION_SOURCE, ARGAND_TEXT_TRANSITION_REVERSE_SHOW,
    ARGAND_TEXT_TRANSITION_SOURCE_PAINT
} ArgandTextTransitionModel;

/* The progress easing of the pose formulas. BACK overshoots by the
 * options' overshoot. Zero is SMOOTH. */
typedef enum ArgandTextTransitionEasing {
    ARGAND_TEXT_TRANSITION_EASE_SMOOTH, ARGAND_TEXT_TRANSITION_EASE_LINEAR, ARGAND_TEXT_TRANSITION_EASE_IN,
    ARGAND_TEXT_TRANSITION_EASE_OUT, ARGAND_TEXT_TRANSITION_EASE_SMOOTHER, ARGAND_TEXT_TRANSITION_EASE_SINE,
    ARGAND_TEXT_TRANSITION_EASE_STEP, ARGAND_TEXT_TRANSITION_EASE_CUBIC, ARGAND_TEXT_TRANSITION_EASE_BACK,
    ARGAND_TEXT_TRANSITION_EASE_BOUNCE, ARGAND_TEXT_TRANSITION_EASE_SPRING
} ArgandTextTransitionEasing;

/* The members of ArgandTextTransitionOptions that replace the profile's stock
 * value when their bit is in `set`; zero is a value like any other there. */
typedef enum ArgandTextTransitionSet {
    ARGAND_TEXT_TRANSITION_SET_DURATION = 1u << 0, ARGAND_TEXT_TRANSITION_SET_STAGGER = 1u << 1,
    ARGAND_TEXT_TRANSITION_SET_JITTER = 1u << 2, ARGAND_TEXT_TRANSITION_SET_DISTANCE = 1u << 3,
    ARGAND_TEXT_TRANSITION_SET_SCATTER = 1u << 4, ARGAND_TEXT_TRANSITION_SET_VARIATION = 1u << 5,
    ARGAND_TEXT_TRANSITION_SET_WIND = 1u << 6, ARGAND_TEXT_TRANSITION_SET_OVERSHOOT = 1u << 7,
    ARGAND_TEXT_TRANSITION_SET_CYCLES = 1u << 8, ARGAND_TEXT_TRANSITION_SET_SCRAMBLE = 1u << 9,
    ARGAND_TEXT_TRANSITION_SET_HUE_SPREAD = 1u << 10, ARGAND_TEXT_TRANSITION_SET_TRAILS = 1u << 11
} ArgandTextTransitionSet;

/* What a replacement ink receives. color and alpha arrive holding the
 * stock ink of the model, which the callback may keep or replace. */
typedef struct ArgandTextTransitionInkSample {
    size_t index;                   /* Code point index; a newline takes one. */
    ArgandTimeUs now_us;            /* start_us plus the paint's elapsed time. */
    double hue_degrees;             /* The pose hue. */
    bool trail;                     /* A SOURCE_PAINT trail glyph. */
    ArgandTextTransitionModel model;
} ArgandTextTransitionInkSample;
typedef ArgandResult (*ArgandTextTransitionInk)(void *user, const ArgandTextTransitionInkSample *sample, ArgandRgba *color, double *alpha);

/* A zero record is the transition's stock. Ranges (out of range or not
 * finite is refused):
 *   duration_us, delay_us   0..60 s        stagger_us, jitter_us  0..10 s
 *   distance                0..100 cells   scatter                0..120 cells
 *   variation               0..2           wind                   -100..100
 *   overshoot               0..3           cycles                 0..50
 *   scramble_hz             0..120         hue_spread             -360..360
 *   trail_length            0..8           batch                  0..128 (zero: 1)
 * alphabet is UTF-8 of 1 to 256 scalars that scrambles and flipboards
 * cycle through (empty: space, A-Z and 0-9). position and width are the
 * layout's origin and column bound (zero width: 100): the layout wraps at
 * width, and formulas that sweep across the run measure it. screen is the
 * frame SOURCE_PAINT wraps and clips by. hide plays the transition out.
 * reverse_order and random_order change the rank clusters start in (a
 * seeded shuffle for random). local holds every cluster settled and
 * visible, even while hiding; under the CANONICAL models echo trails still
 * draw while a cluster runs. ink is the material color (zero alpha: #71c2bc). ink_at, when
 * set, replaces the ink of every pose, with ink_user. With keep_spans the
 * colors that a paint span names (its foreground, its background or both)
 * stand instead of the ink, also of ink_at's, whose alpha still counts;
 * without it the ink is over all of the text. */
typedef struct ArgandTextTransitionOptions {
    uint32_t set;                   /* ArgandTextTransitionSet bits. */
    ArgandTimeUs duration_us, stagger_us, jitter_us, delay_us;
    double distance, scatter, variation, wind, overshoot, cycles, scramble_hz, hue_spread;
    uint32_t trail_length, batch;
    ArgandTextTransitionEasing easing;
    ArgandByteView alphabet;
    bool hide, reverse_order, random_order, local;
    ArgandTextTransitionModel model;
    ArgandCellPoint position;
    uint32_t width;
    ArgandCellSize screen;
    ArgandTimeUs start_us;          /* Clock of the ink: SOURCE_PAINT's hue drift and ink_at's now_us. */
    ArgandRgba ink;
    ArgandTextTransitionInk ink_at;
    void *ink_user;
    bool keep_spans;
} ArgandTextTransitionOptions;

typedef struct ArgandTextTransitionInfo {
    const char *name, *description;
    ArgandTextTransitionProfile profile;
    bool trails;                    /* Draws echo trails of its own accord; a path draws trails only when trail_length asks for them. */
    bool source_travel;             /* The SOURCE model changes it. */
    bool path;                      /* The letters leave their place (<argand/text_path.h>). */
} ArgandTextTransitionInfo;

/* The transitions in a fixed order; index is below the count. */
size_t argand_text_transition_count(void);
ArgandResult argand_text_transition_info(size_t index, ArgandTextTransitionInfo *out);
/* The index of a transition by name; unknown names are INVALID_ARGUMENT. */
ArgandResult argand_text_transition_find(const char *name, size_t *index);

typedef struct ArgandTextTransition ArgandTextTransition;
/* One run of a transition over a text (UTF-8, at most 65536 code points),
 * which must be the text of the layout it paints. Options are copied, the
 * alphabet included; NULL options are stock. A cluster is drawn whole. The
 * marks and letters that stand in for it are as wide as it is: a wide
 * cluster takes the alphabet's wide entries, or shows itself where there
 * are none, and leaves no trail of dots. */
ArgandResult argand_text_transition_create(const ArgandAllocator *allocator, const char *name, uint32_t seed, ArgandByteView text,
                                           const ArgandTextTransitionOptions *options, ArgandTextTransition **out);
void argand_text_transition_destroy(ArgandTextTransition *transition);
/* The effect to paint: visibility, seed, trails, the transform and the
 * schedule hook with the transition as context, transform_all, flattened
 * ink, rounding and mix rules; or a path with what belongs to it, and the
 * transform for an ink, a hue and the colors of spans. The transition must outlive every
 * paint of it, and one transition must not be painted by two threads at
 * once. */
ArgandResult argand_text_transition_effect(ArgandTextTransition *transition, ArgandTextEffect *effect);
/* The transition's own callbacks, to wrap: context is the transition. */
ArgandResult argand_text_transition_transform(void *context, const ArgandTextEffectSample *sample, ArgandTextPose *pose);
ArgandResult argand_text_transition_schedule(void *context, const ArgandTextEffectSample *sample, ArgandTextSlot *slot);

/* The CANONICAL hue: rotate OKLab a/b by degrees (argand_table_sin), reduce
 * chroma into sRGB and quantize in linear light. Zero degrees returns the
 * color unchanged. */
ArgandResult argand_text_transition_hue(ArgandRgba color, double degrees, ArgandRgba *out);
/* The SOURCE_PAINT hue wheel: OKLCH with hue rounded to a whole degree,
 * lightness to thousandths and chroma to ten-thousandths, converted in
 * fixed point with chroma reduced into sRGB. lightness is in [0, 1],
 * chroma in [0, 0.4] and the hue finite. */
ArgandResult argand_text_transition_wheel(double lightness, double chroma, double hue_degrees, ArgandRgba *out);

#ifdef __cplusplus
}
#endif
#endif
