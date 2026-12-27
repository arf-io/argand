#ifndef ARGAND_PAINT_SAMPLE_H
#define ARGAND_PAINT_SAMPLE_H

#include <argand/animation.h>
#include <argand/color.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandPaintAddress {
    ARGAND_PAINT_PAD, ARGAND_PAINT_REPEAT, ARGAND_PAINT_REFLECT
} ArgandPaintAddress;

typedef struct ArgandGradientStop {
    double position;
    ArgandColor color;
    ArgandEasing from_here;
} ArgandGradientStop;

typedef struct ArgandGradient {
    const ArgandGradientStop *stops;
    size_t count;
    ArgandPaintAddress address;
    ArgandColorInterpolation interpolation;
} ArgandGradient;

typedef enum ArgandPaletteFilter {
    ARGAND_PALETTE_LINEAR, ARGAND_PALETTE_STEP
} ArgandPaletteFilter;

typedef struct ArgandPaletteRamp {
    ArgandPaletteView palette;
    ArgandPaletteFilter filter;
    ArgandPaintAddress address;
    ArgandColorInterpolation interpolation;
    ArgandEasing easing;
} ArgandPaletteRamp;

/* Stops are nondecreasing in [0,1]. Equal positions form a hard stop,
 * and the last stop at the position wins. Coordinates are finite. A
 * repeating linear palette includes the last-to-first interval. */
ArgandResult argand_gradient_sample(const ArgandGradient *gradient, double coordinate, ArgandColor *out);
ArgandResult argand_palette_sample(const ArgandPaletteRamp *ramp, double coordinate, ArgandColor *out);

/* How a pattern turns its field into colour: a pattern material
 * (pattern_material.h) and a prompt material (prompt_material.h) take all
 * three. */
typedef enum ArgandPatternColor {
    ARGAND_PATTERN_COLOR_PALETTE, ARGAND_PATTERN_COLOR_HUE_WHEEL, ARGAND_PATTERN_COLOR_RGB_SINE
} ArgandPatternColor;

/* A field a material draws. A pattern material (pattern_material.h) takes
 * every one; a prompt material (prompt_material.h) SOLID to PLASMA. Each
 * header gives its formula for each. */
typedef enum ArgandPattern {
    ARGAND_PATTERN_SOLID, ARGAND_PATTERN_LINEAR, ARGAND_PATTERN_DIAGONAL, ARGAND_PATTERN_WAVE, ARGAND_PATTERN_ROTATING_LINEAR,
    ARGAND_PATTERN_PLASMA, ARGAND_PATTERN_CONCENTRIC, ARGAND_PATTERN_MOIRE, ARGAND_PATTERN_AURORA, ARGAND_PATTERN_INTERFERENCE,
    ARGAND_PATTERN_CHEVRONS, ARGAND_PATTERN_DIAMOND
} ArgandPattern;

typedef enum ArgandPaintPattern {
    ARGAND_PAINT_LINEAR,
    ARGAND_PAINT_RADIAL,
    ARGAND_PAINT_CONIC,
    ARGAND_PAINT_WAVE,
    ARGAND_PAINT_PLASMA,
    ARGAND_PAINT_MOIRE,
    ARGAND_PAINT_AURORA,
    ARGAND_PAINT_INTERFERENCE,
    ARGAND_PAINT_CHEVRONS,
    ARGAND_PAINT_DIAMOND,
    ARGAND_PAINT_CHECKER,
    ARGAND_PAINT_UNIFORM
} ArgandPaintPattern;

/* How a pattern's angle moves: a paint sample's and a pattern material's. */
typedef enum ArgandPatternTurn {
    ARGAND_PATTERN_TURN_FIXED, ARGAND_PATTERN_TURN_SPIN, ARGAND_PATTERN_TURN_SWING
} ArgandPatternTurn;

