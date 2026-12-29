#ifndef ARGAND_TEXT_EFFECT_H
#define ARGAND_TEXT_EFFECT_H

#include <argand/color.h>
#include <argand/mix.h>
#include <argand/motion.h>
#include <argand/paint.h>
#include <argand/text_paint.h>
#include <argand/text_path.h>
#include <argand/timeline.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Who begins when. The clusters of one rank begin together. */
typedef enum ArgandTextEffectOrder {
    ARGAND_TEXT_EFFECT_LOGICAL, ARGAND_TEXT_EFFECT_REVERSE_LOGICAL,
    ARGAND_TEXT_EFFECT_VISUAL, ARGAND_TEXT_EFFECT_REVERSE_VISUAL,
    ARGAND_TEXT_EFFECT_ROWS,      /* Row by row. */
    ARGAND_TEXT_EFFECT_COLUMNS,   /* Column by column. */
    ARGAND_TEXT_EFFECT_DIAGONALS, /* From the upper left corner, a row counting as two columns. */
    ARGAND_TEXT_EFFECT_RINGS,     /* In rings around order_from. */
    ARGAND_TEXT_EFFECT_SPIRAL,    /* One by one along a spiral out of order_from. */
    ARGAND_TEXT_EFFECT_RANDOM,    /* One by one, shuffled by the seed. */
    ARGAND_TEXT_EFFECT_SPREAD     /* From neighbor to neighbor, some quicker than others, from order_from like a stain. */
} ArgandTextEffectOrder;

typedef enum ArgandTextVisibility { ARGAND_TEXT_REVEAL, ARGAND_TEXT_HIDE, ARGAND_TEXT_VISIBLE } ArgandTextVisibility;
typedef enum ArgandTextGlyphEffectKind {
    ARGAND_TEXT_ORIGINAL_GLYPHS, ARGAND_TEXT_SCRAMBLE, ARGAND_TEXT_FLIPBOARD
} ArgandTextGlyphEffectKind;

typedef struct ArgandTextGlyphEffect {
    ArgandTextGlyphEffectKind kind;
    const ArgandByteView *alphabet;
    size_t count;
    ArgandTimeUs interval_us;
    uint32_t rotations;          /* Flipboard with zero rotations uses interval steps. */
} ArgandTextGlyphEffect;

typedef enum ArgandTextTrailMode { ARGAND_TEXT_TRAIL_HISTORY, ARGAND_TEXT_TRAIL_ECHO, ARGAND_TEXT_TRAIL_ECHO_RISING } ArgandTextTrailMode;

/* History layer n samples the effect n * spacing_us earlier, in a pass
 * before the current one. Echo layer n is drawn at the current time just
 * before its own cluster, from count down to one, with spacing_us zero,
 * and only while the current pose is visible. ECHO_RISING draws the echo
 * layers from one up to count, whatever the current pose's opacity: the
 * transform alone decides each layer's visibility. */
typedef struct ArgandTextTrails {
    uint32_t count;
    ArgandTimeUs spacing_us;
    double decay;                /* Layer n uses opacity decay raised to n. */
    ArgandTextTrailMode mode;
} ArgandTextTrails;

/* Hue rotation of the painted foreground: HSL, or a rotation of the OKLab
 * a/b plane with lightness clamped and chroma reduced into sRGB. */
typedef enum ArgandTextHue { ARGAND_TEXT_HUE_HSL, ARGAND_TEXT_HUE_OKLAB } ArgandTextHue;
/* OVER composites ink over the cell's ink in linear light with byte
 * quantized opacity. FLATTEN writes opaque ink mixed from the color the
 * cell beneath flattens to, by the effect's mix rules (<argand/mix.h>;
 * stock: COVERAGE and ROUND_NEAREST): any positive opacity replaces the
 * glyph, the background becomes that color mixed toward the pose's
 * background, and the ink that color mixed toward the pose's foreground.
 * A cell beneath holding a wide glyph flattens to its background. */
typedef enum ArgandTextInk { ARGAND_TEXT_INK_OVER, ARGAND_TEXT_INK_FLATTEN } ArgandTextInk;
/* NEAREST rounds the offset half away from zero before adding the cell.
 * HALF_UP and FLOOR round the absolute frame coordinate. */
typedef enum ArgandTextRounding {
    ARGAND_TEXT_ROUND_NEAREST, ARGAND_TEXT_ROUND_HALF_UP, ARGAND_TEXT_ROUND_FLOOR
} ArgandTextRounding;

typedef struct ArgandTextPose {
    ArgandByteView glyph;
    ArgandPoint offset;         /* Cell displacement before rounding. */
    double opacity, hue_degrees;
    bool recolor;               /* Paint color instead of the sampled style. */
    ArgandCellStyle color;      /* Foreground and background before hue and opacity. */
    /* offset is the cluster's place in the painted view's own cells (its
     * origin is 0, 0), not a displacement from the settled cell. */
    bool placed;
    /* FLATTEN ink: write even at zero opacity; the glyph replaces the
     * cell's and its ink is the color the cell flattened to. */
    bool stamp;
    /* A recolor leaves what a span of the text names: its foreground, its background or both. */
    bool keep_spans;
    ArgandRgba tint;            /* Laid over the foreground before hue; alpha says how much of it is hidden. */
    /* Without a recolor: paint the text's own style in place of a span's. With
     * keep_spans what the span names lies over it. */
    bool own_style;
} ArgandTextPose;