typedef struct ArgandPaintField {
    ArgandPaintPattern pattern;
    double origin_x, origin_y;
    double scale_x, scale_y;
    double angle_degrees;
    ArgandPatternTurn rotation;
    ArgandTimeUs rotation_period_us;
    double swing_degrees;
    bool reverse_rotation;
    double phase, wave_amplitude;
    const ArgandTween *phase_track;
} ArgandPaintField;

typedef struct ArgandPaintSample {
    double x, y;
    ArgandTimeUs elapsed_us;
    ArgandMotionPolicy motion;
} ArgandPaintSample;

/* Transform coordinates from the supplied origin to rotated, scaled axes
 * and return the pattern's scalar plus phase. Sampling takes explicit
 * time. Reduced motion samples all animated controls at elapsed time zero. */
ArgandResult argand_paint_coordinate(const ArgandPaintField *field, ArgandPaintSample sample, double *out);

/* A value that moves with time and with the sample index. At elapsed
 * time t and index i the raw value is
 *     initial + step * i + rate * t / period_us
 * and the boundary maps it into [minimum, maximum]:
 *   CLAMP          stops at the ends.
 *   LOOP           wraps from the maximum back to the minimum.
 *   BOUNCE         travels back and forth.
 *   RANDOM         holds a seeded random level for each unit of travel.
 *   SMOOTH_RANDOM  eases between successive random levels.
 * The easing shapes the position inside the range. A period of zero is
 * one second. An empty range (maximum <= minimum) is the minimum, so
 * argand_paint_track_constant(v) is a fixed value. Reduced motion samples at
 * elapsed time zero. */
typedef enum ArgandPaintBoundary {
    ARGAND_PAINT_CLAMP, ARGAND_PAINT_LOOP, ARGAND_PAINT_BOUNCE, ARGAND_PAINT_RANDOM, ARGAND_PAINT_SMOOTH_RANDOM
} ArgandPaintBoundary;

typedef struct ArgandPaintTrack {
    double initial, step, rate;
    double minimum, maximum;
    ArgandTimeUs period_us;
    ArgandPaintBoundary boundary;
    ArgandEasing easing;
    uint32_t seed;
    /* Sine easing's cosine source. NULL eases with argand_ease; a record
     * eases as 0.5 - 0.5 cos(180 p) with argand_math_cos (with ARGAND_MATH_TABLE,
     * the table cosine's exact values). */
    const ArgandMath *math;
} ArgandPaintTrack;

ArgandPaintTrack argand_paint_track_constant(double value);
ArgandResult argand_paint_track_sample(const ArgandPaintTrack *track, ArgandTimeUs elapsed_us, double index, double *out);

/* Color authored as channels in one space, each its own track: the
 * channel material model.
 *   space     Channels follow the space's order (see color.h), and stops
 *             mix in it. ARGAND_COLOR_DEFAULT is OKLAB, or OKLCH with a
 *             hue_step. Values outside a channel's domain are clamped
 *             before conversion.
 *   alpha     Optional track for straight alpha; NULL is opaque.
 *   per_index When false every sample uses index zero, so one color
 *             covers the whole target; when true the sample's index (which
 *             character or entity) drives each track's step, hue_step and
 *             stop_spacing.
 *   hue_step  Degrees added to the hue of HSL, HSV or OKLCH per index.
 *   stops     Optional cyclic gradient that replaces the channel tracks:
 *             stop_count colors in `space`, equally spaced around a loop.
 *             stop_position (plus index * stop_spacing) picks the place;
 *             its fractional part runs once around. Channels interpolate
 *             linearly, and OKLCH hue takes the shorter arc.
 *   palette   Optional indexed colors: the first channel's value, floored
 *             and wrapped, selects the entry. The result is sRGB.
 * The result stays in that space; argand_paint_sample_rgba's gamut policy
 * brings OKLab and OKLCH into sRGB (REDUCE_CHROMA keeps lightness and
 * hue). */
typedef struct ArgandPaintChannels {
    ArgandColorSpace space;
    ArgandPaintTrack channel[4];
    const ArgandPaintTrack *alpha;
    bool per_index;
    double hue_step;
    const ArgandColor *stops;
    size_t stop_count;
    ArgandPaintTrack stop_position;
    double stop_spacing;
    ArgandPaletteView palette;
} ArgandPaintChannels;

ArgandResult argand_paint_channels_sample(const ArgandPaintChannels *paint, ArgandPaintSample sample, double index,
                                          ArgandColor *out);

/* A caller formula used wherever a paint is: it returns the color of one
 * sample at one index. The callback must be pure for given arguments; a
 * failure or an invalid color fails the sample with CALLBACK_FAILED. */
typedef struct ArgandPaintSampler {
    ArgandResult (*sample)(void *user, ArgandPaintSample sample, double index, ArgandColor *out);
    void *user;
} ArgandPaintSampler;

/* Where a paint is strongest. A sample's distance from the focus is
 * measured in cells by mode: ROW by rows from center_y, COLUMN by columns
 * from center_x, RADIAL from the center with a row counted as two columns,
 * DIAGONAL across the band through the center that falls one row every two
 * columns. Distances beyond `reach` count as reach (zero: no limit). With
 * distance d, the paint's clock runs at (1 - speed_falloff)^d of its rate,
 * and the sampled color keeps (1 - saturation_falloff)^d of its chroma and
 * (1 - brightness_falloff)^d of its lightness, in OKLCH. Falloffs are
 * shares in [0, 1]; all zero, or mode NONE, leaves the paint as it is. */
/* Where a pattern falls off from: a paint sample's focus and a pattern material's. */
typedef enum ArgandPatternFocus {
    ARGAND_PATTERN_FOCUS_NONE, ARGAND_PATTERN_FOCUS_ROW, ARGAND_PATTERN_FOCUS_COLUMN, ARGAND_PATTERN_FOCUS_RADIAL, ARGAND_PATTERN_FOCUS_DIAGONAL
} ArgandPatternFocus;
typedef struct ArgandPaintFocus {
    ArgandPatternFocus mode;
    double center_x, center_y;
    double speed_falloff, saturation_falloff, brightness_falloff;
    double reach;
} ArgandPaintFocus;

typedef enum ArgandPaintKind {
    ARGAND_PAINT_SOLID, ARGAND_PAINT_GRADIENT, ARGAND_PAINT_PALETTE, ARGAND_PAINT_CHANNELS, ARGAND_PAINT_SAMPLER
} ArgandPaintKind;

typedef struct ArgandPaint {
    ArgandPaintKind kind;
    ArgandPaintField field; /* Used by gradient and palette paint. */
    union {
        ArgandColor solid;
        ArgandGradient gradient;
        ArgandPaletteRamp palette;
        ArgandPaintChannels channels;
        ArgandPaintSampler sampler;
    } content;
    double opacity;
    const ArgandKeyframeTrack *opacity_track; /* Optional normalized factor. */
    ArgandPaintFocus focus;               /* Every kind; see ArgandPaintFocus. */
} ArgandPaint;

/* Descriptors and all arrays are borrowed through the call. Sampling is
 * allocation-free and stateless. Opacity multiplies straight alpha. All
 * result-pointer APIs preserve outputs on invalid input or overflow. */
ArgandResult argand_paint_sample(const ArgandPaint *paint, ArgandPaintSample sample, ArgandColor *out);
ArgandResult argand_paint_sample_rgba(const ArgandPaint *paint, ArgandPaintSample sample,
                                      ArgandGamutPolicy gamut, ArgandRgba *out);
/* The same at a sample index, for per-index channel paint and samplers,
 * converted to bytes by an explicit rule (see color.h). The calls above
 * sample at index zero. */
ArgandResult argand_paint_sample_index(const ArgandPaint *paint, ArgandPaintSample sample, double index, ArgandColor *out);
ArgandResult argand_paint_sample_index_rgba(const ArgandPaint *paint, ArgandPaintSample sample, double index,
                                            ArgandRgbaConversion conversion, ArgandRgba *out);

#ifdef __cplusplus
}
#endif
#endif