typedef struct ArgandTextEffectSample {
    ArgandClusterView cluster;
    size_t visual_index, logical_index, rank, count;
    int32_t line_begin, line_end; /* Visual row extent, end exclusive. */
    ArgandTimeUs elapsed_us, local_us, duration_us;
    double progress, travel;     /* Increasing clock progress, and distance from the settled pose. */
    uint64_t seed, identity;
    ArgandPhase phase;           /* Reduced motion reports a finished cluster. */
    double start_us, span_us;    /* The cluster slot, unquantized. */
    double age_us;               /* Evaluation time minus start_us, signed and unquantized. */
    uint32_t trail;              /* Zero for the current pose, n for trail layer n. */
    ArgandMotionPolicy motion;   /* The paint's motion policy. */
} ArgandTextEffectSample;

typedef struct ArgandTextSlot { double start_us, duration_us; } ArgandTextSlot;
/* Called once per cluster before painting. The slot arrives holding the
 * stock schedule, including delay_us; the hook may replace it with finite
 * nonnegative values. Clock fields of the sample are zero. */
typedef ArgandResult (*ArgandTextSchedule)(void *context, const ArgandTextEffectSample *sample, ArgandTextSlot *slot);

/* Called for running clusters, including trail samples, or for every
 * cluster in every phase when transform_all is set. The callback may
 * combine arbitrary transformations. Input and output glyph bytes are
 * borrowed until painting returns. Keep both frames and inputs stable. */
typedef ArgandResult (*ArgandTextTransform)(void *context, const ArgandTextEffectSample *sample, ArgandTextPose *pose);

typedef struct ArgandTextEffect {
    ArgandTimeUs delay_us, duration_us;
    ArgandTrackSchedule schedule;
    ArgandTextEffectOrder order;
    ArgandTextVisibility visibility;
    ArgandEasing opacity_easing;
    ArgandTextGlyphEffect glyphs;
    uint64_t seed;
    ArgandTextTrails trails;
    ArgandTextTransform transform;
    void *context;               /* Passed to transform and schedule_hook. */
    ArgandTextSchedule schedule_hook;
    bool transform_all;
    ArgandTextHue hue;
    ArgandQuantize quantize;     /* Quantization of a hue-rotated foreground. */
    ArgandTextInk ink;
    ArgandTextRounding rounding;
    ArgandMixRules mix;          /* The flatten and mix of FLATTEN ink. */
    ArgandPoint order_from;      /* Where RINGS, SPIRAL and SPREAD begin: shares of the way from the text's middle to its edges. */
    bool order_reverse;          /* The last rank begins first. */
    ArgandTimeUs order_span_us;  /* The time from the first beginning to the last, in place of the schedule's stagger; zero: the stagger. */
    /* Letters that leave their place, lights and what flies about them
     * (<argand/text_path.h>). With any of them HIDE plays the whole
     * backwards, glyph effects and trails too, and then draws nothing. */
    ArgandTextPath path;
    ArgandTextLight light;
    ArgandTextSparks sparks;
    const ArgandTextExtra *extras;
    size_t extra_count;          /* At most 16. */
} ArgandTextEffect;

/* How long the effect takes over this layout until nothing in it moves any
 * more, delay, trails, sparks and lights counted; zero when nothing does.
 * What a transform does after that is its own. A NULL allocator is stock. */
ArgandResult argand_text_effect_measure(const ArgandAllocator *allocator, const ArgandTextLayout *layout,
                                        const ArgandTextEffect *effect, ArgandTimeUs *out);

typedef struct ArgandTextMotion {
    ArgandPoint travel, orbit;
    double phase_turns, cycles, rank_turns, hue_degrees;
    ArgandEasing easing;
    bool seeded_phase;
} ArgandTextMotion;

/* Add phase-driven travel, elliptical motion and hue to a pose.
 * Offsets and hue are weighted by eased travel. */
ArgandResult argand_text_pose_motion(const ArgandTextEffectSample *sample, const ArgandTextMotion *motion, ArgandTextPose *pose);
/* Add independent signed cell offsets sampled from the cluster's seeded clock.
 * Each nonnegative extent is scaled by sample.travel. */
ArgandResult argand_text_pose_noise(const ArgandTextEffectSample *sample, ArgandPoint extent,
                                    ArgandTimeUs interval_us, bool smooth, ArgandTextPose *pose);

/* Apply an effect to an immutable layout at options->elapsed_us. The
 * destination publishes atomically. Reduced motion settles the target. */
ArgandResult argand_text_effect_paint(const ArgandSurfaceView *view, ArgandCellPoint position,
                                      const ArgandTextLayout *layout, const ArgandTextPaintOptions *options,
                                      const ArgandTextEffect *effect);

/* Effect placement is component-local. Uses the mounted node's owner. */
ArgandResult argand_paint_text_effect(ArgandPaintContext *paint, ArgandCellPoint position,
                                      const ArgandTextLayout *layout, const ArgandTextPaintOptions *options,
                                      const ArgandTextEffect *effect);

#ifdef __cplusplus
}
#endif
#endif
